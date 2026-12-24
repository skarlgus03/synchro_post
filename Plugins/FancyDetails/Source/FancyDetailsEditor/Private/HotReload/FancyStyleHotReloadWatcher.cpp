#include "HotReload/FancyStyleHotReloadWatcher.h"

#include "DirectoryWatcherModule.h"
#include "FancyDetailsCoreModule.h"
#include "HAL/FileManager.h"
#include "IDirectoryWatcher.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Serialization/FancyStyleSheetSerializer.h"

namespace FancyStyleHotReloadWatcherPrivate
{
	constexpr float HotReloadDebounceSeconds = 0.15f;
	const FString StyleFileSuffix(TEXT(".fancystyle.json"));
	const FString ThemeFileSuffix(TEXT(".fancytheme.json"));

	FString NormalizeDirForPrefixMatch(const FString& InDir)
	{
		FString FullPath = FPaths::ConvertRelativePathToFull(InDir);
		FPaths::NormalizeDirectoryName(FullPath);
		if (FullPath.EndsWith(TEXT("/")) == false)
		{
			FullPath.AppendChar(TEXT('/'));
		}
		return FullPath;
	}

	bool ExtractBaseNameWithSuffix(const FString& FileNameOnly, const FString& Suffix, FName& OutBaseName)
	{
		if (FileNameOnly.EndsWith(Suffix, ESearchCase::IgnoreCase) == false)
		{
			return false;
		}

		const FString Base = FileNameOnly.Left(FileNameOnly.Len() - Suffix.Len()).TrimStartAndEnd();
		if (Base.IsEmpty())
		{
			return false;
		}

		OutBaseName = FName(*Base);
		return true;
	}
}

FFancyStyleHotReloadWatcher::~FFancyStyleHotReloadWatcher()
{
	StopWatching();
}

void FFancyStyleHotReloadWatcher::StartWatching()
{
	if (IsWatching())
	{
		return;
	}

	const FString TeamDir = FFancyStyleSheetSerializer::GetTeamStyleDirectory();
	const FString LocalDir = FFancyStyleSheetSerializer::GetLocalOverrideStyleDirectory();

	NormalizedTeamFancyDir = FancyStyleHotReloadWatcherPrivate::NormalizeDirForPrefixMatch(TeamDir);
	NormalizedLocalFancyDir = FancyStyleHotReloadWatcherPrivate::NormalizeDirForPrefixMatch(LocalDir);

	// Saved/Config/FancyDetails/는 gitignore 영역이므로 미리 생성해 직접 감시한다.
	IFileManager::Get().MakeDirectory(*LocalDir, /*Tree*/ true);
	RegisterWatchDirectory(LocalDir);

	// Config/FancyDetails/는 git 추적 영역이므로 빈 폴더를 만들지 않고,
	// 미존재 시 항상 존재하는 상위 Config/를 서브트리 포함(Flags=0) 감시해 경로로 필터링한다.
	if (FPaths::DirectoryExists(TeamDir))
	{
		RegisterWatchDirectory(TeamDir);
	}
	else
	{
		const FString ProjectConfigDir = FPaths::ProjectConfigDir();
		if (FPaths::DirectoryExists(ProjectConfigDir))
		{
			RegisterWatchDirectory(ProjectConfigDir);
		}
	}
}

void FFancyStyleHotReloadWatcher::StopWatching()
{
	CancelDebouncedFlush();
	PendingBatch.Reset();

	if (WatchedDirectories.Num() == 0)
	{
		return;
	}

	if (FModuleManager::Get().IsModuleLoaded(TEXT("DirectoryWatcher")))
	{
		FDirectoryWatcherModule& WatcherModule = FModuleManager::GetModuleChecked<FDirectoryWatcherModule>(TEXT("DirectoryWatcher"));
		if (IDirectoryWatcher* Watcher = WatcherModule.Get())
		{
			for (const FWatchedDirectoryEntry& Entry : WatchedDirectories)
			{
				if (Entry.DelegateHandle.IsValid())
				{
					Watcher->UnregisterDirectoryChangedCallback_Handle(Entry.DirectoryPath, Entry.DelegateHandle);
				}
			}
		}
	}

	WatchedDirectories.Empty();
}

void FFancyStyleHotReloadWatcher::ProcessFileChanges(const TArray<FFileChangeData>& FileChanges, bool bDoFlushImmediately)
{
	if (NormalizedTeamFancyDir.IsEmpty())
	{
		NormalizedTeamFancyDir = FancyStyleHotReloadWatcherPrivate::NormalizeDirForPrefixMatch(
			FFancyStyleSheetSerializer::GetTeamStyleDirectory());
	}
	if (NormalizedLocalFancyDir.IsEmpty())
	{
		NormalizedLocalFancyDir = FancyStyleHotReloadWatcherPrivate::NormalizeDirForPrefixMatch(
			FFancyStyleSheetSerializer::GetLocalOverrideStyleDirectory());
	}

	bool bAddedRelevantChange = false;
	for (const FFileChangeData& Change : FileChanges)
	{
		if (Change.Action == FFileChangeData::FCA_RescanRequired)
		{
			PendingBatch.bAllStylesChanged = true;
			PendingBatch.bAllThemesChanged = true;
			bAddedRelevantChange = true;
			continue;
		}

		if (Change.Filename.IsEmpty())
		{
			continue;
		}

		FString NormalizedPath = FPaths::ConvertRelativePathToFull(Change.Filename);
		FPaths::NormalizeFilename(NormalizedPath);
		if (IsInsideWatchedFancyDir(NormalizedPath) == false)
		{
			continue;
		}

		const FString FileNameOnly = FPaths::GetCleanFilename(NormalizedPath);
		FName BaseName = NAME_None;
		if (FancyStyleHotReloadWatcherPrivate::ExtractBaseNameWithSuffix(
			FileNameOnly,
			FancyStyleHotReloadWatcherPrivate::StyleFileSuffix,
			BaseName))
		{
			PendingBatch.ChangedStyleClassNames.Add(BaseName);
			bAddedRelevantChange = true;
		}
		else if (FancyStyleHotReloadWatcherPrivate::ExtractBaseNameWithSuffix(
			FileNameOnly,
			FancyStyleHotReloadWatcherPrivate::ThemeFileSuffix,
			BaseName))
		{
			PendingBatch.ChangedThemeNames.Add(BaseName);
			bAddedRelevantChange = true;
		}
	}

	if (bAddedRelevantChange == false)
	{
		return;
	}

	if (bDoFlushImmediately)
	{
		FlushPendingChangesNow();
	}
	else
	{
		ScheduleDebouncedFlush();
	}
}

void FFancyStyleHotReloadWatcher::FlushPendingChangesNow()
{
	CancelDebouncedFlush();

	if (PendingBatch.HasAnyChanges() == false)
	{
		return;
	}

	const FFancyStyleFileChangeBatch BatchToBroadcast = PendingBatch;
	PendingBatch.Reset();

	UE_LOG(LogFancyDetails, Log, TEXT("[FancyDetails] Style/Theme Hot Reload 감지 | Styles=%d Themes=%d Rescan=%d"),
		BatchToBroadcast.ChangedStyleClassNames.Num(),
		BatchToBroadcast.ChangedThemeNames.Num(),
		(BatchToBroadcast.bAllStylesChanged || BatchToBroadcast.bAllThemesChanged) ? 1 : 0);

	OnStyleFilesChangedEvent.Broadcast(BatchToBroadcast);
}

void FFancyStyleHotReloadWatcher::RegisterWatchDirectory(const FString& DirectoryPath)
{
	if (DirectoryPath.IsEmpty() || FPaths::DirectoryExists(DirectoryPath) == false)
	{
		return;
	}

	FDirectoryWatcherModule* WatcherModule = FModuleManager::LoadModulePtr<FDirectoryWatcherModule>(TEXT("DirectoryWatcher"));
	if (WatcherModule == nullptr)
	{
		return;
	}

	IDirectoryWatcher* Watcher = WatcherModule->Get();
	if (Watcher == nullptr)
	{
		return;
	}

	const FString FullDir = FPaths::ConvertRelativePathToFull(DirectoryPath);
	FDelegateHandle Handle;
	const bool bRegistered = Watcher->RegisterDirectoryChangedCallback_Handle(
		FullDir,
		IDirectoryWatcher::FDirectoryChanged::CreateSP(this, &FFancyStyleHotReloadWatcher::HandleDirectoryChanged),
		Handle,
		/*Flags*/ 0);

	if (bRegistered && Handle.IsValid())
	{
		FWatchedDirectoryEntry Entry;
		Entry.DirectoryPath = FullDir;
		Entry.DelegateHandle = Handle;
		WatchedDirectories.Add(MoveTemp(Entry));
	}
	else
	{
		UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetails] DirectoryWatcher 등록 실패 | Dir=%s"), *FullDir);
	}
}

void FFancyStyleHotReloadWatcher::HandleDirectoryChanged(const TArray<FFileChangeData>& FileChanges)
{
	ProcessFileChanges(FileChanges, /*bDoFlushImmediately*/ false);
}

void FFancyStyleHotReloadWatcher::ScheduleDebouncedFlush()
{
	CancelDebouncedFlush();

	TWeakPtr<FFancyStyleHotReloadWatcher> SelfWeak = AsShared();
	DebounceTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([SelfWeak](float DeltaTime) -> bool
		{
			if (TSharedPtr<FFancyStyleHotReloadWatcher> Self = SelfWeak.Pin())
			{
				Self->DebounceTickerHandle.Reset();
				Self->FlushPendingChangesNow();
			}
			return false;
		}),
		FancyStyleHotReloadWatcherPrivate::HotReloadDebounceSeconds);
}

void FFancyStyleHotReloadWatcher::CancelDebouncedFlush()
{
	if (DebounceTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(DebounceTickerHandle);
		DebounceTickerHandle.Reset();
	}
}

bool FFancyStyleHotReloadWatcher::IsInsideWatchedFancyDir(const FString& NormalizedFilePath) const
{
	if (NormalizedTeamFancyDir.IsEmpty() == false && NormalizedFilePath.StartsWith(NormalizedTeamFancyDir, ESearchCase::IgnoreCase))
	{
		return true;
	}
	if (NormalizedLocalFancyDir.IsEmpty() == false && NormalizedFilePath.StartsWith(NormalizedLocalFancyDir, ESearchCase::IgnoreCase))
	{
		return true;
	}
	return false;
}
