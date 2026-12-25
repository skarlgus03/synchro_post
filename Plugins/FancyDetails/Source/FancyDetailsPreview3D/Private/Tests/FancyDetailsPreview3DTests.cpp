#include "CoreMinimal.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/DebugSkelMeshComponent.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/FancyDetailsContext.h"
#include "Core/FancyPanelRegistry.h"
#include "Core/FancyPropertyAnalyzer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "FXSystemAsset.h"
#include "FXSystemComponent.h"
#include "Misc/AutomationTest.h"
#include "Panels/SFancyPreview3DPanel.h"
#include "Tests/FancyDetailsPreview3DTestTypes.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"
#include "Viewport/SFancyPreview3DViewport.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyPreview3DAutoDetectAndSelectionTest,
	"FancyDetails.Preview3D.AutoDetectAndSelectionSync",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyPreview3DAutoDetectAndSelectionTest::RunTest(const FString& Parameters)
{
	UFancyTestPreview3DAsset* Asset = NewObject<UFancyTestPreview3DAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);

	UStaticMesh* PrimaryMesh = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);
	UStaticMesh* SecondaryMesh = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);
	UStaticMesh* Entry0Mesh = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);
	UStaticMesh* Entry1Mesh = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);

	Asset->SecondaryMesh = SecondaryMesh;
	Asset->PrimaryMesh = PrimaryMesh;
	Asset->SpawnActorClass = AFancyTestPreviewActor::StaticClass();
	Asset->SoftActorClass = TSoftClassPtr<AActor>(FSoftObjectPath(TEXT("/Script/FancyDetailsPreview3D.FancyTestPreviewActor")));

	FFancyTest3DEntry Entry0;
	Entry0.DisplayName = TEXT("First3D");
	Entry0.EntryMesh = Entry0Mesh;
	FFancyTest3DEntry Entry1;
	Entry1.DisplayName = TEXT("Second3D");
	Entry1.EntryMesh = Entry1Mesh;
	Asset->Entries.Add(Entry0);
	Asset->Entries.Add(Entry1);

	const FFancyLayoutModel Model = FFancyPropertyAnalyzer::AnalyzeObject(Asset);

	// HiddenMesh(FancyHide)는 제외, 나머지 루트 6개(PrimaryMesh, SecondaryMesh, CharacterMesh, AttackMontage, SpawnActorClass, SoftActorClass) 감지
	TestEqual(TEXT("루트 3D 프리뷰 필드 6개 감지 (FancyHide 제외)"), Model.Preview3DFields.Num(), 6);
	if (Model.Preview3DFields.Num() > 0)
	{
		TestEqual(TEXT("FancyPreview 필드(PrimaryMesh)가 루트 0번 최우선"), Model.Preview3DFields[0].PropertyChain.ToPathString(), FString(TEXT("PrimaryMesh")));
		TestTrue(TEXT("PrimaryMesh bIsPrimary==true"), Model.Preview3DFields[0].bIsPrimary);
	}

	bool bFoundAnim = false;
	bool bFoundActor = false;
	bool bFoundSoftActor = false;
	bool bFoundHidden = false;
	for (const FFancyPreviewFieldSpec& Spec : Model.Preview3DFields)
	{
		if (Spec.PropertyChain.ToPathString() == TEXT("AttackMontage") && Spec.ResourceKind == EFancyPreviewResourceKind::AnimationAsset)
		{
			bFoundAnim = true;
		}
		if (Spec.PropertyChain.ToPathString() == TEXT("SpawnActorClass")
			&& Spec.ResourceKind == EFancyPreviewResourceKind::ActorClass
			&& Spec.bIsSoftReference == false)
		{
			bFoundActor = true;
		}
		if (Spec.PropertyChain.ToPathString() == TEXT("SoftActorClass")
			&& Spec.ResourceKind == EFancyPreviewResourceKind::ActorClass
			&& Spec.bIsSoftReference)
		{
			bFoundSoftActor = true;
		}
		if (Spec.PropertyChain.ToPathString() == TEXT("HiddenMesh"))
		{
			bFoundHidden = true;
		}
	}
	TestTrue(TEXT("UAnimMontage가 AnimationAsset으로 감지"), bFoundAnim);
	TestTrue(TEXT("TSubclassOf<AActor>가 ActorClass로 감지"), bFoundActor);
	TestTrue(TEXT("TSoftClassPtr<AActor>가 Soft ActorClass로 감지"), bFoundSoftActor);
	TestFalse(TEXT("FancyHide 필드는 3D 프리뷰 목록에서 제외"), bFoundHidden);

	// Master-Detail 선택 항목 연동: Entries[0] → Entries[1] 전환 시 최상단(0번) 리소스 실시간 변경
	TArray<FFancyResolvedPreview3DItem> Resolved0;
	FFancyPropertyAnalyzer::ResolvePreview3DItems(Asset, Model, FName(TEXT("Entries")), 0, Resolved0);
	TestTrue(TEXT("Entries[0] 선택 시 항목 추출 성공"), Resolved0.Num() > 6);
	if (Resolved0.Num() > 0)
	{
		TestTrue(TEXT("선택 항목 0번 bFromSelectedContainerItem==true"), Resolved0[0].Spec.bFromSelectedContainerItem);
		TestEqual(TEXT("선택 항목 0번 메시가 Entry0Mesh"), Resolved0[0].LoadedAsset.Get(), static_cast<UObject*>(Entry0Mesh));
	}

	TArray<FFancyResolvedPreview3DItem> Resolved1;
	FFancyPropertyAnalyzer::ResolvePreview3DItems(Asset, Model, FName(TEXT("Entries")), 1, Resolved1);
	if (Resolved1.Num() > 0)
	{
		TestEqual(TEXT("선택 항목 1번 전환 시 최상단 메시가 Entry1Mesh"), Resolved1[0].LoadedAsset.Get(), static_cast<UObject*>(Entry1Mesh));
	}

	// HiddenPropertyPaths 오버레이로 숨겨진 필드는 ResolvePreview3DItems에서 제외
	FFancyLayoutModel HiddenModel = Model;
	HiddenModel.HiddenPropertyPaths.AddUnique(TEXT("SecondaryMesh"));
	TArray<FFancyResolvedPreview3DItem> ResolvedHidden;
	FFancyPropertyAnalyzer::ResolvePreview3DItems(Asset, HiddenModel, NAME_None, INDEX_NONE, ResolvedHidden);
	const bool bHasSecondaryAfterHide = ResolvedHidden.ContainsByPredicate([](const FFancyResolvedPreview3DItem& Item)
	{
		return Item.Spec.PropertyChain.ToPathString().Equals(TEXT("SecondaryMesh"), ESearchCase::IgnoreCase);
	});
	TestFalse(TEXT("HiddenPropertyPaths 지정 필드는 ResolvePreview3DItems에서 제외"), bHasSecondaryAfterHide);

	// 부모 구조체 경로("Visual")를 hiddenProperties에 지정하면 하위 2D/3D 필드(Visual.NestedMesh, Visual.NestedIcon)도 제외
	UFancyTestHiddenNestedAsset* NestedAsset = NewObject<UFancyTestHiddenNestedAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);
	NestedAsset->Visual.NestedMesh = PrimaryMesh;
	NestedAsset->Visual.NestedIcon = UTexture2D::CreateTransient(16, 16, PF_B8G8R8A8, FName(TEXT("T_NestedHidden")));
	NestedAsset->RootMesh = SecondaryMesh;

	FFancyLayoutModel NestedModel = FFancyPropertyAnalyzer::AnalyzeObject(NestedAsset);
	NestedModel.HiddenPropertyPaths.AddUnique(TEXT("Visual"));

	TArray<FFancyResolvedPreview3DItem> NestedResolved3D;
	FFancyPropertyAnalyzer::ResolvePreview3DItems(NestedAsset, NestedModel, NAME_None, INDEX_NONE, NestedResolved3D);
	TestEqual(TEXT("부모 Visual 숨김 시 RootMesh 1개만 남음"), NestedResolved3D.Num(), 1);
	if (NestedResolved3D.Num() == 1)
	{
		TestEqual(TEXT("남은 3D 항목이 RootMesh"), NestedResolved3D[0].Spec.PropertyChain.ToPathString(), FString(TEXT("RootMesh")));
	}

	TArray<FFancyResolvedPreview2DItem> NestedResolved2D;
	FFancyPropertyAnalyzer::ResolvePreview2DItems(NestedAsset, NestedModel, NAME_None, INDEX_NONE, NestedResolved2D);
	TestEqual(TEXT("부모 Visual 숨김 시 하위 2D NestedIcon도 제외"), NestedResolved2D.Num(), 0);

	// 스켈레톤이 다른 SkeletalMesh는 애니메이션의 짝 메시로 선택되지 않아야 함
	USkeleton* CharSkeleton = NewObject<USkeleton>(GetTransientPackage(), NAME_None, RF_Transient);
	USkeleton* WeaponSkeleton = NewObject<USkeleton>(GetTransientPackage(), NAME_None, RF_Transient);
	USkeletalMesh* WeaponMesh = NewObject<USkeletalMesh>(GetTransientPackage(), NAME_None, RF_Transient);
	WeaponMesh->SetSkeleton(WeaponSkeleton);
	UAnimSequence* CharAnim = NewObject<UAnimSequence>(GetTransientPackage(), NAME_None, RF_Transient);
	CharAnim->SetSkeleton(CharSkeleton);

	UFancyTestSkeletonMismatchAsset* MismatchAsset = NewObject<UFancyTestSkeletonMismatchAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);
	MismatchAsset->CharacterAnim = CharAnim;
	MismatchAsset->WeaponMesh = WeaponMesh;

	TSharedRef<FFancyDetailsContext> MismatchContext = MakeShared<FFancyDetailsContext>();
	MismatchContext->SetTargetObject(MismatchAsset);
	TSharedRef<SFancyPreview3DPanel> MismatchPanel = SNew(SFancyPreview3DPanel)
		.Context(MismatchContext);
	MismatchPanel->SetPanelShown(true);
	if (TSharedPtr<SFancyPreview3DViewport> MismatchViewport = MismatchPanel->GetViewportWidget())
	{
		TestTrue(TEXT("호환되지 않는 무기 메시를 캐릭터 애니메이션에 붙이지 않음"), MismatchViewport->GetActiveSkeletalMeshComponent() == nullptr);
		TestFalse(TEXT("매칭 메시 부재 안내 메시지 표시"), MismatchViewport->GetStatusMessage().IsEmpty());
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyPreview3DSoftOnDemandLoadTest,
	"FancyDetails.Preview3D.SoftAssetOnDemandLoad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyPreview3DSoftOnDemandLoadTest::RunTest(const FString& Parameters)
{
	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	IAssetRegistry& AssetRegistry = AssetRegistryModule.Get();

	TArray<FAssetData> MeshAssets;
	AssetRegistry.GetAssetsByClass(UStaticMesh::StaticClass()->GetClassPathName(), MeshAssets, /*bSearchSubClasses*/ false);

	TArray<FSoftObjectPath> UnloadedPaths;
	for (const FAssetData& AssetData : MeshAssets)
	{
		if (AssetData.FastGetAsset(false) == nullptr)
		{
			UnloadedPaths.Add(AssetData.GetSoftObjectPath());
			if (UnloadedPaths.Num() >= 2)
			{
				break;
			}
		}
	}

	UFancyTestSoft3DAsset* SoftAsset = NewObject<UFancyTestSoft3DAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);

	const bool bHasRealUnloadedMeshes = (UnloadedPaths.Num() >= 2);
	if (bHasRealUnloadedMeshes)
	{
		SoftAsset->FirstSoftMesh = TSoftObjectPtr<UStaticMesh>(UnloadedPaths[0]);
		SoftAsset->SecondSoftMesh = TSoftObjectPtr<UStaticMesh>(UnloadedPaths[1]);
	}
	else
	{
		AddWarning(TEXT("AssetRegistry에서 미로드 UStaticMesh 2개를 찾지 못해 실제 디스크 온디맨드 로드 검증을 대체 경로로 수행합니다."));
		SoftAsset->FirstSoftMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/__FancyNonExistent__/SM_Fake1.SM_Fake1")));
		SoftAsset->SecondSoftMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/__FancyNonExistent__/SM_Fake2.SM_Fake2")));
	}

	// 1) 분석·리졸브 단계에서는 Soft StaticMesh를 절대 로드하지 않는다.
	const FFancyLayoutModel Analyzed = FFancyPropertyAnalyzer::AnalyzeObject(SoftAsset);
	TArray<FFancyResolvedPreview3DItem> Resolved;
	FFancyPropertyAnalyzer::ResolvePreview3DItems(SoftAsset, Analyzed, NAME_None, INDEX_NONE, Resolved);
	TestEqual(TEXT("Soft 3D 필드 2개 감지"), Resolved.Num(), 2);
	TestTrue(TEXT("분석 직후 FirstSoftMesh 미로드 유지"), SoftAsset->FirstSoftMesh.Get() == nullptr);
	TestTrue(TEXT("분석 직후 SecondSoftMesh 미로드 유지"), SoftAsset->SecondSoftMesh.Get() == nullptr);

	// 2) SFancyPreview3DPanel 생성 직후(bIsPanelShown == false)에는 Viewport 지연 생성 + Soft 미로드 유지
	TSharedRef<FFancyDetailsContext> Context = MakeShared<FFancyDetailsContext>();
	Context->SetTargetObject(SoftAsset);

	TSharedRef<SFancyPreview3DPanel> Panel = SNew(SFancyPreview3DPanel)
		.Context(Context);
	TestFalse(TEXT("숨김 상태에서 3D Viewport 지연 생성 유지"), Panel->IsViewportInitialized());
	TestEqual(TEXT("패널 항목 2개"), Panel->GetPreviewItemCount(), 2);
	TestTrue(TEXT("숨김 상태에서 FirstSoftMesh 미로드 유지"), SoftAsset->FirstSoftMesh.Get() == nullptr);
	TestTrue(TEXT("숨김 상태에서 SecondSoftMesh 미로드 유지"), SoftAsset->SecondSoftMesh.Get() == nullptr);

	// 3) 패널 표시(SetPanelShown(true)) 시 Viewport 초기화 + 선택된 0번만 온디맨드 로드, 1번은 미로드 유지
	Panel->SetPanelShown(true);
	TestTrue(TEXT("표시 전환 시 3D Viewport 생성 완료"), Panel->IsViewportInitialized());
	if (bHasRealUnloadedMeshes)
	{
		TestTrue(TEXT("표시 전환 시 선택된 0번 FirstSoftMesh 온디맨드 로드"), SoftAsset->FirstSoftMesh.Get() != nullptr);
		TestTrue(TEXT("비선택 1번 SecondSoftMesh는 여전히 미로드 유지"), SoftAsset->SecondSoftMesh.Get() == nullptr);

		// 4) 1번 항목 선택 시 비로소 SecondSoftMesh 온디맨드 로드
		Panel->SelectPreviewItem(1);
		TestTrue(TEXT("1번 선택 시 SecondSoftMesh 온디맨드 로드"), SoftAsset->SecondSoftMesh.Get() != nullptr);

		// 5) 동일 3D 에셋 유지 상태에서 무관한 편집 알림(RefreshItems)이 와도 컴포넌트 재스폰/카메라 리셋을 건너뛴다.
		if (TSharedPtr<SFancyPreview3DViewport> Viewport = Panel->GetViewportWidget())
		{
			UStaticMeshComponent* CompBeforeRefresh = Viewport->GetActiveStaticMeshComponent();
			Panel->RefreshItems();
			TestEqual(TEXT("동일 에셋 RefreshItems 시 기존 StaticMeshComponent 인스턴스 유지"), Viewport->GetActiveStaticMeshComponent(), CompBeforeRefresh);
		}
	}

	// 6) 깨진 Soft 경로 로드 실패 시 FailedSoftPaths에 캐시되어 불필요한 반복 TryLoad를 방지하는지 확인
	UFancyTestSoft3DAsset* BrokenSoftAsset = NewObject<UFancyTestSoft3DAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);
	BrokenSoftAsset->FirstSoftMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/__FancyNonExistent__/SM_Broken.SM_Broken")));

	Context->SetTargetObject(BrokenSoftAsset);
	Panel->SetPanelShown(true);
	TestEqual(TEXT("깨진 Soft 경로 실패 캐시 등록"), Panel->GetFailedSoftPathCount(), 1);
	TestFalse(TEXT("캐시된 실패 경로는 자동 LoadSoftItemAt 재시도 생략"), Panel->LoadSoftItemAt(0, /*bForceRetry*/ false));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyPreview3DSceneLifecycleStressTest,
	"FancyDetails.Preview3D.SceneLifecycleAndStressSwitch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyPreview3DSceneLifecycleStressTest::RunTest(const FString& Parameters)
{
	UStaticMesh* MeshA = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (MeshA == nullptr)
	{
		MeshA = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);
	}
	UStaticMesh* MeshB = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (MeshB == nullptr)
	{
		MeshB = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);
	}

	// 1) 뷰포트 생성 및 StaticMesh / Actor / Abstract Actor / 빈 상태 20회 이상 연속 전환 + GC 검증
	{
		TSharedRef<SFancyPreview3DViewport> Viewport = SNew(SFancyPreview3DViewport);
		TestTrue(TEXT("FAdvancedPreviewScene 정상 생성"), Viewport->HasPreviewScene());

		Viewport->SetViewportActive(true);

		for (int32 Iteration = 0; Iteration < 24; ++Iteration)
		{
			const int32 Mode = Iteration % 4;
			if (Mode == 0)
			{
				TestTrue(TEXT("StaticMesh A 표시 성공"), Viewport->ShowStaticMesh(MeshA));
				TestTrue(TEXT("StaticMeshComp 활성"), Viewport->GetActiveStaticMeshComponent() != nullptr);
				TestTrue(TEXT("이전 Actor 정리됨"), Viewport->GetActivePreviewActor() == nullptr);
			}
			else if (Mode == 1)
			{
				TestTrue(TEXT("Actor 클래스 스폰 성공"), Viewport->ShowActorClass(AFancyTestPreviewActor::StaticClass()));
				TestTrue(TEXT("PreviewActor 활성"), Viewport->GetActivePreviewActor() != nullptr);
				TestTrue(TEXT("이전 StaticMeshComp 정리됨"), Viewport->GetActiveStaticMeshComponent() == nullptr);
			}
			else if (Mode == 2)
			{
				TestFalse(TEXT("추상 Actor 클래스는 안전하게 거절"), Viewport->ShowActorClass(AFancyTestAbstractActor::StaticClass()));
				TestFalse(TEXT("추상 Actor 거절 시 상태 메시지 설정"), Viewport->GetStatusMessage().IsEmpty());
				TestTrue(TEXT("추상 Actor 거절 후 PreviewActor 없음"), Viewport->GetActivePreviewActor() == nullptr);
			}
			else
			{
				TestTrue(TEXT("StaticMesh B 표시 성공"), Viewport->ShowStaticMesh(MeshB));
				Viewport->SetFloorVisible((Iteration % 8) == 3);
				Viewport->ResetCamera();
			}

			if ((Iteration % 8) == 7)
			{
				CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
			}
		}

		Viewport->ClearPreviewContent();
		TestTrue(TEXT("Clear 후 StaticMeshComp==nullptr"), Viewport->GetActiveStaticMeshComponent() == nullptr);
		TestTrue(TEXT("Clear 후 SkeletalMeshComp==nullptr"), Viewport->GetActiveSkeletalMeshComponent() == nullptr);
		TestTrue(TEXT("Clear 후 NiagaraComp==nullptr"), Viewport->GetActiveNiagaraComponent() == nullptr);
		TestTrue(TEXT("Clear 후 PreviewActor==nullptr"), Viewport->GetActivePreviewActor() == nullptr);

		Viewport->SetViewportActive(false);
	}

	// 2) 뷰포트·PreviewScene 소멸 직후 GC 수행 시 댕글링 크래시 0 검증
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);

	// 3) FFancyPanelRegistry("Preview3D") 팩토리 등록·제어 인터페이스 반환 검증
	TestTrue(TEXT("PanelRegistry에 Preview3D 팩토리 등록됨"), FFancyPanelRegistry::Get().HasPanelFactory(FName(TEXT("Preview3D"))));

	// 4) 실제 프로젝트에 UAnimMontage가 있으면 UDebugSkelMeshComponent·재생·틱 전진·스크럽·부착 자식 FX 정리 검증
	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	TArray<FAssetData> MontageAssets;
	AssetRegistryModule.Get().GetAssetsByClass(UAnimMontage::StaticClass()->GetClassPathName(), MontageAssets, /*bSearchSubClasses*/ false);
	bool bTestedRealMontage = false;
	for (const FAssetData& MontageData : MontageAssets)
	{
		UAnimMontage* Montage = Cast<UAnimMontage>(MontageData.GetAsset());
		USkeletalMesh* ResolvedPreviewMesh = nullptr;
		if (Montage != nullptr)
		{
			ResolvedPreviewMesh = Montage->GetPreviewMesh(false);
			if (ResolvedPreviewMesh == nullptr && Montage->GetSkeleton() != nullptr)
			{
				ResolvedPreviewMesh = Montage->GetSkeleton()->GetPreviewMesh(false);
			}
		}
		if (Montage != nullptr && Montage->GetPlayLength() > 0.1f && ResolvedPreviewMesh != nullptr)
		{
			bTestedRealMontage = true;
			TSharedRef<SFancyPreview3DViewport> AnimViewport = SNew(SFancyPreview3DViewport);
			AnimViewport->SetViewportActive(true);
			if (TestTrue(TEXT("AnimMontage ShowAnimationAsset 성공"), AnimViewport->ShowAnimationAsset(Montage)))
			{
				USkeletalMeshComponent* SkelComp = AnimViewport->GetActiveSkeletalMeshComponent();
				TestTrue(TEXT("SkeletalMeshComp 등록 완료"), SkelComp != nullptr && SkelComp->IsRegistered());
				TestTrue(TEXT("UDebugSkelMeshComponent 사용으로 ShouldFireInEditor 존중"), SkelComp != nullptr && SkelComp->IsA<UDebugSkelMeshComponent>());
				TestTrue(TEXT("bUpdateAnimationInEditor 활성화"), SkelComp != nullptr && SkelComp->GetUpdateAnimationInEditor());
				if (SkelComp != nullptr)
				{
					UAnimSingleNodeInstance* SingleNode = SkelComp->GetSingleNodeInstance();
					TestTrue(TEXT("AnimSingleNodeInstance에 Montage 바인딩"), SingleNode != nullptr && SingleNode->GetCurrentAsset() == Montage);
					TestTrue(TEXT("Montage 활성 인스턴스 재생 중"), SingleNode != nullptr && SingleNode->GetActiveMontageInstance() != nullptr && SingleNode->IsPlaying());
				}

				// ViewportClient가 Realtime + WorldTick 활성 상태이고 틱 3회 호출 시 실제 재생 시간이 전진해야 함
				TSharedPtr<FEditorViewportClient> BaseClient = AnimViewport->GetViewportClient();
				TestTrue(TEXT("Realtime 활성화"), BaseClient.IsValid() && BaseClient->IsRealtime());
				const float InitialTime = AnimViewport->GetAnimationTime();
				if (BaseClient.IsValid())
				{
					BaseClient->Tick(0.05f);
					BaseClient->Tick(0.05f);
					BaseClient->Tick(0.05f);
				}
				TestTrue(TEXT("Montage 틱 후 재생 시간 전진"), AnimViewport->GetAnimationTime() > InitialTime);

				// 스크럽 동작 확인
				const float TargetScrubTime = FMath::Min(0.1f, Montage->GetPlayLength() * 0.5f);
				AnimViewport->SetPlaybackPlaying(false);
				AnimViewport->SetAnimationTime(TargetScrubTime);
				TestTrue(TEXT("Montage 스크럽 시간 반영"), FMath::IsNearlyEqual(AnimViewport->GetAnimationTime(), TargetScrubTime, 0.02f));

				// 노티파이가 부착한 자식 FX 컴포넌트와 월드에 직접 스폰된 독립 FX 컴포넌트가 모두 정식 파기되는지 확인
				if (SkelComp != nullptr && SkelComp->GetWorld() != nullptr)
				{
					UWorld* PreviewWorld = SkelComp->GetWorld();
					UStaticMeshComponent* AttachedNotifyDummy = NewObject<UStaticMeshComponent>(GetTransientPackage(), NAME_None, RF_Transient);
					AttachedNotifyDummy->SetupAttachment(SkelComp);
					AttachedNotifyDummy->RegisterComponentWithWorld(PreviewWorld);
					TWeakObjectPtr<UStaticMeshComponent> WeakChild = AttachedNotifyDummy;

					UFancyTestStrayFXComponent* StrayWorldFX = NewObject<UFancyTestStrayFXComponent>(GetTransientPackage(), NAME_None, RF_Transient);
					StrayWorldFX->RegisterComponentWithWorld(PreviewWorld);
					TWeakObjectPtr<UFXSystemComponent> WeakStrayFX = StrayWorldFX;

					AnimViewport->ClearPreviewContent();
					TestFalse(TEXT("ClearPreviewContent 후 메시에 부착된 자식 컴포넌트 정식 파기"), WeakChild.IsValid());
					TestFalse(TEXT("ClearPreviewContent 후 월드에 직접 스폰된 잔류 FX 컴포넌트 정식 파기"), WeakStrayFX.IsValid());
				}

				// B 회귀 1: Loop Off + bEnableAutoBlendOut=true 몽타주가 블렌드아웃 시작에서 조기 정지하지 않고 끝까지 완료되는지 확인
				UAnimMontage* AutoBlendOutMontage = DuplicateObject<UAnimMontage>(Montage, GetTransientPackage());
				AutoBlendOutMontage->SetFlags(RF_Transient);
				AutoBlendOutMontage->bEnableAutoBlendOut = true;
				AutoBlendOutMontage->BlendOut.SetBlendTime(FMath::Min(0.25f, AutoBlendOutMontage->GetPlayLength() * 0.4f));
				if (TestTrue(TEXT("AutoBlendOut=true 몽타주 표시"), AnimViewport->ShowAnimationAsset(AutoBlendOutMontage, ResolvedPreviewMesh)))
				{
					AnimViewport->SetAnimationLooping(false);
					TSharedPtr<FEditorViewportClient> BaseClientForMontage = AnimViewport->GetViewportClient();
					USkeletalMeshComponent* MontageComp = AnimViewport->GetActiveSkeletalMeshComponent();
					UAnimSingleNodeInstance* MontageNode = (MontageComp != nullptr) ? MontageComp->GetSingleNodeInstance() : nullptr;

					bool bObservedBlendOutStillPlaying = false;
					const int32 MaxTicks = FMath::CeilToInt((AutoBlendOutMontage->GetPlayLength() + 1.0f) / 0.05f);
					for (int32 TickIdx = 0; TickIdx < MaxTicks && AnimViewport->GetIsPlaybackPlaying(); ++TickIdx)
					{
						// USkeletalMeshComponent::ShouldTickPose는 같은 GFrameCounter에서 중복 틱을 스킵한다(SkeletalMeshComponent.cpp:1892).
						++GFrameCounter;
						if (BaseClientForMontage.IsValid())
						{
							BaseClientForMontage->Tick(0.05f);
						}
						if (MontageNode != nullptr
							&& MontageNode->GetActiveMontageInstance() == nullptr
							&& MontageNode->IsAnyMontagePlaying()
							&& AnimViewport->GetIsPlaybackPlaying())
						{
							bObservedBlendOutStillPlaying = true;
						}
					}
					TestTrue(TEXT("AutoBlendOut=true 몽타주 블렌드아웃 구간에서도 조기 정지하지 않음"), bObservedBlendOutStillPlaying || (AutoBlendOutMontage->BlendOut.GetBlendTime() <= KINDA_SMALL_NUMBER));
					TestFalse(TEXT("AutoBlendOut=true 몽타주 완전 종료 후 재생 정지"), AnimViewport->GetIsPlaybackPlaying());
				}

				// B 회귀 2: Loop Off + bEnableAutoBlendOut=false 몽타주가 끝을 감지해 정지하고 Play 시 0초부터 재시작하는지 확인
				UAnimMontage* HoldEndMontage = DuplicateObject<UAnimMontage>(Montage, GetTransientPackage());
				HoldEndMontage->SetFlags(RF_Transient);
				HoldEndMontage->bEnableAutoBlendOut = false;
				if (TestTrue(TEXT("AutoBlendOut=false 몽타주 표시"), AnimViewport->ShowAnimationAsset(HoldEndMontage, ResolvedPreviewMesh)))
				{
					AnimViewport->SetAnimationLooping(false);
					TSharedPtr<FEditorViewportClient> BaseClientForHold = AnimViewport->GetViewportClient();
					const int32 MaxTicks = FMath::CeilToInt((HoldEndMontage->GetPlayLength() + 1.0f) / 0.05f);
					for (int32 TickIdx = 0; TickIdx < MaxTicks && AnimViewport->GetIsPlaybackPlaying(); ++TickIdx)
					{
						++GFrameCounter;
						if (BaseClientForHold.IsValid())
						{
							BaseClientForHold->Tick(0.05f);
						}
					}
					TestFalse(TEXT("AutoBlendOut=false 몽타주 끝 도달 시 재생 정지 감지"), AnimViewport->GetIsPlaybackPlaying());

					AnimViewport->SetPlaybackPlaying(true);
					TestTrue(TEXT("AutoBlendOut=false 몽타주 Play 재시작 성공"), AnimViewport->GetIsPlaybackPlaying());
					TestTrue(TEXT("AutoBlendOut=false 몽타주 재시작 후 위치 0초 근처로 복귀"), AnimViewport->GetAnimationTime() < HoldEndMontage->GetPlayLength() * 0.5f);
				}
			}
			AnimViewport->SetViewportActive(false);
			break;
		}
	}
	if (bTestedRealMontage == false)
	{
		AddWarning(TEXT("PreviewMesh가 설정된 UAnimMontage 에셋을 찾지 못해 실제 몽타주 재생 회귀 검증을 건너뛰었습니다."));
	}

	// 4b) 7번 회귀: Loop Off인 UAnimSequence가 끝 도달 시 정지하고 Play 시 0초로 되감아 재시작하는지 확인
	TArray<FAssetData> SeqAssets;
	AssetRegistryModule.Get().GetAssetsByClass(UAnimSequence::StaticClass()->GetClassPathName(), SeqAssets, /*bSearchSubClasses*/ false);
	bool bTestedRealSequence = false;
	for (const FAssetData& SeqData : SeqAssets)
	{
		UAnimSequence* Seq = Cast<UAnimSequence>(SeqData.GetAsset());
		USkeletalMesh* SeqMesh = nullptr;
		if (Seq != nullptr)
		{
			SeqMesh = Seq->GetPreviewMesh(false);
			if (SeqMesh == nullptr && Seq->GetSkeleton() != nullptr)
			{
				SeqMesh = Seq->GetSkeleton()->GetPreviewMesh(false);
			}
		}
		if (Seq != nullptr && Seq->GetPlayLength() > 0.1f && SeqMesh != nullptr)
		{
			bTestedRealSequence = true;
			TSharedRef<SFancyPreview3DViewport> SeqViewport = SNew(SFancyPreview3DViewport);
			SeqViewport->SetViewportActive(true);
			if (TestTrue(TEXT("AnimSequence 표시 성공"), SeqViewport->ShowAnimationAsset(Seq, SeqMesh)))
			{
				SeqViewport->SetAnimationLooping(false);
				TSharedPtr<FEditorViewportClient> SeqClient = SeqViewport->GetViewportClient();
				const int32 MaxTicks = FMath::CeilToInt((Seq->GetPlayLength() + 1.0f) / 0.05f);
				for (int32 TickIdx = 0; TickIdx < MaxTicks && SeqViewport->GetIsPlaybackPlaying(); ++TickIdx)
				{
					++GFrameCounter;
					if (SeqClient.IsValid())
					{
						SeqClient->Tick(0.05f);
					}
				}
				TestFalse(TEXT("Loop Off AnimSequence 끝 도달 시 재생 정지"), SeqViewport->GetIsPlaybackPlaying());

				SeqViewport->SetPlaybackPlaying(true);
				TestTrue(TEXT("Loop Off AnimSequence 끝에서 Play 시 재시작"), SeqViewport->GetIsPlaybackPlaying());
				TestTrue(TEXT("Loop Off AnimSequence 재시작 시 0초로 되감기"), SeqViewport->GetAnimationTime() < Seq->GetPlayLength() * 0.5f);
			}
			SeqViewport->SetViewportActive(false);
			break;
		}
	}
	if (bTestedRealSequence == false)
	{
		AddWarning(TEXT("PreviewMesh가 설정된 UAnimSequence 에셋을 찾지 못해 Loop Off 시퀀스 재시작 검증을 건너뛰었습니다."));
	}

	// 5) Niagara 리플렉션 계약(SetAsset/SetForceSolo/SetPaused/ResetSystem) 및 실제 NiagaraSystem 표시 경로 검증
	UClass* NiagaraCompClass = FindObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraComponent"));
	if (NiagaraCompClass == nullptr)
	{
		NiagaraCompClass = LoadObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraComponent"));
	}
	if (NiagaraCompClass != nullptr)
	{
		TestTrue(TEXT("UNiagaraComponent::SetAsset UFUNCTION 존재"), NiagaraCompClass->FindFunctionByName(FName(TEXT("SetAsset"))) != nullptr);
		TestTrue(TEXT("UNiagaraComponent::SetForceSolo UFUNCTION 존재"), NiagaraCompClass->FindFunctionByName(FName(TEXT("SetForceSolo"))) != nullptr);
		TestTrue(TEXT("UNiagaraComponent::SetPaused UFUNCTION 존재"), NiagaraCompClass->FindFunctionByName(FName(TEXT("SetPaused"))) != nullptr);
		TestTrue(TEXT("UNiagaraComponent::ResetSystem UFUNCTION 존재"), NiagaraCompClass->FindFunctionByName(FName(TEXT("ResetSystem"))) != nullptr);

		UClass* NiagaraSystemClass = FindObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraSystem"));
		if (NiagaraSystemClass == nullptr)
		{
			NiagaraSystemClass = LoadObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraSystem"));
		}

		bool bTestedRealNiagara = false;
		if (NiagaraSystemClass != nullptr)
		{
			TArray<FAssetData> NiagaraAssets;
			AssetRegistryModule.Get().GetAssetsByClass(NiagaraSystemClass->GetClassPathName(), NiagaraAssets, /*bSearchSubClasses*/ false);
			for (const FAssetData& NiagaraData : NiagaraAssets)
			{
				if (UObject* NiagaraAsset = NiagaraData.GetAsset())
				{
					bTestedRealNiagara = true;
					TSharedRef<SFancyPreview3DViewport> VfxViewport = SNew(SFancyPreview3DViewport);
					VfxViewport->SetViewportActive(true);
					TestTrue(TEXT("NiagaraSystem ShowNiagaraSystem 성공"), VfxViewport->ShowNiagaraSystem(NiagaraAsset));
					TestTrue(TEXT("NiagaraComp 활성"), VfxViewport->HasActiveNiagara());
					VfxViewport->SetPlaybackPlaying(false);
					TestFalse(TEXT("Niagara 일시정지 반영"), VfxViewport->GetIsPlaybackPlaying());
					VfxViewport->ReplayNiagara();
					TestTrue(TEXT("Niagara Replay 후 재생 상태"), VfxViewport->GetIsPlaybackPlaying());
					VfxViewport->ClearPreviewContent();
					TestFalse(TEXT("Niagara Clear 후 비활성"), VfxViewport->HasActiveNiagara());
					VfxViewport->SetViewportActive(false);
					break;
				}
			}
		}
		if (bTestedRealNiagara == false)
		{
			AddWarning(TEXT("프로젝트에서 UNiagaraSystem 에셋을 찾지 못해 실제 Niagara 표시 경로 검증을 건너뛰었습니다."));
		}
	}
	else
	{
		AddWarning(TEXT("Niagara 플러그인이 비활성 환경이라 Niagara 리플렉션 계약 검증을 건너뛰었습니다."));
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
