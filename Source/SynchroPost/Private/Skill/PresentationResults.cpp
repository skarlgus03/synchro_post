#include "Skill/PresentationResults.h"
#include "Framework/CombatEventComponent.h"
#include "Interfaces/Damageable.h"
#include "Types/SPGameplayTags.h"
#include "Unit/Unit.h"

void FPresentationResults::Build(const TArray<FEffectRecord>& InRecords)
{
	Records = InRecords;
	Pieces.Reset();
	ShownAmountByRecord.Init(0, Records.Num());
	PendingPieceCountByRecord.Init(0, Records.Num());

	for (int32 RecordIndex = 0; RecordIndex < Records.Num(); ++RecordIndex)
	{
		const int32 FirstPiece = Pieces.Num();
		if (const FHealthRecord* Health = Records[RecordIndex].Data.GetPtr<FHealthRecord>())
		{
			FSPHealthActionData Hit = Health->ActionData;
			Hit.EnsureParts();
			const bool bHeal = Hit.ActionTypeTags.HasTag(SPTags::Action::Heal);
			for (const FDamagePart& Part : Hit.Parts)
			{
				if (Part.Amount == 0)
				{
					continue;   // 면역 등 — 지금은 표시하지 않음
				}
				FPiece& Piece = Pieces.AddDefaulted_GetRef();
				Piece.Amount = bHeal ? Part.Amount : -Part.Amount;
				Piece.Tags = Part.Tags;
				Piece.bCritical = Hit.bIsCriticalHit;   // 치명타는 타격 단위
			}
		}
		else if (const FStateRecord* State = Records[RecordIndex].Data.GetPtr<FStateRecord>())
		{
			FPiece& Piece = Pieces.AddDefaulted_GetRef();
			Piece.Tags.AddTag(State->StateTag);
		}

		for (int32 PieceIndex = FirstPiece; PieceIndex < Pieces.Num(); ++PieceIndex)
		{
			Pieces[PieceIndex].RecordIndex = RecordIndex;
		}
		PendingPieceCountByRecord[RecordIndex] = Pieces.Num() - FirstPiece;
	}
}

void FPresentationResults::ShowPart(int32 PieceIndex, int32 PartIndex, int32 PartCount, bool bDoHitMontage)
{
	FPiece& Piece = Pieces[PieceIndex];
	if (PartIndex >= PartCount - 1)
	{
		ShowRemaining(PieceIndex, bDoHitMontage);   // 나머지는 마지막 토막에 → 합이 정확히 Amount
		return;
	}
	if (Piece.bShown == false && Piece.Amount != 0)
	{
		ShowAmount(Piece, Piece.Amount / PartCount, bDoHitMontage);   // 0 쪽으로 버림 → 음수(피해)도 대칭
	}
}

void FPresentationResults::ShowRemaining(int32 PieceIndex, bool bDoHitMontage)
{
	FPiece& Piece = Pieces[PieceIndex];
	if (Piece.bShown)
	{
		return;
	}
	Piece.bShown = true;
	--PendingPieceCountByRecord[Piece.RecordIndex];

	if (Piece.Amount != 0)
	{
		ShowAmount(Piece, Piece.Amount - Piece.ShownAmount, bDoHitMontage);
	}
	else
	{
		ShowState(Piece);
	}
}

void FPresentationResults::ShowAmount(FPiece& Piece, int32 Amount, bool bDoHitMontage)
{
	if (Amount == 0)
	{
		return;
	}
	Piece.ShownAmount += Amount;
	ShownAmountByRecord[Piece.RecordIndex] += Amount;

	// 숫자는 계산값 그대로(초과 피해 포함), 체력바는 실제로 바뀐 만큼만
	AActor* Target = Records[Piece.RecordIndex].Target.Get();
	if (Target != nullptr && Target->Implements<UDamageable>())
	{
		IDamageable::Execute_ApplyVisualDamage(Target, Amount, GetPresentedHealth(Target), Piece.bCritical, Piece.Tags);
	}

	AUnit* Unit = Cast<AUnit>(Target);
	if (Unit != nullptr && bDoHitMontage && Amount < 0)
	{
		Unit->PresentHit();
	}
}

void FPresentationResults::ShowState(FPiece& Piece)
{
	const FEffectRecord& Record = Records[Piece.RecordIndex];
	const FStateRecord* State = Record.Data.GetPtr<FStateRecord>();
	AUnit* Unit = Cast<AUnit>(Record.Target.Get());
	UCombatEventComponent* EventComp = Unit != nullptr ? Unit->GetCombatEventComponent() : nullptr;
	if (State != nullptr && EventComp != nullptr)
	{
		EventComp->OnStatePresentedEvent.Broadcast(Unit, State->StateTag, State->StacksBefore, State->StacksAfter);
	}
}

int32 FPresentationResults::GetPresentedHealth(const AActor* Target) const
{
	int32 PresentedHealth = INDEX_NONE;
	for (int32 RecordIndex = 0; RecordIndex < Records.Num(); ++RecordIndex)
	{
		const FHealthRecord* Health = Records[RecordIndex].Data.GetPtr<FHealthRecord>();
		if (Health == nullptr || Records[RecordIndex].Target.Get() != Target)
		{
			continue;
		}
		if (PresentedHealth == INDEX_NONE)
		{
			PresentedHealth = Health->HealthBefore;
		}

		// 다 보여준 기록은 서버 값 그대로, 도중이면 실제 변화량을 넘지 않게
		const int32 Change = Health->HealthAfter - Health->HealthBefore;
		PresentedHealth += PendingPieceCountByRecord[RecordIndex] == 0
			? Change
			: FMath::Clamp(ShownAmountByRecord[RecordIndex], FMath::Min(0, Change), FMath::Max(0, Change));
	}
	return PresentedHealth == INDEX_NONE ? INDEX_NONE : FMath::Max(0, PresentedHealth);
}
