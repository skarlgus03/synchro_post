#include "Style/FancyUIPrimitives.h"

#include "Core/FancyDetailsContext.h"
#include "DetailWidgetRow.h"
#include "DetailsDisplayManager.h"
#include "DetailsViewObjectFilter.h"
#include "DetailsViewStyleKey.h"
#include "Fonts/CompositeFont.h"
#include "Framework/Application/SlateApplication.h"
#include "IDetailPropertyRow.h"
#include "IDetailsView.h"
#include "Misc/Paths.h"
#include "PropertyHandle.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "UObject/UnrealType.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace FancyUIPrimitivesPrivate
{
	FLinearColor WithAlpha(const FLinearColor& Color, float NewAlpha)
	{
		return FLinearColor(Color.R, Color.G, Color.B, NewAlpha);
	}

	FLinearColor ScaleBrightness(const FLinearColor& Color, float Factor)
	{
		return FLinearColor(
			FMath::Clamp(Color.R * Factor, 0.0f, 1.0f),
			FMath::Clamp(Color.G * Factor, 0.0f, 1.0f),
			FMath::Clamp(Color.B * Factor, 0.0f, 1.0f),
			Color.A);
	}

	void SetupRoundedButtonStyle(
		FButtonStyle& OutStyle,
		const FSlateRoundedBoxBrush& NormalBrush,
		const FSlateRoundedBoxBrush& HoveredBrush,
		const FSlateRoundedBoxBrush& PressedBrush,
		const FSlateRoundedBoxBrush& DisabledBrush,
		const FLinearColor& NormalForeground,
		const FLinearColor& HoveredForeground,
		const FMargin& NormalPadding)
	{
		OutStyle = FButtonStyle()
			.SetNormal(NormalBrush)
			.SetHovered(HoveredBrush)
			.SetPressed(PressedBrush)
			.SetDisabled(DisabledBrush)
			.SetNormalForeground(FSlateColor(NormalForeground))
			.SetHoveredForeground(FSlateColor(HoveredForeground))
			.SetPressedForeground(FSlateColor(HoveredForeground))
			.SetDisabledForeground(FSlateColor(WithAlpha(NormalForeground, 0.42f)))
			.SetNormalPadding(NormalPadding)
			.SetPressedPadding(FMargin(NormalPadding.Left, NormalPadding.Top + 0.5f, NormalPadding.Right, FMath::Max(0.0f, NormalPadding.Bottom - 0.5f)));
	}
}

FFancyUIThemeBrushes::FFancyUIThemeBrushes()
{
	UpdateFromTheme(FFancyThemeData::MakeDefaultDark());
}

FFancyUIThemeBrushes::FFancyUIThemeBrushes(const FFancyThemeData& InitialTheme)
{
	// UE 5.9 내장 Starship 사이드 패널 토글 SVG (좌/우 패널 열림·닫힘 상태를 아이콘으로 직접 전달)
	const FString SidePanelDir = FPaths::EngineContentDir() / TEXT("Slate/Starship/SourceControl");
	const FVector2D PanelIconSize(14.0f, 14.0f);
	SidePanelLeftOpenBrush = MakeShared<FSlateVectorImageBrush>(SidePanelDir / TEXT("RC_SidePanelLeftOpen.svg"), PanelIconSize);
	SidePanelLeftCloseBrush = MakeShared<FSlateVectorImageBrush>(SidePanelDir / TEXT("RC_SidePanelLeftClose.svg"), PanelIconSize);
	SidePanelRightOpenBrush = MakeShared<FSlateVectorImageBrush>(SidePanelDir / TEXT("RC_SidePanelRightOpen.svg"), PanelIconSize);
	SidePanelRightCloseBrush = MakeShared<FSlateVectorImageBrush>(SidePanelDir / TEXT("RC_SidePanelRightClose.svg"), PanelIconSize);

	UpdateFromTheme(InitialTheme);
}

void FFancyUIThemeBrushes::UpdateFromTheme(const FFancyThemeData& InTheme)
{
	CachedTheme = InTheme;
	const FString NewFontPath = InTheme.ResolveFontFilePath();
	if (NewFontPath.Equals(ResolvedCustomFontPath) == false)
	{
		ResolvedCustomFontPath = NewFontPath;
		if (ResolvedCustomFontPath.IsEmpty() == false)
		{
			CachedCustomCompositeFont = MakeShared<FStandaloneCompositeFont>(
				NAME_None,
				ResolvedCustomFontPath,
				EFontHinting::Default,
				EFontLoadingPolicy::LazyLoad);
		}
		else
		{
			CachedCustomCompositeFont.Reset();
		}
	}

	const FLinearColor Track = InTheme.GetTrackBackgroundColor();
	const FLinearColor Shell = InTheme.ShellBackgroundColor;
	const FLinearColor Panel = InTheme.PanelBackgroundColor;
	const FLinearColor Elevated = InTheme.GetElevatedBackgroundColor();
	const FLinearColor BorderSubtle = InTheme.GetBorderSubtleColor();
	const FLinearColor BorderStrong = InTheme.GetBorderStrongColor();
	const FLinearColor Hover = InTheme.GetHoverOverlayColor();
	const FLinearColor Selection = InTheme.GetSelectionFillColor();
	const FLinearColor Accent = InTheme.AccentColor;
	const FLinearColor AccentBorder = FancyUIPrimitivesPrivate::WithAlpha(Accent, 0.52f);
	const FLinearColor TextPrimary = InTheme.TextPrimaryColor;
	const FLinearColor TextMuted = InTheme.TextMutedColor;
	const FLinearColor DirtyAmber(0.96f, 0.62f, 0.04f, 1.0f);

	// 1) 표면 & 카드 브러시
	ShellBrush = FSlateColorBrush(Shell);
	HeaderBrush = FSlateColorBrush(Panel);
	DividerBrush = FSlateColorBrush(BorderStrong);
	TransparentBrush = FSlateRoundedBoxBrush(FLinearColor::Transparent, 0.0f);

	CardBrush = FSlateRoundedBoxBrush(Panel, 6.0f, BorderSubtle, 1.0f);
	TrackBrush = FSlateRoundedBoxBrush(Track, 6.0f, BorderSubtle, 1.0f);
	ElevatedChipBrush = FSlateRoundedBoxBrush(Elevated, 10.0f, BorderStrong, 1.0f);
	AccentIconBadgeBrush = FSlateRoundedBoxBrush(Selection, 6.0f, AccentBorder, 1.0f);
	IndexChipBrush = FSlateRoundedBoxBrush(Elevated, 4.0f, BorderSubtle, 1.0f);
	IndexChipSelectedBrush = FSlateRoundedBoxBrush(Accent, 4.0f);

	SelectedRowBrush = FSlateRoundedBoxBrush(Selection, 5.0f, AccentBorder, 1.0f);
	HoverRowBrush = FSlateRoundedBoxBrush(Hover, 5.0f);
	AccentBarBrush = FSlateRoundedBoxBrush(Accent, 2.0f);

	// 2) 상태 도트 · LED · 필 · 반투명 배너
	DirtyDotBrush = FSlateRoundedBoxBrush(DirtyAmber, 4.0f);
	DirtyPillBrush = FSlateRoundedBoxBrush(
		InTheme.GetStatusTintColor(DirtyAmber),
		10.0f,
		FancyUIPrimitivesPrivate::WithAlpha(DirtyAmber, 0.45f),
		1.0f);

	LedOnBrush = FSlateRoundedBoxBrush(Accent, 4.0f);
	LedOffBrush = FSlateRoundedBoxBrush(FLinearColor::Transparent, 4.0f, TextMuted, 1.5f);

	ValidPillBrush = FSlateRoundedBoxBrush(
		InTheme.GetStatusTintColor(InTheme.ValidBadgeColor),
		10.0f,
		FancyUIPrimitivesPrivate::WithAlpha(InTheme.ValidBadgeColor, 0.42f),
		1.0f);
	WarningPillBrush = FSlateRoundedBoxBrush(
		InTheme.GetStatusTintColor(InTheme.WarningBadgeColor),
		10.0f,
		FancyUIPrimitivesPrivate::WithAlpha(InTheme.WarningBadgeColor, 0.48f),
		1.0f);
	ErrorPillBrush = FSlateRoundedBoxBrush(
		InTheme.GetStatusTintColor(InTheme.ErrorBadgeColor),
		10.0f,
		FancyUIPrimitivesPrivate::WithAlpha(InTheme.ErrorBadgeColor, 0.50f),
		1.0f);

	WarningBannerBrush = FSlateRoundedBoxBrush(
		InTheme.GetStatusTintColor(InTheme.WarningBadgeColor),
		6.0f,
		FancyUIPrimitivesPrivate::WithAlpha(InTheme.WarningBadgeColor, 0.35f),
		1.0f);
	ErrorBannerBrush = FSlateRoundedBoxBrush(
		InTheme.GetStatusTintColor(InTheme.ErrorBadgeColor),
		6.0f,
		FancyUIPrimitivesPrivate::WithAlpha(InTheme.ErrorBadgeColor, 0.38f),
		1.0f);
	WarningBarBrush = FSlateRoundedBoxBrush(InTheme.WarningBadgeColor, 2.0f);
	ErrorBarBrush = FSlateRoundedBoxBrush(InTheme.ErrorBadgeColor, 2.0f);

	// 3) 버튼 6종 규격 (높이 24px 기준, 반경 4px)
	const FLinearColor Transparent = FLinearColor::Transparent;
	const FSlateRoundedBoxBrush ClearR4(Transparent, 4.0f);
	const FSlateRoundedBoxBrush HoverR4(Hover, 4.0f, BorderSubtle, 1.0f);
	const FSlateRoundedBoxBrush ElevatedR4(Elevated, 4.0f, BorderStrong, 1.0f);

	// Primary
	FancyUIPrimitivesPrivate::SetupRoundedButtonStyle(
		PrimaryButtonStyle,
		FSlateRoundedBoxBrush(Accent, 4.0f),
		FSlateRoundedBoxBrush(FancyUIPrimitivesPrivate::ScaleBrightness(Accent, 1.12f), 4.0f),
		FSlateRoundedBoxBrush(FancyUIPrimitivesPrivate::ScaleBrightness(Accent, 0.88f), 4.0f),
		FSlateRoundedBoxBrush(FancyUIPrimitivesPrivate::WithAlpha(Accent, 0.30f), 4.0f),
		FLinearColor::White,
		FLinearColor::White,
		FMargin(10.0f, 3.0f));

	// Command (즉시 실행)
	FancyUIPrimitivesPrivate::SetupRoundedButtonStyle(
		CommandButtonStyle,
		ElevatedR4,
		FSlateRoundedBoxBrush(FMath::Lerp(Elevated, Accent, 0.14f), 4.0f, AccentBorder, 1.0f),
		FSlateRoundedBoxBrush(FMath::Lerp(Elevated, Accent, 0.24f), 4.0f, Accent, 1.0f),
		FSlateRoundedBoxBrush(FancyUIPrimitivesPrivate::WithAlpha(Elevated, 0.45f), 4.0f, BorderSubtle, 1.0f),
		TextPrimary,
		TextPrimary,
		FMargin(9.0f, 3.0f));

	// Ghost
	FancyUIPrimitivesPrivate::SetupRoundedButtonStyle(
		GhostButtonStyle,
		ClearR4,
		HoverR4,
		FSlateRoundedBoxBrush(Selection, 4.0f, BorderStrong, 1.0f),
		ClearR4,
		TextMuted,
		TextPrimary,
		FMargin(8.0f, 3.0f));

	// Toggle Off / On
	ToggleOffButtonStyle = GhostButtonStyle;
	FancyUIPrimitivesPrivate::SetupRoundedButtonStyle(
		ToggleOnButtonStyle,
		FSlateRoundedBoxBrush(Selection, 4.0f, AccentBorder, 1.0f),
		FSlateRoundedBoxBrush(FMath::Lerp(Selection, Accent, 0.15f), 4.0f, Accent, 1.0f),
		FSlateRoundedBoxBrush(FMath::Lerp(Selection, Accent, 0.25f), 4.0f, Accent, 1.0f),
		FSlateRoundedBoxBrush(FancyUIPrimitivesPrivate::WithAlpha(Selection, 0.4f), 4.0f, BorderSubtle, 1.0f),
		TextPrimary,
		TextPrimary,
		FMargin(8.0f, 3.0f));

	// PanelToggle Off / On (트랙 캡슐 내부 전용)
	FancyUIPrimitivesPrivate::SetupRoundedButtonStyle(
		PanelToggleOffButtonStyle,
		ClearR4,
		HoverR4,
		FSlateRoundedBoxBrush(Selection, 4.0f, BorderSubtle, 1.0f),
		ClearR4,
		TextMuted,
		TextPrimary,
		FMargin(8.0f, 2.0f));

	FancyUIPrimitivesPrivate::SetupRoundedButtonStyle(
		PanelToggleOnButtonStyle,
		FSlateRoundedBoxBrush(Elevated, 4.0f, AccentBorder, 1.0f),
		FSlateRoundedBoxBrush(FMath::Lerp(Elevated, Accent, 0.12f), 4.0f, Accent, 1.0f),
		FSlateRoundedBoxBrush(Selection, 4.0f, Accent, 1.0f),
		FSlateRoundedBoxBrush(Elevated, 4.0f, BorderSubtle, 1.0f),
		TextPrimary,
		TextPrimary,
		FMargin(8.0f, 2.0f));

	// Icon-Only
	FancyUIPrimitivesPrivate::SetupRoundedButtonStyle(
		IconButtonStyle,
		ClearR4,
		ElevatedR4,
		FSlateRoundedBoxBrush(Selection, 4.0f, AccentBorder, 1.0f),
		ClearR4,
		TextMuted,
		TextPrimary,
		FMargin(4.0f, 3.0f));

	// Danger Icon-Only (평상시 무채색, Hover만 적색)
	const FLinearColor DangerTint = InTheme.GetStatusTintColor(InTheme.ErrorBadgeColor);
	const FLinearColor DangerBorder = FancyUIPrimitivesPrivate::WithAlpha(InTheme.ErrorBadgeColor, 0.55f);
	FancyUIPrimitivesPrivate::SetupRoundedButtonStyle(
		DangerIconButtonStyle,
		ClearR4,
		FSlateRoundedBoxBrush(DangerTint, 4.0f, DangerBorder, 1.0f),
		FSlateRoundedBoxBrush(FMath::Lerp(DangerTint, InTheme.ErrorBadgeColor, 0.25f), 4.0f, InTheme.ErrorBadgeColor, 1.0f),
		ClearR4,
		TextMuted,
		InTheme.ErrorBadgeColor,
		FMargin(4.0f, 3.0f));

	// 언더라인 탭 버튼
	FancyUIPrimitivesPrivate::SetupRoundedButtonStyle(
		TabButtonStyle,
		ClearR4,
		FSlateRoundedBoxBrush(Hover, 4.0f),
		FSlateRoundedBoxBrush(Selection, 4.0f),
		ClearR4,
		TextMuted,
		TextPrimary,
		FMargin(10.0f, 5.0f));

	// 프리뷰 2D/3D/Custom 모드 세그먼트 버튼
	FancyUIPrimitivesPrivate::SetupRoundedButtonStyle(
		SegOffButtonStyle,
		ClearR4,
		HoverR4,
		FSlateRoundedBoxBrush(Selection, 4.0f),
		ClearR4,
		TextMuted,
		TextPrimary,
		FMargin(8.0f, 3.0f));

	FancyUIPrimitivesPrivate::SetupRoundedButtonStyle(
		SegOnButtonStyle,
		FSlateRoundedBoxBrush(Elevated, 4.0f, BorderStrong, 1.0f),
		FSlateRoundedBoxBrush(Elevated, 4.0f, AccentBorder, 1.0f),
		FSlateRoundedBoxBrush(Selection, 4.0f, Accent, 1.0f),
		FSlateRoundedBoxBrush(Elevated, 4.0f, BorderSubtle, 1.0f),
		TextPrimary,
		TextPrimary,
		FMargin(8.0f, 3.0f));
}

FSlateFontInfo FFancyUIThemeBrushes::MakeFont(FName FallbackTypeface, float BaseSize, bool bPreferCustomFont) const
{
	const float FinalSize = FMath::Clamp(BaseSize + CachedTheme.FontSizeOffset, 7.0f, 24.0f);
	if (bPreferCustomFont && CachedCustomCompositeFont.IsValid())
	{
		return FSlateFontInfo(CachedCustomCompositeFont, FinalSize);
	}
	return FCoreStyle::GetDefaultFontStyle(FallbackTypeface, FinalSize);
}

FSlateFontInfo FFancyUIThemeBrushes::GetAssetTitleFont() const
{
	return MakeFont(TEXT("Bold"), 12.0f, /*bPreferCustomFont*/ true);
}

FSlateFontInfo FFancyUIThemeBrushes::GetTabFont(bool bIsActive) const
{
	return MakeFont(bIsActive ? TEXT("Bold") : TEXT("Regular"), 9.5f, /*bPreferCustomFont*/ true);
}

FSlateFontInfo FFancyUIThemeBrushes::GetBodyFont(bool bIsBold) const
{
	return MakeFont(bIsBold ? TEXT("Bold") : TEXT("Regular"), 9.0f, /*bPreferCustomFont*/ true);
}

FSlateFontInfo FFancyUIThemeBrushes::GetSubtextFont() const
{
	return MakeFont(TEXT("Regular"), 8.0f, /*bPreferCustomFont*/ true);
}

FSlateFontInfo FFancyUIThemeBrushes::GetSectionHeaderFont() const
{
	return MakeFont(TEXT("Bold"), 8.0f, /*bPreferCustomFont*/ true);
}

FSlateFontInfo FFancyUIThemeBrushes::GetMonoBadgeFont() const
{
	return MakeFont(TEXT("Mono"), 8.0f, /*bPreferCustomFont*/ false);
}

FSlateFontInfo FFancyUIThemeBrushes::GetPropertyLabelFont() const
{
	return MakeFont(TEXT("Regular"), 9.5f, /*bPreferCustomFont*/ true);
}

namespace FancyUI
{
	FSlateFontInfo GetAssetTitleFont()
	{
		return FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 12);
	}

	FSlateFontInfo GetTabFont(bool bIsActive)
	{
		return FCoreStyle::GetDefaultFontStyle(bIsActive ? TEXT("Bold") : TEXT("Regular"), 9.5f);
	}

	FSlateFontInfo GetBodyFont(bool bIsBold)
	{
		return FCoreStyle::GetDefaultFontStyle(bIsBold ? TEXT("Bold") : TEXT("Regular"), 9.0f);
	}

	FSlateFontInfo GetSubtextFont()
	{
		return FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 8.0f);
	}

	FSlateFontInfo GetSectionHeaderFont()
	{
		return FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 8.0f);
	}

	FSlateFontInfo GetMonoBadgeFont()
	{
		return FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), 8.0f);
	}

	TSharedRef<SWidget> MakeVerticalDivider(const TSharedRef<FFancyUIThemeBrushes>& Brushes, float Height)
	{
		return SNew(SBox)
			.WidthOverride(1.0f)
			.HeightOverride(Height)
			.VAlign(VAlign_Center)
			[
				SNew(SBorder)
				.BorderImage(&Brushes->DividerBrush)
				.Padding(0.0f)
			];
	}

	TSharedRef<SWidget> MakeHorizontalDivider(const TSharedRef<FFancyUIThemeBrushes>& Brushes)
	{
		return SNew(SBox)
			.HeightOverride(1.0f)
			[
				SNew(SBorder)
				.BorderImage(&Brushes->DividerBrush)
				.Padding(0.0f)
			];
	}

	TSharedRef<SWidget> MakeZoneTag(const TSharedRef<FFancyUIThemeBrushes>& Brushes, const FText& Label)
	{
		return SNew(STextBlock)
			.Text(Label)
			.Font_Lambda([Brushes]() { return Brushes->GetSectionHeaderFont(); })
			.ColorAndOpacity_Lambda([Brushes]()
			{
				return FSlateColor(Brushes->CachedTheme.TextMutedColor);
			});
	}

	TSharedRef<SWidget> MakeCountChip(const TSharedRef<FFancyUIThemeBrushes>& Brushes, const TAttribute<FText>& CountText)
	{
		return SNew(SBorder)
			.BorderImage(&Brushes->ElevatedChipBrush)
			.Padding(FMargin(6.0f, 1.0f))
			[
				SNew(STextBlock)
				.Text(CountText)
				.Font_Lambda([Brushes]() { return Brushes->GetMonoBadgeFont(); })
				.ColorAndOpacity_Lambda([Brushes]()
				{
					return FSlateColor(Brushes->CachedTheme.TextMutedColor);
				})
			];
	}

	TSharedRef<SWidget> MakeIconButton(
		const TSharedRef<FFancyUIThemeBrushes>& Brushes,
		FName IconBrushName,
		const TAttribute<FText>& ToolTipText,
		const TAttribute<bool>& IsEnabledAttr,
		FOnClicked OnClicked,
		bool bIsDanger)
	{
		return SNew(SBox)
			.WidthOverride(24.0f)
			.HeightOverride(24.0f)
			[
				SNew(SButton)
				.ButtonStyle(bIsDanger ? &Brushes->DangerIconButtonStyle : &Brushes->IconButtonStyle)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(0.0f))
				.ToolTipText(ToolTipText)
				.IsEnabled(IsEnabledAttr)
				.OnClicked(OnClicked)
				[
					SNew(SImage)
					.Image(FAppStyle::GetBrush(IconBrushName))
					.DesiredSizeOverride(FVector2D(13.0f, 13.0f))
					.ColorAndOpacity(FSlateColor::UseForeground())
				]
			];
	}

	TSharedRef<SWidget> MakePanelToggleButton(
		const TSharedRef<FFancyUIThemeBrushes>& Brushes,
		const FSlateBrush* IconWhenOn,
		const FSlateBrush* IconWhenOff,
		const FText& Label,
		const FText& ToolTipText,
		const TAttribute<bool>& IsOnAttr,
		FOnClicked OnClicked)
	{
		return SNew(SButton)
			.ButtonStyle(&Brushes->PanelToggleOffButtonStyle)
			.ToolTipText(ToolTipText)
			.OnClicked(OnClicked)
			.ContentPadding(FMargin(0.0f))
			[
				SNew(SBorder)
				.BorderImage_Lambda([Brushes, IsOnAttr]() -> const FSlateBrush*
				{
					return IsOnAttr.Get(false)
						? &Brushes->PanelToggleOnButtonStyle.Normal
						: &Brushes->TransparentBrush;
				})
				.Padding(FMargin(7.0f, 2.5f))
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 5.0f, 0.0f)
					[
						SNew(SImage)
						.Image_Lambda([IconWhenOn, IconWhenOff, IsOnAttr]() -> const FSlateBrush*
						{
							return IsOnAttr.Get(false) ? IconWhenOn : IconWhenOff;
						})
						.DesiredSizeOverride(FVector2D(14.0f, 14.0f))
						.ColorAndOpacity_Lambda([Brushes, IsOnAttr]()
						{
							return FSlateColor(IsOnAttr.Get(false)
								? Brushes->CachedTheme.AccentColor
								: Brushes->CachedTheme.TextMutedColor);
						})
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(Label)
						.Font_Lambda([Brushes, IsOnAttr]()
						{
							return Brushes->GetBodyFont(IsOnAttr.Get(false));
						})
						.ColorAndOpacity_Lambda([Brushes, IsOnAttr]()
						{
							return FSlateColor(IsOnAttr.Get(false)
								? Brushes->CachedTheme.TextPrimaryColor
								: Brushes->CachedTheme.TextMutedColor);
						})
					]
				]
			];
	}

	bool ShouldAutoExpandStructProperty(const FProperty* Property)
	{
		const FStructProperty* StructProp = CastField<FStructProperty>(Property);
		if (StructProp == nullptr || StructProp->Struct == nullptr)
		{
			return false;
		}

		// 한 줄 인라인 위젯으로 표시되는 엔진 기본·수학·태그 구조체는 펼치지 않는다.
		const FName StructName = StructProp->Struct->GetFName();
		static const TSet<FName> InlineStructNames = {
			FName(TEXT("Vector")),
			FName(TEXT("Vector2D")),
			FName(TEXT("Vector4")),
			FName(TEXT("Rotator")),
			FName(TEXT("Quat")),
			FName(TEXT("Transform")),
			FName(TEXT("Color")),
			FName(TEXT("LinearColor")),
			FName(TEXT("IntPoint")),
			FName(TEXT("IntVector")),
			FName(TEXT("GameplayTag")),
			FName(TEXT("GameplayTagContainer")),
			FName(TEXT("SoftObjectPath")),
			FName(TEXT("SoftClassPath")),
			FName(TEXT("SlateColor")),
			FName(TEXT("Margin")),
			FName(TEXT("Guid")),
			FName(TEXT("SlateBrush")),
			FName(TEXT("InstancedStruct")),
		};
		if (InlineStructNames.Contains(StructName))
		{
			return false;
		}

		int32 EditableFieldCount = 0;
		for (TFieldIterator<FProperty> It(StructProp->Struct, EFieldIteratorFlags::IncludeSuper); It; ++It)
		{
			const FProperty* Field = *It;
			if (Field != nullptr && Field->HasAnyPropertyFlags(CPF_Edit))
			{
				++EditableFieldCount;
			}
		}
		return EditableFieldCount >= 1 && EditableFieldCount <= 8;
	}

	void ApplyFancyPropertyRowStyle(
		IDetailPropertyRow& Row,
		const TSharedPtr<IPropertyHandle>& PropertyHandle,
		const TSharedRef<FFancyUIThemeBrushes>& Brushes,
		const FText& OptionalDisplayNameOverride,
		bool bDoAutoExpandNestedStruct)
	{
		if (PropertyHandle.IsValid() == false || PropertyHandle->IsValidHandle() == false)
		{
			return;
		}

		const FProperty* Prop = PropertyHandle->GetProperty();
		if (bDoAutoExpandNestedStruct && ShouldAutoExpandStructProperty(Prop))
		{
			Row.ShouldAutoExpand(true);
		}

		// Instanced UObject* 참조는 클래스 선택·인라인 펼침 레이아웃을 엔진 기본에 맡긴다.
		if (Prop != nullptr && Prop->HasAnyPropertyFlags(CPF_InstancedReference | CPF_PersistentInstance))
		{
			return;
		}

		TSharedPtr<SWidget> DefaultNameWidget;
		TSharedPtr<SWidget> DefaultValueWidget;
		// FDetailPropertyRow::GetWidgetRow()(DetailPropertyRow.cpp:298)가 CustomWidget에도 bAddWidgetDecoration=true로
		// MakeValueWidget을 호출하므로, 여기서 true를 넘기면 배열의 (+)(휴지통) 버튼이 2중으로 생긴다(DetailPropertyRow.cpp:1172).
		Row.GetDefaultWidgets(DefaultNameWidget, DefaultValueWidget, /*bAddWidgetDecoration*/ false);
		if (DefaultValueWidget.IsValid() == false)
		{
			return;
		}

		const FText LabelText = OptionalDisplayNameOverride.IsEmpty()
			? PropertyHandle->GetPropertyDisplayName()
			: OptionalDisplayNameOverride;
		const FText ToolTip = PropertyHandle->GetToolTipText();

		Row.CustomWidget(/*bShowChildren*/ true)
			.NameContent()
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.Padding(FMargin(4.0f, 4.0f))
				[
					SNew(STextBlock)
					.Text(LabelText)
					.ToolTipText(ToolTip)
					.Font_Lambda([Brushes]()
					{
						return Brushes->GetPropertyLabelFont();
					})
					// IDetailsView 내부는 항상 FAppStyle 다크 배경이므로 Light 테마에서도 가독성 있는 밝은 텍스트를 유지한다.
					.ColorAndOpacity(FSlateColor(FLinearColor(0.86f, 0.88f, 0.92f, 1.0f)))
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
			]
			.ValueContent()
			.MinDesiredWidth(220.0f)
			.MaxDesiredWidth(600.0f)
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.Padding(FMargin(0.0f, 3.0f))
				[
					DefaultValueWidget.ToSharedRef()
				]
			];
	}

	bool IsEditableTextFocused()
	{
		if (FSlateApplication::IsInitialized() == false)
		{
			return false;
		}

		TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetKeyboardFocusedWidget();
		if (Focused.IsValid() == false)
		{
			return false;
		}

		const FString TypeStr = Focused->GetTypeAsString();
		return TypeStr.Contains(TEXT("EditableText"))
			|| TypeStr.Contains(TEXT("SpinBox"))
			|| TypeStr.Contains(TEXT("NumericEntry"))
			|| TypeStr.Contains(TEXT("SearchBox"));
	}

	namespace DetailsStyleFilterPrivate
	{
		class FFancyDetailsDisplayManager : public FDetailsDisplayManager
		{
		public:
			FFancyDetailsDisplayManager(TWeakPtr<FFancyDetailsContext> InContext, bool bInFallbackUseCard)
				: ContextWeak(InContext)
				, bFallbackUseCard(bInFallbackUseCard)
			{
			}

			virtual const FDetailsViewStyleKey& GetDetailsViewStyleKey() const override
			{
				bool bUseCard = bFallbackUseCard;
				if (TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin())
				{
					bUseCard = Ctx->GetUseCardStyle();
				}
				return bUseCard ? FDetailsViewStyleKeys::Card() : FDetailsViewStyleKeys::Classic();
			}

		private:
			TWeakPtr<FFancyDetailsContext> ContextWeak;
			bool bFallbackUseCard = true;
		};

		class FFancyDetailsStyleObjectFilter : public FDetailsViewObjectFilter
		{
		public:
			FFancyDetailsStyleObjectFilter(TWeakPtr<FFancyDetailsContext> InContext, bool bInFallbackUseCard)
			{
				DisplayManager = MakeShared<FFancyDetailsDisplayManager>(InContext, bInFallbackUseCard);
			}

			virtual TArray<FDetailsViewObjectRoot> FilterObjects(const TArray<UObject*>& SourceObjects) override
			{
				TArray<FDetailsViewObjectRoot> Roots;
				if (SourceObjects.Num() > 0)
				{
					Roots.Add(FDetailsViewObjectRoot(SourceObjects));
				}
				return Roots;
			}
		};
	}

	void ApplyDetailsViewStyleFilter(
		const TSharedRef<IDetailsView>& DetailsView,
		const TSharedPtr<FFancyDetailsContext>& Context,
		bool bFallbackUseCard)
	{
		DetailsView->SetObjectFilter(
			MakeShared<DetailsStyleFilterPrivate::FFancyDetailsStyleObjectFilter>(Context, bFallbackUseCard));
		DetailsView->UpdateStyleKey();
	}
}
