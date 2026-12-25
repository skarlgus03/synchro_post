#include "Viewport/SFancyPreview3DViewport.h"

#include "AdvancedPreviewScene.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimationAsset.h"
#include "Animation/DebugSkelMeshComponent.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "FXSystemComponent.h"
#include "GameFramework/Actor.h"
#include "Slate/SceneViewport.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"

namespace SFancyPreview3DViewportPrivate
{
	const FBox DefaultPreviewBounds(FVector(-60.0f, -60.0f, 0.0f), FVector(60.0f, 60.0f, 120.0f));
	constexpr float MinBoundsExtent = 10.0f;

	FBox SanitizeBounds(const FBox& InBounds)
	{
		if (InBounds.IsValid == false)
		{
			return DefaultPreviewBounds;
		}

		const FVector Extent = InBounds.GetExtent();
		if (Extent.GetMax() < MinBoundsExtent)
		{
			const FVector Center = InBounds.GetCenter();
			return FBox(Center - FVector(50.0f), Center + FVector(50.0f));
		}

		return InBounds;
	}

	/**
	 * NiagaraComponent의 UFUNCTION(SetForceSolo, SetPaused 등)을 Niagara 모듈 하드 링크 없이 안전하게 호출한다.
	 */
	bool CallSingleBoolUFunction(UObject* Target, FName FunctionName, bool bValue)
	{
		if (IsValid(Target) == false)
		{
			return false;
		}
		UFunction* Func = Target->FindFunction(FunctionName);
		if (Func == nullptr)
		{
			return false;
		}

		TArray<uint8> ParamsBuffer;
		ParamsBuffer.SetNumZeroed(Func->ParmsSize);
		for (TFieldIterator<FProperty> It(Func); It; ++It)
		{
			FProperty* Prop = *It;
			if (Prop == nullptr || Prop->HasAnyPropertyFlags(CPF_Parm) == false || Prop->HasAnyPropertyFlags(CPF_ReturnParm))
			{
				continue;
			}
			if (FBoolProperty* BoolProp = CastField<FBoolProperty>(Prop))
			{
				BoolProp->SetPropertyValue_InContainer(ParamsBuffer.GetData(), bValue);
				break;
			}
		}

		Target->ProcessEvent(Func, ParamsBuffer.GetData());
		return true;
	}

	bool CallNoArgUFunction(UObject* Target, FName FunctionName)
	{
		if (IsValid(Target) == false)
		{
			return false;
		}
		UFunction* Func = Target->FindFunction(FunctionName);
		if (Func == nullptr)
		{
			return false;
		}

		TArray<uint8> ParamsBuffer;
		ParamsBuffer.SetNumZeroed(Func->ParmsSize);
		Target->ProcessEvent(Func, ParamsBuffer.GetData());
		return true;
	}

	/**
	 * UNiagaraComponent::SetAsset(UNiagaraSystem* InAsset, bool bResetExistingOverrideParameters) (NiagaraComponent.h:300) 동적 호출.
	 */
	bool CallNiagaraSetAsset(UObject* NiagaraComp, UObject* NiagaraSystemAsset)
	{
		if (IsValid(NiagaraComp) == false || IsValid(NiagaraSystemAsset) == false)
		{
			return false;
		}
		UFunction* Func = NiagaraComp->FindFunction(FName(TEXT("SetAsset")));
		if (Func == nullptr)
		{
			return false;
		}

		TArray<uint8> ParamsBuffer;
		ParamsBuffer.SetNumZeroed(Func->ParmsSize);
		bool bSetObjectParam = false;
		for (TFieldIterator<FProperty> It(Func); It; ++It)
		{
			FProperty* Prop = *It;
			if (Prop == nullptr || Prop->HasAnyPropertyFlags(CPF_Parm) == false || Prop->HasAnyPropertyFlags(CPF_ReturnParm))
			{
				continue;
			}
			if (FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Prop))
			{
				ObjProp->SetObjectPropertyValue_InContainer(ParamsBuffer.GetData(), NiagaraSystemAsset);
				bSetObjectParam = true;
			}
			else if (FBoolProperty* BoolProp = CastField<FBoolProperty>(Prop))
			{
				BoolProp->SetPropertyValue_InContainer(ParamsBuffer.GetData(), true);
			}
		}

		if (bSetObjectParam == false)
		{
			return false;
		}

		NiagaraComp->ProcessEvent(Func, ParamsBuffer.GetData());
		return true;
	}

	/**
	 * 몽타주 노티파이 등이 메시에 부착한 자식 컴포넌트(Niagara/Particle FX 등)를 재귀적으로 정식 파기해
	 * 다음 프리뷰 항목에 잔류하지 않도록 차단한다.
	 */
	void DestroyAttachedChildComponents(USceneComponent* RootComp)
	{
		if (IsValid(RootComp) == false)
		{
			return;
		}

		TArray<USceneComponent*> AttachedChildren;
		RootComp->GetChildrenComponents(/*bIncludeAllDescendants*/ true, AttachedChildren);
		for (int32 Idx = AttachedChildren.Num() - 1; Idx >= 0; --Idx)
		{
			USceneComponent* Child = AttachedChildren[Idx];
			if (IsValid(Child) == false)
			{
				continue;
			}
			if (UFXSystemComponent* FXChild = Cast<UFXSystemComponent>(Child))
			{
				FXChild->DeactivateImmediate();
			}
			Child->DestroyComponent();
		}
	}

	/**
	 * 메시에 붙지 않고 프리뷰 월드에 직접 스폰된 노티파이 FX(SpawnSystemAtLocation)나
	 * 메시 등록 해제 도중 NotifyEnd가 새로 만든 FX 컴포넌트까지 모두 정식 파기한다.
	 */
	void CleanupStrayWorldFXComponents(UWorld* PreviewWorld)
	{
		if (IsValid(PreviewWorld) == false)
		{
			return;
		}

		TArray<UFXSystemComponent*> StrayFXComps;
		for (TObjectIterator<UFXSystemComponent> It; It; ++It)
		{
			UFXSystemComponent* FXComp = *It;
			if (IsValid(FXComp) && FXComp->GetWorld() == PreviewWorld)
			{
				StrayFXComps.Add(FXComp);
			}
		}

		for (UFXSystemComponent* FXComp : StrayFXComps)
		{
			if (IsValid(FXComp))
			{
				FXComp->DeactivateImmediate();
				FXComp->DestroyComponent();
			}
		}
	}
}

FFancyPreview3DViewportClient::FFancyPreview3DViewportClient(
	FAdvancedPreviewScene* InPreviewScene,
	const TWeakPtr<SFancyPreview3DViewport>& InOwnerViewport)
	: FEditorViewportClient(nullptr, InPreviewScene, InOwnerViewport)
	, OwnerViewport(InOwnerViewport)
{
	DrawHelper.bDrawGrid = false;
	SetViewModes(VMI_Lit, VMI_Lit);
	SetViewportType(LVT_Perspective);
	SetRealtime(false);
	ToggleOrbitCamera(true);
	EngineShowFlags.SetSelectionOutline(false);
	bSetListenerPosition = false;
	SetViewLocation(FVector(-220.0f, 180.0f, 140.0f));
	SetViewRotation(FRotator(-22.0f, -38.0f, 0.0f));
}

void FFancyPreview3DViewportClient::Tick(float DeltaSeconds)
{
	FEditorViewportClient::Tick(DeltaSeconds);

	// EditorViewportClient::Tick은 PreviewWorld를 자동 틱하지 않으므로,
	// 애니메이션·Niagara가 표시·재생 중일 때만 PreviewWorld를 안전하게 틱한다.
	if (bAllowWorldTick && PreviewScene != nullptr && GIntraFrameDebuggingGameThread == false)
	{
		if (UWorld* World = PreviewScene->GetWorld())
		{
			World->Tick(LEVELTICK_All, DeltaSeconds);
		}
		if (TSharedPtr<SFancyPreview3DViewport> Owner = OwnerViewport.Pin())
		{
			Owner->SyncPlaybackCompletionState();
		}
	}
}

SFancyPreview3DViewport::SFancyPreview3DViewport() = default;

SFancyPreview3DViewport::~SFancyPreview3DViewport()
{
	// 핵심: UE 5.9의 FViewport는 클라이언트를 TStrongPtrVariant로 강참조한다(UnrealClient.h:802).
	// 따라서 SceneViewport->SetViewportClient(nullptr)로 강참조를 먼저 끊은 뒤 Client를 해제해야
	// FEditorViewportClient가 PreviewScene보다 먼저 소멸되는 역순이 실제로 보장된다.
	ClearPreviewContent();

	if (ViewportClient.IsValid())
	{
		ViewportClient->SetAllowWorldTick(false);
		ViewportClient->Viewport = nullptr;
	}

	if (SceneViewport.IsValid())
	{
		SceneViewport->SetViewportClient(nullptr);
	}

	ViewportClient.Reset();
	if (Client.IsValid())
	{
		Client->Viewport = nullptr;
		Client.Reset();
	}

	PreviewScene.Reset();
}

void SFancyPreview3DViewport::Construct(const FArguments& InArgs)
{
	FPreviewScene::ConstructionValues CVS;
	CVS.bDefaultLighting = true;
	CVS.bAllowAudioPlayback = false;
	CVS.bCreatePhysicsScene = false;
	CVS.bShouldSimulatePhysics = false;
	CVS.bTransactional = false;
	CVS.bEditor = true;

	PreviewScene = MakeUnique<FAdvancedPreviewScene>(CVS);
	PreviewScene->SetFloorVisibility(bFloorVisible, /*bDirect*/ true);

	SEditorViewport::Construct(SEditorViewport::FArguments());
}

void SFancyPreview3DViewport::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObject(PreviewStaticMeshComp);
	Collector.AddReferencedObject(PreviewSkeletalMeshComp);
	Collector.AddReferencedObject(PreviewNiagaraComp);
	Collector.AddReferencedObject(PreviewActor);
	Collector.AddReferencedObject(ActiveAnimationAsset);
	Collector.AddReferencedObject(ActiveNiagaraAsset);
}

TSharedRef<FEditorViewportClient> SFancyPreview3DViewport::MakeEditorViewportClient()
{
	ViewportClient = MakeShared<FFancyPreview3DViewportClient>(
		PreviewScene.Get(),
		StaticCastSharedRef<SFancyPreview3DViewport>(AsShared()));
	return ViewportClient.ToSharedRef();
}

void SFancyPreview3DViewport::ClearPreviewContent()
{
	if (IsValid(PreviewNiagaraComp))
	{
		PreviewNiagaraComp->DeactivateImmediate();
		SFancyPreview3DViewportPrivate::DestroyAttachedChildComponents(PreviewNiagaraComp);
		if (PreviewScene.IsValid())
		{
			PreviewScene->RemoveComponent(PreviewNiagaraComp);
		}
		PreviewNiagaraComp->DestroyComponent();
	}
	PreviewNiagaraComp = nullptr;
	ActiveNiagaraAsset = nullptr;

	if (IsValid(PreviewSkeletalMeshComp))
	{
		// 메시를 먼저 정지·등록 해제해야 등록 해제 도중 NotifyEnd(AnimInstance.cpp:538-566)가
		// 새로 붙이거나 월드에 스폰한 FX 컴포넌트까지 뒤이어 누락 없이 정리할 수 있다.
		PreviewSkeletalMeshComp->Stop();
		if (PreviewScene.IsValid())
		{
			PreviewScene->RemoveComponent(PreviewSkeletalMeshComp);
		}
		SFancyPreview3DViewportPrivate::DestroyAttachedChildComponents(PreviewSkeletalMeshComp);
		PreviewSkeletalMeshComp->DestroyComponent();
	}
	PreviewSkeletalMeshComp = nullptr;
	ActiveAnimationAsset = nullptr;

	if (IsValid(PreviewStaticMeshComp))
	{
		SFancyPreview3DViewportPrivate::DestroyAttachedChildComponents(PreviewStaticMeshComp);
		if (PreviewScene.IsValid())
		{
			PreviewScene->RemoveComponent(PreviewStaticMeshComp);
		}
		PreviewStaticMeshComp->DestroyComponent();
	}
	PreviewStaticMeshComp = nullptr;

	if (IsValid(PreviewActor))
	{
		if (PreviewScene.IsValid())
		{
			if (UWorld* World = PreviewScene->GetWorld())
			{
				World->DestroyActor(PreviewActor, /*bNetForce*/ false, /*bShouldModifyLevel*/ false);
			}
		}
	}
	PreviewActor = nullptr;

	// 메시에 붙지 않고 월드에 직접 스폰된 노티파이 FX(SpawnSystemAtLocation 등)까지 전부 정리한다.
	if (PreviewScene.IsValid())
	{
		SFancyPreview3DViewportPrivate::CleanupStrayWorldFXComponents(PreviewScene->GetWorld());
	}

	StatusMessage.Reset();
	UpdateRealtimeTickState();
}

bool SFancyPreview3DViewport::ShowStaticMesh(UStaticMesh* Mesh)
{
	ClearPreviewContent();

	if (PreviewScene.IsValid() == false || IsValid(Mesh) == false)
	{
		StatusMessage = TEXT("StaticMesh is empty.");
		return false;
	}

	PreviewStaticMeshComp = NewObject<UStaticMeshComponent>(GetTransientPackage(), NAME_None, RF_Transient);
	PreviewStaticMeshComp->SetStaticMesh(Mesh);
	PreviewStaticMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PreviewScene->AddComponent(PreviewStaticMeshComp, FTransform::Identity);
	PreviewStaticMeshComp->UpdateBounds();

	FocusCameraOnBounds(PreviewStaticMeshComp->Bounds.GetBox());
	UpdateRealtimeTickState();
	return true;
}

bool SFancyPreview3DViewport::ShowSkeletalMesh(USkeletalMesh* Mesh, UAnimationAsset* OptionalAnim)
{
	ClearPreviewContent();

	if (PreviewScene.IsValid() == false || IsValid(Mesh) == false)
	{
		StatusMessage = TEXT("SkeletalMesh is empty.");
		return false;
	}

	// UDebugSkelMeshComponent를 사용해야 UAnimNotify::ShouldFireInEditor() 설정이 엔진에서 존중된다(AnimInstance.cpp:2232).
	PreviewSkeletalMeshComp = NewObject<UDebugSkelMeshComponent>(GetTransientPackage(), NAME_None, RF_Transient);
	PreviewSkeletalMeshComp->SetSkeletalMesh(Mesh);
	PreviewSkeletalMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PreviewSkeletalMeshComp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	PreviewScene->AddComponent(PreviewSkeletalMeshComp, FTransform::Identity);

	// USkeletalMeshComponent::SetUpdateAnimationInEditor는 IsRegistered()==true일 때만 반영된다(SkeletalMeshComponent.cpp:5438).
	PreviewSkeletalMeshComp->SetUpdateAnimationInEditor(true);

	if (IsValid(OptionalAnim))
	{
		ActiveAnimationAsset = OptionalAnim;
		bPlaybackPlaying = true;
		bPlaybackCompleted = false;

		// SetAnimationMode를 먼저 호출한 뒤 OverrideAnimationData를 부르면 bNeedChange==false로 InitAnim이 스킵된다
		// (SkeletalMeshComponent.cpp:4258-4268). OverrideAnimationData 단독 호출 + SingleNode 직접 설정으로 확정한다.
		PreviewSkeletalMeshComp->OverrideAnimationData(
			OptionalAnim,
			bAnimationLooping,
			bPlaybackPlaying,
			/*Position*/ 0.0f,
			/*PlayRate*/ 1.0f);

		if (UAnimSingleNodeInstance* SingleNode = PreviewSkeletalMeshComp->GetSingleNodeInstance())
		{
			if (SingleNode->GetCurrentAsset() != OptionalAnim)
			{
				SingleNode->SetAnimationAsset(OptionalAnim, bAnimationLooping, 1.0f);
			}
			SingleNode->SetLooping(bAnimationLooping);
			if (UAnimMontage* Montage = Cast<UAnimMontage>(OptionalAnim))
			{
				SingleNode->SetMontageLoop(Montage, bAnimationLooping);
			}
			SingleNode->SetPlaying(bPlaybackPlaying);
		}

		PreviewSkeletalMeshComp->TickAnimation(0.0f, false);
		PreviewSkeletalMeshComp->RefreshBoneTransforms();
	}

	PreviewSkeletalMeshComp->UpdateBounds();
	FocusCameraOnBounds(PreviewSkeletalMeshComp->Bounds.GetBox());
	UpdateRealtimeTickState();
	return true;
}

bool SFancyPreview3DViewport::ShowAnimationAsset(UAnimationAsset* AnimAsset, USkeletalMesh* FallbackMesh)
{
	ClearPreviewContent();

	if (PreviewScene.IsValid() == false || IsValid(AnimAsset) == false)
	{
		StatusMessage = TEXT("Animation asset is empty.");
		return false;
	}

	USkeletalMesh* ResolvedMesh = IsValid(FallbackMesh) ? FallbackMesh : nullptr;
	if (ResolvedMesh == nullptr)
	{
		ResolvedMesh = AnimAsset->GetPreviewMesh(false);
	}
	if (ResolvedMesh == nullptr)
	{
		if (USkeleton* Skeleton = AnimAsset->GetSkeleton())
		{
			ResolvedMesh = Skeleton->GetPreviewMesh(false);
		}
	}

	if (IsValid(ResolvedMesh) == false)
	{
		StatusMessage = FString::Printf(
			TEXT("No preview SkeletalMesh found for '%s' (set a Preview Mesh on the animation or its Skeleton)."),
			*AnimAsset->GetName());
		return false;
	}

	return ShowSkeletalMesh(ResolvedMesh, AnimAsset);
}

bool SFancyPreview3DViewport::ShowActorClass(UClass* ActorClass)
{
	ClearPreviewContent();

	if (PreviewScene.IsValid() == false || IsValid(ActorClass) == false)
	{
		StatusMessage = TEXT("Actor class is empty.");
		return false;
	}

	if (ActorClass->IsChildOf(AActor::StaticClass()) == false)
	{
		StatusMessage = FString::Printf(TEXT("'%s' is not an Actor class."), *ActorClass->GetName());
		return false;
	}

	if (ActorClass->HasAnyClassFlags(CLASS_Abstract))
	{
		StatusMessage = FString::Printf(TEXT("Abstract Actor class '%s' cannot be spawned for preview."), *ActorClass->GetName());
		return false;
	}

	UWorld* World = PreviewScene->GetWorld();
	if (IsValid(World) == false)
	{
		StatusMessage = TEXT("Preview world is unavailable.");
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags = RF_Transient;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.bNoFail = true;

	PreviewActor = World->SpawnActor<AActor>(ActorClass, FTransform::Identity, SpawnParams);
	if (IsValid(PreviewActor) == false)
	{
		StatusMessage = FString::Printf(TEXT("Failed to spawn preview Actor '%s'."), *ActorClass->GetName());
		return false;
	}

	// 게임플레이 로직 사이드이펙트 차단을 위해 액터 자체의 틱을 끈다.
	PreviewActor->SetActorTickEnabled(false);

	FocusCameraOnBounds(ComputeActorBounds(PreviewActor));
	UpdateRealtimeTickState();
	return true;
}

bool SFancyPreview3DViewport::ShowNiagaraSystem(UObject* NiagaraSystemAsset)
{
	ClearPreviewContent();

	if (PreviewScene.IsValid() == false || IsValid(NiagaraSystemAsset) == false)
	{
		StatusMessage = TEXT("NiagaraSystem asset is empty.");
		return false;
	}

	// FindFirstObject는 전체 경로가 아닌 객체 이름을 기대하므로(UObjectGlobals.cpp:759-784) FindObject → LoadObject 순으로 조회한다.
	UClass* NiagaraCompClass = FindObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraComponent"));
	if (NiagaraCompClass == nullptr)
	{
		NiagaraCompClass = LoadObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraComponent"));
	}

	if (NiagaraCompClass == nullptr || NiagaraCompClass->IsChildOf(UFXSystemComponent::StaticClass()) == false)
	{
		StatusMessage = TEXT("Niagara plugin is not enabled in this project.");
		return false;
	}

	UFXSystemComponent* NewComp = NewObject<UFXSystemComponent>(GetTransientPackage(), NiagaraCompClass, NAME_None, RF_Transient);
	if (IsValid(NewComp) == false)
	{
		StatusMessage = TEXT("Failed to create UNiagaraComponent.");
		return false;
	}

	// 프리뷰 씬에서도 독립 시뮬레이션되도록 ForceSolo를 켜고 에셋을 주입한다(NiagaraComponent.h:300, 313).
	SFancyPreview3DViewportPrivate::CallSingleBoolUFunction(NewComp, FName(TEXT("SetForceSolo")), true);
	if (SFancyPreview3DViewportPrivate::CallNiagaraSetAsset(NewComp, NiagaraSystemAsset) == false)
	{
		NewComp->MarkAsGarbage();
		StatusMessage = TEXT("Failed to bind NiagaraSystem to preview component.");
		return false;
	}

	PreviewNiagaraComp = NewComp;
	ActiveNiagaraAsset = NiagaraSystemAsset;
	bPlaybackPlaying = true;

	PreviewScene->AddComponent(PreviewNiagaraComp, FTransform::Identity);
	PreviewNiagaraComp->Activate(/*bReset*/ true);
	SFancyPreview3DViewportPrivate::CallSingleBoolUFunction(PreviewNiagaraComp, FName(TEXT("SetPaused")), false);

	PreviewNiagaraComp->UpdateBounds();
	FocusCameraOnBounds(PreviewNiagaraComp->Bounds.GetBox());
	UpdateRealtimeTickState();
	return true;
}

void SFancyPreview3DViewport::SetViewportActive(bool bIsActive)
{
	bViewportActive = bIsActive;
	UpdateRealtimeTickState();
}

void SFancyPreview3DViewport::SetPlaybackPlaying(bool bDoPlay)
{
	bPlaybackPlaying = bDoPlay;

	if (IsValid(PreviewSkeletalMeshComp))
	{
		if (UAnimSingleNodeInstance* SingleNode = PreviewSkeletalMeshComp->GetSingleNodeInstance())
		{
			if (bPlaybackPlaying && bAnimationLooping == false)
			{
				if (UAnimMontage* Montage = Cast<UAnimMontage>(ActiveAnimationAsset))
				{
					// 비-루프 몽타주가 끝나서 정지한 상태(AutoBlendOut On/Off 모두)에서 Play를 누르면 0초부터 재시작한다.
					if (bPlaybackCompleted || SingleNode->GetActiveMontageInstance() == nullptr)
					{
						SingleNode->RestartMontage(Montage);
						SingleNode->SetMontageLoop(Montage, bAnimationLooping);
						SingleNode->SetPosition(0.0f, /*bFireNotifies*/ false);
					}
				}
				else
				{
					// 비-루프 AnimSequence가 끝에 도달한 상태에서 Play를 누르면 0초로 되감고 재생한다(AnimSingleNodeInstance.cpp:285-302).
					const float Length = SingleNode->GetLength();
					if (bPlaybackCompleted || (Length > KINDA_SMALL_NUMBER && SingleNode->GetCurrentTime() >= Length - KINDA_SMALL_NUMBER))
					{
						SingleNode->SetPosition(0.0f, /*bFireNotifies*/ false);
					}
				}
				bPlaybackCompleted = false;
			}
			SingleNode->SetPlaying(bPlaybackPlaying);
		}
	}

	if (IsValid(PreviewNiagaraComp))
	{
		SFancyPreview3DViewportPrivate::CallSingleBoolUFunction(PreviewNiagaraComp, FName(TEXT("SetPaused")), bPlaybackPlaying == false);
	}

	UpdateRealtimeTickState();
}

void SFancyPreview3DViewport::SyncPlaybackCompletionState()
{
	if (bPlaybackPlaying == false || bAnimationLooping || HasActiveAnimation() == false)
	{
		return;
	}

	UAnimSingleNodeInstance* SingleNode = PreviewSkeletalMeshComp->GetSingleNodeInstance();
	if (SingleNode == nullptr)
	{
		return;
	}

	bool bReachedEnd = false;
	if (const UAnimMontage* Montage = Cast<UAnimMontage>(ActiveAnimationAsset))
	{
		if (Montage->bEnableAutoBlendOut)
		{
			// 자동 블렌드아웃 몽타주는 블렌드아웃 시작 시점에 GetActiveMontageInstance()가 이미 nullptr이 된다
			// (AnimMontage.h:533-536). 블렌드아웃 종료까지 기다리려면 IsAnyMontagePlaying()(MontageInstances.Num()>0,
			// AnimInstance.cpp:3772-3775)을 기준으로 판정해야 마지막 구간이 잘리지 않는다.
			bReachedEnd = (SingleNode->IsAnyMontagePlaying() == false);
		}
		else
		{
			// 자동 블렌드아웃이 꺼진 몽타주는 끝에 도달해도 인스턴스가 활성으로 남고 bPlaying만 false가 된다(AnimMontage.cpp:2741).
			const FAnimMontageInstance* ActiveInst = SingleNode->GetActiveMontageInstance();
			bReachedEnd = (ActiveInst == nullptr || ActiveInst->bPlaying == false);
		}
	}
	else
	{
		const float Length = SingleNode->GetLength();
		bReachedEnd = (Length > KINDA_SMALL_NUMBER && SingleNode->GetCurrentTime() >= Length - KINDA_SMALL_NUMBER);
	}

	if (bReachedEnd)
	{
		bPlaybackPlaying = false;
		bPlaybackCompleted = true;
		SingleNode->SetPlaying(false);
		UpdateRealtimeTickState();
	}
}

void SFancyPreview3DViewport::SetAnimationLooping(bool bDoLoop)
{
	bAnimationLooping = bDoLoop;

	if (IsValid(PreviewSkeletalMeshComp))
	{
		if (UAnimSingleNodeInstance* SingleNode = PreviewSkeletalMeshComp->GetSingleNodeInstance())
		{
			if (UAnimMontage* Montage = Cast<UAnimMontage>(ActiveAnimationAsset))
			{
				SingleNode->SetMontageLoop(Montage, bAnimationLooping);
			}
			SingleNode->SetLooping(bAnimationLooping);
		}
	}
}

void SFancyPreview3DViewport::SetAnimationTime(float NewTimeSeconds)
{
	if (IsValid(PreviewSkeletalMeshComp) == false)
	{
		return;
	}

	const float Length = GetAnimationLength();
	const float ClampedTime = (Length > KINDA_SMALL_NUMBER) ? FMath::Clamp(NewTimeSeconds, 0.0f, Length) : 0.0f;
	bPlaybackCompleted = false;

	// 비-루프 몽타주가 끝난 뒤 스크럽할 때 활성 몽타주 인스턴스가 없으면 재시작해 포즈가 갱신되도록 보장한다.
	if (UAnimSingleNodeInstance* SingleNode = PreviewSkeletalMeshComp->GetSingleNodeInstance())
	{
		if (UAnimMontage* Montage = Cast<UAnimMontage>(ActiveAnimationAsset))
		{
			if (SingleNode->GetActiveMontageInstance() == nullptr)
			{
				SingleNode->RestartMontage(Montage);
				SingleNode->SetMontageLoop(Montage, bAnimationLooping);
				SingleNode->SetPlaying(bPlaybackPlaying);
			}
		}
	}

	// 스크럽 시 게임플레이 AnimNotify 부작용을 막기 위해 bFireNotifies=false로 포즈만 갱신한다.
	PreviewSkeletalMeshComp->SetPosition(ClampedTime, /*bFireNotifies*/ false);
	PreviewSkeletalMeshComp->TickAnimation(0.0f, false);
	PreviewSkeletalMeshComp->RefreshBoneTransforms();

	if (ViewportClient.IsValid())
	{
		ViewportClient->Invalidate();
	}
	SEditorViewport::Invalidate();
}

float SFancyPreview3DViewport::GetAnimationTime() const
{
	if (IsValid(PreviewSkeletalMeshComp))
	{
		if (UAnimSingleNodeInstance* SingleNode = PreviewSkeletalMeshComp->GetSingleNodeInstance())
		{
			return SingleNode->GetCurrentTime();
		}
		return PreviewSkeletalMeshComp->GetPosition();
	}
	return 0.0f;
}

float SFancyPreview3DViewport::GetAnimationLength() const
{
	if (IsValid(PreviewSkeletalMeshComp))
	{
		if (UAnimSingleNodeInstance* SingleNode = PreviewSkeletalMeshComp->GetSingleNodeInstance())
		{
			return SingleNode->GetLength();
		}
	}
	if (IsValid(ActiveAnimationAsset))
	{
		return ActiveAnimationAsset->GetPlayLength();
	}
	return 0.0f;
}

bool SFancyPreview3DViewport::HasActiveAnimation() const
{
	return IsValid(ActiveAnimationAsset) && IsValid(PreviewSkeletalMeshComp);
}

bool SFancyPreview3DViewport::HasActiveNiagara() const
{
	return IsValid(PreviewNiagaraComp) && IsValid(ActiveNiagaraAsset);
}

void SFancyPreview3DViewport::ReplayNiagara()
{
	if (IsValid(PreviewNiagaraComp) == false)
	{
		return;
	}

	bPlaybackPlaying = true;
	SFancyPreview3DViewportPrivate::CallSingleBoolUFunction(PreviewNiagaraComp, FName(TEXT("SetPaused")), false);
	SFancyPreview3DViewportPrivate::CallNoArgUFunction(PreviewNiagaraComp, FName(TEXT("ResetSystem")));
	PreviewNiagaraComp->Activate(/*bReset*/ true);
	UpdateRealtimeTickState();
}

void SFancyPreview3DViewport::ResetCamera()
{
	FocusCameraOnBounds(LastPreviewBounds);
}

void SFancyPreview3DViewport::SetFloorVisible(bool bDoShow)
{
	bFloorVisible = bDoShow;
	if (PreviewScene.IsValid())
	{
		// 전역 UAssetViewerSettings 프로필을 오염시키지 않도록 bDirect=true로 이 씬만 토글한다(AdvancedPreviewScene.h:59).
		PreviewScene->SetFloorVisibility(bFloorVisible, /*bDirect*/ true);
	}
	if (ViewportClient.IsValid())
	{
		ViewportClient->Invalidate();
	}
}

void SFancyPreview3DViewport::FocusCameraOnBounds(const FBox& InBounds)
{
	LastPreviewBounds = SFancyPreview3DViewportPrivate::SanitizeBounds(InBounds);
	if (ViewportClient.IsValid())
	{
		ViewportClient->SetViewRotation(FRotator(-20.0f, -35.0f, 0.0f));
		ViewportClient->FocusViewportOnBox(LastPreviewBounds, /*bInstant*/ true);
		ViewportClient->Invalidate();
	}
}

void SFancyPreview3DViewport::UpdateRealtimeTickState()
{
	const bool bHasAnimatedContent = HasActiveAnimation() || HasActiveNiagara();
	const bool bShouldTick = bViewportActive && bHasAnimatedContent && bPlaybackPlaying;

	if (ViewportClient.IsValid())
	{
		ViewportClient->SetAllowWorldTick(bShouldTick);
		ViewportClient->SetRealtime(bShouldTick);
		if (bViewportActive)
		{
			ViewportClient->Invalidate();
		}
	}

	// SEditorViewport::Invalidate()를 호출해야 ActiveTimer(EnsureTick)가 등록되어
	// 마우스 입력이 없어도 Realtime 틱과 PreviewWorld 애니메이션·VFX가 매 프레임 진행된다(SEditorViewport.cpp:1014-1019, 1476-1481).
	if (bViewportActive)
	{
		SEditorViewport::Invalidate();
	}
}

FBox SFancyPreview3DViewport::ComputeActorBounds(const AActor* Actor) const
{
	if (IsValid(Actor) == false)
	{
		return SFancyPreview3DViewportPrivate::DefaultPreviewBounds;
	}

	const FBox ComponentsBox = Actor->GetComponentsBoundingBox(/*bNonColliding*/ true);
	return SFancyPreview3DViewportPrivate::SanitizeBounds(ComponentsBox);
}
