#include "Core/FancyTheme.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace FancyThemePrivate
{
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

		FString JsonContent;
		if (FFileHelper::LoadFileToString(JsonContent, *FilePath) == false)
		{
			if (OutWarnings != nullptr)
			{
				OutWarnings->Add(FString::Printf(TEXT("테마 파일 읽기 실패('%s') → 다음 후보로 폴백"), *FilePath));
			}
			continue;
		}

		FFancyThemeData ParsedTheme;
		if (FromJsonString(JsonContent, ParsedTheme))
		{
			return ParsedTheme;
		}

		if (OutWarnings != nullptr)
		{
			OutWarnings->Add(FString::Printf(TEXT("테마 JSON 파싱 실패('%s') → 다음 후보로 폴백"), *FilePath));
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
			const FString FullPath = FPaths::Combine(DirectoryPath, FileName);
			FString JsonContent;
			if (FFileHelper::LoadFileToString(JsonContent, *FullPath) == false)
			{
				continue;
			}

			FFancyThemeData ParsedTheme;
			if (FromJsonString(JsonContent, ParsedTheme) == false)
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

FString FFancyThemeData::ToJsonString() const
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schemaVersion"), 1);
	Root->SetStringField(TEXT("themeName"), ThemeName.ToString());
	Root->SetStringField(TEXT("displayName"), DisplayName.ToString());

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
