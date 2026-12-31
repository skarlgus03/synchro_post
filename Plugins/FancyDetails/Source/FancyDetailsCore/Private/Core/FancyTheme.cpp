#include "Core/FancyTheme.h"

#include "Dom/JsonObject.h"
#include "FancyDetailsCoreModule.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace FancyThemePrivate
{
	const FString ThemeFileSuffix(TEXT(".fancytheme.json"));

	FString ColorToHex(const FLinearColor& Color)
	{
		return Color.ToFColor(true).ToHex();
	}

	bool TryParseColor(const TSharedPtr<FJsonObject>& Obj, const TCHAR* FieldName, FLinearColor& InOutColor)
	{
		if (Obj.IsValid() == false)
		{
			return false;
		}

		FString HexValue;
		if (Obj->TryGetStringField(FieldName, HexValue) == false || HexValue.IsEmpty())
		{
			return false;
		}

		const FColor Parsed = FColor::FromHex(HexValue);
		InOutColor = FLinearColor(Parsed);
		return true;
	}

	/**
	 * 파일에서 테마를 읽고, 파일명 기반 CanonicalThemeName을 정식 ThemeName으로 확정한다.
	 * JSON 내 themeName이 파일명과 다르거나 비어 있어도 메뉴/로드/감지 키가 어긋나지 않게 한다.
	 */
	bool LoadThemeFromFile(
		const FString& FilePath,
		FName CanonicalThemeName,
		FFancyThemeData& OutTheme,
		TArray<FString>* OutWarnings)
	{
		FString JsonContent;
		if (FFileHelper::LoadFileToString(JsonContent, *FilePath) == false)
		{
			const FString Msg = FString::Printf(TEXT("테마 파일 읽기 실패('%s') → 다음 후보로 폴백"), *FilePath);
			if (OutWarnings != nullptr)
			{
				OutWarnings->Add(Msg);
			}
			else
			{
				UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetails] %s"), *Msg);
			}
			return false;
		}

		TSharedPtr<FJsonObject> Root;
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonContent);
		if (FJsonSerializer::Deserialize(Reader, Root) == false || Root.IsValid() == false)
		{
			const FString Msg = FString::Printf(TEXT("테마 JSON 파싱 실패('%s') → 다음 후보로 폴백"), *FilePath);
			if (OutWarnings != nullptr)
			{
				OutWarnings->Add(Msg);
			}
			else
			{
				UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetails] %s"), *Msg);
			}
			return false;
		}

		if (FFancyThemeData::FromJsonString(JsonContent, OutTheme) == false)
		{
			return false;
		}

		FString JsonThemeNameStr;
		const bool bHasJsonThemeName = Root->TryGetStringField(TEXT("themeName"), JsonThemeNameStr) && JsonThemeNameStr.IsEmpty() == false;
		if (bHasJsonThemeName && JsonThemeNameStr.Equals(CanonicalThemeName.ToString(), ESearchCase::IgnoreCase) == false)
		{
			const FString Msg = FString::Printf(
				TEXT("테마 파일명('%s')과 JSON themeName('%s') 불일치('%s') → 파일명 기준으로 확정"),
				*CanonicalThemeName.ToString(),
				*JsonThemeNameStr,
				*FilePath);
			if (OutWarnings != nullptr)
			{
				OutWarnings->Add(Msg);
			}
			else
			{
				UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetails] %s"), *Msg);
			}
		}

		OutTheme.ThemeName = CanonicalThemeName;

		FString JsonDisplayNameStr;
		if (Root->TryGetStringField(TEXT("displayName"), JsonDisplayNameStr) == false || JsonDisplayNameStr.IsEmpty())
		{
			OutTheme.DisplayName = FText::FromName(CanonicalThemeName);
		}

		return true;
	}
}

FString FFancyThemeData::ResolveFontFilePath() const
{
	const FString Trimmed = FontPath.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return FString();
	}

	if (FPaths::FileExists(Trimmed))
	{
		return FPaths::ConvertRelativePathToFull(Trimmed);
	}

	const FString ProjectRelative = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), Trimmed));
	if (FPaths::FileExists(ProjectRelative))
	{
		return ProjectRelative;
	}

	return FString();
}

bool FFancyThemeData::IsLightTheme() const
{
	return ShellBackgroundColor.GetLuminance() > 0.35f;
}

FLinearColor FFancyThemeData::GetTrackBackgroundColor() const
{
	const float Scale = IsLightTheme() ? 0.88f : 0.62f;
	return FLinearColor(
		FMath::Clamp(ShellBackgroundColor.R * Scale, 0.0f, 1.0f),
		FMath::Clamp(ShellBackgroundColor.G * Scale, 0.0f, 1.0f),
		FMath::Clamp(ShellBackgroundColor.B * Scale, 0.0f, 1.0f),
		1.0f);
}

FLinearColor FFancyThemeData::GetElevatedBackgroundColor() const
{
	const float Delta = IsLightTheme() ? 0.08f : 0.035f;
	return FLinearColor(
		FMath::Clamp(PanelBackgroundColor.R + Delta, 0.0f, 1.0f),
		FMath::Clamp(PanelBackgroundColor.G + Delta, 0.0f, 1.0f),
		FMath::Clamp(PanelBackgroundColor.B + Delta, 0.0f, 1.0f),
		1.0f);
}

FLinearColor FFancyThemeData::GetBorderSubtleColor() const
{
	return IsLightTheme()
		? FLinearColor(0.08f, 0.10f, 0.15f, 0.14f)
		: FLinearColor(1.0f, 1.0f, 1.0f, 0.09f);
}

FLinearColor FFancyThemeData::GetBorderStrongColor() const
{
	return IsLightTheme()
		? FLinearColor(0.08f, 0.10f, 0.15f, 0.28f)
		: FLinearColor(1.0f, 1.0f, 1.0f, 0.18f);
}

FLinearColor FFancyThemeData::GetHoverOverlayColor() const
{
	return IsLightTheme()
		? FLinearColor(0.08f, 0.10f, 0.15f, 0.07f)
		: FLinearColor(1.0f, 1.0f, 1.0f, 0.07f);
}

FLinearColor FFancyThemeData::GetSelectionFillColor() const
{
	const float BlendAlpha = IsLightTheme() ? 0.22f : 0.30f;
	return FMath::Lerp(PanelBackgroundColor, SelectedItemColor, BlendAlpha);
}

FLinearColor FFancyThemeData::GetStatusTintColor(const FLinearColor& BadgeColor) const
{
	const float BlendAlpha = IsLightTheme() ? 0.16f : 0.20f;
	FLinearColor Blended = FMath::Lerp(PanelBackgroundColor, BadgeColor, BlendAlpha);
	Blended.A = 1.0f;
	return Blended;
}

FFancyThemeData FFancyThemeData::MakeDefaultDark()
{
	FFancyThemeData Theme;
	Theme.ThemeName = FName(TEXT("DefaultDark"));
	Theme.DisplayName = FText::FromString(TEXT("Default Dark"));
	Theme.ShellBackgroundColor = FLinearColor(0.03f, 0.03f, 0.035f, 1.0f);
	Theme.PanelBackgroundColor = FLinearColor(0.055f, 0.055f, 0.065f, 1.0f);
	Theme.AccentColor = FLinearColor(0.22f, 0.45f, 0.85f, 1.0f);
	Theme.SelectedItemColor = FLinearColor(0.18f, 0.36f, 0.68f, 0.70f);
	Theme.CategoryHeaderTint = FLinearColor(0.22f, 0.45f, 0.85f, 1.0f);
	Theme.TextPrimaryColor = FLinearColor(0.92f, 0.92f, 0.94f, 1.0f);
	Theme.TextMutedColor = FLinearColor(0.62f, 0.64f, 0.68f, 1.0f);
	return Theme;
}

FFancyThemeData FFancyThemeData::MakeMidnightBlue()
{
	FFancyThemeData Theme = MakeDefaultDark();
	Theme.ThemeName = FName(TEXT("MidnightBlue"));
	Theme.DisplayName = FText::FromString(TEXT("Midnight Blue"));
	Theme.ShellBackgroundColor = FLinearColor(0.02f, 0.035f, 0.065f, 1.0f);
	Theme.PanelBackgroundColor = FLinearColor(0.035f, 0.055f, 0.10f, 1.0f);
	Theme.AccentColor = FLinearColor(0.18f, 0.62f, 0.95f, 1.0f);
	Theme.SelectedItemColor = FLinearColor(0.14f, 0.42f, 0.72f, 0.75f);
	Theme.CategoryHeaderTint = FLinearColor(0.18f, 0.62f, 0.95f, 1.0f);
	return Theme;
}

FFancyThemeData FFancyThemeData::MakeWarmCharcoal()
{
	FFancyThemeData Theme = MakeDefaultDark();
	Theme.ThemeName = FName(TEXT("WarmCharcoal"));
	Theme.DisplayName = FText::FromString(TEXT("Warm Charcoal"));
	Theme.ShellBackgroundColor = FLinearColor(0.045f, 0.038f, 0.032f, 1.0f);
	Theme.PanelBackgroundColor = FLinearColor(0.075f, 0.064f, 0.055f, 1.0f);
	Theme.AccentColor = FLinearColor(0.86f, 0.52f, 0.18f, 1.0f);
	Theme.SelectedItemColor = FLinearColor(0.68f, 0.39f, 0.14f, 0.72f);
	Theme.CategoryHeaderTint = FLinearColor(0.86f, 0.52f, 0.18f, 1.0f);
	return Theme;
}

FFancyThemeData FFancyThemeData::MakeLight()
{
	FFancyThemeData Theme = MakeDefaultDark();
	Theme.ThemeName = FName(TEXT("Light"));
	Theme.DisplayName = FText::FromString(TEXT("Light"));
	Theme.ShellBackgroundColor = FLinearColor(0.78f, 0.80f, 0.83f, 1.0f);
	Theme.PanelBackgroundColor = FLinearColor(0.86f, 0.88f, 0.90f, 1.0f);
	Theme.AccentColor = FLinearColor(0.14f, 0.42f, 0.82f, 1.0f);
	Theme.SelectedItemColor = FLinearColor(0.24f, 0.52f, 0.88f, 0.45f);
	Theme.CategoryHeaderTint = FLinearColor(0.14f, 0.42f, 0.82f, 1.0f);
	Theme.TextPrimaryColor = FLinearColor(0.10f, 0.11f, 0.13f, 1.0f);
	Theme.TextMutedColor = FLinearColor(0.35f, 0.37f, 0.41f, 1.0f);
	return Theme;
}

const TArray<FFancyThemeData>& FFancyThemeData::GetBuiltinThemes()
{
	static const TArray<FFancyThemeData> Builtins = {
		MakeDefaultDark(),
		MakeMidnightBlue(),
		MakeWarmCharcoal(),
		MakeLight(),
	};
	return Builtins;
}

FFancyThemeData FFancyThemeData::FindBuiltinOrDefault(FName InThemeName)
{
	for (const FFancyThemeData& Theme : GetBuiltinThemes())
	{
		if (Theme.ThemeName == InThemeName)
		{
			return Theme;
		}
	}
	return MakeDefaultDark();
}

FString FFancyThemeData::GetTeamThemeDirectory()
{
	return FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("FancyDetails"));
}

FString FFancyThemeData::GetLocalOverrideThemeDirectory()
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Config"), TEXT("FancyDetails"));
}

FString FFancyThemeData::GetTeamThemeFilePath(FName InThemeName)
{
	if (InThemeName.IsNone())
	{
		return FString();
	}
	return FPaths::Combine(GetTeamThemeDirectory(), InThemeName.ToString() + TEXT(".fancytheme.json"));
}

FString FFancyThemeData::GetLocalOverrideThemeFilePath(FName InThemeName)
{
	if (InThemeName.IsNone())
	{
		return FString();
	}
	return FPaths::Combine(GetLocalOverrideThemeDirectory(), InThemeName.ToString() + TEXT(".fancytheme.json"));
}

FFancyThemeData FFancyThemeData::LoadThemeOrBuiltin(FName InThemeName, TArray<FString>* OutWarnings)
{
	if (InThemeName.IsNone())
	{
		return MakeDefaultDark();
	}

	const FString CandidatePaths[2] = {
		GetLocalOverrideThemeFilePath(InThemeName),
		GetTeamThemeFilePath(InThemeName),
	};

	for (const FString& FilePath : CandidatePaths)
	{
		if (FilePath.IsEmpty() || FPaths::FileExists(FilePath) == false)
		{
			continue;
		}

		FFancyThemeData ParsedTheme;
		if (FancyThemePrivate::LoadThemeFromFile(FilePath, InThemeName, ParsedTheme, OutWarnings))
		{
			return ParsedTheme;
		}
	}

	for (const FFancyThemeData& Builtin : GetBuiltinThemes())
	{
		if (Builtin.ThemeName == InThemeName)
		{
			return Builtin;
		}
	}

	if (OutWarnings != nullptr)
	{
		OutWarnings->Add(FString::Printf(TEXT("테마 '%s'를 찾지 못해 DefaultDark로 폴백"), *InThemeName.ToString()));
	}
	return MakeDefaultDark();
}

TArray<FFancyThemeData> FFancyThemeData::GetAvailableThemes()
{
	TArray<FFancyThemeData> Result = GetBuiltinThemes();

	auto MergeDirectory = [&Result](const FString& DirectoryPath)
	{
		if (FPaths::DirectoryExists(DirectoryPath) == false)
		{
			return;
		}

		TArray<FString> FoundFiles;
		IFileManager::Get().FindFiles(FoundFiles, *FPaths::Combine(DirectoryPath, TEXT("*.fancytheme.json")), /*Files*/ true, /*Directories*/ false);
		FoundFiles.Sort();

		for (const FString& FileName : FoundFiles)
		{
			if (FileName.EndsWith(FancyThemePrivate::ThemeFileSuffix, ESearchCase::IgnoreCase) == false)
			{
				continue;
			}
			const FString BaseName = FileName.Left(FileName.Len() - FancyThemePrivate::ThemeFileSuffix.Len()).TrimStartAndEnd();
			if (BaseName.IsEmpty())
			{
				continue;
			}

			const FName CanonicalName(*BaseName);
			const FString FullPath = FPaths::Combine(DirectoryPath, FileName);
			FFancyThemeData ParsedTheme;
			if (FancyThemePrivate::LoadThemeFromFile(FullPath, CanonicalName, ParsedTheme, nullptr) == false)
			{
				continue;
			}

			FFancyThemeData* Existing = Result.FindByPredicate([&ParsedTheme](const FFancyThemeData& Candidate)
			{
				return Candidate.ThemeName == ParsedTheme.ThemeName;
			});

			if (Existing != nullptr)
			{
				*Existing = MoveTemp(ParsedTheme);
			}
			else
			{
				Result.Add(MoveTemp(ParsedTheme));
			}
		}
	};

	// 우선순위: 개인 로컬 오버라이드(Saved/) > 팀 공용(Config/) > 내장 프리셋
	MergeDirectory(GetTeamThemeDirectory());
	MergeDirectory(GetLocalOverrideThemeDirectory());
	return Result;
}

bool FFancyThemeData::SaveLocalOverrideTheme(FString* OutSavedPath) const
{
	if (ThemeName.IsNone())
	{
		return false;
	}

	const FString FilePath = GetLocalOverrideThemeFilePath(ThemeName);
	const FString JsonText = ToJsonString();
	if (FFileHelper::SaveStringToFile(JsonText, *FilePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) == false)
	{
		return false;
	}

	if (OutSavedPath != nullptr)
	{
		*OutSavedPath = FilePath;
	}
	return true;
}

bool FFancyThemeData::EqualsPalette(const FFancyThemeData& Other) const
{
	return ThemeName == Other.ThemeName
		&& DisplayName.EqualTo(Other.DisplayName)
		&& ShellBackgroundColor.Equals(Other.ShellBackgroundColor, 0.001f)
		&& PanelBackgroundColor.Equals(Other.PanelBackgroundColor, 0.001f)
		&& AccentColor.Equals(Other.AccentColor, 0.001f)
		&& SelectedItemColor.Equals(Other.SelectedItemColor, 0.001f)
		&& CategoryHeaderTint.Equals(Other.CategoryHeaderTint, 0.001f)
		&& TextPrimaryColor.Equals(Other.TextPrimaryColor, 0.001f)
		&& TextMutedColor.Equals(Other.TextMutedColor, 0.001f)
		&& ValidBadgeColor.Equals(Other.ValidBadgeColor, 0.001f)
		&& WarningBadgeColor.Equals(Other.WarningBadgeColor, 0.001f)
		&& ErrorBadgeColor.Equals(Other.ErrorBadgeColor, 0.001f)
		&& FontPath.Equals(Other.FontPath)
		&& FMath::IsNearlyEqual(FontSizeOffset, Other.FontSizeOffset, 0.01f);
}

FString FFancyThemeData::ToJsonString() const
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schemaVersion"), 1);
	Root->SetStringField(TEXT("themeName"), ThemeName.ToString());
	Root->SetStringField(TEXT("displayName"), DisplayName.ToString());
	if (FontPath.IsEmpty() == false)
	{
		Root->SetStringField(TEXT("fontPath"), FontPath);
	}
	if (FMath::IsNearlyZero(FontSizeOffset) == false)
	{
		Root->SetNumberField(TEXT("fontSizeOffset"), FontSizeOffset);
	}

	TSharedRef<FJsonObject> Colors = MakeShared<FJsonObject>();
	Colors->SetStringField(TEXT("shellBackground"), FancyThemePrivate::ColorToHex(ShellBackgroundColor));
	Colors->SetStringField(TEXT("panelBackground"), FancyThemePrivate::ColorToHex(PanelBackgroundColor));
	Colors->SetStringField(TEXT("accent"), FancyThemePrivate::ColorToHex(AccentColor));
	Colors->SetStringField(TEXT("selectedItem"), FancyThemePrivate::ColorToHex(SelectedItemColor));
	Colors->SetStringField(TEXT("categoryHeaderTint"), FancyThemePrivate::ColorToHex(CategoryHeaderTint));
	Colors->SetStringField(TEXT("textPrimary"), FancyThemePrivate::ColorToHex(TextPrimaryColor));
	Colors->SetStringField(TEXT("textMuted"), FancyThemePrivate::ColorToHex(TextMutedColor));
	Colors->SetStringField(TEXT("validBadge"), FancyThemePrivate::ColorToHex(ValidBadgeColor));
	Colors->SetStringField(TEXT("warningBadge"), FancyThemePrivate::ColorToHex(WarningBadgeColor));
	Colors->SetStringField(TEXT("errorBadge"), FancyThemePrivate::ColorToHex(ErrorBadgeColor));
	Root->SetObjectField(TEXT("colors"), Colors);

	FString Output;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Output);
	FJsonSerializer::Serialize(Root, Writer);
	return Output;
}

bool FFancyThemeData::FromJsonString(const FString& JsonString, FFancyThemeData& OutTheme)
{
	TSharedPtr<FJsonObject> Root;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonString);
	if (FJsonSerializer::Deserialize(Reader, Root) == false || Root.IsValid() == false)
	{
		return false;
	}

	OutTheme = MakeDefaultDark();

	FString NameStr;
	if (Root->TryGetStringField(TEXT("themeName"), NameStr) && NameStr.IsEmpty() == false)
	{
		OutTheme.ThemeName = FName(*NameStr);
	}

	FString DisplayStr;
	if (Root->TryGetStringField(TEXT("displayName"), DisplayStr) && DisplayStr.IsEmpty() == false)
	{
		OutTheme.DisplayName = FText::FromString(DisplayStr);
	}
	else
	{
		OutTheme.DisplayName = FText::FromName(OutTheme.ThemeName);
	}

	FString ParsedFontPath;
	if (Root->TryGetStringField(TEXT("fontPath"), ParsedFontPath))
	{
		OutTheme.FontPath = ParsedFontPath.TrimStartAndEnd();
	}

	double ParsedFontSizeOffset = 0.0;
	if (Root->TryGetNumberField(TEXT("fontSizeOffset"), ParsedFontSizeOffset))
	{
		OutTheme.FontSizeOffset = FMath::Clamp(static_cast<float>(ParsedFontSizeOffset), -2.0f, 6.0f);
	}

	const TSharedPtr<FJsonObject>* ColorsPtr = nullptr;
	if (Root->TryGetObjectField(TEXT("colors"), ColorsPtr) && ColorsPtr != nullptr && ColorsPtr->IsValid())
	{
		const TSharedPtr<FJsonObject>& Colors = *ColorsPtr;
		FancyThemePrivate::TryParseColor(Colors, TEXT("shellBackground"), OutTheme.ShellBackgroundColor);
		FancyThemePrivate::TryParseColor(Colors, TEXT("panelBackground"), OutTheme.PanelBackgroundColor);
		FancyThemePrivate::TryParseColor(Colors, TEXT("accent"), OutTheme.AccentColor);
		FancyThemePrivate::TryParseColor(Colors, TEXT("selectedItem"), OutTheme.SelectedItemColor);
		FancyThemePrivate::TryParseColor(Colors, TEXT("categoryHeaderTint"), OutTheme.CategoryHeaderTint);
		FancyThemePrivate::TryParseColor(Colors, TEXT("textPrimary"), OutTheme.TextPrimaryColor);
		FancyThemePrivate::TryParseColor(Colors, TEXT("textMuted"), OutTheme.TextMutedColor);
		FancyThemePrivate::TryParseColor(Colors, TEXT("validBadge"), OutTheme.ValidBadgeColor);
		FancyThemePrivate::TryParseColor(Colors, TEXT("warningBadge"), OutTheme.WarningBadgeColor);
		FancyThemePrivate::TryParseColor(Colors, TEXT("errorBadge"), OutTheme.ErrorBadgeColor);
	}

	return true;
}
