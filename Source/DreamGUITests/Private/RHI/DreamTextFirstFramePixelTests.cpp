// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR && WITH_FREETYPE

#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Core/Components/DreamText.h"
#include "Core/DreamUIFontData_DistanceField.h"
#include "Core/DreamUISettings.h"
#include "Core/DreamUITextData.h"
#include "Core/Text/DreamTextLayout.h"
#include "DreamGalleryStage.h"
#include "DreamPixelProbe.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamFirstFrameInkPixels,
	"DreamGUI.RHI.TextFirstFrame.ColdLabelsDrawTogetherInTheFirstSubmittedPicture",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamFirstFrameInkPixels::RunTest(const FString&)
{
	using namespace DreamGalleryStage;
	const FStageRef Stage = BeginStage(*this, FIntPoint(768, 160), FColor::Black);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	Stage->UseBuiltInShader(true);
	Stage->UseSmallTextCoverage(true);
	// Make the stage ready without touching the test font. A green marker, added
	// with the new labels, distinguishes their first submission from an older
	// readback. Never wait for text or for the worker to finish before this read.
	Stage->AddBlock(TEXT("Setup"), FVector2D(12, 12), FVector2D(373, 0), FColor::Blue);
	EnqueueFramesUntilDrawn(Stage, 40);
	EnqueueDo([this, Stage]()
	{
		auto* Settings = GetMutableDefault<UDreamUISettings>();
		TGuardValue<bool> Async(Settings->bAsyncGlyphRasterization, true);
		TGuardValue<bool> Immediate(Settings->bImmediateGlyphPreview, true);
		UDreamUIFontData_FreeTypeRender::SetAsyncGlyphSyncBudgetOverride(0);
		ON_SCOPE_EXIT { UDreamUIFontData_FreeTypeRender::SetAsyncGlyphSyncBudgetOverride(-1); };
		auto MakeFont = [&Stage](const TCHAR* Name)
		{
			auto* Font = NewObject<UDreamUIFontData_DistanceField>(Stage->GetWorld());
			Stage->KeepAlive(Font);
			Font->SetFontFilePath(FPaths::Combine(FPaths::EngineContentDir(), TEXT("Slate/Fonts"), Name), false);
			Font->InitFont();
			return Font;
		};
		auto* Font = MakeFont(TEXT("Roboto-Regular.ttf"));
		Font->SetFallbackFonts({ MakeFont(TEXT("DroidSansFallback.ttf")) });
		const TCHAR* Runs[] = { TEXT("中文初次显示工坊AW39"), TEXT("切换标签立即可见BQ57") };
		for (int32 Row = 0; Row < 2; ++Row)
		{
			for (int32 I = 0; I < 12; ++I)
			{
				const FString Name = FString::Printf(TEXT("Cold_%d_%02d"), Row, I);
				const TCHAR Letter[] = { Runs[Row][I], 0 };
				auto* Text = Stage->AddText(*Name, Letter, Row == 0 ? 48.f : 18.f,
					FVector2D(62, 72), FVector2D(-352 + I * 64, Row == 0 ? 36 : -36), FColor::White);
				if (!TestNotNull(TEXT("text on the stage"), Text)) return;
				Text->SetFont(Font);
				if (Row == 0) Text->SetFontStyle(EDreamUITextFontStyle::Bold);
				const auto& List = Text->GetCacheTextGeometryData().GetDisplayList();
				TestTrue(Name + TEXT(" has ink before a worker drain"), List.Items.Num() == 1 && List.Items[0].bEmit);
			}
		}
		TestTrue(TEXT("field refinement remains queued"), Font->GetPendingAsyncGlyphCount() >= 20);
		Stage->AddBlock(TEXT("Frame"), FVector2D(14, 14), FVector2D(-373, 0), FColor::Green);
		Stage->RequestRedraw();
	});
	const auto Ink = [](const TArray<FColor>& Pixels, int32 Row, int32 I)
	{
		int32 Count = 0;
		for (int32 Y = 9 + Row * 72; Y < 79 + Row * 72; ++Y)
			for (int32 X = 3 + I * 64; X < 61 + I * 64; ++X)
				Count += Pixels[Y * 768 + X].R > 100;
		return Count;
	};
	const TSharedRef<TArray<FColor>> First = MakeShared<TArray<FColor>>();
	EnqueueStep([this, Stage, First, Ink, Attempts = 0]() mutable
	{
		FIntPoint Size;
		if (Stage->ReadBack(*First, Size) && Size == FIntPoint(768, 160) && (*First)[80 * 768 + 11].G > 160)
		{
			FDreamPixelProbe::SaveCapture(*First, Size, TEXT("TextFirstFrame_Cold"));
			for (int32 I = 0; I < 12; ++I)
			{
				TestTrue(FString::Printf(TEXT("large glyph %d on first submission"), I), Ink(*First, 0, I) > 50);
				TestTrue(FString::Printf(TEXT("small glyph %d on first submission"), I), Ink(*First, 1, I) > 6);
			}
			return true;
		}
		if (++Attempts > 120)
		{
			AddError(TEXT("The first render with the marker never arrived."));
			First->Reset();
			return true;
		}
		Stage->RequestRedraw();
		return false;
	});
	EnqueueFramesUntilSettled(Stage);
	EnqueueDo([this, Stage, First, Ink]()
	{
		if (First->IsEmpty()) return;
		TArray<FColor> Final;
		FIntPoint Size;
		if (!TestTrue(TEXT("read the settled labels"), Stage->ReadBack(Final, Size) && Size == FIntPoint(768, 160))) return;
		FDreamPixelProbe::SaveCapture(Final, Size, TEXT("TextFirstFrame_Final"));
		for (int32 I = 0; I < 12; ++I)
		{
			const int32 Cold = Ink(*First, 0, I);
			const int32 Ready = Ink(Final, 0, I);
			TestTrue(FString::Printf(TEXT("glyph %d stays visible across refinement (%d, %d)"), I, Cold, Ready),
				Ready > 50 && Cold >= .75 * Ready && Cold <= 1.25 * Ready);
		}
	});
	EnqueueTearDown(Stage);
	return true;
}

#endif
