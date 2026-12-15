#include "Framework/SPTestSettings.h"

USPTestSettings::USPTestSettings()
{
	CategoryName = TEXT("Game");
}

FName USPTestSettings::GetContainerName() const
{
	static const FName ProjectContainerName(TEXT("Project"));
	return ProjectContainerName;
}
