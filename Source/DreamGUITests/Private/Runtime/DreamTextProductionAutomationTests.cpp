// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Core/Components/DreamText.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIGeometry.h"
#include "Core/DreamUIRichTextImageData.h"
#include "Core/Text/DreamTextLayout.h"
#include "Controls/DreamButton.h"
#include "Driver/DreamDriverRig.h"
#include "DreamTextTestFont.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamRubyColumnTest,
	"DreamGUI.Text.Production.RubyPreservesBodyIndicesAndUprightColumnsWrapToTheLeft",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamRubyColumnTest::RunTest(const FString&)
{
	FDreamTextLayoutInput Input;
	Input.Font = NewObject<UDreamTextTestFont>();
	Input.bRichText = true;
	Input.Content = TEXT("<City>東京</City>");
	Input.FontSize = 24;
	Input.Width = 200;
	Input.Height = 100;
	Input.ParagraphVAlign = EDreamUITextParagraphVerticalAlign::Top;
	FDreamTextDisplayList Plain, Annotated;
	FDreamTextLayoutEngine::Layout(Input, Plain);
	Input.RubyReadings.Add(TEXT("City"), TEXT("とうきょう"));
	FDreamTextLayoutEngine::Layout(Input, Annotated);
	TestEqual(TEXT("body count"), Annotated.VisibleCharCount, 2);
	TestTrue(TEXT("lane is measured"), Annotated.PreferredSize.Y > Plain.PreferredSize.Y);
	if (!TestEqual(TEXT("base plus reading"), Annotated.Items.Num(), 7)) return false;
	TestTrue(TEXT("reading above body"), Annotated.Items.Last().Pen.Y > Annotated.Items[0].Pen.Y);
	TestFalse(TEXT("reading has no extra character slot"), Annotated.Items.Last().bCountsAsVisible);
	Input.bVerticalText = true;
	Input.ParagraphHAlign = EDreamUITextParagraphHorizontalAlign::Right;
	FDreamTextLayoutEngine::Layout(Input, Annotated);
	if (!TestEqual(TEXT("vertical reading"), Annotated.Items.Num(), 7)) return false;
	TestTrue(TEXT("reading to the right"), Annotated.Items.Last().Pen.X > Annotated.Items[0].Pen.X);
	Input.RubyReadings.Reset();
	Input.Content = TEXT("東京大阪");
	Input.Height = 49;
	Input.bAutoWrapText = true;
	FDreamTextLayoutEngine::Layout(Input, Annotated);
	if (!TestEqual(TEXT("two columns"), Annotated.LineBoxes.Num(), 2) || Annotated.Items.Num() < 4) return false;
	TestTrue(TEXT("down and left"), Annotated.Items[0].Pen.Y > Annotated.Items[1].Pen.Y &&
		Annotated.LineBoxes[0].Left >= Annotated.LineBoxes[1].Right - .01f);
	TestEqual(TEXT("width"), Annotated.ContentBox.GetWidth(), Input.Width);
	TestEqual(TEXT("height"), Annotated.ContentBox.GetHeight(), Input.Height);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamRevealRunTest,
	"DreamGUI.Text.Production.RevealIsExplicitLocalAndSafeWhenAnEventReplacesTheText",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamRevealRunTest::RunTest(const FString&)
{
	auto Rig = FDreamDriverRig::Headless(FIntPoint(800, 600));
	Rig.BindTest(this);
	if (!Rig.IsUsable()) return false;
	auto* Widget = Rig.MakeWidget(TEXT("Line"), nullptr, FVector2D(500, 100));
	if (!Widget) return false;
	auto* Label = Widget->CreateNewVisual<UDreamText>();
	if (!Label) return false;
	Label->SetFont(NewObject<UDreamTextTestFont>(Rig.GetWorld()));
	Label->SetSmallTextRaster(EDreamTextSmallTextRaster::Off);
	Label->SetRichText(true);
	Label->SetText(FText::FromString(TEXT("A<Word>BC</Word>D")));
	FDreamUIGeometry Original;
	Label->OnUpdateGeometry(Original, true, true, true, true);
	if (!TestEqual(TEXT("whole line immediately"), Label->GetVisibleCharCount(), 4)) return false;
	TArray<int32> Seen;
	Label->OnCharacterShown.AddLambda([&](FName, int32 Index, int32) { Seen.Add(Index); });
	TestFalse(TEXT("unknown range"), Label->SetCharacterReveal(TEXT("Other"), 0));
	TestTrue(TEXT("partial reveal"), Label->SetCharacterReveal(TEXT("Word"), .5f, 4.f));
	FDreamUIGeometry Animation;
	Label->OnUpdateGeometry(Animation, true, true, true, true);
	const auto& Properties = Label->GetCharPropertyArray();
	if (Properties.Num() != 4 || Animation.Vertices.Num() < 16) return false;
	auto Alpha = [&](int32 Index) { return Animation.Vertices[Properties[Index].StartVertIndex].Color.A; };
	TestTrue(TEXT("neighbours remain visible"), Alpha(0) > Alpha(1) && Alpha(1) > 0 && Alpha(2) == 0 && Alpha(3) == Alpha(0));
	Label->SetCharacterReveal(TEXT("Word"), 2);
	Label->SetCharacterReveal(TEXT("Word"), 2);
	TestTrue(TEXT("a seek emits both events once"), Seen == TArray<int32>({1, 2}));
	Label->ClearCharacterReveal();
	Seen.Reset();
	Label->OnCharacterShown.AddLambda([&](FName, int32, int32) { Label->SetText(FText::FromString(TEXT("New"))); });
	Label->SetCharacterReveal(NAME_None, 4);
	TestTrue(TEXT("old delivery stopped"), Seen.Num() == 1 && !Label->HasPerCharacterAnimation());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamInlineControlTest,
	"DreamGUI.Text.Production.InlineControlIsARealChildAndSurvivesReflow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamInlineControlTest::RunTest(const FString&)
{
	auto Rig = FDreamDriverRig::Headless(FIntPoint(800, 600));
	Rig.BindTest(this);
	if (!Rig.IsUsable()) return false;
	auto* Widget = Rig.MakeWidget(TEXT("Sentence"), nullptr, FVector2D(500, 100));
	if (!Widget) return false;
	auto* Data = NewObject<UDreamUIRichTextImageData>(Rig.GetWorld());
	auto& Entry = Data->GetMutableImageMap().FindOrAdd(TEXT("Action"));
	Entry.WidgetClass = UDreamButton::StaticClass();
	Entry.WidgetSize = FIntPoint(100, 50);
	auto* Label = Widget->CreateNewVisual<UDreamText>();
	if (!Label) return false;
	Label->SetFont(NewObject<UDreamTextTestFont>(Rig.GetWorld()));
	Label->SetRichText(true);
	Label->SetRichTextImageData(Data);
	Label->SetText(FText::FromString(TEXT("A<img=Action,30/>B")));
	const auto& Tags = Label->GetRichTextImageTagArray();
	if (!TestEqual(TEXT("inline slot"), Tags.Num(), 1) || Widget->GetChildrenCount() != 1) return false;
	auto* Button = Cast<UDreamButton>(Widget->GetChildByIndex(0));
	if (!TestNotNull(TEXT("real button"), Button)) return false;
	TestTrue(TEXT("dimensions match slot"), FMath::IsNearlyEqual(Button->GetWidth(), static_cast<float>(Tags[0].Size.X)));
	Label->SetText(FText::FromString(TEXT("Longer<img=Action,30/>B")));
	Label->GetRichTextImageTagArray();
	TestTrue(TEXT("same child"), Widget->GetChildrenCount() == 1 && Widget->GetChildByIndex(0) == Button);
	Label->SetText(FText::FromString(TEXT("No slots")));
	Label->GetRichTextImageTagArray();
	TestEqual(TEXT("removed"), Widget->GetChildrenCount(), 0);
	return true;
}

#endif
