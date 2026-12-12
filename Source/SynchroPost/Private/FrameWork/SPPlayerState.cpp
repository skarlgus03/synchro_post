
#include "FrameWork/SPPlayerState.h"

#include "Net/UnrealNetwork.h"
#include "Item/ItemBase.h"
#include "Item/ItemDataAsset.h"
#include "Types/SPGameplayTags.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/SynchroPostSettings.h"



ASPPlayerState::ASPPlayerState()
{

	bReplicates = true;

}

void ASPPlayerState::BeginPlay()
{

	Super::BeginPlay();

}

void ASPPlayerState::OnRep_PlayerName()
{
	Super::OnRep_PlayerName();
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->NotifyPlayerProgressChanged();
	}
}

void ASPPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ASPPlayerState, ReadyStageSerial);
	DOREPLIFETIME(ASPPlayerState, RewardDoneSerial);
	DOREPLIFETIME(ASPPlayerState, NodeVote);
	DOREPLIFETIME(ASPPlayerState, PlayerNumber);
}

void ASPPlayerState::S_SetNodeVote(int32 StageSerial, int32 NodeIndex)
{
	if (HasAuthority() == false || NodeVote.StageSerial == StageSerial && NodeVote.NodeIndex == NodeIndex)
	{
		return;
	}
	NodeVote.StageSerial = StageSerial;
	NodeVote.NodeIndex = NodeIndex;
	OnRep_NodeVote();
}

FLinearColor ASPPlayerState::GetPlayerColor() const
{
	const TArray<FLinearColor>& Palette = GetDefault<USynchroPostSettings>()->PlayerColors;
	if (PlayerNumber == INDEX_NONE || Palette.Num() == 0)
	{
		return FLinearColor::Gray;	// 아직 번호를 못 받음
	}
	return Palette[PlayerNumber % Palette.Num()];
}

void ASPPlayerState::S_SetPlayerNumber(int32 NewNumber)
{
	if (HasAuthority() == false || PlayerNumber == NewNumber)
	{
		return;
	}
	PlayerNumber = NewNumber;
	OnRep_PlayerNumber();
}

void ASPPlayerState::S_SetReadyStageSerial(int32 NewSerial)
{
	if (HasAuthority() == false || ReadyStageSerial == NewSerial)
	{
		return;
	}
	ReadyStageSerial = NewSerial;
	OnRep_ReadyStageSerial();
}

void ASPPlayerState::S_SetRewardDoneSerial(int32 NewSerial)
{
	if (HasAuthority() == false || RewardDoneSerial == NewSerial)
	{
		return;
	}
	RewardDoneSerial = NewSerial;
	OnRep_RewardDoneSerial();
}

void ASPPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);

	ASPPlayerState* CopyTargetPlayerState = Cast<ASPPlayerState>(PlayerState);
	if (CopyTargetPlayerState == nullptr)
	{
		return;
	}
	// 번호가 같아야 슬롯을 돌려받는다 (ASPGameMode::PostLogin).
	// 보상·투표는 스테이지 번호로 저장돼 있어 지난 스테이지 값이 따라와도 무해하다.
	// 보상 완료를 넘기지 않으면 나갔다 들어와 보상을 또 받는다 (결정 0007).
	// 준비(ReadyStageSerial)는 넘기지 않는다: "이 접속에서 레벨·유닛을 다 받았다"는 뜻인데 서버는 값만 보고
	// 전원 준비를 판정한다 (RunProgressComponent::AreAllPlayersReady). 복원하면 다시 로딩하는 중에 전투가 시작된다.
	CopyTargetPlayerState->PlayerNumber = PlayerNumber;
	CopyTargetPlayerState->RewardDoneSerial = RewardDoneSerial;
	CopyTargetPlayerState->NodeVote = NodeVote;
}

void ASPPlayerState::OnRep_ReadyStageSerial()
{
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->NotifyPlayerProgressChanged();
	}
}

void ASPPlayerState::OnRep_RewardDoneSerial()
{
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->NotifyPlayerProgressChanged();
	}
}

void ASPPlayerState::OnRep_NodeVote()
{
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->NotifyPlayerProgressChanged();
	}
}

void ASPPlayerState::OnRep_PlayerNumber()
{
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->NotifyPlayerProgressChanged();
	}
}
