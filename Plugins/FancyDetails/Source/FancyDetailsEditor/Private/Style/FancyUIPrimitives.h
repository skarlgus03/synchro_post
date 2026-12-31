#pragma once

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateImageBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Core/FancyTheme.h"
#include "CoreMinimal.h"
#include "Framework/SlateDelegates.h"
#include "Styling/SlateTypes.h"

class FFancyDetailsContext;
class IDetailPropertyRow;
class IDetailsView;
class IPropertyHandle;
class SWidget;

/**
 * FancyDetails 에디터 창 1개가 소유하는 테마 연동 브러시·버튼 스타일 묶음.
 * - DESIGN.md 규격(표면 4계층, 반경 6/4/10, 버튼 6종, LED 패널 토글, 반투명 검증 배너)을 코드로 강제한다.
 * - 테마가 바뀌면 멤버 브러시와 FButtonStyle을 제자리(in-place) 갱신하므로 기존 위젯의 포인터가 무효화되지 않는다.
 */
struct FFancyUIThemeBrushes
{
	// ======================================== PROPERTIES ========================================
	// 표면 & 카드 브러시
	FSlateColorBrush ShellBrush = FSlateColorBrush(FLinearColor::Black);
	FSlateColorBrush HeaderBrush = FSlateColorBrush(FLinearColor::Black);
	FSlateColorBrush DividerBrush = FSlateColorBrush(FLinearColor::Gray);
	FSlateRoundedBoxBrush TransparentBrush = FSlateRoundedBoxBrush(FLinearColor::Transparent, 0.0f);

	FSlateRoundedBoxBrush CardBrush = FSlateRoundedBoxBrush(FLinearColor::Black, 6.0f);
	FSlateRoundedBoxBrush TrackBrush = FSlateRoundedBoxBrush(FLinearColor::Black, 6.0f);
	FSlateRoundedBoxBrush ElevatedChipBrush = FSlateRoundedBoxBrush(FLinearColor::Black, 10.0f);
	FSlateRoundedBoxBrush AccentIconBadgeBrush = FSlateRoundedBoxBrush(FLinearColor::Black, 6.0f);
	FSlateRoundedBoxBrush IndexChipBrush = FSlateRoundedBoxBrush(FLinearColor::Black, 4.0f);
	FSlateRoundedBoxBrush IndexChipSelectedBrush = FSlateRoundedBoxBrush(FLinearColor::Black, 4.0f);

	FSlateRoundedBoxBrush SelectedRowBrush = FSlateRoundedBoxBrush(FLinearColor::Black, 5.0f);
	FSlateRoundedBoxBrush HoverRowBrush = FSlateRoundedBoxBrush(FLinearColor::Transparent, 5.0f);
	FSlateRoundedBoxBrush AccentBarBrush = FSlateRoundedBoxBrush(FLinearColor::Blue, 2.0f);

	// 상태 도트 / LED / 필 / 배너
	FSlateRoundedBoxBrush DirtyDotBrush = FSlateRoundedBoxBrush(FLinearColor(0.96f, 0.62f, 0.04f, 1.0f), 4.0f);
	FSlateRoundedBoxBrush DirtyPillBrush = FSlateRoundedBoxBrush(FLinearColor(0.96f, 0.62f, 0.04f, 0.16f), 10.0f);
	FSlateRoundedBoxBrush LedOnBrush = FSlateRoundedBoxBrush(FLinearColor::Blue, 4.0f);
	FSlateRoundedBoxBrush LedOffBrush = FSlateRoundedBoxBrush(FLinearColor::Transparent, 4.0f);

	FSlateRoundedBoxBrush ValidPillBrush = FSlateRoundedBoxBrush(FLinearColor::Green, 10.0f);
	FSlateRoundedBoxBrush WarningPillBrush = FSlateRoundedBoxBrush(FLinearColor::Yellow, 10.0f);
	FSlateRoundedBoxBrush ErrorPillBrush = FSlateRoundedBoxBrush(FLinearColor::Red, 10.0f);

	FSlateRoundedBoxBrush WarningBannerBrush = FSlateRoundedBoxBrush(FLinearColor::Yellow, 6.0f);
	FSlateRoundedBoxBrush ErrorBannerBrush = FSlateRoundedBoxBrush(FLinearColor::Red, 6.0f);
	FSlateRoundedBoxBrush WarningBarBrush = FSlateRoundedBoxBrush(FLinearColor::Yellow, 2.0f);
	FSlateRoundedBoxBrush ErrorBarBrush = FSlateRoundedBoxBrush(FLinearColor::Red, 2.0f);

	// 좌/우 사이드 패널 토글용 UE 5.9 Starship SVG 아이콘 브러시
	TSharedPtr<FSlateVectorImageBrush> SidePanelLeftOpenBrush;
	TSharedPtr<FSlateVectorImageBrush> SidePanelLeftCloseBrush;
	TSharedPtr<FSlateVectorImageBrush> SidePanelRightOpenBrush;
	TSharedPtr<FSlateVectorImageBrush> SidePanelRightCloseBrush;

	// DESIGN.md 버튼 6종 + 탭/세그먼트 스타일
	FButtonStyle PrimaryButtonStyle;
	FButtonStyle CommandButtonStyle;
	FButtonStyle GhostButtonStyle;
	FButtonStyle ToggleOffButtonStyle;
	FButtonStyle ToggleOnButtonStyle;
	FButtonStyle PanelToggleOffButtonStyle;
	FButtonStyle PanelToggleOnButtonStyle;
	FButtonStyle IconButtonStyle;
	FButtonStyle DangerIconButtonStyle;
	FButtonStyle TabButtonStyle;
	FButtonStyle SegOffButtonStyle;
	FButtonStyle SegOnButtonStyle;

	// 현재 적용된 테마 캐시(람다·텍스트 컬러·폰트 바인딩용)
	FFancyThemeData CachedTheme;
	/** ResolveFontFilePath() 결과 캐시(매 프레임 디스크 FileExists 호출 방지). */
	FString ResolvedCustomFontPath;
	/** UE 5.9 정식 FCompositeFont 캐시(CompositeFont.h:503, C4996 경고 방지). */
	TSharedPtr<const FCompositeFont> CachedCustomCompositeFont;

	// ========================================= FUNCTIONS ========================================
	FFancyUIThemeBrushes();
	explicit FFancyUIThemeBrushes(const FFancyThemeData& InitialTheme);

	void UpdateFromTheme(const FFancyThemeData& InTheme);

	/** 현재 테마의 FontPath + FontSizeOffset을 반영한 폰트를 반환한다. */
	FSlateFontInfo MakeFont(FName FallbackTypeface, float BaseSize, bool bPreferCustomFont = true) const;
	FSlateFontInfo GetAssetTitleFont() const;
	FSlateFontInfo GetTabFont(bool bIsActive) const;
	FSlateFontInfo GetBodyFont(bool bIsBold = false) const;
	FSlateFontInfo GetSubtextFont() const;
	FSlateFontInfo GetSectionHeaderFont() const;
	FSlateFontInfo GetMonoBadgeFont() const;
	FSlateFontInfo GetPropertyLabelFont() const;
};

/**
 * DESIGN.md 규격에 맞춘 공용 Slate 폰트·위젯 빌더.
 */
namespace FancyUI
{
	FSlateFontInfo GetAssetTitleFont();
	FSlateFontInfo GetTabFont(bool bIsActive);
	FSlateFontInfo GetBodyFont(bool bIsBold = false);
	FSlateFontInfo GetSubtextFont();
	FSlateFontInfo GetSectionHeaderFont();
	FSlateFontInfo GetMonoBadgeFont();

	TSharedRef<SWidget> MakeVerticalDivider(const TSharedRef<FFancyUIThemeBrushes>& Brushes, float Height = 16.0f);
	TSharedRef<SWidget> MakeHorizontalDivider(const TSharedRef<FFancyUIThemeBrushes>& Brushes);
	TSharedRef<SWidget> MakeZoneTag(const TSharedRef<FFancyUIThemeBrushes>& Brushes, const FText& Label);
	TSharedRef<SWidget> MakeCountChip(const TSharedRef<FFancyUIThemeBrushes>& Brushes, const TAttribute<FText>& CountText);

	TSharedRef<SWidget> MakeIconButton(
		const TSharedRef<FFancyUIThemeBrushes>& Brushes,
		FName IconBrushName,
		const TAttribute<FText>& ToolTipText,
		const TAttribute<bool>& IsEnabledAttr,
		FOnClicked OnClicked,
		bool bIsDanger = false);

	TSharedRef<SWidget> MakePanelToggleButton(
		const TSharedRef<FFancyUIThemeBrushes>& Brushes,
		const FSlateBrush* IconWhenOn,
		const FSlateBrush* IconWhenOff,
		const FText& Label,
		const FText& ToolTipText,
		const TAttribute<bool>& IsOnAttr,
		FOnClicked OnClicked);

	/**
	 * IDetailPropertyRow의 좌측 Name 라벨만 FancyDetails 커스텀 폰트·여백·색상으로 교체하고,
	 * 우측 Value 입력 위젯은 UE 네이티브 GetDefaultWidgets 그대로 유지한다(EditCondition/Undo 무손실).
	 * bDoAutoExpandNestedStruct가 true이면 인라인 소형 엔진 구조체를 제외한 중첩 Struct를 기본 펼침한다.
	 */
	void ApplyFancyPropertyRowStyle(
		IDetailPropertyRow& Row,
		const TSharedPtr<IPropertyHandle>& PropertyHandle,
		const TSharedRef<FFancyUIThemeBrushes>& Brushes,
		const FText& OptionalDisplayNameOverride = FText::GetEmpty(),
		bool bDoAutoExpandNestedStruct = false);

	/** 인라인 커스텀 위젯이 없는 일반 중첩 Struct 프로퍼티(편집 필드 1~8개)인지 판별한다. */
	bool ShouldAutoExpandStructProperty(const FProperty* Property);

	/** 현재 키보드 포커스가 텍스트 입력 위젯(SEditableText 계열)에 있는지 확인한다(단축키 충돌 방지). */
	bool IsEditableTextFocused();

	/**
	 * UE 5.9 SDetailsView::UpdateStyleKey()(SDetailsView.cpp:1668)는 기본 FDetailsDisplayManager가
	 * Classic()을 반환할 때 FDetailsViewArgs::StyleKey를 무시한다.
	 * 전용 FDetailsDisplayManager를 담은 패스스루 FDetailsViewObjectFilter를 등록해
	 * 전역 CVar를 건드리지 않고 FancyDetails 창 전용 Card/Classic 전환이 실제로 반영되게 한다.
	 */
	void ApplyDetailsViewStyleFilter(
		const TSharedRef<IDetailsView>& DetailsView,
		const TSharedPtr<FFancyDetailsContext>& Context,
		bool bFallbackUseCard = true);
}
