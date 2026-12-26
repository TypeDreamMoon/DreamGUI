// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR && WITH_FREETYPE

#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Core/DreamUIFontData_DistanceField.h"
#include "Core/Text/DreamGlyphPack.h"
#include "Text/DreamUISourceFile.h"

namespace DreamGlyphPackTests
{
	UDreamUIFontData_DistanceField* Face(const TCHAR* File)
	{
		auto* Font = NewObject<UDreamUIFontData_DistanceField>();
		Font->SetFontFilePath(FPaths::Combine(FPaths::EngineContentDir(), TEXT("Slate/Fonts"), File), false);
		Font->InitFont();
		return Font;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamGlyphPackRoundTrip,
	"DreamGUI.Text.GlyphPack.InstallsFrequentFieldsOnceAndLeavesDynamicFallbackIntact",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamGlyphPackRoundTrip::RunTest(const FString&)
{
	using namespace DreamGlyphPackTests;
	auto* Source = Face(TEXT("Roboto-Regular.ttf"));
	auto* Target = Face(TEXT("Roboto-Regular.ttf"));
	FDreamGlyphSample Sample;
	Sample.Layout.Content = TEXT("WAW");
	Sample.Layout.FontSize = 32;
	Sample.Layout.Width = 8;
	Sample.Layout.Height = 8;
	TArray<uint8> Bytes;
	TArray<FDreamGlyphSurvey> Survey;
	int32 Count = 0;
	if (!TestTrue(TEXT("bake"), FDreamGlyphPack::Bake(Source, TEXT("en"), {Sample}, 1, Bytes, Survey, Count))) return false;
	TestEqual(TEXT("one popular field"), Count, 1);
	TestTrue(TEXT("narrow line overflows"), Survey.Num() == 1 && Survey[0].bOverflow && Survey[0].Missing.IsEmpty());
	TestFalse(TEXT("language mismatch"), FDreamGlyphPack::Install(Target, TEXT("ja"), Bytes, Count));
	TestFalse(TEXT("wrong font"), FDreamGlyphPack::Install(Face(TEXT("DroidSansFallback.ttf")), TEXT("en"), Bytes, Count));
	if (Bytes.Num() < 25) return false;
	Bytes[20] ^= 1;
	TestFalse(TEXT("damaged entry"), FDreamGlyphPack::Install(Target, TEXT("en"), Bytes, Count));
	Bytes[20] ^= 1;
	if (!TestTrue(TEXT("install"), FDreamGlyphPack::Install(Target, TEXT("en"), Bytes, Count))) return false;
	TestEqual(TEXT("one insert"), Count, 1);
	TestTrue(TEXT("repeat install"), FDreamGlyphPack::Install(Target, TEXT("en"), Bytes, Count));
	TestEqual(TEXT("deduplicated"), Count, 0);
	TestEqual(TEXT("prebaked at any size"), UDreamGlyphLibrary::WarmText(Target, TEXT("W"), TEXT("en"), 55), 0);
	TestTrue(TEXT("other field requested dynamically"), UDreamGlyphLibrary::WarmText(Target, TEXT("A"), TEXT("en")) > 0);
	Target->WaitForAsyncGlyphs();
	FDreamUIFontMemoryInfo Info;
	Target->GetMemoryInfo(Info);
	TestTrue(TEXT("hit and insert counters"), Info.BakedGlyphs == 1 && Info.FieldHits > 0 && Info.FieldGlyphs >= 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamGlyphPackCultureSurvey,
	"DreamGUI.Text.GlyphPack.SurveysFallbackFacesAndWrappedJapanese",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamGlyphPackCultureSurvey::RunTest(const FString&)
{
	using namespace DreamGlyphPackTests;
	auto* Font = Face(TEXT("Roboto-Regular.ttf"));
	Font->SetFallbackFonts({Face(TEXT("DroidSansFallback.ttf"))});
	FDreamGlyphSample Sample;
	Sample.Layout.Content = TEXT("日本語日本語");
	Sample.Layout.bAutoWrapText = true;
	Sample.Layout.FontSize = 20;
	Sample.Layout.Width = 45;
	Sample.Layout.Height = 200;
	TArray<uint8> Bytes;
	TArray<FDreamGlyphSurvey> Survey;
	int32 Count;
	if (!TestTrue(TEXT("Japanese survey"), FDreamGlyphPack::Bake(Font, TEXT("ja"), {Sample}, 0, Bytes, Survey, Count))) return false;
	TestTrue(TEXT("wraps and fits"), Survey.Num() == 1 && Survey[0].Lines > 1 && !Survey[0].bOverflow && Survey[0].Missing.IsEmpty());
	TestEqual(TEXT("three distinct fields"), Count, 3);
	TestTrue(TEXT("installs fallback fields"), FDreamGlyphPack::Install(Font, TEXT("ja"), Bytes, Count));
	TestEqual(TEXT("fallback is warm"), UDreamGlyphLibrary::WarmText(Font, TEXT("日本語"), TEXT("ja")), 0);

	auto* LatinOnly = Face(TEXT("Roboto-Regular.ttf"));
	// The shape cache and the one-time resolver warning are not the audit.
	// The per-row survey must retain the missing codepoint on every bake.
	Sample.Source = TEXT("Label.Japanese");
	Sample.Layout.Content = TEXT("日日");
	if (!TestTrue(TEXT("missing glyph survey"), FDreamGlyphPack::Bake(LatinOnly, TEXT("ja"), {Sample}, 0, Bytes, Survey, Count))) return false;
	TestTrue(TEXT("missing once, no missing-glyph box baked"), Count == 0 && Survey.Num() == 1 &&
		Survey[0].Missing.Num() == 1 && Survey[0].Missing[0] == 0x65E5u);
	TestTrue(TEXT("no .notdef cells installed"), FDreamGlyphPack::Install(LatinOnly, TEXT("ja"), Bytes, Count) && Count == 0);
	FDreamGlyphSample Caption = Sample;
	Caption.Source = TEXT("Caption.Japanese");
	Caption.Layout.Content = TEXT("A日");
	if (!TestTrue(TEXT("repeated audit"), FDreamGlyphPack::Bake(LatinOnly, TEXT("ja"), {Sample, Caption}, 0, Bytes, Survey, Count))) return false;
	TestTrue(TEXT("each label reports the missing codepoint and only the Latin glyph is baked"),
		Count == 1 && Survey.Num() == 2 && Survey[0].Source == Sample.Source && Survey[1].Source == Caption.Source &&
		Survey[0].Missing == TArray<uint32>{0x65E5u} && Survey[1].Missing == Survey[0].Missing);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamGlyphPackLibraryCorpus,
	"DreamGUI.Text.GlyphPack.ScansLibrariesWithoutAcceptingRootlessClasses",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamGlyphPackLibraryCorpus::RunTest(const FString&)
{
	FDreamUIAst Ast;
	FDreamUIDiagnosticBag Diagnostics;
	const FString Styles = TEXT("style Hint { Text = \"Boarding\" }\n");
	TestTrue(TEXT("A resource file needs no hierarchy for a glyph survey"),
		FDreamUISourceFile::ParseDocument(Styles, TEXT("Theme.dui"), Ast, Diagnostics, nullptr));
	TestTrue(TEXT("The library keeps its style and text"),
		!Ast.bHasRoot && Ast.Styles.Num() == 1 && Ast.Styles[0].Properties.Num() == 1 &&
		Ast.Styles[0].Properties[0].Value.Raw == TEXT("Boarding"));
	TestFalse(TEXT("A class with styles alone is still an error"),
		FDreamUISourceFile::ParseDocument(TEXT("class /Game/UI/WBP_Invalid\n") + Styles, TEXT("Invalid.dui"), Ast, Diagnostics, nullptr));
	TestTrue(TEXT("Class diagnostic"), Diagnostics.NumErrors() == 1 &&
		Diagnostics.Diagnostics.Last().Code == EDreamUIDiagnosticCode::MalformedRoot);
	Diagnostics.Reset();
	TestFalse(TEXT("The normal widget compiler still requires a hierarchy"),
		FDreamUISourceFile::Parse(Styles, TEXT("Theme.dui"), Ast, Diagnostics));
	return true;
}

#endif
