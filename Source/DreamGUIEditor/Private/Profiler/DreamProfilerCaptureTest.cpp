// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Profiler/DreamProfilerPanel.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamTexture.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIManager.h"
#include "Core/DreamUIProfiler.h"
#include "DreamUICaptureLibrary.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "Styling/AppStyle.h"
#include "UObject/StrongObjectPtr.h"
#include "Utils/DreamUIUtils.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace DreamProfilerCapture
{
	// A real UI manager in a disposable world. Only the workload and the delta inputs are scripted.
	static UDreamWidget* MakeWidget(UWorld* World, UDreamWidget* Parent, const TCHAR* Name, float W, float H)
	{
		auto* Widget = NewObject<UDreamWidget>(World, NAME_None, RF_Transient);
		Widget->SetDisplayName(Name);
		Widget->SetWidth(W);
		Widget->SetHeight(H);
		Widget->OnRegister();
		if (Parent) Widget->TrySetParent(Parent, false);
		return Widget;
	}

	// Use actual arranged rectangles, so a missing chart or a collapsed table fails independently.
	static int32 CountPixels(const TArray<FColor>& Pixels, FIntPoint Size, const SWidget& Widget, bool bText)
	{
		const FSlateRect Rect = Widget.GetPaintSpaceGeometry().GetLayoutBoundingRect();
		const int32 Left = FMath::Clamp(FMath::CeilToInt32(Rect.Left), 0, Size.X);
		const int32 Right = FMath::Clamp(FMath::FloorToInt32(Rect.Right), 0, Size.X);
		const int32 Top = FMath::Clamp(FMath::CeilToInt32(Rect.Top) + (bText ? 35 : 0), 0, Size.Y);
		const int32 Bottom = FMath::Clamp(FMath::FloorToInt32(Rect.Bottom), 0, Size.Y);
		int32 Count = 0;
		for (int32 Y = Top; Y < Bottom; ++Y)
		{
			for (int32 X = Left; X < Right; ++X)
			{
				const FColor& P = Pixels[Y * Size.X + X];
				const bool bBright = FMath::Min3(P.R, P.G, P.B) > 135;
				const bool bColor = FMath::Abs(int32(P.R) - int32(P.B)) > 38;
				if (bText ? bBright : bColor) ++Count;
			}
		}
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamProfilerOffscreenTest,
	"DreamGUI.Profiler.Panel.RenderOffscreen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamProfilerOffscreenTest::RunTest(const FString&)
{
	using namespace DreamProfilerCapture;
	using FRecorder = FDreamUIProfiler;
	if (!TestTrue(TEXT("Slate renderer"), FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())) return false;
	if (!TestTrue(TEXT("Do not replace a user's capture"), !FRecorder::GetWorld() && FRecorder::GetHistory().IsEmpty())) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated world"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Manager = UDreamUIManagerWorldSubsystem::GetInstance(World);
	if (!TestNotNull(TEXT("UI manager"), Manager)) return false;
	auto* Root = MakeWidget(World, nullptr, TEXT("Loadout"), 640, 360);
	ON_SCOPE_EXIT { if (IsValid(Root)) Root->DestroyWidget(); };
	auto* Canvas = Root->AddComponent<UDreamCanvas>();
	if (!TestNotNull(TEXT("World canvas"), Canvas)) return false;
	Canvas->SetRenderMode(EDreamRenderMode::WorldSpace);

	const TCHAR* Names[] = {
		TEXT("Primary"), TEXT("Secondary"), TEXT("Utility"), TEXT("Armor"),
		TEXT("Scope"), TEXT("Stock"), TEXT("Grip"), TEXT("Barrel"),
		TEXT("Repair"), TEXT("Energy"), TEXT("Scanner"), TEXT("Beacon")
	};
	TArray<UDreamWidget*> Cards;
	for (int32 I = 0; I < static_cast<int32>(UE_ARRAY_COUNT(Names)); ++I)
	{
		auto* Card = MakeWidget(World, Root, Names[I], 139, 88);
		Card->SetAnchoredPosition(FVector2D((I % 4 - 1.5) * 154, (1 - I / 4) * 108));
		auto* Badge = MakeWidget(World, Card, TEXT("Charge"), 48, 18);
		Badge->SetAnchoredPosition(FVector2D(32, 21));
		for (auto* W : { Card, Badge })
		{
			auto* Visual = W->CreateNewVisual<UDreamTexture>();
			if (!TestNotNull(TEXT("Texture visual"), Visual)) return false;
			Visual->SetTexture(FDreamUIUtils::GetDefaultWhiteTexture());
			Visual->SetBlendMode(W == Badge ? EDreamUIBlendMode::Additive : EDreamUIBlendMode::Alpha);
		}
		Cards.Add(Card);
	}

	if (!TestTrue(TEXT("Attach recorder"), FRecorder::Start(World, 80, 33.3))) return false;
	ON_SCOPE_EXIT { FRecorder::Stop(); FRecorder::Clear(); };
	for (int32 I = 0; I < 64; ++I)
	{
		for (int32 Card = 0; Card < Cards.Num(); ++Card)
		{
			if (I == 63 || (I + Card) % 5 == 0)
			{
				Cards[Card]->SetWidth(134.f + (I + Card) % 8);
				UDreamWidget::MarkLayoutForRebuild(Cards[Card], EDreamLayoutInvalidation::Measure);
			}
		}
		Manager->Tick(I == 63 ? .045f : .016f + (I % 7) * .0004f + (I % 13 == 0 ? .009f : 0.f));
		Manager->SubmitCanvasDrawCall();
	}
	const auto& Frames = FRecorder::GetHistory();
	if (!TestTrue(TEXT("Actual trigger frame"), FRecorder::IsFrozen() && Frames.Num() == 64)) return false;
	if (!TestTrue(TEXT("Actual widgets and batches"), Frames.Last()->Widgets.Num() >= Cards.Num() && Frames.Last()->Batches.Num() >= 2)) return false;

	const FIntPoint Size(1380, 850);
	TStrongObjectPtr<UTextureRenderTarget2D> Target(NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient));
	Target->ClearColor = FLinearColor::Black;
	Target->InitCustomFormat(Size.X, Size.Y, PF_B8G8R8A8, true);
	Target->UpdateResourceImmediate(true);
	auto* Renderer = new FWidgetRenderer(true, true);
	ON_SCOPE_EXIT { BeginCleanup(Renderer); };
	for (bool bBatches : { false, true })
	{
		const auto Widgets = DreamProfilerPanel::CaptureWidgets(bBatches);
		const auto Surface = SNew(SBorder).BorderImage(FAppStyle::GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(27, 30, 35))).Padding(8)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(8, 4)
				[
					SNew(STextBlock).Font(FAppStyle::GetFontStyle("BoldFont"))
					.ColorAndOpacity(FLinearColor(.9f, .63f, .21f))
					.Text(FText::FromString(TEXT("DreamGUI Profiler    /    Isolated test world    /    Recorded widget measurements with scripted frame intervals")))
				]
				+ SVerticalBox::Slot().FillHeight(1)[ Widgets.Panel ]
			];
		for (int32 Pass = 0; Pass < 4; ++Pass)
		{
			Renderer->DrawWidget(Target.Get(), Surface, 1.f, FVector2D(Size), .016f);
			FSlateApplication::Get().Tick();
			FlushRenderingCommands();
		}
		FIntPoint Actual;
		TArray<FColor> Pixels;
		if (!TestTrue(TEXT("Read back Slate"), UDreamUICaptureLibrary::ReadRenderTargetPixels(Target.Get(), Pixels, Actual) && Actual == Size)) return false;
		const FString Name = bBatches ? TEXT("DreamGUIProfiler-Batches.png") : TEXT("DreamGUIProfiler-Widgets.png");
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamGUITests/Captures") / Name);
		if (!TestTrue(TEXT("Save profiler panel"), UDreamUICaptureLibrary::SavePixelsToPng(Pixels, Size, Path))) return false;
		const int32 Bars = CountPixels(Pixels, Size, Widgets.Timeline.Get(), false);
		const int32 Labels = CountPixels(Pixels, Size, Widgets.Table.Get(), true);
		const int32 Map = CountPixels(Pixels, Size, Widgets.Heatmap.Get(), false);
		AddInfo(FString::Printf(TEXT("%s   Timeline %d   Table %d   Heatmap %d"), *Path, Bars, Labels, Map));
		TestTrue(TEXT("Timeline has colored bars"), Bars > 1000);
		TestTrue(TEXT("Table body has text"), Labels > 120);
		TestTrue(TEXT("Heatmap has colored cells"), Map > 800);
	}
	return true;
}

#endif
