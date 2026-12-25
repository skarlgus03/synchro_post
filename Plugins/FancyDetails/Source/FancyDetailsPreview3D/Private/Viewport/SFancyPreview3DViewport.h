#pragma once

#include "CoreMinimal.h"
#include "EditorViewportClient.h"
#include "SEditorViewport.h"
#include "UObject/GCObject.h"

class AActor;
class FAdvancedPreviewScene;
class SFancyPreview3DViewport;
class UAnimationAsset;
class UFXSystemComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * FancyDetails 3D 프리뷰 전용 뷰포트 클라이언트.
 * - PreviewScene의 World Tick은 애니메이션/VFX가 실제로 표시·재생 중일 때만 실행해 유휴 비용을 줄인다.
 */
class FFancyPreview3DViewportClient : public FEditorViewportClient
{
	// ========================================= FUNCTIONS ========================================
public:
	FFancyPreview3DViewportClient(
		FAdvancedPreviewScene* InPreviewScene,
		const TWeakPtr<SFancyPreview3DViewport>& InOwnerViewport);

	virtual void Tick(float DeltaSeconds) override;

	void SetAllowWorldTick(bool bDoAllow) { bAllowWorldTick = bDoAllow; }
	bool GetAllowWorldTick() const { return bAllowWorldTick; }

	// ======================================== PROPERTIES ========================================
private:
	TWeakPtr<SFancyPreview3DViewport> OwnerViewport;
	bool bAllowWorldTick = false;
};

/**
 * FAdvancedPreviewScene + SEditorViewport 기반 3D/Anim/Actor/Niagara 프리뷰 뷰포트.
 * - 소멸 시 반드시 [스폰된 Actor/Component 정리 → ViewportClient 해제 → PreviewScene 해제] 역순으로 정리한다.
 * - Niagara 모듈에 하드 의존하지 않고 UFXSystemComponent + UFunction 리플렉션으로 동적 구동한다.
 */
class SFancyPreview3DViewport : public SEditorViewport, public FGCObject
{
	// ========================================= FUNCTIONS ========================================
public:
	SLATE_BEGIN_ARGS(SFancyPreview3DViewport)
	{}
	SLATE_END_ARGS()

	SFancyPreview3DViewport();
	virtual ~SFancyPreview3DViewport() override;

	void Construct(const FArguments& InArgs);

	//~ FGCObject interface
	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("SFancyPreview3DViewport"); }
	//~ End of FGCObject interface

	/** 현재 프리뷰 씬에 스폰된 모든 Actor/Component를 즉시 해제한다. */
	void ClearPreviewContent();

	bool ShowStaticMesh(UStaticMesh* Mesh);
	bool ShowSkeletalMesh(USkeletalMesh* Mesh, UAnimationAsset* OptionalAnim = nullptr);
	bool ShowAnimationAsset(UAnimationAsset* AnimAsset, USkeletalMesh* FallbackMesh = nullptr);
	bool ShowActorClass(UClass* ActorClass);
	bool ShowNiagaraSystem(UObject* NiagaraSystemAsset);

	/** 뷰포트 활성 상태(패널 표시 여부). false면 실시간 틱과 월드 틱을 즉시 끈다. */
	void SetViewportActive(bool bIsActive);
	bool GetIsViewportActive() const { return bViewportActive; }

	void SetPlaybackPlaying(bool bDoPlay);
	bool GetIsPlaybackPlaying() const { return bPlaybackPlaying; }

	void SetAnimationLooping(bool bDoLoop);
	bool GetIsAnimationLooping() const { return bAnimationLooping; }

	void SetAnimationTime(float NewTimeSeconds);
	float GetAnimationTime() const;
	float GetAnimationLength() const;
	bool HasActiveAnimation() const;

	bool HasActiveNiagara() const;
	void ReplayNiagara();

	void ResetCamera();
	void SetFloorVisible(bool bDoShow);
	bool GetIsFloorVisible() const { return bFloorVisible; }

	/** 비-루프 애니메이션이 끝에 도달했을 때 재생 상태와 유휴 틱을 동기화한다. */
	void SyncPlaybackCompletionState();

	const FString& GetStatusMessage() const { return StatusMessage; }
	bool HasPreviewScene() const { return PreviewScene.IsValid(); }

	// 테스트·진단용 접근자
	AActor* GetActivePreviewActor() const { return PreviewActor; }
	UStaticMeshComponent* GetActiveStaticMeshComponent() const { return PreviewStaticMeshComp; }
	USkeletalMeshComponent* GetActiveSkeletalMeshComponent() const { return PreviewSkeletalMeshComp; }
	UFXSystemComponent* GetActiveNiagaraComponent() const { return PreviewNiagaraComp; }

protected:
	//~ SEditorViewport interface
	virtual TSharedRef<FEditorViewportClient> MakeEditorViewportClient() override;
	virtual TSharedPtr<SWidget> BuildViewportToolbar() override { return nullptr; }
	//~ End of SEditorViewport interface

private:
	void FocusCameraOnBounds(const FBox& InBounds);
	void UpdateRealtimeTickState();
	FBox ComputeActorBounds(const AActor* Actor) const;

	// ======================================== PROPERTIES ========================================
private:
	TUniquePtr<FAdvancedPreviewScene> PreviewScene;
	TSharedPtr<FFancyPreview3DViewportClient> ViewportClient;

	TObjectPtr<UStaticMeshComponent> PreviewStaticMeshComp = nullptr;
	TObjectPtr<USkeletalMeshComponent> PreviewSkeletalMeshComp = nullptr;
	TObjectPtr<UFXSystemComponent> PreviewNiagaraComp = nullptr;
	TObjectPtr<AActor> PreviewActor = nullptr;
	TObjectPtr<UAnimationAsset> ActiveAnimationAsset = nullptr;
	TObjectPtr<UObject> ActiveNiagaraAsset = nullptr;

	FBox LastPreviewBounds = FBox(FVector(-60.0f), FVector(60.0f));
	FString StatusMessage;

	bool bViewportActive = false;
	bool bPlaybackPlaying = true;
	bool bPlaybackCompleted = false;
	bool bAnimationLooping = true;
	bool bFloorVisible = true;
};
