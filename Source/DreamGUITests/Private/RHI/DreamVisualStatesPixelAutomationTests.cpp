// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "Core/Components/DreamVisual.h"
#include "Designer/DreamWidgetBlueprintEditor.h"
#include "Designer/DreamWidgetDesignerTabs.h"
#include "Driver/Designer/DreamSlatePanelDriver.h"
#include "Driver/Designer/Tests/DreamDesignerDuiFixture.h"
#include "Driver/Designer/Tests/DreamDesignerInputTestSupport.h"
#include "DreamUICaptureLibrary.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Docking/TabManager.h"
#include "Misc/ScopeExit.h"
#include "RenderingThread.h"
#include "RHI/DreamPixelProbe.h"
#include "Slate/SceneViewport.h"
#include "Slate/WidgetRenderer.h"
#include "Styling/AppStyle.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SWeakWidget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamVisualStatesDesignerPixelTest,
	"DreamGUI.VisualStates.RHI.DesignerTabPreviewsAndRestoresEquipmentCard",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::EngineFilter)

bool FDreamVisualStatesDesignerPixelTest::RunTest(const FString&)
{
	using namespace DreamTests;
	FScopedDuiDesigner Scoped(TEXT("VisualStatesCard"), {
		TEXT("use \"Plugin.DreamGUI:Presets/Default.dui\" as ui"),
		TEXT("states Interaction {"),
		TEXT("    state Normal {}"),
		TEXT("    state Focused { Card.RenderScale = (1, 1.1, 1.1) }"),
		TEXT("    state Disabled { Card.RenderOpacity = 0.35 }"),
		TEXT("    transition Any -> Any = 0.04 ease OutCubic"),
		TEXT("}"),
		TEXT("states Selection { state Available {} state Equipped { Badge.Shown = true } }"),
		TEXT("states Rarity {"),
		TEXT("    state Common {}"),
		TEXT("    state Rare { Band.Color = #4DCCFF }"),
		TEXT("    state Epic { Band.Color = #B68AFF Title.Color = #D5BBFF }"),
		TEXT("}"),
		TEXT("Widget Root {"),
		TEXT("    + CanvasPanel"),
		TEXT("    Widget Card {"),
		TEXT("        AnchorData.SizeDelta = (416, 240)"),
		TEXT("        RectBlock Frame : ui.Panel { AnchorData.SizeDelta = (416, 240) }"),
		TEXT("        RectBlock Band { AnchorData.SizeDelta = (144, 6); AnchorData.AnchoredPosition = (0, 91); Color = #8899AA }"),
		TEXT("        Text Title : ui.Label { AnchorData.SizeDelta = (380, 55); AnchorData.AnchoredPosition = (0, 44); FontSize = 32; Text = \"Silver Bow\" }"),
		TEXT("        Text Stats : ui.Label { AnchorData.SizeDelta = (380, 40); AnchorData.AnchoredPosition = (0, -6); Text = \"ATK  248     /     LV  40\" }"),
		TEXT("        Text Badge : ui.Label { AnchorData.SizeDelta = (380, 44); AnchorData.AnchoredPosition = (0, -68); Color = #62E3B4; Text = \"EQUIPPED\"; Shown = false }"),
		TEXT("    }"),
		TEXT("}")
	});
	if (!TestTrue(*FString::Printf(TEXT("Designer opened (%s)"), *Scoped.Failure), Scoped.IsReady())) return false;
	auto& Driver = *Scoped.Driver;
	auto Tab = Driver.Toolkit()->GetTabManager()->TryInvokeTab(FDreamWidgetDesignerTabs::VisualStatesID);
	if (!TestTrue(TEXT("Visual States dock tab opens"), Tab.IsValid())) return false;
	ON_SCOPE_EXIT { Tab->RequestCloseTab(); };
	const auto Panel = Tab->GetContent();
	const FString Before = Scoped.ReadFile();

	// Offscreen sessions can leave the dock stack at zero size. Paint its live content through a weak
	// wrapper so the dock keeps ownership. The scene view uses its own renderer and pixel grid.
	FBox2D Area(ForceInit);
	if (!PrepareDesignerOneToOne(*this, Driver, Area)) return false;
	const FIntPoint PanelSize(FMath::Max(1080, Driver.ViewportPixelSize().X), 360);
	auto Root = SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(30, 32, 38)))
		.Padding(8.f)
		[ SNew(SWeakWidget).PossiblyNullContent(Panel) ];
	TStrongObjectPtr<UTextureRenderTarget2D> Target(NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient));
	Target->InitCustomFormat(PanelSize.X, PanelSize.Y, EPixelFormat::PF_B8G8R8A8, true);
	Target->UpdateResourceImmediate(true);
	auto* Renderer = new FWidgetRenderer(true, true);
	ON_SCOPE_EXIT { BeginCleanup(Renderer); };
	auto Draw = [&]()
	{
		for (int32 Frame = 0; Frame < 6; ++Frame)
		{
			Renderer->DrawWidget(Target.Get(), Root, 1.f, FVector2D(PanelSize), 1.f / 60.f);
			FSlateApplication::Get().Tick();
			Driver.PumpFrame();
			Driver.DrawFrame();
			FlushRenderingCommands();
		}
	};
	auto Click = [&](const TCHAR* Label)
	{
		const auto Text = DreamSlatePanel::FindTextBlockAsWritten(Panel, Label);
		if (!TestTrue(*FString::Printf(TEXT("Label %s exists in the dock"), Label), Text.IsValid())) return false;
		const auto Button = DreamSlatePanel::FindAncestorOfType(Text.ToSharedRef(), TEXT("SButton"));
		if (!TestTrue(TEXT("State command is a real enabled button"), Button && Button->GetType() == TEXT("SButton") && Button->IsEnabled())) return false;
		StaticCastSharedPtr<SButton>(Button)->SimulateClick();
		return true;
	};
	auto Preview = [&](const TCHAR* Name) { return Driver.PreviewFor(Scoped.FindTemplate(Name)); };
	auto ReadScene = [&](TArray<FColor>& Pixels, FIntPoint& Size)
	{
		const auto Viewport = Driver.SceneViewport();
		return Viewport && UDreamUICaptureLibrary::ReadViewportPixels(Viewport.Get(), Pixels, Size)
			&& Size.X > 0 && Size.Y > 0 && Pixels.Num() == Size.X * Size.Y;
	};

	Draw();
	if (!TestNotNull(TEXT("Card in live preview"), Preview(TEXT("Card")))
		|| !TestNotNull(TEXT("Badge in live preview"), Preview(TEXT("Badge")))
		|| !TestNotNull(TEXT("Band in live preview"), Preview(TEXT("Band")))
		|| !TestNotNull(TEXT("Band visual"), Preview(TEXT("Band"))->GetVisual())) return false;
	const FColor Base = Preview(TEXT("Band"))->GetVisual()->GetColor();
	TestFalse(TEXT("Base badge hidden"), Preview(TEXT("Badge"))->GetShown());
	if (!Click(TEXT("Focused")) || !Click(TEXT("Equipped")) || !Click(TEXT("Epic"))) return false;
	Draw();
	TestTrue(TEXT("Focus animation scaled the live card"), FMath::IsNearlyEqual(Preview(TEXT("Card"))->GetRenderScale().Y, 1.1, 0.001));
	TestTrue(TEXT("Independent selection revealed the badge"), Preview(TEXT("Badge"))->GetShown());
	TestTrue(TEXT("Rarity changed the visual"), Preview(TEXT("Band"))->GetVisual()->GetColor() == FColor(182, 138, 255));
	TestFalse(TEXT("The template stayed hidden"), Scoped.FindTemplate(TEXT("Badge"))->GetShown());

	TArray<FColor> Scene, Controls;
	FIntPoint SceneSize, Actual;
	if (!TestTrue(TEXT("Read Designer preview pixels"), ReadScene(Scene, SceneSize))
		|| !TestTrue(TEXT("Read the active state panel"), FDreamPixelProbe::ReadBack(Target.Get(), Controls, Actual)
			&& Actual == PanelSize && Controls.Num() == PanelSize.X * PanelSize.Y)) return false;
	int32 Ink = 0;
	for (const FColor& Pixel : Controls)
	{
		Ink += Pixel.R > 140 && Pixel.G > 140 && Pixel.B > 140;
	}
	TestTrue(TEXT("The panel rendered text and controls"), Ink > 100);

	// Both surfaces from the same frame, at native resolution. The picture contains no desktop or unrelated tabs.
	const FIntPoint Size(FMath::Max(SceneSize.X, PanelSize.X), SceneSize.Y + PanelSize.Y);
	TArray<FColor> Picture;
	Picture.Init(FColor(30, 32, 38), Size.X * Size.Y);
	auto CopyRows = [&](const TArray<FColor>& Pixels, FIntPoint Extent, int32 Top)
	{
		for (int32 Row = 0; Row < Extent.Y; ++Row)
		{
			FMemory::Memcpy(Picture.GetData() + (Row + Top) * Size.X + (Size.X - Extent.X) / 2,
				Pixels.GetData() + Row * Extent.X, Extent.X * sizeof(FColor));
		}
	};
	CopyRows(Scene, SceneSize, 0);
	CopyRows(Controls, PanelSize, SceneSize.Y);
	for (auto& Pixel : Picture) Pixel.A = 255;
	TestFalse(TEXT("Saved VisualStates.png"), FDreamPixelProbe::SaveCapture(Picture, Size, TEXT("VisualStates")).IsEmpty());

	if (!Click(TEXT("Stop preview"))) return false;
	Draw();
	TestTrue(TEXT("Restored scale"), Preview(TEXT("Card"))->GetRenderScale().Equals(FVector::OneVector));
	TestFalse(TEXT("Restored visibility"), Preview(TEXT("Badge"))->GetShown());
	TestTrue(TEXT("Restored color"), Preview(TEXT("Band"))->GetVisual()->GetColor() == Base);
	TestEqualSensitive(TEXT("Preview never writes the source"), Scoped.ReadFile(), Before);
	TArray<FColor> Restored;
	FIntPoint RestoredSize;
	if (!TestTrue(TEXT("Read the restored view"), ReadScene(Restored, RestoredSize) && RestoredSize == SceneSize)) return false;
	int32 Changed = 0;
	for (int32 Index = 0; Index < Scene.Num(); ++Index)
	{
		const FColor& A = Scene[Index];
		const FColor& B = Restored[Index];
		Changed += FMath::Abs(A.R - B.R) + FMath::Abs(A.G - B.G) + FMath::Abs(A.B - B.B) > 40;
	}
	TestTrue(TEXT("State preview changed the actual viewport picture"), Changed > 300);
	return true;
}

#endif
