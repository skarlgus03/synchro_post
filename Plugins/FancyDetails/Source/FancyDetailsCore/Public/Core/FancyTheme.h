#pragma once

#include "CoreMinimal.h"

/**
 * .fancytheme.json과 직렬화되는 컬러 팔레트 토큰.
 * 에디터 내부에서는 외곽 쉘(탭 바, Master 리스트, 배너, 브라우저, 프레임)과
 * IDetailCategoryBuilder::SetColor() 카테고리 컬러 띠에 적용되며, FAppStyle 전역은 건드리지 않는다.
 */
struct FANCYDETAILSCORE_API FFancyThemeData
{
	FName ThemeName = FName(TEXT("DefaultDark"));
	FText DisplayName;

	FLinearColor ShellBackgroundColor = FLinearColor(0.03f, 0.03f, 0.035f, 1.0f);
	FLinearColor PanelBackgroundColor = FLinearColor(0.055f, 0.055f, 0.065f, 1.0f);
	FLinearColor AccentColor = FLinearColor(0.22f, 0.45f, 0.85f, 1.0f);
	FLinearColor SelectedItemColor = FLinearColor(0.18f, 0.36f, 0.68f, 0.65f);
	FLinearColor CategoryHeaderTint = FLinearColor(0.22f, 0.45f, 0.85f, 1.0f);
	FLinearColor TextPrimaryColor = FLinearColor(0.92f, 0.92f, 0.94f, 1.0f);
	FLinearColor TextMutedColor = FLinearColor(0.62f, 0.64f, 0.68f, 1.0f);
	FLinearColor ValidBadgeColor = FLinearColor(0.16f, 0.56f, 0.28f, 1.0f);
	FLinearColor WarningBadgeColor = FLinearColor(0.78f, 0.56f, 0.12f, 1.0f);
	FLinearColor ErrorBadgeColor = FLinearColor(0.76f, 0.18f, 0.18f, 1.0f);

	static FFancyThemeData MakeDefaultDark();
	static FFancyThemeData MakeMidnightBlue();
	static FFancyThemeData MakeWarmCharcoal();
	static FFancyThemeData MakeLight();

	/** 내장 컬러 프리셋 전체 목록. */
	static const TArray<FFancyThemeData>& GetBuiltinThemes();

	/** 이름으로 내장 프리셋을 찾는다. 없으면 DefaultDark를 반환한다. */
	static FFancyThemeData FindBuiltinOrDefault(FName InThemeName);

	/** 팀 공용 테마 폴더 경로 (Config/FancyDetails). */
	static FString GetTeamThemeDirectory();

	/** 개인 로컬 오버라이드 테마 폴더 경로 (Saved/Config/FancyDetails). */
	static FString GetLocalOverrideThemeDirectory();

	static FString GetTeamThemeFilePath(FName InThemeName);
	static FString GetLocalOverrideThemeFilePath(FName InThemeName);

	/**
	 * 2단 레이어링 경로(Saved/Config/FancyDetails → Config/FancyDetails)에서 .fancytheme.json을 로드하고,
	 * 없거나 깨진 JSON이면 경고 기록 후 내장 프리셋 → DefaultDark 순으로 폴백한다.
	 */
	static FFancyThemeData LoadThemeOrBuiltin(FName InThemeName, TArray<FString>* OutWarnings = nullptr);

	/** 내장 프리셋과 디스크의 커스텀 .fancytheme.json을 합친 사용 가능 테마 목록을 반환한다. */
	static TArray<FFancyThemeData> GetAvailableThemes();

	bool SaveLocalOverrideTheme(FString* OutSavedPath = nullptr) const;
	bool EqualsPalette(const FFancyThemeData& Other) const;

	FString ToJsonString() const;
	static bool FromJsonString(const FString& JsonString, FFancyThemeData& OutTheme);
};
