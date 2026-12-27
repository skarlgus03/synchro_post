#include "FancyDataBridgeDryRunSession.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "DataBridgePipeline.h"
#include "DataBridgeRegistry.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Interfaces/DataBridgeFormat.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/UObjectHash.h"

namespace FancyDataBridgeDryRunSessionPrivate
{
	bool AreJsonValuesEquivalent(const TSharedPtr<FJsonValue>& A, const TSharedPtr<FJsonValue>& B)
	{
		if (A.IsValid() == false && B.IsValid() == false)
		{
			return true;
		}
		if (A.IsValid() == false || B.IsValid() == false)
		{
			return false;
		}
		if (A->Type != B->Type)
		{
			return false;
		}

		switch (A->Type)
		{
		case EJson::Null:
			return true;
		case EJson::Boolean:
			return A->AsBool() == B->AsBool();
		case EJson::Number:
			return FMath::IsNearlyEqual(A->AsNumber(), B->AsNumber(), 1e-6);
		case EJson::String:
			return A->AsString().Equals(B->AsString(), ESearchCase::CaseSensitive);
		case EJson::Array:
		{
			const TArray<TSharedPtr<FJsonValue>>& ArrA = A->AsArray();
			const TArray<TSharedPtr<FJsonValue>>& ArrB = B->AsArray();
			if (ArrA.Num() != ArrB.Num())
			{
				return false;
			}
			for (int32 Index = 0; Index < ArrA.Num(); ++Index)
			{
				if (AreJsonValuesEquivalent(ArrA[Index], ArrB[Index]) == false)
				{
					return false;
				}
			}
			return true;
		}
		case EJson::Object:
		{
			const TSharedPtr<FJsonObject> ObjA = A->AsObject();
			const TSharedPtr<FJsonObject> ObjB = B->AsObject();
			if (ObjA.IsValid() == false || ObjB.IsValid() == false)
			{
				return ObjA.IsValid() == ObjB.IsValid();
			}
			if (ObjA->Values.Num() != ObjB->Values.Num())
			{
				return false;
			}
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : ObjA->Values)
			{
				const TSharedPtr<FJsonValue> OtherVal = ObjB->TryGetField(Pair.Key);
				if (OtherVal.IsValid() == false || AreJsonValuesEquivalent(Pair.Value, OtherVal) == false)
				{
					return false;
				}
			}
			return true;
		}
		default:
			return false;
		}
	}
}

void FFancyDataBridgeDryRunSession::Reset()
{
	SourceLabel.Reset();
	Plan = FDataBridgeImportPlan();
	Changes.Reset();
	RehearseCtx = FDataBridgeContext();
	BaselineSnapshotByPackageName.Reset();
	bRehearseSucceeded = false;
	bCommitted = false;
}

bool FFancyDataBridgeDryRunSession::RehearseFromFile(const FString& FilePath)
{
	Reset();

	FString ResolvedPath = FilePath.TrimStartAndEnd().TrimQuotes();
	if (ResolvedPath.IsEmpty())
	{
		RehearseCtx.AddError(TEXT("Input file path is empty"));
		return false;
	}
	if (FPaths::IsRelative(ResolvedPath))
	{
		ResolvedPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), ResolvedPath);
	}

	FString FileText;
	if (FFileHelper::LoadFileToString(FileText, *ResolvedPath) == false)
	{
		SourceLabel = ResolvedPath;
		RehearseCtx.AddError(FString::Printf(TEXT("Cannot read file '%s'"), *ResolvedPath));
		return false;
	}

	return RehearseFromJsonString(FileText, ResolvedPath);
}

bool FFancyDataBridgeDryRunSession::RehearseFromJsonString(const FString& JsonText, const FString& InSourceLabel)
{
	Reset();
	SourceLabel = InSourceLabel;

	const IDataBridgeFormat* JsonFormat = FDataBridgeRegistry::FindFormatByExtension(TEXT("json"));
	if (JsonFormat == nullptr)
	{
		RehearseCtx.AddError(TEXT("No DataBridge JSON format registered"));
		return false;
	}

	TSharedPtr<FDataBridgeObject> RootObj;
	if (JsonFormat->Read(JsonText, RootObj, RehearseCtx) == false || RootObj.IsValid() == false)
	{
		return false;
	}

	if (FDataBridgePipeline::BuildImportPlan(*RootObj, Plan, RehearseCtx) == false)
	{
		Plan = FDataBridgeImportPlan();
		Changes.Reset();
		return false;
	}

	if (FDataBridgePipeline::Rehearse(Plan, RehearseCtx, &Changes) == false)
	{
		Plan = FDataBridgeImportPlan();
		Changes.Reset();
		return false;
	}

	// Commit 직전 Stale 덮어쓰기를 막기 위해 Rehearse 시점의 각 Update 대상 에셋 IR 스냅샷을 저장한다.
	for (const FDataBridgeImportEntry& Entry : Plan.Entries)
	{
		if (Entry.Action != EDataBridgeImportAction::Update)
		{
			continue;
		}

		TSharedPtr<FDataBridgeObject> SnapshotObj;
		FString CaptureErr;
		if (CaptureAssetSnapshot(Entry, SnapshotObj, CaptureErr) == false)
		{
			RehearseCtx.AddError(TEXT("Snapshot capture failed: ") + CaptureErr);
			Plan = FDataBridgeImportPlan();
			Changes.Reset();
			BaselineSnapshotByPackageName.Reset();
			return false;
		}
		BaselineSnapshotByPackageName.Add(Entry.PackageName, SnapshotObj);
	}

	bRehearseSucceeded = true;
	return true;
}

bool FFancyDataBridgeDryRunSession::HasStaleTargets(TArray<FString>& OutStaleReasons) const
{
	OutStaleReasons.Reset();

	if (bRehearseSucceeded == false)
	{
		OutStaleReasons.Add(TEXT("Dry-Run has not succeeded yet."));
		return true;
	}

	IAssetRegistry* AssetRegistry = IAssetRegistry::Get();

	for (const FDataBridgeImportEntry& Entry : Plan.Entries)
	{
		if (Entry.Action == EDataBridgeImportAction::Update)
		{
			const TSharedPtr<FDataBridgeObject>* BaselinePtr = BaselineSnapshotByPackageName.Find(Entry.PackageName);
			if (BaselinePtr == nullptr || BaselinePtr->IsValid() == false)
			{
				OutStaleReasons.Add(FString::Printf(TEXT("%s: missing baseline snapshot"), *Entry.PackageName));
				continue;
			}

			TSharedPtr<FDataBridgeObject> CurrentSnapshot;
			FString CaptureErr;
			if (CaptureAssetSnapshot(Entry, CurrentSnapshot, CaptureErr) == false)
			{
				OutStaleReasons.Add(CaptureErr);
				continue;
			}

			if (AreJsonObjectsEquivalent(*(*BaselinePtr), *CurrentSnapshot) == false)
			{
				OutStaleReasons.Add(FString::Printf(
					TEXT("%s: asset was modified after Dry-Run (re-run Dry-Run before Commit)"),
					*Entry.PackageName));
			}
		}
		else if (Entry.Action == EDataBridgeImportAction::Create)
		{
			if (UPackage* ExistingPkg = FindPackage(nullptr, *Entry.PackageName))
			{
				bool bHasExistingObject = (FindObject<UObject>(ExistingPkg, *Entry.AssetName) != nullptr)
					|| (ExistingPkg->FindAssetInPackage() != nullptr);
				if (bHasExistingObject == false)
				{
					// Transient 패키지에서도 RF_Public|RF_Standalone 탑레벨 객체가 생성됐으면 충돌로 차단한다.
					ForEachObjectWithPackage(ExistingPkg, [&bHasExistingObject](UObject* Obj)
					{
						if (IsValid(Obj) && Obj->HasAnyFlags(RF_Public | RF_Standalone))
						{
							bHasExistingObject = true;
							return false;
						}
						return true;
					}, EGetObjectsFlags::None);
				}

				if (bHasExistingObject)
				{
					OutStaleReasons.Add(FString::Printf(
						TEXT("%s: asset appeared in target package after Dry-Run (re-run Dry-Run before Commit)"),
						*Entry.PackageName));
					continue;
				}
			}

			if (AssetRegistry != nullptr)
			{
				TArray<FAssetData> ExistingAssets;
				AssetRegistry->GetAssetsByPackageName(FName(*Entry.PackageName), ExistingAssets);
				if (ExistingAssets.Num() > 0)
				{
					OutStaleReasons.Add(FString::Printf(
						TEXT("%s: asset registered in AssetRegistry after Dry-Run (re-run Dry-Run before Commit)"),
						*Entry.PackageName));
					continue;
				}
			}

			if (FPackageName::DoesPackageExist(Entry.PackageName))
			{
				OutStaleReasons.Add(FString::Printf(
					TEXT("%s: package appeared on disk after Dry-Run (re-run Dry-Run before Commit)"),
					*Entry.PackageName));
			}
		}
	}

	return OutStaleReasons.Num() > 0;
}

bool FFancyDataBridgeDryRunSession::TryCommit(TArray<FString>& OutStaleReasons, FDataBridgeContext& OutCommitCtx)
{
	OutStaleReasons.Reset();
	OutCommitCtx = FDataBridgeContext();

	if (CanCommit() == false)
	{
		OutCommitCtx.AddError(bCommitted
			? TEXT("This Dry-Run session was already committed. Re-run Dry-Run to apply again.")
			: TEXT("Cannot commit before a successful Dry-Run."));
		return false;
	}

	if (HasStaleTargets(OutStaleReasons))
	{
		for (const FString& Reason : OutStaleReasons)
		{
			OutCommitCtx.AddError(TEXT("Stale target blocked: ") + Reason);
		}
		return false;
	}

	if (FDataBridgePipeline::Commit(Plan, OutCommitCtx) == false)
	{
		return false;
	}

	bCommitted = true;
	return true;
}

bool FFancyDataBridgeDryRunSession::CaptureAssetSnapshot(
	const FDataBridgeImportEntry& Entry,
	TSharedPtr<FDataBridgeObject>& OutSnapshotObj,
	FString& OutErrorReason)
{
	OutSnapshotObj.Reset();
	OutErrorReason.Reset();

	UClass* ExpectedClass = Entry.Class.Get();
	if (ExpectedClass == nullptr)
	{
		OutErrorReason = FString::Printf(TEXT("%s: target class is no longer loaded"), *Entry.PackageName);
		return false;
	}

	UObject* RealObj = LoadObject<UObject>(nullptr, *Entry.GetObjectPath(), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (IsValid(RealObj) == false)
	{
		OutErrorReason = FString::Printf(TEXT("%s: existing asset could not be loaded"), *Entry.PackageName);
		return false;
	}

	if (RealObj->GetClass() != ExpectedClass)
	{
		OutErrorReason = FString::Printf(TEXT("%s: asset class changed (%s -> %s)"),
			*Entry.PackageName, *ExpectedClass->GetName(), *RealObj->GetClass()->GetName());
		return false;
	}

	FDataBridgeContext ScratchCtx;
	UObject* Targets[] = { RealObj };
	TSharedPtr<FDataBridgeObject> Exported = FDataBridgePipeline::Export(Targets, ScratchCtx);
	if (Exported.IsValid() == false || ScratchCtx.HasErrors())
	{
		OutErrorReason = FString::Printf(TEXT("%s: failed to capture snapshot (%s)"), *Entry.PackageName, *ScratchCtx.BuildReport());
		return false;
	}

	OutSnapshotObj = Exported;
	return true;
}

bool FFancyDataBridgeDryRunSession::AreJsonObjectsEquivalent(const FDataBridgeObject& A, const FDataBridgeObject& B)
{
	if (A.Values.Num() != B.Values.Num())
	{
		return false;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : A.Values)
	{
		const TSharedPtr<FJsonValue> OtherVal = B.TryGetField(Pair.Key);
		if (OtherVal.IsValid() == false || FancyDataBridgeDryRunSessionPrivate::AreJsonValuesEquivalent(Pair.Value, OtherVal) == false)
		{
			return false;
		}
	}
	return true;
}
