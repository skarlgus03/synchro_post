#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"

struct FFileChangeData;

/**
 * 디바운스 구간 동안 누적된 .fancystyle.json / .fancytheme.json 변경 내역 배치.
 */
struct FFancyStyleFileChangeBatch
{
	TSet<FName> ChangedStyleClassNames;
	TSet<FName> ChangedThemeNames;
	bool bAllStylesChanged = false;
	bool bAllThemesChanged = false;

	bool HasAnyChanges() const
	{
		return bAllStylesChanged || bAllThemesChanged || ChangedStyleClassNames.Num() > 0 || ChangedThemeNames.Num() > 0;
	}

	bool AffectsStyleClass(FName ClassName) const
	{
		if (bAllStylesChanged)
		{
			return true;
		}
		return ClassName.IsNone() == false && ChangedStyleClassNames.Contains(ClassName);
	}

	bool AffectsTheme(FName ThemeName) const
	{
		if (bAllThemesChanged)
		{
			return true;
		}
		return ThemeName.IsNone() == false && ChangedThemeNames.Contains(ThemeName);
	}

	void Reset()
	{
		ChangedStyleClassNames.Reset();
		ChangedThemeNames.Reset();
		bAllStylesChanged = false;
		bAllThemesChanged = false;
	}
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnFancyStyleFilesChanged, const FFancyStyleFileChangeBatch&);

/**
 * IDirectoryWatcher를 이용해 Config/FancyDetails/ 와 Saved/Config/FancyDetails/ 의
 * .fancystyle.json / .fancytheme.json 파일 변경을 감시하고 짧은 디바운스 후 알린다.
 * - Windows ReadDirectoryChangesW는 미존재 디렉터리 등록 시 실패(DirectoryWatchRequestWindows.cpp:74-86)하므로
 *   Saved/Config/FancyDetails/는 생성 후 감시하고, Config/FancyDetails/는 미존재 시 상위 Config/를
 *   서브트리 포함(Flags=0) 감시하며 경로 필터링한다.
 */
class FFancyStyleHotReloadWatcher : public TSharedFromThis<FFancyStyleHotReloadWatcher>
{
	// ========================================== EVENTS ==========================================
public:
	FOnFancyStyleFilesChanged OnStyleFilesChangedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	FFancyStyleHotReloadWatcher() = default;
	~FFancyStyleHotReloadWatcher();

	void StartWatching();
	void StopWatching();
	bool IsWatching() const { return WatchedDirectories.Num() > 0; }

	/** 테스트·수동 트리거용으로 파일 변경 이벤트를 직접 처리한다. */
	void ProcessFileChanges(const TArray<FFileChangeData>& FileChanges, bool bDoFlushImmediately = false);

	/** 예약된 디바운스 배치를 즉시 발행한다. */
	void FlushPendingChangesNow();

private:
	void RegisterWatchDirectory(const FString& DirectoryPath);
	void HandleDirectoryChanged(const TArray<FFileChangeData>& FileChanges);
	void ScheduleDebouncedFlush();
	void CancelDebouncedFlush();

	bool IsInsideWatchedFancyDir(const FString& NormalizedFilePath) const;

	// ======================================== PROPERTIES ========================================
private:
	struct FWatchedDirectoryEntry
	{
		FString DirectoryPath;
		FDelegateHandle DelegateHandle;
	};

	TArray<FWatchedDirectoryEntry> WatchedDirectories;
	FString NormalizedTeamFancyDir;
	FString NormalizedLocalFancyDir;

	FFancyStyleFileChangeBatch PendingBatch;
	FTSTicker::FDelegateHandle DebounceTickerHandle;
};
