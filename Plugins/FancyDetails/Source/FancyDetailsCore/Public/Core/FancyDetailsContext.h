#pragma once

#include "CoreMinimal.h"
#include "Core/FancyLayoutModel.h"
#include "Core/FancyTheme.h"
#include "UObject/ObjectMacros.h"

class UBlueprint;
class UObject;

struct FANCYDETAILSCORE_API FFancyValidationSummary
{
	EDataValidationResult Result = EDataValidationResult::NotValidated;
	TArray<FText> Errors;
	TArray<FText> Warnings;

	bool HasIssues() const
	{
		return Errors.Num() > 0 || Warnings.Num() > 0;
	}
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnFancyTargetChanged, UObject*);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnFancySelectionChanged, FName /*ContainerPath*/, int32 /*ElementIndex*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnFancyThemeChanged, const FFancyThemeData&);
DECLARE_MULTICAST_DELEGATE(FOnFancyLayoutChanged);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnFancyValidationUpdated, const FFancyValidationSummary&);

/**
 * FancyDetails 창 하나가 소유하는 공용 상태 허브.
 * - UBlueprint(Data-Only Blueprint 등)가 들어오면 내부 CDO(GeneratedClass->GetDefaultObject())로
 *   자동 언랩하고, 편집 완료 시 FBlueprintEditorUtils::MarkBlueprintAsModified로 BP Dirty를 동기화한다.
 */
class FANCYDETAILSCORE_API FFancyDetailsContext : public TSharedFromThis<FFancyDetailsContext>
{
	// ========================================== EVENTS ==========================================
public:
	/** SetTargetObject가 새 대상으로 전환하기 직전에 발행된다(활성 프리뷰 패널의 선행 Soft 로드 차단용). */
	FSimpleMulticastDelegate OnTargetChangingEvent;
	FOnFancyTargetChanged OnTargetChangedEvent;
	/** Master-Detail 선택 전환 직전·직후 브래킷 이벤트(2D/3D 동시 갱신 뒤 모드 1회 결정용). */
	FSimpleMulticastDelegate OnSelectionChangingEvent;
	FOnFancySelectionChanged OnSelectionChangedEvent;
	FSimpleMulticastDelegate OnSelectionChangedCompletedEvent;
	FOnFancyThemeChanged OnThemeChangedEvent;
	FOnFancyLayoutChanged OnLayoutChangedEvent;
	FOnFancyValidationUpdated OnValidationUpdatedEvent;
	/** 대상 객체의 데이터가 편집·Undo·CallInEditor 등으로 변경되었을 때 발행된다. */
	FSimpleMulticastDelegate OnDataEditedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	FFancyDetailsContext();
	~FFancyDetailsContext();

	/** UObject(또는 UBlueprint)를 설정한다. UBlueprint면 GeneratedClass의 CDO로 자동 어댑트한다. */
	void SetTargetObject(UObject* NewTarget);

	/** 실제 DetailsView에 바인딩되는 대상 객체 (BP인 경우 CDO). */
	UObject* GetTargetObject() const { return TargetObject.Get(); }

	/** Data-Only Blueprint 어댑터를 통해 열린 경우 원본 UBlueprint를 반환한다. 아니면 nullptr. */
	UBlueprint* GetSourceBlueprint() const { return SourceBlueprint.Get(); }

	/** 브라우저·탭 라벨에 표시할 논리적 대표 에셋 객체 (BP면 UBlueprint, 아니면 TargetObject). */
	UObject* GetDisplayObject() const;

	bool IsTargetAsset() const;
	bool IsBlueprintCDOAdapterActive() const { return SourceBlueprint.IsValid(); }
	/** BP 리컴파일 등으로 대상 객체가 동일 논리 대상으로 교체되는 중인지 여부. */
	bool GetIsReplacingTargetObject() const { return bIsReplacingTargetObject; }

	/** 편집 완료 시 호출한다. BP CDO 어댑터가 활성화돼 있으면 원본 UBlueprint를 Modified 처리하고 OnDataEditedEvent를 발행한다. */
	void NotifyTargetEdited();

	const FFancyLayoutModel& GetLayoutModel() const { return LayoutModel; }
	void ApplyLayoutModel(const FFancyLayoutModel& NewModel);

	const FFancyThemeData& GetTheme() const { return CurrentTheme; }
	void SetThemeByName(FName ThemeName);
	void SetTheme(const FFancyThemeData& NewTheme);

	bool GetUseCardStyle() const { return LayoutModel.bUseCardStyle; }
	void SetUseCardStyle(bool bDoUseCardStyle);

	float GetUIScale() const { return LayoutModel.UIScale; }
	void SetUIScale(float NewScale);

	float GetFontSizeOffset() const { return CurrentTheme.FontSizeOffset; }
	void SetFontSizeOffset(float NewOffset);
	void SetCustomFontPath(const FString& NewFontPath);

	bool GetShowPreviewPanel() const { return LayoutModel.bShowPreviewPanel; }
	void SetShowPreviewPanel(bool bDoShowPreviewPanel);

	/**
	 * 디스크의 .fancystyle.json / .fancytheme.json을 다시 읽어 현재 컨텍스트에 반영한다.
	 * 파일이 깨졌거나 삭제된 경우에도 크래시 없이 자동 분석 레이아웃·기본 테마로 안전 폴백한다.
	 */
	void ReloadStyleAndThemeFromDisk(bool bDoReloadStyle = true, bool bDoReloadTheme = true);

	/**
	 * Master-Detail 선택 상태를 알린다.
	 * bForceNotify=true이면 이전과 같은 (ContainerPath, ElementIndex)라도
	 * 삭제·Undo·편집으로 해당 인덱스의 내용이 바뀐 경우 프리뷰 갱신을 위해 이벤트를 발행한다.
	 */
	void NotifyContainerSelection(FName ContainerPath, int32 ElementIndex, bool bForceNotify = false);
	FName GetSelectedContainerPath() const { return SelectedContainerPath; }
	int32 GetSelectedElementIndex() const { return SelectedElementIndex; }

	const FFancyValidationSummary& RunValidationNow();
	const FFancyValidationSummary& GetValidationSummary() const { return ValidationSummary; }

	bool InvokeActionFunction(FName FunctionName);

	/** UBlueprint를 입력받았을 때 편집 가능한 CDO로 변환하는 정적 헬퍼. */
	static UObject* ResolveEditableTarget(UObject* InObject, UBlueprint*& OutSourceBlueprint);

private:
	void HandleObjectsReplaced(const TMap<UObject*, UObject*>& ReplacementMap);

	// ======================================== PROPERTIES ========================================
private:
	TWeakObjectPtr<UObject> TargetObject;
	TWeakObjectPtr<UBlueprint> SourceBlueprint;
	FFancyLayoutModel LayoutModel;
	FFancyThemeData CurrentTheme;
	FFancyValidationSummary ValidationSummary;

	FName SelectedContainerPath = NAME_None;
	int32 SelectedElementIndex = INDEX_NONE;
	bool bIsReplacingTargetObject = false;

	/** 같은 창에서 다른 에셋으로 전환해도 유지되는 사용자 지정 뷰 스케일/폰트 크기 오버라이드. */
	bool bHasUserUIScaleOverride = false;
	float UserUIScaleOverride = 1.0f;
	bool bHasUserFontSizeOffsetOverride = false;
	float UserFontSizeOffsetOverride = 0.0f;

	FDelegateHandle ObjectsReplacedHandle;
};
