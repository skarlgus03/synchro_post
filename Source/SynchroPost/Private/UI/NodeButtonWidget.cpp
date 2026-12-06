#include "UI/NodeButtonWidget.h"
#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "UI/PlayerMarkerWidget.h"

void UNodeButtonWidget::SetNodeChoice(const FNodeChoice& InChoice)
{
	NodeChoice = InChoice;
	BP_OnNodeChoiceSet(NodeChoice);
}

void UNodeButtonWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (Button_Node)
	{
		Button_Node->OnClicked.AddDynamic(this, &UNodeButtonWidget::HandleClicked);
	}
}

void UNodeButtonWidget::HandleClicked()
{
	OnNodeSelectedEvent.Broadcast(NodeChoice.NodeIndex);
}

void UNodeButtonWidget::SetVoters(const TArray<const ASPPlayerState*>& Voters, bool bIsMyVote)
{
	if (Panel_Voters && VoterMarkerClass)
	{
		while (Panel_Voters->GetChildrenCount() < Voters.Num())
		{
			Panel_Voters->AddChild(CreateWidget<UPlayerMarkerWidget>(this, VoterMarkerClass));
		}
		while (Panel_Voters->GetChildrenCount() > Voters.Num())
		{
			Panel_Voters->RemoveChildAt(Panel_Voters->GetChildrenCount() - 1);
		}
		for (int32 Index = 0; Index < Voters.Num(); ++Index)
		{
			if (UPlayerMarkerWidget* Marker = Cast<UPlayerMarkerWidget>(Panel_Voters->GetChildAt(Index)))
			{
				Marker->SetPlayer(Voters[Index]);
			}
		}
	}

	if (Voters.Num() != ShownVoteCount || bIsMyVote != bShownIsMyVote)
	{
		ShownVoteCount = Voters.Num();
		bShownIsMyVote = bIsMyVote;
		BP_OnVoteStateSet(ShownVoteCount, bShownIsMyVote);
	}
}

UPlayerMarkerWidget* UNodeButtonWidget::GetVoterMarker(int32 Index) const
{
	return Panel_Voters ? Cast<UPlayerMarkerWidget>(Panel_Voters->GetChildAt(Index)) : nullptr;
}