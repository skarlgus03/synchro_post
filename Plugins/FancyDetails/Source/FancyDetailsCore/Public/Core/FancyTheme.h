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

	/** 선택적 커스텀 .ttf/.otf 폰트 경로(절대 경로 또는 프로젝트 루트 기준 상대 경로). 비어 있으면 UE 기본 폰트 사용. */
	FString FontPath;

	/** 테마 글자 크기 오프셋(pt, -2.0 ~ +6.0). */
	float FontSizeOffset = 0.0f;

	/** FontPath가 유효한 디스크 폰트 파일을 가리키면 전체 경로를 반환하고, 아니면 빈 문자열을 반환한다. */
	FString ResolveFontFilePath() const;

	/** 현재 팔레트가 밝은 배경 계열인지 판별한다(파생 보더·호버 대비 계산용). */
	bool IsLightTheme() const;

	/** 토글 캡슐 트랙·검색 입력 배경용 파생 표면색(Shell보다 한 단계 낮음). */
	FLinearColor GetTrackBackgroundColor() const;

	/** 커맨드 버튼·칩·드롭다운용 파생 상승 표면색(Panel보다 한 단계 높음). */
	FLinearColor GetElevatedBackgroundColor() const;

	/** 카드 외곽선·내부 구분선용 1px 약한 경계선색. */
	FLinearColor GetBorderSubtleColor() const;

	/** 커맨드 버튼·입력창·활성 프레임용 1px 강한 경계선색. */
	FLinearColor GetBorderStrongColor() const;

	/** 비선택 행·Ghost 버튼 호버 배경색. */
	FLinearColor GetHoverOverlayColor() const;

	/** 리스트·활성 토글용 정돈된 선택 배경색(SelectedItemColor 기반). */
	FLinearColor GetSelectionFillColor() const;

	/** 배너·상태 필용 반투명 틴트 배경색(원색 배경 채우기 방지). */
	FLinearColor GetStatusTintColor(const FLinearColor& BadgeColor) const;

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
