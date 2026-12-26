// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "CoreMinimal.h"
#include "Controls/DreamUIStyleSheet.h"
#include "Core/DreamGUISettings.h"
#include "HAL/FileManager.h"
#include "Misc/ScopeExit.h"
#include "Core/DreamWidgetPropertyBinding.h"
#include "Core/DreamWidgetTree.h"
#include "Import/DreamFigmaMapper.h"
#include "Import/DreamPsdImporter.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Text/DreamUIAst.h"
#include "Text/DreamUIDiagnostics.h"
#include "Text/DreamUISourceFile.h"
#include "Text/DreamUITextBuilder.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamFigmaSelectionTest,
	"DreamGUI.Psd.Figma.SelectionBuildsWithEditableVisualsLayoutVariablesAndPrototypeLinks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamFigmaSelectionTest::RunTest(const FString& Parameters)
{
	const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamGUI"));
	if (!TestTrue(TEXT("DreamGUI installed"), Plugin.IsValid())) { return false; }
	FDreamPsdImportRequest Request;
	Request.SourceFile = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Tools/Figma/Board.figma.json"));
	Request.AssetFolder = TEXT("/Temp/DreamGUITests/Figma");
	Request.DuiFile = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), FGuid::NewGuid().ToString() + TEXT(".dui"));
	Request.bDryRun = true;
	FDreamPsdImportReport Report;
	const bool bOK = DreamPsdImporter::Import(Request, Report);
	if (!TestTrue(Report.ToString(), bOK)) { return false; }
	TestFalse(TEXT("dry run writes no source"), FPaths::FileExists(Request.DuiFile));
	TestFalse(TEXT("dry run writes no manifest"), FPaths::FileExists(FDreamPsdImportManifest::PathFor(Request.DuiFile)));
	if (!TestEqual(TEXT("one extracted PNG"), Report.Map.Textures.Num(), 1)) { return false; }
	const FDreamPsdImage& Pixels = Report.Map.Textures[0].Image;
	TestTrue(TEXT("decoded alpha and dimensions"), Pixels.Width == 2 && Pixels.Height == 2 && Pixels.At(0, 0).A == 255 && Pixels.At(1, 0).A == 0);
	const FString& Text = Report.DuiText;
	TestTrue(TEXT("native visuals"), Text.Contains(TEXT("linear-gradient(90deg")) && Text.Contains(TEXT("+ DreamLayerStyle"))
		&& Text.Contains(TEXT("Text Title_psd")) && Text.Contains(TEXT("FontSize = 18")));
	TestTrue(TEXT("flow and anchored placement"), Text.Contains(TEXT("VerticalBox Flow_psd")) && Text.Contains(TEXT("@slot HorizontalAlignment = Fill"))
		&& Text.Contains(TEXT("AnchorData.AnchoredPosition = (-60, 50)")));
	FDreamUIAst Ast;
	FDreamUIDiagnosticBag Diagnostics;
	if (!FDreamUISourceFile::Parse(Text, Request.DuiFile, Ast, Diagnostics))
	{
		AddError(Diagnostics.ToString() + TEXT("\n") + Text);
		return false;
	}
	TestEqual(TEXT("variable resources"), Ast.Resources.Num(), 2);
	TestEqual(TEXT("text style"), Ast.Styles.Num(), 1);
	TestEqual(TEXT("instance and screen groups"), Ast.VisualGroups.Num(), 2);
	for (const auto& Group : Ast.VisualGroups)
	{
		TestEqual(TEXT("two destinations"), Group.States.Num(), 2);
		TestEqual(TEXT("click in each direction"), Group.Triggers.Num(), 2);
	}
	DreamPsdImporter::MakeTextures(Report.Map.Textures, false, Report.Messages);
	TArray<FDreamWidgetPropertyBinding> Bindings;
	TStrongObjectPtr<UDreamWidgetTree> Tree(FDreamUITextBuilder::Build(Ast, GetTransientPackage(), Diagnostics, Bindings));
	TestTrue(Diagnostics.ToString(), Tree.IsValid() && !Diagnostics.HasErrors());

	FDreamPsdImportManifest Last = FDreamPsdImportManifest::FromTree(Report.Map.Root);
	FString Merged;
	FDreamPsdMergeReport Preview;
	TestTrue(TEXT("reimport parses"), DreamPsdDuiMerge::Merge(Text, &Last, Report.Map.Root, Merged, Preview, EDreamDesignMergePolicy::KeepLocal));
	TestEqual(TEXT("unchanged export preserves source bytes"), Merged, Text);
	TestEqual(TEXT("no false conflict"), Preview.Conflicts.Num(), 0);

	// Styles are resolved on every intermediate parse. The old style must outlive its last reference.
	FString Source;
	if (!TestTrue(TEXT("fixture readable"), FFileHelper::LoadFileToString(Source, *Request.SourceFile))) { return false; }
	Source.ReplaceInline(TEXT("Heading"), TEXT("Subtitle"));
	FDreamPsdMapOptions Options;
	Options.TextureFolder = TEXT("/Temp/DreamGUITests/Figma/Board");
	FDreamPsdMapResult Revision;
	if (!TestTrue(TEXT("new text style maps"), DreamFigmaMapper::Map(Source, Options, Revision))) { return false; }
	FDreamPsdMergeReport Rename;
	TestTrue(TEXT("style rename updates the clause and retires the old definition"),
		DreamPsdDuiMerge::Merge(Text, &Last, Revision.Root, Merged, Rename, EDreamDesignMergePolicy::KeepLocal)
		&& Merged.Contains(TEXT(" : Fig_Subtitle_")) && !Merged.Contains(TEXT("Fig_Heading_")));
	Last = FDreamPsdImportManifest::FromTree(Revision.Root);
	if (!Revision.Root.Children.IsValidIndex(0) || !Revision.Root.Children[0].Children.IsValidIndex(0)) { return false; }
	auto& Stack = Revision.Root.Children[0].Children[0];
	if (!TestTrue(TEXT("first flow child is the styled title"), !Stack.Children.IsEmpty() && !Stack.Children[0].StyleName.IsEmpty())) { return false; }
	Revision.Root.Declarations.Remove(Stack.Children[0].StyleName);
	Stack.Children.RemoveAt(0);
	FDreamPsdMergeReport Remove;
	const FString Renamed = Merged;
	TestTrue(TEXT("removed text and its unreferenced style disappear together"),
		DreamPsdDuiMerge::Merge(Renamed, &Last, Revision.Root, Merged, Remove, EDreamDesignMergePolicy::KeepLocal)
		&& !Merged.Contains(TEXT("Text Title_psd")) && !Merged.Contains(TEXT("Fig_Subtitle_")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamFigmaRejectTest,
	"DreamGUI.Psd.Figma.InvalidSelectionAndMissingImagesFailBeforeAssetCreation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamFigmaRejectTest::RunTest(const FString& Parameters)
{
	FDreamPsdMapOptions Options;
	FDreamPsdMapResult Map;
	const FString Header = TEXT("{\"format\":\"DreamGUI.Figma/1\",\"frames\":[");
	const FString Frame = TEXT("{\"id\":\"0:1\",\"type\":\"FRAME\",\"width\":50,\"height\":100}");
	TestFalse(TEXT("reject unrelated JSON"), DreamFigmaMapper::Map(TEXT("{}"), Options, Map));
	TestFalse(TEXT("reject duplicate IDs"), DreamFigmaMapper::Map(Header + Frame + TEXT(",") + Frame + TEXT("]}"), Options, Map));
	TestFalse(TEXT("reject missing PNG"), DreamFigmaMapper::Map(Header + Frame.LeftChop(1) + TEXT(",\"image\":\"0:1\"}]}"), Options, Map));
	TestTrue(TEXT("failure is reported"), Map.Messages.HasErrors());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamFigmaControlSheetTest,
	"DreamGUI.Psd.Figma.OptionalStyleSheetPreservesExistingAssetsAndInheritsMissingFields",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamFigmaControlSheetTest::RunTest(const FString& Parameters)
{
	const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamGUI"));
	if (!TestTrue(TEXT("DreamGUI installed"), Plugin.IsValid())) { return false; }
	const FString Stamp = FGuid::NewGuid().ToString();
	FDreamPsdImportRequest Request;
	Request.SourceFile = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Tools/Figma/Board.figma.json"));
	Request.AssetFolder = TEXT("/Temp/DreamGUITests/Figma_") + Stamp;
	Request.DuiFile = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), Stamp + TEXT(".dui"));
	Request.bSave = false;
	Request.bCreateBlueprint = false;
	const FString SheetPath = Request.AssetFolder + TEXT("/SS_Board.SS_Board");
	const auto DefaultBefore = UDreamGUISettings::Get()->DefaultStyleSheet.ToSoftObjectPath();
	ON_SCOPE_EXIT
	{
		IFileManager::Get().Delete(*Request.DuiFile);
		IFileManager::Get().Delete(*FDreamPsdImportManifest::PathFor(Request.DuiFile));
	};

	FDreamPsdImportReport Report;
	if (!TestTrue(TEXT("regular import"), DreamPsdImporter::Import(Request, Report))) { AddError(Report.ToString()); return false; }
	TestNull(TEXT("opt-in only"), FindObject<UDreamUIStyleSheet>(nullptr, *SheetPath));
	const FString OriginalSource = Report.DuiText;
	Request.bDryRun = true;
	Request.bExportStyleSheet = true;
	TestTrue(TEXT("preview lists semantic names"), DreamPsdImporter::Import(Request, Report)
		&& Report.ToString().Contains(TEXT("Mode_State_On")) && Report.ToString().Contains(TEXT("Heading")));
	TestNull(TEXT("dry run never creates a sheet"), FindObject<UDreamUIStyleSheet>(nullptr, *SheetPath));
	Request.bDryRun = false;
	if (!TestTrue(TEXT("actual import"), DreamPsdImporter::Import(Request, Report))) { AddError(Report.ToString()); return false; }
	TestEqual(TEXT("sheet export leaves inline styles intact"), Report.DuiText, OriginalSource);
	auto* Sheet = FindObject<UDreamUIStyleSheet>(nullptr, *SheetPath);
	if (!TestNotNull(TEXT("standalone UDreamUIStyleSheet"), Sheet)) { return false; }
	const auto* Button = Sheet->ButtonVariants.Find(TEXT("Continue"));
	const auto* Title = Sheet->RichTextVariants.Find(TEXT("Heading"));
	const auto* Ink = Sheet->BorderVariants.Find(TEXT("Ink"));
	TestTrue(TEXT("separate instance variants"), Sheet->ButtonVariants.Contains(TEXT("Mode_State_Off"))
		&& Sheet->ButtonVariants.Contains(TEXT("Mode_State_On")));
	TestTrue(TEXT("solid colour token"), Ink && Ink->bOverride_Background && Ink->Background == FColor::White && !Ink->bOverride_Padding);
	TestTrue(TEXT("mapped text fields only"), Title && Title->bOverride_TextColor && Title->TextColor == FColor::White
		&& Title->bOverride_FontSize && Title->FontSize == 18 && !Title->bOverride_Font && !Title->bOverride_TextStyle);
	TestTrue(TEXT("mapped button fields only"), Button && Button->bOverride_Normal && Button->Normal.B == 204
		&& Button->bOverride_Height && Button->Height == 44 && Button->bOverride_CornerRadius && Button->CornerRadius == 8
		&& !Button->bOverride_Hovered && !Button->bOverride_Pressed && !Button->bOverride_ContentPadding);
	Sheet->Button.Hovered = FColor::Magenta;
	TestTrue(TEXT("unspecified state inherits the family default"), Sheet->ButtonStyle(TEXT("Continue")).Hovered == FColor::Magenta);
	Sheet->ButtonVariants.Reset();
	TestTrue(TEXT("reimport reports existing asset"), DreamPsdImporter::Import(Request, Report)
		&& Report.ToString().Contains(TEXT("Preserved existing")));
	TestTrue(TEXT("local edits survive"), Sheet->ButtonVariants.IsEmpty() && Sheet->Button.Hovered == FColor::Magenta);
	TestTrue(TEXT("default sheet unchanged"), UDreamGUISettings::Get()->DefaultStyleSheet.ToSoftObjectPath() == DefaultBefore);
	return true;
}

#endif
