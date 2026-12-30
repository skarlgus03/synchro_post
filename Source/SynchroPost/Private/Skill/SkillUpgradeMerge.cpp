#include "Skill/SkillUpgradeMerge.h"
#include "Math/StatMath.h"
#include "Skill/CombatCondition.h"
#include "Skill/CombatEffect.h"
#include "Skill/CombatHitArea.h"
#include "Skill/FinalSkill.h"
#include "Skill/SkillActivation.h"
#include "Skill/SkillDataAsset.h"
#include "Skill/SkillUpgradeDataAsset.h"
#include "Skill/Step_Branch.h"
#include "SynchroPost.h"

namespace SkillUpgradeMergePrivate
{
	// === 네 가지 목록의 줄을 같은 함수로 다루기 위한 것 ===

	const TObjectPtr<UCombatEffect>& GetPart(const FSkillEffectChange& Change) { return Change.Effect; }
	const TObjectPtr<UPresentationStep>& GetPart(const FSkillStepChange& Change) { return Change.Step; }
	const TObjectPtr<USkillActivation>& GetPart(const FSkillActivationChange& Change) { return Change.Activation; }
	const FCombatCastCondition& GetPart(const FSkillCastConditionChange& Change) { return Change.CastCondition; }

	FName& GetNameField(UCombatEffect& Effect) { return Effect.EffectName; }
	FName& GetNameField(UPresentationStep& Step) { return Step.StepName; }
	FName& GetNameField(USkillActivation& Activation) { return Activation.Label; }

	bool IsEmptyPart(const FCombatCastCondition& CastCondition) { return CastCondition.Condition == nullptr; }
	FName GetPartName(const FCombatCastCondition& CastCondition) { return CastCondition.Name; }
	FCombatCastCondition WithName(FCombatCastCondition CastCondition, FName Name)
	{
		CastCondition.Name = Name;
		return CastCondition;
	}

	template <typename PartType>
	bool IsEmptyPart(const TObjectPtr<PartType>& Part) { return Part == nullptr; }

	template <typename PartType>
	FName GetPartName(const TObjectPtr<PartType>& Part) { return Part != nullptr ? GetNameField(*Part) : FName(); }

	// 이름이 다르면 복사해서 바꾼다. 업그레이드 DA도 여러 유닛이 같이 쓰므로 고치지 않는다
	template <typename PartType>
	TObjectPtr<PartType> WithName(const TObjectPtr<PartType>& Part, FName Name)
	{
		if (GetNameField(*Part) == Name)
		{
			return Part;
		}
		PartType* Copy = DuplicateObject<PartType>(Part.Get(), GetTransientPackage());
		GetNameField(*Copy) = Name;
		return Copy;
	}

	/** 목록 하나에 대한 변경. 어느 업그레이드의 것인지 로그에 남기려고 같이 들고 다닌다 */
	template <typename ChangeType>
	struct TChangeList
	{
		struct FItem
		{
			const ChangeType* Change = nullptr;
			const USkillUpgradeDataAsset* Upgrade = nullptr;
			bool bFoundTarget = false;
		};
		TArray<FItem> Items;

		void Append(const USkillUpgradeDataAsset& Upgrade, const TArray<ChangeType>& Changes)
		{
			for (const ChangeType& Change : Changes)
			{
				if (Change.Type != ESkillPartChangeType::Remove && IsEmptyPart(GetPart(Change)))
				{
					UE_LOG(LogSP, Warning, TEXT("[Upgrade] 새 줄이 비어 있음 → 건너뜀 | 업그레이드=%s 가리킨 이름=%s"), *GetNameSafe(&Upgrade), *Change.TargetName.ToString());
					continue;
				}
				Items.Add({ &Change, &Upgrade });
			}
		}

		// 기본 스킬의 줄에만 적용한다. 새로 넣은 줄은 다시 보지 않으므로 업그레이드끼리 서로의 줄을 건드리지 못한다
		template <typename PartType>
		void ApplyToNamedParts(TArray<PartType>& Parts)
		{
			TArray<PartType> Result;
			Result.Reserve(Parts.Num());
			for (const PartType& Part : Parts)
			{
				const FName PartName = GetPartName(Part);
				TArray<PartType> PartsAfter;
				const ChangeType* LastChange = nullptr;
				for (FItem& Item : Items)
				{
					if (PartName.IsNone() || Item.Change->TargetName != PartName)
					{
						continue;
					}
					Item.bFoundTarget = true;
					if (Item.Change->Type != ESkillPartChangeType::Add)
					{
						LastChange = Item.Change;
						continue;
					}
					(Item.Change->Position == ESkillPartPosition::Before ? Result : PartsAfter).Add(GetPart(*Item.Change));
				}

				if (LastChange == nullptr)
				{
					Result.Add(Part);
				}
				else if (LastChange->Type == ESkillPartChangeType::Replace)
				{
					Result.Add(WithName(GetPart(*LastChange), PartName));
				}
				Result.Append(PartsAfter);
			}
			Parts = MoveTemp(Result);
		}

		template <typename PartType>
		void AddToEnd(TArray<PartType>& Parts) const
		{
			for (const FItem& Item : Items)
			{
				if (Item.Change->Type == ESkillPartChangeType::Add && Item.Change->TargetName.IsNone())
				{
					Parts.Add(GetPart(*Item.Change));
				}
			}
		}

		void WarnMissingTargets() const
		{
			for (const FItem& Item : Items)
			{
				const bool bAddsToEnd = Item.Change->Type == ESkillPartChangeType::Add && Item.Change->TargetName.IsNone();
				if (Item.bFoundTarget == false && bAddsToEnd == false)
				{
					UE_LOG(LogSP, Warning, TEXT("[Upgrade] 가리킨 이름이 없음 → 건너뜀 | 업그레이드=%s 이름=%s"), *GetNameSafe(Item.Upgrade), *Item.Change->TargetName.ToString());
				}
			}
		}
	};

	using FStepChangeList = TChangeList<FSkillStepChange>;

	bool HasChangeInside(const UStep_Branch& Branch, const FStepChangeList& Changes)
	{
		TArray<const UPresentationStep*> NestedSteps;
		Branch.CollectNestedSteps(NestedSteps);
		return NestedSteps.ContainsByPredicate([&Changes](const UPresentationStep* Step)
		{
			return Step->StepName.IsNone() == false && Changes.Items.ContainsByPredicate([Step](const FStepChangeList::FItem& Item)
			{
				return Item.Change->TargetName == Step->StepName;
			});
		});
	}

	void ApplyToSteps(TArray<TObjectPtr<UPresentationStep>>& Steps, FStepChangeList& Changes, UStep_Branch* OwnerBranch);

	void ApplyInsideBranch(UStep_Branch& Branch, FStepChangeList& Changes)
	{
		for (FPresentationBranchCase& Case : Branch.Cases)
		{
			ApplyToSteps(Case.Steps, Changes, &Branch);
		}
		ApplyToSteps(Branch.ElseSteps, Changes, &Branch);
	}

	// OwnerBranch: 이 목록을 가진 분기의 복사본. 맨 바깥이면 nullptr
	void ApplyToSteps(TArray<TObjectPtr<UPresentationStep>>& Steps, FStepChangeList& Changes, UStep_Branch* OwnerBranch)
	{
		// 새로 넣을 줄의 안쪽까지 고치지 않도록 분기부터 본다
		for (TObjectPtr<UPresentationStep>& Step : Steps)
		{
			UStep_Branch* Branch = Cast<UStep_Branch>(Step);
			if (Branch == nullptr || HasChangeInside(*Branch, Changes) == false)
			{
				continue;
			}
			// 안쪽 분기는 바깥을 복사할 때 같이 복사됐다
			if (OwnerBranch == nullptr)
			{
				Branch = DuplicateObject<UStep_Branch>(Branch, GetTransientPackage());
				Step = Branch;
			}
			ApplyInsideBranch(*Branch, Changes);
		}

		Changes.ApplyToNamedParts(Steps);

		// 재생할 때 분기에 속한 Step만 같이 복제된다 (DuplicateDataWriter.cpp GetDuplicatedObject).
		// 속하지 않으면 업그레이드 DA의 Step이 그대로 재생된다
		if (OwnerBranch != nullptr)
		{
			for (TObjectPtr<UPresentationStep>& Step : Steps)
			{
				if (Step != nullptr && Step->IsIn(OwnerBranch) == false)
				{
					Step = DuplicateObject<UPresentationStep>(Step.Get(), OwnerBranch);
				}
			}
		}
	}

	template <typename ChangeType, typename PartType>
	void ApplyChanges(TArray<PartType>& Parts, TChangeList<ChangeType>& Changes)
	{
		Changes.ApplyToNamedParts(Parts);
		Changes.AddToEnd(Parts);
		Changes.WarnMissingTargets();
	}

	// ParamUpgrades는 같은 업그레이드가 여러 번 들어 있을 수 있고, UniqueUpgrades는 한 번씩만 있다
	void ApplyParams(TMap<FName, FSkillParam>& Params, const TArray<const USkillUpgradeDataAsset*>& ParamUpgrades, const TArray<const USkillUpgradeDataAsset*>& UniqueUpgrades)
	{
		struct FParamTotal
		{
			double Added = 0.;
			double Percent = 0.;
			TOptional<int32> FixedValue;
		};
		TMap<FName, FParamTotal> TotalByParam;
		for (const USkillUpgradeDataAsset* Upgrade : ParamUpgrades)
		{
			for (const FSkillParamChange& Change : Upgrade->ParamChanges)
			{
				if (Params.Contains(Change.ParamName) == false)
				{
					UE_LOG(LogSP, Warning, TEXT("[Upgrade] 없는 수치를 바꿈 → 건너뜀 | 업그레이드=%s 이름=%s"), *GetNameSafe(Upgrade), *Change.ParamName.ToString());
					continue;
				}
				FParamTotal& Total = TotalByParam.FindOrAdd(Change.ParamName);
				switch (Change.Type)
				{
				case ESkillParamChangeType::Add:
					Total.Added += Change.Value;
					break;
				case ESkillParamChangeType::Multiply:
					Total.Percent += Change.Value;
					break;
				case ESkillParamChangeType::Set:
					Total.FixedValue = Change.Value;
					break;
				}
			}
		}
		for (const TPair<FName, FParamTotal>& Pair : TotalByParam)
		{
			const FParamTotal& Total = Pair.Value;
			int32& Value = Params[Pair.Key].Value;
			Value = Total.FixedValue.IsSet()
				? Total.FixedValue.GetValue()
				: FMath::RoundToInt32((Value + Total.Added) * (StatMath::PercentScale + Total.Percent) / StatMath::PercentScale);
		}

		TMap<FName, FSkillParam> AddedParams;
		for (const USkillUpgradeDataAsset* Upgrade : UniqueUpgrades)
		{
			for (const TPair<FName, FSkillParam>& Pair : Upgrade->NewParams)
			{
				if (Params.Contains(Pair.Key))
				{
					UE_LOG(LogSP, Warning, TEXT("[Upgrade] 새 수치의 이름이 기본 스킬에 있음 → 건너뜀 | 업그레이드=%s 이름=%s"), *GetNameSafe(Upgrade), *Pair.Key.ToString());
					continue;
				}
				AddedParams.Add(Pair.Key, Pair.Value);
			}
		}
		Params.Append(MoveTemp(AddedParams));
	}

	// === 충돌 ===

	template <typename ChangeType>
	bool ChangesSamePart(const TArray<ChangeType>& ChangesA, const TArray<ChangeType>& ChangesB)
	{
		for (const ChangeType& A : ChangesA)
		{
			for (const ChangeType& B : ChangesB)
			{
				if (A.Type != ESkillPartChangeType::Add && B.Type != ESkillPartChangeType::Add && A.TargetName == B.TargetName)
				{
					return true;
				}
			}
		}
		return false;
	}

	template <typename ChangeType>
	void CollectNewNames(const TArray<ChangeType>& Changes, TSet<FName>& OutNames)
	{
		for (const ChangeType& Change : Changes)
		{
			if (Change.Type == ESkillPartChangeType::Add && GetPartName(GetPart(Change)).IsNone() == false)
			{
				OutNames.Add(GetPartName(GetPart(Change)));
			}
		}
	}

	template <typename ChangeType>
	bool AddsSameName(const TArray<ChangeType>& ChangesA, const TArray<ChangeType>& ChangesB)
	{
		TSet<FName> NamesA;
		TSet<FName> NamesB;
		CollectNewNames(ChangesA, NamesA);
		CollectNewNames(ChangesB, NamesB);
		return NamesA.Intersect(NamesB).IsEmpty() == false;
	}

	// 발동 방식과 시전 시 조건의 이름은 한 묶음으로 읽는다 (FEffectExecution::MetCastConditions)
	TSet<FName> CollectNewCastNames(const USkillUpgradeDataAsset& Upgrade)
	{
		TSet<FName> Names;
		CollectNewNames(Upgrade.ActivationChanges, Names);
		CollectNewNames(Upgrade.CastConditionChanges, Names);
		return Names;
	}

	TSet<FName> CollectNewRecordNames(const USkillUpgradeDataAsset& Upgrade)
	{
		TSet<FName> Names;
		for (const FSkillEffectChange& Change : Upgrade.EffectChanges)
		{
			if (Change.Type == ESkillPartChangeType::Add && Change.Effect != nullptr && Change.Effect->RecordName.IsNone() == false)
			{
				Names.Add(Change.Effect->RecordName);
			}
		}
		return Names;
	}

	bool ConflictsInParams(const USkillUpgradeDataAsset& A, const USkillUpgradeDataAsset& B)
	{
		for (const TPair<FName, FSkillParam>& Pair : A.NewParams)
		{
			if (B.NewParams.Contains(Pair.Key))
			{
				return true;
			}
		}
		return A.ParamChanges.ContainsByPredicate([&B](const FSkillParamChange& ChangeA)
		{
			return ChangeA.Type == ESkillParamChangeType::Set && B.ParamChanges.ContainsByPredicate([&ChangeA](const FSkillParamChange& ChangeB)
			{
				return ChangeB.Type == ESkillParamChangeType::Set && ChangeB.ParamName == ChangeA.ParamName;
			});
		});
	}

	bool ConflictsInRules(const USkillUpgradeDataAsset& A, const USkillUpgradeDataAsset& B)
	{
		return ChangesSamePart(A.EffectChanges, B.EffectChanges)
			|| ChangesSamePart(A.ActivationChanges, B.ActivationChanges)
			|| ChangesSamePart(A.CastConditionChanges, B.CastConditionChanges)
			|| AddsSameName(A.EffectChanges, B.EffectChanges)
			|| CollectNewCastNames(A).Intersect(CollectNewCastNames(B)).IsEmpty() == false
			|| CollectNewRecordNames(A).Intersect(CollectNewRecordNames(B)).IsEmpty() == false
			|| (A.HitArea != nullptr && B.HitArea != nullptr)
			|| ConflictsInParams(A, B);
	}

	bool ConflictsInPresentation(const USkillUpgradeDataAsset& A, const USkillUpgradeDataAsset& B)
	{
		const bool bReplacesAllA = A.PresentationSteps.IsEmpty() == false;
		const bool bReplacesAllB = B.PresentationSteps.IsEmpty() == false;
		return (bReplacesAllA && (bReplacesAllB || B.StepChanges.IsEmpty() == false))
			|| (bReplacesAllB && A.StepChanges.IsEmpty() == false)
			|| ChangesSamePart(A.StepChanges, B.StepChanges)
			|| AddsSameName(A.StepChanges, B.StepChanges)
			|| (A.SkillName.IsEmpty() == false && B.SkillName.IsEmpty() == false)
			|| (A.SkillIcon != nullptr && B.SkillIcon != nullptr);
	}
}

FFinalSkill SkillUpgradeMerge::Merge(const USkillDataAsset& BaseSkill, const TArray<TObjectPtr<const USkillUpgradeDataAsset>>& Upgrades)
{
	using namespace SkillUpgradeMergePrivate;

	FFinalSkill Result = FFinalSkill::FromAsset(BaseSkill);

	TArray<const USkillUpgradeDataAsset*> MatchingUpgrades;
	for (const USkillUpgradeDataAsset* Upgrade : Upgrades)
	{
		if (Upgrade != nullptr && Upgrade->TargetSkill == &BaseSkill)
		{
			MatchingUpgrades.Add(Upgrade);
		}
	}
	if (MatchingUpgrades.IsEmpty())
	{
		return Result;
	}

	// 같은 업그레이드가 여러 번이면 마지막 자리만 남긴다. 충돌할 때 "뒤에 있는 것"과 같은 기준이다
	TArray<const USkillUpgradeDataAsset*> UniqueUpgrades;
	for (const USkillUpgradeDataAsset* Upgrade : MatchingUpgrades)
	{
		UniqueUpgrades.Remove(Upgrade);
		UniqueUpgrades.Add(Upgrade);
	}

	ApplyParams(Result.Params, MatchingUpgrades, UniqueUpgrades);

	TChangeList<FSkillActivationChange> ActivationChanges;
	TChangeList<FSkillCastConditionChange> CastConditionChanges;
	TChangeList<FSkillEffectChange> EffectChanges;
	FStepChangeList StepChanges;
	bool bReplacedPresentation = false;
	for (const USkillUpgradeDataAsset* Upgrade : UniqueUpgrades)
	{
		ActivationChanges.Append(*Upgrade, Upgrade->ActivationChanges);
		CastConditionChanges.Append(*Upgrade, Upgrade->CastConditionChanges);
		EffectChanges.Append(*Upgrade, Upgrade->EffectChanges);
		StepChanges.Append(*Upgrade, Upgrade->StepChanges);

		if (Upgrade->HitArea != nullptr)
		{
			Result.HitArea = Upgrade->HitArea;
		}
		if (Upgrade->PresentationSteps.IsEmpty() == false)
		{
			Result.EffectSet.PresentationSteps = Upgrade->PresentationSteps;
			bReplacedPresentation = true;
		}
		if (Upgrade->SkillName.IsEmpty() == false)
		{
			Result.SkillName = Upgrade->SkillName;
		}
		if (Upgrade->SkillIcon != nullptr)
		{
			Result.SkillIcon = Upgrade->SkillIcon;
		}
	}

	ApplyChanges(Result.Activations, ActivationChanges);
	ApplyChanges(Result.EffectSet.CastConditions, CastConditionChanges);
	ApplyChanges(Result.EffectSet.Effects, EffectChanges);

	// 대본이 통째로 바뀌었으면 기본 스킬의 Step이 없는 것이 정상이라 경고하지 않는다
	if (bReplacedPresentation == false)
	{
		ApplyToSteps(Result.EffectSet.PresentationSteps, StepChanges, nullptr);
		StepChanges.WarnMissingTargets();
	}
	StepChanges.AddToEnd(Result.EffectSet.PresentationSteps);
	return Result;
}

ESkillUpgradeConflict SkillUpgradeMerge::FindConflict(const USkillUpgradeDataAsset& A, const USkillUpgradeDataAsset& B)
{
	using namespace SkillUpgradeMergePrivate;

	if (&A == &B || A.TargetSkill == nullptr || A.TargetSkill != B.TargetSkill)
	{
		return ESkillUpgradeConflict::None;
	}
	if (ConflictsInRules(A, B))
	{
		return ESkillUpgradeConflict::Rules;
	}
	return ConflictsInPresentation(A, B) ? ESkillUpgradeConflict::Presentation : ESkillUpgradeConflict::None;
}
