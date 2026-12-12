// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "DreamOnDiskFixture.h"
#include "DreamWidgetBlueprint.h"
#include "Core/DreamTextUserWidget.h"
#include "Core/DreamWidgetGeneratedClass.h"
#include "Core/DreamWidgetTree.h"
#include "Core/Components/DreamWidget.h"

#include "HAL/FileManager.h"
#include "Kismet2/CompilerResultsLog.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"

/*
 * The compile that runs as a .dui-backed Blueprint loads.
 *
 * The engine compiles a loading Blueprint from inside its package's export creation. Building the tree there resolved
 * every texture and data asset the file names with a synchronous load -- in a cook, a recursive sync load and a
 * partially loaded package for each -- and rebuilt every .dui on every load. So a load whose files have not changed
 * since the saved tree was built keeps that tree; a changed file, or a compile somebody asks for, builds.
 */

namespace DreamUITextLoadTestLocal
{
	/** A .dui in Saved/, gone again when the test returns. */
	struct FScopedDuiFile
	{
		explicit FScopedDuiFile(const TCHAR* InFileName)
		{
			FilePath = FPaths::ConvertRelativePathToFull(
				FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamGUITests"), InFileName));
			FPaths::NormalizeFilename(FilePath);
		}

		~FScopedDuiFile()
		{
			IFileManager::Get().Delete(*FilePath, /*RequireExists*/false, /*EvenReadOnly*/true, /*Quiet*/true);
		}

		FScopedDuiFile(const FScopedDuiFile&) = delete;
		FScopedDuiFile& operator=(const FScopedDuiFile&) = delete;

		bool Write(const TArray<FString>& InLines) const
		{
			return FFileHelper::SaveStringToFile(FString::Join(InLines, TEXT("\n")), *FilePath);
		}

		FString FilePath;
	};

	UDreamWidget* FindWidget(const UDreamWidgetTree* InTree, const TCHAR* InDisplayName)
	{
		UDreamWidget* Found = nullptr;
		if (IsValid(InTree))
		{
			InTree->ForEachWidget([&Found, InDisplayName](UDreamWidget* Widget)
			{
				if (Found == nullptr && Widget->GetDisplayName() == InDisplayName)
				{
					Found = Widget;
				}
			});
		}
		return Found;
	}

	FString JoinMessages(const FCompilerResultsLog& InResults)
	{
		FString All;
		for (const TSharedRef<FTokenizedMessage>& Message : InResults.Messages)
		{
			All += Message->ToText().ToString() + TEXT(" | ");
		}
		return All;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamUITextLoadKeepsSavedTreeTest,
	"DreamGUI.WidgetBlueprint.ALoadKeepsTheSavedTreeWhileItsDuiIsUnchangedAndBuildsWhenItChanges",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamUITextLoadKeepsSavedTreeTest::RunTest(const FString& Parameters)
{
	using namespace DreamUITextLoadTestLocal;

	FScopedDuiFile Source(TEXT("LoadKeepsSavedTree.dui"));
	if (!TestTrue(TEXT("the fixture wrote a .dui"), Source.Write({
		TEXT("Widget Root {"),
		TEXT("    Widget Child { }"),
		TEXT("}")
	})))
	{
		return false;
	}

	const FString AssetName = TEXT("BP_LoadKeepsSavedTree");
	DreamOnDiskFixture::FScopedOnDiskPackage Disk(*AssetName);
	UDreamWidgetBlueprint* Blueprint = Cast<UDreamWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(
		UDreamTextUserWidget::StaticClass(), Disk.Package, FName(*AssetName), BPTYPE_Normal,
		UDreamWidgetBlueprint::StaticClass(), UDreamWidgetGeneratedClass::StaticClass()));
	if (!TestNotNull(TEXT("the Blueprint was created"), Blueprint)) return false;
	UDreamTextUserWidget* Defaults = Cast<UDreamTextUserWidget>(Blueprint->GeneratedClass->GetDefaultObject());
	if (!TestNotNull(TEXT("it has class defaults to name the file on"), Defaults)) return false;
	Defaults->SourceFile.FilePath = Source.FilePath;

	FCompilerResultsLog Results;
	FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
	if (!TestEqual(TEXT("the file compiles without a message"), Results.NumErrors + Results.NumWarnings, 0))
	{
		AddInfo(FString::Printf(TEXT("the compile said: %s"), *JoinMessages(Results)));
		return false;
	}
	const FString Fingerprint = Blueprint->TextSourceFingerprint;
	TestFalse(TEXT("a build that said nothing records what it was built from"), Fingerprint.IsEmpty());

	// A name in the SAVED tree that the file does not say is what tells a kept tree from a built one.
	UDreamWidget* SavedChild = FindWidget(Blueprint->WidgetTree, TEXT("Child"));
	if (!TestNotNull(TEXT("the file's child is in the tree"), SavedChild)) return false;
	SavedChild->SetDisplayName(TEXT("KeptChild"));

	FString Error;
	if (!TestTrue(TEXT("the asset saved"), Disk.Save(Blueprint, Error))) { AddInfo(Error); return false; }
	UDreamWidgetBlueprint* Loaded = Cast<UDreamWidgetBlueprint>(Disk.Reload(Error));
	if (!TestNotNull(TEXT("the asset reloaded"), Loaded)) { AddInfo(Error); return false; }
	TestTrue(TEXT("the reloaded asset is a different object"), Loaded != Blueprint);
	TestEqual(TEXT("and carries the fingerprint it was saved with"), Loaded->TextSourceFingerprint, Fingerprint);
	TestNotNull(TEXT("the load kept the saved tree: the widget has the name the tree was saved with"),
		FindWidget(Loaded->WidgetTree, TEXT("KeptChild")));
	TestNull(TEXT("rather than the name the file gives it"), FindWidget(Loaded->WidgetTree, TEXT("Child")));
	if (UDreamWidgetGeneratedClass* LoadedClass = Cast<UDreamWidgetGeneratedClass>(Loaded->GeneratedClass))
	{
		TestNotNull(TEXT("and the class's variables follow the kept tree"), LoadedClass->FindPropertyByName(FName(TEXT("KeptChild"))));
	}
	else
	{
		AddError(TEXT("the loaded asset did not compile into a DreamGUI class"));
	}

	// A compile somebody asks for always reads the file.
	FCompilerResultsLog Recompiled;
	FKismetEditorUtilities::CompileBlueprint(Loaded, EBlueprintCompileOptions::SkipGarbageCollection, &Recompiled);
	UDreamWidget* RebuiltChild = FindWidget(Loaded->WidgetTree, TEXT("Child"));
	TestNotNull(TEXT("an asked-for compile builds from the file"), RebuiltChild);
	TestEqual(TEXT("and records the same fingerprint for the same files"), Loaded->TextSourceFingerprint, Fingerprint);
	if (RebuiltChild == nullptr) return false;

	// A file that changed after the tree was saved is built on the next load.
	RebuiltChild->SetDisplayName(TEXT("KeptChild"));
	if (!TestTrue(TEXT("the asset saved again"), Disk.Save(Loaded, Error))) { AddInfo(Error); return false; }
	if (!TestTrue(TEXT("the file changed"), Source.Write({
		TEXT("Widget Root {"),
		TEXT("    Widget Child { }"),
		TEXT("    Widget Added { }"),
		TEXT("}")
	})))
	{
		return false;
	}
	UDreamWidgetBlueprint* Changed = Cast<UDreamWidgetBlueprint>(Disk.Reload(Error));
	if (!TestNotNull(TEXT("the asset reloaded again"), Changed)) { AddInfo(Error); return false; }
	TestNotNull(TEXT("the load built the changed file"), FindWidget(Changed->WidgetTree, TEXT("Added")));
	TestNotNull(TEXT("all of it"), FindWidget(Changed->WidgetTree, TEXT("Child")));
	TestNull(TEXT("so the saved tree's name is gone"), FindWidget(Changed->WidgetTree, TEXT("KeptChild")));
	TestTrue(TEXT("and the fingerprint is the changed file's"),
		!Changed->TextSourceFingerprint.IsEmpty() && Changed->TextSourceFingerprint != Fingerprint);
	return true;
}

#endif
