#include "Framework/SPRunDebug.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/CombatEventComponent.h"
#include "Unit/Unit.h"
#include "Unit/SkillComponent.h"
#include "Unit/StatComponent.h"
#include "Unit/StateComponent.h"
#include "Skill/CombatEffect.h"
#include "Skill/CombatHitArea.h"
#include "Skill/PresentationStep.h"
#include "Skill/SkillActivation.h"
#include "Skill/SkillDataAsset.h"
#include "Skill/SkillInstance.h"
#include "Skill/SkillUpgradeDataAsset.h"
#include "Slot/UnitSlot.h"
#include "Slot/UnitSlotComponent.h"
#include "StatusEffect/StatusEffectDataAsset.h"
#include "Debug/DebugDrawService.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/ObjectLibrary.h"
#include "EngineUtils.h"
#include "SynchroPost.h"
#include "HAL/IConsoleManager.h"

namespace SPRunDebugPrivate
{
	static URunProgressComponent* GetServerRunProgress(UWorld* World)
	{
		if (World == nullptr || World->GetNetMode() == NM_Client)
		{
			UE_LOG(LogSP, Warning, TEXT("[RunDebug] 서버(호스트) 창에서 실행할 것"));
			return nullptr;
		}
		return URunProgressComponent::Get(World);
	}

	// 없는 슬롯이거나 클라 창이면 이유를 로그로 남기고 nullptr
	static UUnitSlot* FindServerSlot(UWorld* World, const TArray<FString>& Args)
	{
		if (World == nullptr || World->GetNetMode() == NM_Client)
		{
			UE_LOG(LogSP, Warning, TEXT("[Upgrade] 서버(호스트) 창에서 실행할 것"));
			return nullptr;
		}
		UUnitSlotComponent* Slots = UUnitSlotComponent::Get(World);
		UUnitSlot* Slot = Slots != nullptr && Args.Num() > 0 && Args[0].IsNumeric() ? Slots->GetUnitSlotByIndex(FCString::Atoi(*Args[0])) : nullptr;
		if (Slot == nullptr)
		{
			UE_LOG(LogSP, Warning, TEXT("[Upgrade] 없는 슬롯 | 입력=%s"), Args.Num() > 0 ? *Args[0] : TEXT("(없음)"));
		}
		return Slot;
	}

	static const USkillUpgradeDataAsset* FindUpgradeAsset(const FString& AssetName)
	{
		UObjectLibrary* Library = UObjectLibrary::CreateLibrary(USkillUpgradeDataAsset::StaticClass(), false, true);
		Library->LoadAssetDataFromPath(TEXT("/Game"));
		TArray<FAssetData> Assets;
		Library->GetAssetDataList(Assets);
		const FAssetData* Found = Assets.FindByPredicate([&AssetName](const FAssetData& Asset)
		{
			return Asset.AssetName.ToString().Equals(AssetName, ESearchCase::IgnoreCase);
		});
		return Found != nullptr ? Cast<USkillUpgradeDataAsset>(Found->GetAsset()) : nullptr;
	}

	static void DumpSkill(const USkillComponent& Skills, const FSkillEntry& Entry)
	{
		const FFinalSkill& Skill = Entry.Skill->GetFinalSkill();
		UE_LOG(LogSP, Display, TEXT("[Upgrade]  %s: %s 이름=%s 범위=%s 남은 쿨다운=%d"), *Entry.SkillSlotTag.ToString(), *GetNameSafe(Entry.Skill->GetSkillAsset()),
			*Skill.SkillName.ToString(), *GetNameSafe(Skill.HitArea), Skills.GetRemainingCooldownTurns(Entry.SkillSlotTag));
		UE_LOG(LogSP, Display, TEXT("[Upgrade]   적용된 업그레이드: %s"), *FString::JoinBy(Entry.Skill->GetAppliedUpgrades(), TEXT(", "),
			[](const TObjectPtr<const USkillUpgradeDataAsset>& Upgrade) { return GetNameSafe(Upgrade); }));
		UE_LOG(LogSP, Display, TEXT("[Upgrade]   수치: %s"), *FString::JoinBy(Skill.Params, TEXT(", "),
			[](const TPair<FName, FSkillParam>& Pair) { return FString::Printf(TEXT("%s=%d"), *Pair.Key.ToString(), Pair.Value.Value); }));
		UE_LOG(LogSP, Display, TEXT("[Upgrade]   발동 방식: %s"), *FString::JoinBy(Skill.Activations, TEXT(", "),
			[](const TObjectPtr<USkillActivation>& Activation) { return Activation != nullptr ? Activation->Label.ToString() : TEXT("(빈 칸)"); }));
		UE_LOG(LogSP, Display, TEXT("[Upgrade]   효과: %s"), *FString::JoinBy(Skill.EffectSet.Effects, TEXT(", "),
			[](const TObjectPtr<UCombatEffect>& Effect) { return Effect != nullptr ? FString::Printf(TEXT("%s(%s)"), *Effect->EffectName.ToString(), *Effect->GetClass()->GetName()) : TEXT("(빈 칸)"); }));
		UE_LOG(LogSP, Display, TEXT("[Upgrade]   연출: %s"), *FString::JoinBy(Skill.EffectSet.PresentationSteps, TEXT(", "),
			[](const TObjectPtr<UPresentationStep>& Step) { return Step != nullptr ? FString::Printf(TEXT("%s(%s)"), *Step->StepName.ToString(), *Step->GetClass()->GetName()) : TEXT("(빈 칸)"); }));
	}

	static FDelegateHandle UnitOverlayHandle;

	// 창마다 불린다. 그 창의 월드에 있는 유닛만 그리므로 클라 창에는 복제받은 값이 나온다.
	// 엔진 기본 글꼴에 한글이 없을 수 있어 스킬 이름 대신 에셋 이름을 쓴다
	static void DrawUnitOverlay(UCanvas* Canvas, APlayerController* PlayerController)
	{
		if (Canvas == nullptr || PlayerController == nullptr)
		{
			return;
		}
		for (TActorIterator<AUnit> It(PlayerController->GetWorld()); It; ++It)
		{
			const FVector ScreenPosition = Canvas->Project(It->GetActorLocation() + FVector(0.0, 0.0, 120.0));
			const UStatComponent* Stats = It->GetStatComponent();
			const UStateComponent* States = It->GetStateComponent();
			const USkillComponent* Skills = It->GetSkillComponent();
			if (ScreenPosition.Z <= 0.0 || Stats == nullptr || States == nullptr || Skills == nullptr)
			{
				continue;
			}

			FString Text = FString::Printf(TEXT("%s HP=%d"), *It->GetName(), Stats->GetCurrentHealth());
			for (const FStateTagEntry& State : States->GetStates())
			{
				const FString Duration = State.RemainingDuration == StatusEffectConst::Infinite ? TEXT("inf") : FString::FromInt(State.RemainingDuration);
				Text += FString::Printf(TEXT("\n[State] %s stack=%d turn=%s"), *GetNameSafe(State.DataAsset), State.StackCount, *Duration);
			}
			for (const FSkillEntry& Entry : Skills->GetSkillEntries())
			{
				if (Entry.Skill == nullptr)
				{
					continue;
				}
				Text += FString::Printf(TEXT("\n[Skill] %s"), *GetNameSafe(Entry.Skill->GetSkillAsset()));
				for (const TObjectPtr<const USkillUpgradeDataAsset>& Upgrade : Entry.Skill->GetAppliedUpgrades())
				{
					Text += FString::Printf(TEXT(" + %s"), *GetNameSafe(Upgrade));
				}
			}
			Canvas->SetDrawColor(FColor::Yellow);
			Canvas->DrawText(GEngine->GetMediumFont(), Text, ScreenPosition.X, ScreenPosition.Y);
		}
	}
}

bool SPRunDebug::S_ForceCombatResult(UWorld* World, ECombatResult Result)
{
	URunProgressComponent* RunProgress = SPRunDebugPrivate::GetServerRunProgress(World);
	if (RunProgress == nullptr)
	{
		return false;
	}
	if (RunProgress->GetRunPhase() != ERunPhase::Combat)
	{
		UE_LOG(LogSP, Warning, TEXT("[RunDebug] 전투 단계가 아니다 | 단계=%s"), *UEnum::GetValueAsString(RunProgress->GetRunPhase()));
		return false;
	}

	const EFaction LosingFaction = (Result == ECombatResult::Victory) ? EFaction::Enemy : EFaction::Player;

	// 사망이 승패 판정을 부르면 참가자 목록을 거치므로, 순회는 복사본으로 한다
	const TArray<TObjectPtr<AUnit>> Participants = RunProgress->GetStageParticipants();
	int32 KilledCount = 0;
	{
		// 한 행동으로 묶는다: 사망 반응을 다 모은 뒤 행동 끝에서 승패를 한 번 판정한다 (UTurnManager::HandleUnitDied)
		FCombatActionScope ActionScope(UCombatEventComponent::Get(World));
		for (AUnit* Unit : Participants)
		{
			if (IsValid(Unit) == false || Unit->IsDead() || Unit->GetFaction() != LosingFaction)
			{
				continue;
			}
			if (UStatComponent* Stats = Unit->GetStatComponent())
			{
				Stats->S_SetCurrentHealthForDebug(0);
				++KilledCount;
			}
		}
	}

	UE_LOG(LogSP, Display, TEXT("[RunDebug] 전투 강제 종료: %s | 쓰러뜨린 유닛=%d 단계=%s"),
		*UEnum::GetValueAsString(Result), KilledCount, *UEnum::GetValueAsString(RunProgress->GetRunPhase()));
	return KilledCount > 0;
}

bool SPRunDebug::S_JumpToNode(UWorld* World, int32 NodeIndex)
{
	URunProgressComponent* RunProgress = SPRunDebugPrivate::GetServerRunProgress(World);
	if (RunProgress == nullptr)
	{
		return false;
	}

	// 전투 중에 넘어가면 턴 매니저가 지난 스테이지 참가자로 계속 돈다
	const ERunPhase RunPhase = RunProgress->GetRunPhase();
	if (RunPhase != ERunPhase::Deploy && RunPhase != ERunPhase::NodeSelect)
	{
		UE_LOG(LogSP, Warning, TEXT("[RunDebug] 배치·노드 선택 단계에서만 이동한다 (전투 중이면 sp.Run.WinCombat 먼저) | 단계=%s"),
			*UEnum::GetValueAsString(RunPhase));
		return false;
	}
	if (RunProgress->ResolvedNodeGraph.IsValidIndex(NodeIndex) == false)
	{
		UE_LOG(LogSP, Warning, TEXT("[RunDebug] 없는 노드 | Node=%d 전체=%d"), NodeIndex, RunProgress->ResolvedNodeGraph.Num());
		return false;
	}

	UE_LOG(LogSP, Display, TEXT("[RunDebug] 노드 이동 → Node %d (%s)"), NodeIndex,
		*UEnum::GetValueAsString(RunProgress->ResolvedNodeGraph[NodeIndex].StageType));

	// 투표 발표 타이머가 남아 있어도 S_EnterNode가 단계를 Deploy로 바꾸므로 발표 끝 처리는 무시된다 (HandleVoteRevealFinished)
	RunProgress->S_EnterNode(NodeIndex);
	return true;
}

int32 SPRunDebug::FindNodeIndex(const TArray<FStageNode>& Nodes, const FString& NodeIndexOrType)
{
	if (NodeIndexOrType.IsNumeric())
	{
		const int32 NodeIndex = FCString::Atoi(*NodeIndexOrType);
		return Nodes.IsValidIndex(NodeIndex) ? NodeIndex : INDEX_NONE;
	}

	// 대소문자를 가리지 않고 짧은 이름(Elite)도 받는다 (UEnum::GetIndexByNameString)
	const int64 StageTypeValue = StaticEnum<EStageType>()->GetValueByNameString(NodeIndexOrType);
	if (StageTypeValue == INDEX_NONE)
	{
		return INDEX_NONE;
	}
	return FindFirstNodeOfType(Nodes, static_cast<EStageType>(StageTypeValue));
}

int32 SPRunDebug::FindFirstNodeOfType(const TArray<FStageNode>& Nodes, EStageType StageType)
{
	int32 FoundIndex = INDEX_NONE;
	for (int32 NodeIndex = 0; NodeIndex < Nodes.Num(); ++NodeIndex)
	{
		if (Nodes[NodeIndex].StageType != StageType)
		{
			continue;
		}
		if (FoundIndex == INDEX_NONE || Nodes[NodeIndex].Depth < Nodes[FoundIndex].Depth)
		{
			FoundIndex = NodeIndex;
		}
	}
	return FoundIndex;
}

// ===== 콘솔 명령. sp.Skill.Dump, sp.Unit.Overlay 말고는 모두 서버(호스트) 창에서 =====

static FAutoConsoleCommandWithWorld GRunWinCombat(
	TEXT("sp.Run.WinCombat"),
	TEXT("지금 전투를 바로 이긴다 (적 전원 체력 0 → 보상·노드 선택). 서버 창에서"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		SPRunDebug::S_ForceCombatResult(World, ECombatResult::Victory);
	}));

static FAutoConsoleCommandWithWorld GRunLoseCombat(
	TEXT("sp.Run.LoseCombat"),
	TEXT("지금 전투를 바로 진다 (아군 전원 체력 0 → 런 종료). 서버 창에서"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		SPRunDebug::S_ForceCombatResult(World, ECombatResult::Defeat);
	}));

static FAutoConsoleCommandWithWorldAndArgs GRunGoNode(
	TEXT("sp.Run.GoNode"),
	TEXT("노드로 바로 들어간다. 배치·노드 선택 단계에서. sp.Run.GoNode <노드 번호|종류: Combat Elite Boss Event Rest Upgrade Shop Draft>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const URunProgressComponent* RunProgress = SPRunDebugPrivate::GetServerRunProgress(World);
		if (RunProgress == nullptr)
		{
			return;
		}
		const int32 NodeIndex = (Args.Num() >= 1) ? SPRunDebug::FindNodeIndex(RunProgress->ResolvedNodeGraph, Args[0]) : INDEX_NONE;
		if (NodeIndex == INDEX_NONE)
		{
			UE_LOG(LogSP, Warning, TEXT("[RunDebug] 노드를 찾지 못했다: %s | 사용법: sp.Run.GoNode <번호|종류>, 목록은 sp.Run.Nodes"),
				Args.Num() >= 1 ? *Args[0] : TEXT("(없음)"));
			return;
		}
		SPRunDebug::S_JumpToNode(World, NodeIndex);
	}));

static FAutoConsoleCommandWithWorld GRunNodes(
	TEXT("sp.Run.Nodes"),
	TEXT("이번 층의 노드 번호·종류·다음 노드를 로그로 찍는다 (* = 지금 노드). 서버 창에서"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		const URunProgressComponent* RunProgress = SPRunDebugPrivate::GetServerRunProgress(World);
		if (RunProgress == nullptr)
		{
			return;
		}
		UE_LOG(LogSP, Display, TEXT("[RunDebug] ===== 노드 %d개 | 지금=%d 단계=%s ====="), RunProgress->ResolvedNodeGraph.Num(),
			RunProgress->CurrentNodeIndex, *UEnum::GetValueAsString(RunProgress->GetRunPhase()));
		for (int32 NodeIndex = 0; NodeIndex < RunProgress->ResolvedNodeGraph.Num(); ++NodeIndex)
		{
			const FStageNode& Node = RunProgress->ResolvedNodeGraph[NodeIndex];
			const FString NextNodes = FString::JoinBy(Node.NextNodeIndices, TEXT(","), [](int32 NextIndex) { return FString::FromInt(NextIndex); });
			UE_LOG(LogSP, Display, TEXT("[RunDebug] %s[%d] 층=%d %s → %s"),
				NodeIndex == RunProgress->CurrentNodeIndex ? TEXT("*") : TEXT(" "), NodeIndex, Node.Depth,
				*StaticEnum<EStageType>()->GetNameStringByValue(static_cast<int64>(Node.StageType)), *NextNodes);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GSkillUpgrade(
	TEXT("sp.Skill.Upgrade"),
	TEXT("슬롯에 스킬 업그레이드를 넣는다. 전투 중에도 된다. 서버 창에서. sp.Skill.Upgrade <슬롯> <DA 이름>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UUnitSlot* Slot = SPRunDebugPrivate::FindServerSlot(World, Args);
		if (Slot == nullptr)
		{
			return;
		}
		const USkillUpgradeDataAsset* Upgrade = Args.Num() >= 2 ? SPRunDebugPrivate::FindUpgradeAsset(Args[1]) : nullptr;
		if (Upgrade == nullptr)
		{
			UE_LOG(LogSP, Warning, TEXT("[Upgrade] DA를 찾지 못했다: %s | 사용법: sp.Skill.Upgrade <슬롯> <DA 이름>"), Args.Num() >= 2 ? *Args[1] : TEXT("(없음)"));
			return;
		}
		if (Slot->S_AddSkillUpgrade(Upgrade))
		{
			UE_LOG(LogSP, Display, TEXT("[Upgrade] 추가 | 슬롯=%s 업그레이드=%s 전체=%d개"), *Args[0], *GetNameSafe(Upgrade), Slot->CollectSkillUpgrades().Num());
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GSkillClearUpgrades(
	TEXT("sp.Skill.ClearUpgrades"),
	TEXT("슬롯의 스킬 업그레이드를 모두 뺀다. 전투 중에도 된다. 서버 창에서. sp.Skill.ClearUpgrades <슬롯>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UUnitSlot* Slot = SPRunDebugPrivate::FindServerSlot(World, Args))
		{
			Slot->S_ClearSkillUpgrades();
			UE_LOG(LogSP, Display, TEXT("[Upgrade] 모두 뺌 | 슬롯=%s"), *Args[0]);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GSkillDump(
	TEXT("sp.Skill.Dump"),
	TEXT("슬롯 유닛의 최종 스킬을 이 기기 기준으로 로그에 찍는다. 클라 창에서도 된다. sp.Skill.Dump [슬롯]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(World);
		if (SlotComponent == nullptr)
		{
			UE_LOG(LogSP, Warning, TEXT("[Upgrade] 슬롯 컴포넌트가 없다"));
			return;
		}
		const TArray<UUnitSlot*> UnitSlots(SlotComponent->GetUnitSlots());
		for (int32 SlotIndex = 0; SlotIndex < UnitSlots.Num(); ++SlotIndex)
		{
			const AUnit* Unit = UnitSlots[SlotIndex] != nullptr ? UnitSlots[SlotIndex]->GetCurrentUnit() : nullptr;
			const USkillComponent* Skills = Unit != nullptr ? Unit->GetSkillComponent() : nullptr;
			if (Skills == nullptr || (Args.Num() > 0 && FCString::Atoi(*Args[0]) != SlotIndex))
			{
				continue;
			}
			UE_LOG(LogSP, Display, TEXT("[Upgrade] ===== 슬롯 %d (%s) 유닛=%s 목록=%d개 ====="), SlotIndex,
				World->GetNetMode() == NM_Client ? TEXT("Client") : TEXT("Server"), *GetNameSafe(Unit), UnitSlots[SlotIndex]->CollectSkillUpgrades().Num());
			for (const FSkillEntry& Entry : Skills->GetSkillEntries())
			{
				if (Entry.Skill != nullptr)
				{
					SPRunDebugPrivate::DumpSkill(*Skills, Entry);
				}
			}
		}
	}));

static FAutoConsoleCommand GUnitOverlay(
	TEXT("sp.Unit.Overlay"),
	TEXT("유닛 위에 체력·상태(스택, 남은 턴)·스킬에 적용된 업그레이드를 글자로 띄운다. 다시 치면 끈다. 어느 창에서든 (한 프로세스 PIE면 모든 창에 뜬다)"),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		FDelegateHandle& Handle = SPRunDebugPrivate::UnitOverlayHandle;
		if (Handle.IsValid())
		{
			UDebugDrawService::Unregister(Handle);
			Handle.Reset();
			return;
		}
		Handle = UDebugDrawService::Register(TEXT("Game"), FDebugDrawDelegate::CreateStatic(&SPRunDebugPrivate::DrawUnitOverlay));
	}));
