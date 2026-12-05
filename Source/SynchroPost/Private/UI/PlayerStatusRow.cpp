#include "UI/PlayerStatusRow.h"
#include "Components/TextBlock.h"
#include "UI/PlayerMarkerWidget.h"
#include "Framework/SPPlayerState.h"

namespace PlayerStatusRowPrivate
{
	// 활동 상태를 한글로 바꿔줌. BP에서 NSLOCTEXT를 쓰면 번역이 안 되므로 C++에서 처리
	FText GetActivityText(EPlayerActivity Activity)
	{
		switch (Activity)
		{
		case EPlayerActivity::Deploying:	return NSLOCTEXT("PlayerStatus", "Deploying", "배치 중");
		case EPlayerActivity::Ready:		return NSLOCTEXT("PlayerStatus", "Ready", "준비 완료");
		case EPlayerActivity::Rewarding:	return NSLOCTEXT("PlayerStatus", "Rewarding", "보상 확인 중");
		case EPlayerActivity::Voting:		return NSLOCTEXT("PlayerStatus", "Voting", "노드 선택 중");
		case EPlayerActivity::Voted:		return NSLOCTEXT("PlayerStatus", "Voted", "투표 완료");
		default:							return FText::GetEmpty();
		}
	}
}


void UPlayerStatusRow::SetPlayer(const ASPPlayerState& PlayerState, EPlayerActivity Activity, bool bIsLocalPlayer)
{
	if (NameText)
	{
		NameText->SetText(FText::FromString(PlayerState.GetPlayerName()));
	}
	if (PingText)
	{
		PingText->SetText(FText::Format(NSLOCTEXT("PlayerStatus", "Ping", "{0}ms"),
			FText::AsNumber(FMath::RoundToInt(PlayerState.GetPingInMilliseconds()))));
	}
	if (Marker)
	{
		Marker->SetPlayer(&PlayerState);
	}

	if (bHasShown == false || Activity != ShownActivity)
	{
		ShownActivity = Activity;
		if (StatusText)
		{
			StatusText->SetText(PlayerStatusRowPrivate::GetActivityText(Activity));
			StatusText->SetVisibility(Activity == EPlayerActivity::None ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		}
		BP_OnActivitySet(Activity);
	}
	if (bHasShown == false || bIsLocalPlayer != bShownIsLocal)
	{
		bShownIsLocal = bIsLocalPlayer;
		BP_OnLocalPlayerSet(bIsLocalPlayer);
	}
	bHasShown = true;
}