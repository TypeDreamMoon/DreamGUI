// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Studio/DreamComponentStudio.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamText.h"
#include "Core/DreamUserWidget.h"
#include "DreamViewModelTestTypes.h"
#include "DreamWidgetBlueprint.h"
#include "Engine/TextureRenderTarget2D.h"
#include "RHI/DreamPixelProbe.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "Driver/Designer/DreamSlatePanelDriver.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Input/HittestGrid.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Rendering/DrawElements.h"
#include "Types/PaintArgs.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SWindow.h"

namespace DreamStudioTests
{
	using namespace DreamComponentStudio;

	static FString TempPath()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamGUITests")
			/ (TEXT("Studio_") + FGuid::NewGuid().ToString(EGuidFormats::Digits)));
	}

	static bool Click(const TSharedRef<SWidget>& Panel, const TCHAR* Label)
	{
		const auto Text = DreamTests::DreamSlatePanel::FindTextBlockAsWritten(Panel, Label);
		if (!Text.IsValid()) return false;
		const auto Button = DreamTests::DreamSlatePanel::FindAncestorOfType(Text.ToSharedRef(), TEXT("SButton"));
		if (!Button || Button->GetType() != TEXT("SButton")) return false;
		StaticCastSharedPtr<SButton>(Button)->SimulateClick();
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamStudioPanelTest, "DreamGUI.ComponentStudio.PanelPaintsTwoWorldsAndStepsOneFrame",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamStudioPanelTest::RunTest(const FString&)
	{
		if (!TestTrue(TEXT("Slate initialized"), FSlateApplication::IsInitialized())) return false;
		const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamGUI"));
		if (!TestTrue(TEXT("Plugin found"), Plugin.IsValid())) return false;
		FString Error;
		UDreamWidgetBlueprint* Demo = CompileFile(Plugin->GetBaseDir() / TEXT("DreamSource/UI/Examples/ComponentStudio.dui"), Error);
		if (!TestNotNull(*FString::Printf(TEXT("Demo compiles (%s)"), *Error), Demo)) return false;

		TSharedPtr<FPreview> Left;
		TSharedPtr<FPreview> Right;
		const auto Panel = MakePanel(Demo, Left, Right);
		if (!TestNotNull(TEXT("A"), Left->Screen()) || !TestNotNull(TEXT("B"), Right->Screen())) return false;
		TestTrue(TEXT("The draft title uses its source filename"),
			DreamTests::DreamSlatePanel::FindTextBlockAsWritten(Panel, TEXT("ComponentStudio.dui")).IsValid());
		TestTrue(TEXT("The two cameras never share a world"), Left->Screen()->GetWorld() != Right->Screen()->GetWorld());
		TestEqual(TEXT("A device"), Left->Screen()->GetVisualState(TEXT("Input")), FName(TEXT("Keyboard")));
		TestEqual(TEXT("B device"), Right->Screen()->GetVisualState(TEXT("Input")), FName(TEXT("Touch")));
		TestTrue(TEXT("Pulse appears in the animation list"), Left->Timelines().Contains(TEXT("Pulse")));
		TestTrue(TEXT("B lays out at 1080 / 2 units"), FMath::IsNearlyEqual(Right->Screen()->GetWidth(), 540.f, .1f));
		TestTrue(TEXT("Pause both"), Click(Panel, TEXT("Pause")));

		const FVector2D Size(1300, 850);
		const auto Window = SNew(SWindow).ClientSize(Size);
		Window->SetContent(Panel);
		FHittestGrid& Grid = Window->GetHittestGrid();
		Grid.SetHittestArea(FVector2D::ZeroVector, Size);
		Panel->SlatePrepass(1.f);
		const FGeometry Geometry = FGeometry::MakeRoot(Size, FSlateLayoutTransform());
		FSlateWindowElementList Elements(Window);
		const FPaintArgs Args(&Window.Get(), Grid, FVector2D::ZeroVector, FPlatformTime::Seconds(), 1.f / 60.f);
		TestTrue(TEXT("Real panel painted"), Panel->Paint(Args, Geometry, Geometry.GetLayoutBoundingRect(), Elements, 0, FWidgetStyle(), true) > 0);
		TestTrue(TEXT("The state button targets the first column"), Click(Panel, TEXT("Disabled")));
		UDreamWidget* Card = Left->Screen()->GetWidgetFromName(TEXT("Card"));
		if (!TestNotNull(TEXT("Card"), Card)) return false;
		TestTrue(TEXT("Step"), Click(Panel, TEXT("Step 1/60 s")));
		TestTrue(TEXT("One frame on A"), FMath::IsNearlyEqual(Left->Time(), 1. / 60., 1.e-6));
		TestTrue(TEXT("One frame on B"), FMath::IsNearlyEqual(Right->Time(), Left->Time()));
		TestTrue(TEXT("Transition is in flight"), Card->GetRenderOpacity() < 1.f && Card->GetRenderOpacity() > .35f);
		TestEqual(TEXT("Other side stays normal"), Right->Screen()->GetVisualState(TEXT("Interaction")), FName(TEXT("Normal")));
		Left->Advance(.3f);
		TestTrue(TEXT("Transition reaches its endpoint"), FMath::IsNearlyEqual(Card->GetRenderOpacity(), .35f));
		TestTrue(TEXT("Compile recognizes the live class"), Left->UsesClass(Demo->GeneratedClass));
		Left->ReleaseForRecompile();
		TestNull(TEXT("Nothing left to reinstance"), Left->Screen());
		Left->RebuildAfterRecompile();
		if (!TestNotNull(TEXT("Rebuilt preview"), Left->Screen())) return false;
		TestEqual(TEXT("Selection survives rebuild"), Left->Screen()->GetVisualState(TEXT("Interaction")), FName(TEXT("Disabled")));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamStudioDataTest, "DreamGUI.ComponentStudio.DesignTimeSamplesDriveBindingsAndStayIsolated",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamStudioDataTest::RunTest(const FString&)
	{
		const FString File = TempPath() + TEXT(".dui");
		ON_SCOPE_EXIT { IFileManager::Get().Delete(*File); };
		if (!TestTrue(TEXT("Write a classless draft"), FFileHelper::SaveStringToFile(
			TEXT("viewmodels { DreamTestPlayerVM Player }\nWidget Root {\n    Text Title { Text <- Player.Name }\n}\n"), *File))) return false;
		FString Error;
		auto* Asset = CompileFile(File, Error);
		if (!TestNotNull(*FString::Printf(TEXT("VM draft compiles (%s)"), *Error), Asset)) return false;
		FPreview First, Other;
		FProfile Profile;
		Profile.Data = EData::Sample;
		Profile.Language = TEXT("ja");
		Profile.Overrides = TEXT("{\"Player.Name\":\"Jin\",\"Player.Gold\":17}");
		if (!TestTrue(TEXT("Open draft"), First.Open(Asset, Profile, Error))) { AddError(Error); return false; }
		auto* Player = Cast<UDreamTestPlayerVM>(First.Screen()->GetViewModel(TEXT("Player")));
		if (!TestNotNull(TEXT("A sample exists"), Player)) return false;
		TestTrue(TEXT("Tagged as design time"), Player->IsDesignTimeInstance());
		TestEqual(TEXT("Typed integer override"), Player->Gold, 17);
		UDreamWidget* Widget = First.Screen()->GetWidgetFromName(TEXT("Title"));
		auto* Title = Widget ? Widget->GetVisual<UDreamText>() : nullptr;
		if (!TestNotNull(TEXT("Title visual"), Title)) return false;
		TestEqual(TEXT("Sample reached the binding"), Title->GetText().ToString(), FString(TEXT("Jin")));
		TestEqual(TEXT("Language per text"), Title->GetLanguage(), FString(TEXT("ja")));
		Profile.Overrides.Reset();
		for (const EData Case : { EData::Empty, EData::Loading, EData::Error })
		{
			Profile.Data = Case;
			if (!TestTrue(TEXT("Open second sample"), Other.Open(Asset, Profile, Error))) { AddError(Error); return false; }
			auto* Second = Cast<UDreamTestPlayerVM>(Other.Screen()->GetViewModel(TEXT("Player")));
			if (!TestNotNull(TEXT("Second sample"), Second)) return false;
			const FString Expected = Case == EData::Empty ? TEXT("") : Case == EData::Loading ? TEXT("Loading...") : TEXT("Connection lost");
			TestEqual(TEXT("Other sample"), Second->Name.ToString(), Expected);
			TestEqual(TEXT("A unaffected"), Player->Name.ToString(), FString(TEXT("Jin")));
			TestTrue(TEXT("Distinct baseline keys"), First.Directory() != Other.Directory());
		}
		Profile.Overrides = TEXT("{\"Player.Gold\":\"oops\"}");
		TestFalse(TEXT("No silent conversion"), Other.Open(Asset, Profile, Error));
		TestTrue(TEXT("Field identified"), Error.Contains(TEXT("Player.Gold")));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamStudioDiffTest, "DreamGUI.ComponentStudio.BaselinesCatchChangedPixelsAndRejectSizeMismatch",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamStudioDiffTest::RunTest(const FString&)
	{
		const FString Folder = TempPath();
		ON_SCOPE_EXIT
		{
			for (const TCHAR* File : { TEXT("actual.png"), TEXT("baseline.png"), TEXT("diff.png") })
				IFileManager::Get().Delete(*(Folder / File));
			IFileManager::Get().DeleteDirectory(*Folder, false, false);
		};
		FReport Report;
		TArray<FColor> Pixels;
		Pixels.Init(FColor(40, 50, 60), 16);
		const FIntPoint Size(4, 4);
		TestFalse(TEXT("Missing baseline"), ProcessPixels(EShot::Compare, Folder, Size, Pixels, 2, Report));
		if (!TestTrue(TEXT("Create baseline"), ProcessPixels(EShot::Baseline, Folder, Size, Pixels, 2, Report))) return false;
		Pixels[0].R += 2;
		TestTrue(TEXT("At tolerance"), ProcessPixels(EShot::Compare, Folder, Size, Pixels, 2, Report));
		Pixels[1].B += 3;
		TestFalse(TEXT("Over tolerance"), ProcessPixels(EShot::Compare, Folder, Size, Pixels, 2, Report));
		TestEqual(TEXT("Only the second pixel differs"), Report.Changed, 1);
		TestEqual(TEXT("Largest channel error"), Report.Peak, 3);
		TestTrue(TEXT("Diff exists"), FPaths::FileExists(Folder / TEXT("diff.png")));
		TestFalse(TEXT("Wrong shape"), ProcessPixels(EShot::Compare, Folder, FIntPoint(8, 2), Pixels, 2, Report));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamStudioPictureTest, "DreamGUI.ComponentStudio.DrawsTheComponentAndItsDisabledState",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

	bool FDreamStudioPictureTest::RunTest(const FString&)
	{
		const FString File = TempPath() + TEXT(".dui");
		ON_SCOPE_EXIT { IFileManager::Get().Delete(*File); };
		if (!TestTrue(TEXT("Write a red card"), FFileHelper::SaveStringToFile(TEXT(
			"states Interaction {\n state Normal {}\n state Disabled { Card.RenderOpacity = 0 }\n state Hidden { Card.Shown = false }\n}\n"
			"Widget Root {\n Image Card {\n AnchorData.SizeDelta = (96, 64)\n Brush.TintColor = #FF0000\n }\n}\n"), *File))) return false;
		FString Error;
		auto* Asset = CompileFile(File, Error);
		FPreview Scene;
		FProfile Profile;
		Profile.Pixels = FIntPoint(320, 180);
		if (!TestTrue(TEXT("Open picture"), Scene.Open(Asset, Profile, Error))) { AddError(Error); return false; }
		UDreamWidget* Card = Scene.Screen()->GetWidgetFromName(TEXT("Card"));
		if (!TestNotNull(TEXT("Red card instance"), Card)) return false;
		auto Draw = [&](bool bExpectRed)
		{
			TArray<FColor> Frame;
			FIntPoint Size;
			if (!Scene.Read(Frame, Size) || Size != Profile.Pixels) return false;
			const FColor Center = Frame[90 * 320 + 160];
			AddInfo(FString::Printf(TEXT("state=%s opacity=%.3f shown=%d center=%s backdrop=%s"),
				*Scene.Screen()->GetVisualState(TEXT("Interaction")).ToString(), Card->GetRenderOpacity(), int32(Card->GetShown()),
				*Center.ToString(), *Frame[0].ToString()));
			return bExpectRed ? (Center.R > 240 && Center.G < 10 && Frame[0].R < 100) : (Center == Frame[0] && Center.R < 100);
		};
		TestTrue(TEXT("Red card on a dark canvas"), Draw(true));
		TestTrue(TEXT("Select hidden state"), Scene.SelectState(TEXT("Interaction"), TEXT("Disabled"), false));
		TestEqual(TEXT("The state changed the actual widget"), Card->GetRenderOpacity(), 0.f);
		TestTrue(TEXT("Now the middle matches the backdrop"), Draw(false));
		TestTrue(TEXT("Restore within the same engine frame"), Scene.SelectState(TEXT("Interaction"), TEXT("Normal"), false));
		TestTrue(TEXT("Restored vertices reach the target immediately"), Draw(true));

		// A transparent card still has geometry. Collapse it to exercise a genuinely empty draw.
		auto* Canvas = Card->GetRenderCanvas();
		if (!TestNotNull(TEXT("Studio canvas"), Canvas)) return false;
		Canvas->SetRenderTargetUpdateMode(EDreamCanvasRenderTargetUpdateMode::WhenRequest);
		Canvas->RequestUpdateForRenderTarget();
		Scene.Advance(0.f);
		TestTrue(TEXT("Collapse the only visual"), Scene.SelectState(TEXT("Interaction"), TEXT("Hidden"), false));
		TestFalse(TEXT("Card removed from rendering"), Card->GetShown());
		TestTrue(TEXT("Manual target retains red until requested"), Draw(true));

		// Submit both empty targets before the first readback. Neither clear can leak into the other one.
		FPreview Other;
		if (!TestTrue(TEXT("Second canvas"), Other.Open(Asset, Profile, Error))) return false;
		UDreamCanvas* Second = Other.Screen()->GetRenderCanvas();
		if (!TestNotNull(TEXT("Second canvas root"), Second)) return false;
		Second->SetRenderTargetClearColor(FColor::Green);
		Canvas->RequestUpdateForRenderTarget();
		Scene.Advance(0.f);
		TestTrue(TEXT("Remove the second card"), Other.SelectState(TEXT("Interaction"), TEXT("Hidden"), false));
		TestTrue(TEXT("Requested empty frame clears the retained card"), Draw(false));
		TArray<FColor> OtherPixels;
		FIntPoint OtherSize;
		if (!TestTrue(TEXT("Read second target"), Other.Read(OtherPixels, OtherSize) && OtherSize == Profile.Pixels)) return false;
		TestEqual(TEXT("Independent clear at center"), OtherPixels[90 * 320 + 160], FColor::Green);
		TestEqual(TEXT("Independent clear in corner"), OtherPixels[0], FColor::Green);

		// Render the dockable page itself. This includes the two Slate brush bindings, scaling and chrome.
		const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamGUI"));
		if (!TestTrue(TEXT("Plugin found"), Plugin.IsValid())) return false;
		auto* Demo = CompileFile(Plugin->GetBaseDir() / TEXT("DreamSource/UI/Examples/ComponentStudio.dui"), Error);
		if (!TestNotNull(*FString::Printf(TEXT("Demo compiles (%s)"), *Error), Demo)) return false;
		TSharedPtr<FPreview> Left;
		TSharedPtr<FPreview> Right;
		const auto Panel = MakePanel(Demo, Left, Right);
		if (!TestNotNull(TEXT("Left target"), Left->Texture()) || !TestNotNull(TEXT("Right target"), Right->Texture())) return false;
		TestTrue(TEXT("Independent render targets"), Left->Texture() != Right->Texture());
		const FIntPoint PageSize(1560, 1040);
		TStrongObjectPtr<UTextureRenderTarget2D> Target(NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient));
		Target->InitCustomFormat(PageSize.X, PageSize.Y, EPixelFormat::PF_B8G8R8A8, true);
		Target->UpdateResourceImmediate(true);
		FWidgetRenderer* Renderer = new FWidgetRenderer(true, true);
		ON_SCOPE_EXIT { BeginCleanup(Renderer); };
		for (int32 Pass = 0; Pass < 5; ++Pass)
		{
			Renderer->DrawWidget(Target.Get(), Panel, 1.f, FVector2D(PageSize), .016f);
			FSlateApplication::Get().Tick();
			FlushRenderingCommands();
		}
		TArray<FColor> Page;
		FIntPoint Actual;
		if (!TestTrue(TEXT("Read the panel"), FDreamPixelProbe::ReadBack(Target.Get(), Page, Actual) && Actual == PageSize)) return false;
		TestFalse(TEXT("Saved a full panel capture"), FDreamPixelProbe::SaveCapture(Page, PageSize, TEXT("ComponentStudio")).IsEmpty());
		for (int32 Side = 0; Side < 2; ++Side)
		{
			int32 Blue = 0;
			for (int32 Y = 150; Y < 580; ++Y)
			{
				for (int32 X = Side * 780 + 20; X < Side * 780 + 760; ++X)
				{
					const FColor& C = Page[Y * PageSize.X + X];
					Blue += C.B > 100 && C.B > C.R + 35 && C.G > C.R + 10;
				}
			}
			TestTrue(FString::Printf(TEXT("The blue scan action is visible on side %d (%d pixels)"), Side, Blue), Blue > 300);
		}
		return true;
	}
}

#endif
