// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Commandlets/DreamGlyphBakeCommandlet.h"

#include "Core/Components/DreamText.h"
#include "Core/Components/DreamWidget.h"
#include "UObject/UnrealType.h"
#include "Core/DreamUIFontData_DistanceField.h"
#include "Core/DreamUIRichTextCustomStyleData.h"
#include "Core/DreamUIRichTextImageData_BaseObject.h"
#include "Core/Text/DreamGlyphPack.h"
#include "DreamWidgetBlueprint.h"
#include "Internationalization/StringTable.h"
#include "HAL/FileManager.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/StringTableCore.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Text/DreamUISourceFile.h"
#include "UObject/UObjectHash.h"

namespace DreamGlyphBakeLocal
{
	struct FCorpus
	{
		TArray<FDreamGlyphSample> Samples;

		FDreamTextLayoutInput& Add(const FString& Source, const FString& Text)
		{
			FDreamGlyphSample& Sample = Samples.AddDefaulted_GetRef();
			Sample.Source = Source;
			auto& Input = Sample.Layout;
			Input.Content = Text;
			Input.FontSize = 24;
			Input.bAllowLigatures = true;
			Input.bUseKerning = true;
			return Input;
		}

		void Value(const FString& Path, const FDreamUIValue& Literal, bool Rich)
		{
			if (Literal.Kind == EDreamUIValueKind::String && !Literal.Raw.IsEmpty())
			{
				Add(FString::Printf(TEXT("%s:%d"), *Path, Literal.Location.Line), Literal.Raw).bRichText = Rich;
			}
			for (const auto& Child : Literal.Items) Value(Path, Child, Rich);
		}

		void Properties(const FString& Path, const TArray<FDreamUIProperty>& Fields)
		{
			const bool Rich = Fields.ContainsByPredicate([](const FDreamUIProperty& Field)
			{
				return (Field.Name == TEXT("RichText") || Field.Name == TEXT("bRichText")) && Field.Value.Raw.ToBool();
			});
			for (const auto& Field : Fields)
			{
				if (!Field.IsBinding() && !Field.IsEventBinding()) Value(Path, Field.Value, Rich);
			}
		}

		void Node(const FString& Path, const FDreamUINode& Item)
		{
			Properties(Path, Item.Properties);
			for (const auto& Component : Item.Components) Properties(Path, Component.Properties);
			for (const auto& Child : Item.Children) Node(Path, Child);
		}

		bool Dui(const FString& File)
		{
			FString Text;
			FDreamUIAst Ast;
			FDreamUIDiagnosticBag Diagnostics;
			if (!FFileHelper::LoadFileToString(Text, *File)) return false;
			if (!FDreamUISourceFile::ParseDocument(Text, File, Ast, Diagnostics, FDreamUISourceFile::MakeFileImportReader()))
			{
				UE_LOG(LogTemp, Error, TEXT("%s"), *Diagnostics.ToString());
				return false;
			}
			if (Ast.bHasRoot) Node(File, Ast.Root);
			for (const auto& Style : Ast.Styles) Properties(File, Style.Properties);
			for (const auto& Resource : Ast.Resources) Value(File, Resource.Value, false);
			for (const auto& Resource : Ast.ImportedResources) Value(Resource.SourceName, Resource.Value, false);
			return true;
		}

		bool Rows(const FString& File, const FString& Language)
		{
			TArray<FString> Lines;
			if (!FFileHelper::LoadFileToStringArray(Lines, *File)) return false;
			int32 Number = 0;
			for (const FString& Line : Lines)
			{
				++Number;
				if (Line.IsEmpty() || Line.StartsWith(TEXT("#"))) continue;
				TArray<FString> Parts;
				Line.ParseIntoArray(Parts, TEXT("\t"), false);
				if (Parts.Num() != 7) return false;
				if (!Parts[0].Equals(Language, ESearchCase::IgnoreCase) && Parts[0] != TEXT("*")) continue;
				auto& Input = Add(FString::Printf(TEXT("%s:%d:%s"), *File, Number, *Parts[1]), Parts[6].Replace(TEXT("\\n"), TEXT("\n")));
				if (!LexTryParseString(Input.FontSize, *Parts[2]) || !LexTryParseString(Input.Width, *Parts[3]) ||
					!LexTryParseString(Input.Height, *Parts[4]) || Input.FontSize <= 0 || Input.Width < 0 || Input.Height < 0 ||
					!FMath::IsFinite(Input.FontSize) || !FMath::IsFinite(Input.Width) || !FMath::IsFinite(Input.Height)) return false;
				Input.bAutoWrapText = Parts[5].Contains(TEXT("wrap"));
				Input.bRichText = Parts[5].Contains(TEXT("rich"));
				Input.bVerticalText = Parts[5].Contains(TEXT("vertical"));
			}
			return true;
		}

		bool Table(const FString& Asset)
		{
			const auto* TableAsset = LoadObject<UStringTable>(nullptr, *Asset);
			if (!TableAsset) return false;
			TableAsset->GetStringTable()->EnumerateSourceStrings([&](const FTextKey& Key, const FString&)
			{
				Add(Asset + TEXT("/") + Key.ToString(), FText::FromStringTable(TableAsset->GetStringTableId(), Key).ToString());
				return true;
			});
			return true;
		}

		// Controls can keep their labels on the template until they construct a visual at runtime.
		void StaticTextFields(UObject* Object)
		{
			if (!Object || !Object->IsA<UDreamWidget>()) return;
			for (TFieldIterator<FTextProperty> Field(Object->GetClass()); Field; ++Field)
			{
				if (Field->HasAnyPropertyFlags(CPF_Transient | CPF_Deprecated | CPF_EditorOnly)) continue;
				const FText& Value = Field->GetPropertyValue_InContainer(Object);
				if (!Value.IsEmpty()) Add(Object->GetPathName() + TEXT(".") + Field->GetName(), Value.ToString());
			}
		}

		bool Blueprint(const FString& Asset)
		{
			auto* Widget = LoadObject<UDreamWidgetBlueprint>(nullptr, *Asset);
			if (!Widget) return false;
			if (Widget->GeneratedClass) StaticTextFields(Widget->GeneratedClass->GetDefaultObject());
			ForEachObjectWithOuter(Widget, [&](UObject* Object)
			{
				StaticTextFields(Object);
				if (const auto* Text = Cast<UDreamText>(Object))
				{
					if (Text->GetText().IsEmpty()) return;
					auto& Input = Add(Text->GetPathName(), Text->GetText().ToString());
					Input.FontSize = Text->GetFontSize();
					Input.FontStyle = Text->GetFontStyle();
					Input.bUseKerning = Text->GetUseKerning();
					Input.bAllowLigatures = Text->GetLigatures();
					Input.bRichText = Text->GetRichText();
					Input.bVerticalText = Text->GetVerticalText();
					Input.RubyReadings = Text->GetRubyReadings();
					Input.RichTextFilterFlags = Text->GetRichTextTagFilterFlags();
					Input.RichTextCustomStyleData = Text->GetRichTextCustomStyleData();
					Input.RichTextImageData = Text->GetRichTextImageData();
					Input.Language = Text->GetLanguage();
				}
			}, EGetObjectsFlags::IncludeNestedObjects);
			return true;
		}
	};
}

UDreamGlyphBakeCommandlet::UDreamGlyphBakeCommandlet()
{
	IsClient = IsServer = false;
	IsEditor = LogToConsole = true;
}

int32 UDreamGlyphBakeCommandlet::Main(const FString& Params)
{
	using namespace DreamGlyphBakeLocal;
	FString Destination, FontPath;
	int32 Limit = 0;
	FParse::Value(*Params, TEXT("Font="), FontPath);
	FParse::Value(*Params, TEXT("Limit="), Limit);
	if (!FParse::Value(*Params, TEXT("Out="), Destination) || Limit < 0 || !Destination.EndsWith(TEXT(".dgp")))
	{
		UE_LOG(LogTemp, Error, TEXT("Specify -Out=.../language.dgp and an optional non-negative -Limit=N."));
		return 1;
	}
	const FString Language = FInternationalization::Get().GetCurrentLanguage()->GetName();
	FCorpus Corpus;
	for (const TCHAR* Option : {TEXT("Dui="), TEXT("Rows="), TEXT("Table="), TEXT("Blueprint=")})
	{
		FString Argument;
		if (!FParse::Value(*Params, Option, Argument, false)) continue;
		TArray<FString> Paths;
		Argument.ParseIntoArray(Paths, TEXT(","), true);
		for (const FString& Path : Paths)
		{
			bool Success = false;
			if (FCString::Strcmp(Option, TEXT("Dui=")) == 0)
			{
				if (FPaths::DirectoryExists(Path))
				{
					TArray<FString> Files;
					IFileManager::Get().FindFilesRecursive(Files, *Path, TEXT("*.dui"), true, false);
					Files.Sort();
					Success = !Files.IsEmpty();
					for (const auto& File : Files) Success &= Corpus.Dui(File);
				}
				else Success = Corpus.Dui(Path);
			}
			else if (FCString::Strcmp(Option, TEXT("Rows=")) == 0) Success = Corpus.Rows(Path, Language);
			else if (FCString::Strcmp(Option, TEXT("Table=")) == 0) Success = Corpus.Table(Path);
			else Success = Corpus.Blueprint(Path);
			if (!Success)
			{
				UE_LOG(LogTemp, Error, TEXT("Cannot collect %s%s"), Option, *Path);
				return 1;
			}
		}
	}
	auto* Font = FontPath.IsEmpty() ? Cast<UDreamUIFontData_DistanceField>(UDreamUIFontData_BaseObject::GetDefaultFont())
		: LoadObject<UDreamUIFontData_DistanceField>(nullptr, *FontPath);
	TArray<uint8> Bytes;
	TArray<FDreamGlyphSurvey> Survey;
	int32 Count;
	if (!FDreamGlyphPack::Bake(Font, Language, Corpus.Samples, Limit, Bytes, Survey, Count))
	{
		UE_LOG(LogTemp, Error, TEXT("Glyph bake failed for %s. Check the corpus, MTSDF family and pack size."), *Language);
		return 1;
	}
	FString Report = TEXT("language\tsource\tlines\twidth\theight\toverflow\tmissing\n");
	int32 Issues = 0;
	for (const auto& Row : Survey)
	{
		Report += FString::Printf(TEXT("%s\t%s\t%d\t%.2f\t%.2f\t%d\t"), *Language, *Row.Source, Row.Lines, Row.Width, Row.Height, Row.bOverflow ? 1 : 0);
		for (uint32 Code : Row.Missing) Report += FString::Printf(TEXT("U+%04X "), Code);
		Report += TEXT("\n");
		if (Row.bOverflow || !Row.Missing.IsEmpty()) ++Issues;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Destination), true);
	if (!FFileHelper::SaveStringToFile(Report, *(Destination + TEXT(".tsv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) return 1;
	UE_LOG(LogTemp, Display, TEXT("%s: %d rows, %d issues, %d fields (%d bytes)"), *Language, Survey.Num(), Issues, Count, Bytes.Num());
	if (Issues && FParse::Param(*Params, TEXT("Strict"))) return 2;
	return FFileHelper::SaveArrayToFile(Bytes, *Destination) ? 0 : 1;
}
