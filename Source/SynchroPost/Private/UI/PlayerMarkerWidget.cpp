#include "UI/PlayerMarkerWidget.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Framework/SPPlayerState.h"

void UPlayerMarkerWidget::SetPlayer(const ASPPlayerState* PlayerState)
{
	const int32 Number = PlayerState ? PlayerState->GetPlayerNumber() : INDEX_NONE;
	if (Player.Get() == PlayerState && ShowNumber == Number)
	{
		return; // 같은 사람 같은 번호면 다시 안그림
	}
	Player = PlayerState;
	ShowNumber = Number;
	
	const FLinearColor Color = PlayerState ? PlayerState->GetPlayerColor() : FLinearColor::Gray;
	const int32 DisplayNumber = Number == INDEX_NONE ? 0 : Number + 1;

	if (Image_Color)
	{
		Image_Color->SetColorAndOpacity(Color);
	}
	if (TextBlock_Number)
	{
		TextBlock_Number->SetText(DisplayNumber > 0
			? FText::Format(NSLOCTEXT("PlayerMarker", "Number", "{0}P"), FText::AsNumber(DisplayNumber))
			: FText::GetEmpty());
	}
	SetToolTipText(PlayerState ? FText::FromString(PlayerState->GetPlayerName()) : FText::GetEmpty());

	BP_OnPlayerSet(Color, DisplayNumber);
}

void UPlayerMarkerWidget::SetRevealHighlight(bool bHighlighted, bool bFinal)
{
	BP_OnRevealHighlight(bHighlighted, bFinal);
}