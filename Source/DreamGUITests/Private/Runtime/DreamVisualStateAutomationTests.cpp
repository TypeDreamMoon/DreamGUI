// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Controls/DreamButton.h"
#include "Core/Components/DreamVisual.h"
#include "Core/DreamUserWidget.h"
#include "Core/DreamWidgetTree.h"
#include "Text/DreamUISourceFile.h"
#include "Text/DreamUITextBuilder.h"
#include "Text/DreamUIVisualStateWriteBack.h"
#include "UObject/StrongObjectPtr.h"

namespace DreamVisualStateTestLocal
{
	const TCHAR* Source =
		TEXT("states Interaction {\r\n")
		TEXT("    state Normal {}\r\n")
		TEXT("    state Hover {\r\n")
		TEXT("        Card.RenderOpacity = 0.25 // keep this note\r\n")
		TEXT("        Label.Color = #ff8800\r\n")
		TEXT("    }\r\n")
		TEXT("    state Pressed { Card.RenderOpacity = 0 }\r\n")
		TEXT("    transition Normal -> Hover = 1 ease InQuad\r\n")
		TEXT("    transition Any -> Any = 0.50\r\n")
		TEXT("}\r\n")
		TEXT("states Selection { state Off {} state On { Badge.Shown = false } on SelectButton.OnClicked -> Next }\r\n")
		TEXT("Widget Card {\r\n")
		TEXT("    Text Label { Text = \"Item\" }\r\n")
		TEXT("    Widget Badge {}\r\n")
		TEXT("    Native.Button SelectButton {}\r\n")
		TEXT("}");

	struct FFixture
	{
		FDreamUIAst Ast;
		FDreamUIDiagnosticBag Bag;
		TArray<FDreamWidgetPropertyBinding> Bindings;
		TStrongObjectPtr<UDreamWidgetTree> Tree;

		explicit FFixture(const FString& Text = Source)
		{
			if (FDreamUISourceFile::Parse(Text, TEXT("StateCard.dui"), Ast, Bag))
			{
				Tree.Reset(FDreamUITextBuilder::Build(Ast, GetTransientPackage(), Bag, Bindings));
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamVisualStateTransitionsTest,
	"DreamGUI.VisualStates.ReverseAndInterruptFromActualValuesAcrossIndependentInstances",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamVisualStateTransitionsTest::RunTest(const FString&)
{
	using namespace DreamVisualStateTestLocal;
	FFixture Built;
	if (!TestNotNull(*Built.Bag.ToString(), Built.Tree.Get())) return false;
	TStrongObjectPtr<UDreamUserWidget> First(NewObject<UDreamUserWidget>());
	TStrongObjectPtr<UDreamUserWidget> Second(NewObject<UDreamUserWidget>());
	First->InitializeFromArchetype(Built.Tree.Get());
	Second->InitializeFromArchetype(Built.Tree.Get());
	const FName Interaction = TEXT("Interaction");
	auto* Card = First->GetWidgetFromName(TEXT("Card"));
	auto* Label = First->GetWidgetFromName(TEXT("Label"));
	auto* Badge = First->GetWidgetFromName(TEXT("Badge"));
	auto* Button = Cast<UDreamButton>(First->GetWidgetFromName(TEXT("SelectButton")));
	if (!TestNotNull(TEXT("instanced root"), Card) || !TestNotNull(TEXT("text"), Label)
		|| !TestNotNull(TEXT("visual"), Label->GetVisual()) || !TestNotNull(TEXT("badge"), Badge)
		|| !TestNotNull(TEXT("button"), Button)) return false;

	TestEqual(TEXT("both groups"), First->GetVisualStateGroups().Num(), 2);
	TestEqual(TEXT("state names"), First->GetVisualStates(Interaction).Num(), 3);
	TestFalse(TEXT("unrecognized names fail"), First->SetVisualState(Interaction, TEXT("Wrong")));
	TestTrue(TEXT("animated switch"), First->SetVisualState(Interaction, TEXT("Hover")));
	First->AdvanceVisualStates(.5f);
	TestEqual(TEXT("quarter of the way on InQuad"), Card->GetRenderOpacity(), .8125f);
	Button->OnClicked.Broadcast();
	TestFalse(TEXT("a second group responds during the animation"), Badge->GetShown());
	TestEqual(TEXT("the second instance remained idle"), Second->GetVisualState(TEXT("Selection")), FName(TEXT("Off")));
	TestEqual(TEXT("no mutation of the authored template"), Built.Tree->RootWidget->GetRenderOpacity(), 1.f);
	TestFalse(TEXT("state playback does not opt the user into Tick"), First->GetWantsTick());

	First->SetVisualState(Interaction, TEXT("Normal"));
	TestEqual(TEXT("no jump when reversing"), Card->GetRenderOpacity(), .8125f);
	First->AdvanceVisualStates(.25f);
	TestEqual(TEXT("same easing curve traversed backwards"), Card->GetRenderOpacity(), .953125f);
	First->AdvanceVisualStates(.25f);
	TestFalse(TEXT("returns in elapsed time"), First->IsVisualStateTransitioning(Interaction));
	TestEqual(TEXT("base opacity restored"), Card->GetRenderOpacity(), 1.f);
	First->SetVisualState(Interaction, TEXT("Hover"));
	First->AdvanceVisualStates(.5f);
	First->SetVisualState(Interaction, TEXT("Pressed"));
	TestEqual(TEXT("third destination starts at displayed value"), Card->GetRenderOpacity(), .8125f);
	First->AdvanceVisualStates(.25f);
	TestEqual(TEXT("linear fallback begins at the interruption"), Card->GetRenderOpacity(), .40625f);
	First->SetVisualState(Interaction, TEXT("Hover"), false);
	TestEqual(TEXT("snap bypasses remaining transition"), Card->GetRenderOpacity(), .25f);
	TestTrue(TEXT("color reaches visual on a different node"), Label->GetVisual()->GetColor() == FColor(255, 136, 0));
	TestFalse(TEXT("selection still independent"), Badge->GetShown());
	Button->OnClicked.Broadcast();
	TestTrue(TEXT("next wraps to base"), Badge->GetShown());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamVisualStateDiagnosticsTest,
	"DreamGUI.VisualStates.RefusesAmbiguousWritersMissingTargetsAndMalformedEdges",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamVisualStateDiagnosticsTest::RunTest(const FString&)
{
	using namespace DreamVisualStateTestLocal;
	FFixture Shared(FString(Source) + TEXT("\ntimeline Fade {\n    RenderOpacity : 0 = 0, 1 = 1\n}"));
	TestTrue(TEXT("timeline overlap is a warning, separate playback is legal"), Shared.Tree.IsValid()
		&& Shared.Bag.Diagnostics.ContainsByPredicate([](const auto& Diagnostic)
		{
			return !Diagnostic.IsError() && Diagnostic.Code == EDreamUIDiagnosticCode::VisualStateTimelineOverlap;
		}));
	const TCHAR* BadGroups[] = {
		TEXT("states Other { state On {} transition On -> Any = 12ms }"),
		TEXT("states Other { state On { Card.RenderOpacity = 0 } }"),
		TEXT("states Other { state On { Missing.RenderScale = (1, 1, 1) } }"),
		TEXT("states Other { state On {} transition On -> Gone = 1 }"),
		TEXT("states Other { state On {} on Card.OnClicked -> On }"),
		TEXT("states Other { state On {} state On {} }"),
		TEXT("states Other { state On { Card.Color = #FFFFFF } }"),
		TEXT("states Other { state On {} transition On -> Any = -1 }"),
		TEXT("states Other { state On {} transition On -> Any = 1 ease NotAnEase }"),
		TEXT("states Other { state On { Badge.Shown = 0.1 } }"),
		TEXT("states Other { state On {} transition On -> }")
	};
	for (const TCHAR* Bad : BadGroups)
	{
		FFixture Built(FString(Source) + TEXT("\n") + Bad);
		TestTrue(Bad, !Built.Tree.IsValid() && Built.Bag.NumErrors() > 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamVisualStateWriteBackTest,
	"DreamGUI.VisualStates.EditsOnlyTheSelectedOverrideAndRoundTripsStructuralEdits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamVisualStateWriteBackTest::RunTest(const FString&)
{
	using namespace DreamVisualStateTestLocal;
	FFixture Built;
	if (!TestNotNull(*Built.Bag.ToString(), Built.Tree.Get())) return false;
	FDreamVisualStateSet Set = Built.Tree->VisualStates;
	if (!TestTrue(TEXT("compiled declaration shape"), Set.Groups.Num() == 2 && Set.Groups[0].States.Num() == 3
		&& Set.Groups[0].States[1].Overrides.Num() == 2)) return false;
	FString Updated, Error;
	auto Plan = [&]() { return FDreamUIVisualStateWriteBack::Plan(Source, TEXT("StateCard.dui"), *Built.Tree.Get(), Built.Bindings, Set, Updated, Error); };
	TestTrue(TEXT("unmodified set writes"), Plan());
	TestEqualSensitive(TEXT("unmodified bytes"), Updated, FString(Source));
	Set.Groups[0].States[1].Overrides[0].Opacity = .375f;
	TestTrue(TEXT("a changed value is writable"), Plan());
	TestEqualSensitive(TEXT("comments, CRLF, authored color case and transition precision remain"),
		Updated, FString(Source).Replace(TEXT("0.25"), TEXT("0.375")));
	Set.Groups[0].States.AddDefaulted_GetRef().Name = TEXT("Locked");
	Set.Groups[0].Transitions.RemoveAt(1);
	Set.Groups[1].Triggers[0].To = TEXT("On");
	Set.Groups[1].Binding = TEXT("Player.bIsDead");
	if (!TestTrue(TEXT("add state, remove edge, change trigger and bind a group"), Plan()))
	{
		AddError(Error);
		return false;
	}
	FFixture Reloaded(Updated);
	if (!TestNotNull(*Reloaded.Bag.ToString(), Reloaded.Tree.Get())) return false;
	TestEqualSensitive(TEXT("independent rebuild matches the staged authoring model"),
		FDreamUIVisualStateWriteBack::Describe(Reloaded.Tree->VisualStates), FDreamUIVisualStateWriteBack::Describe(Set));
	Set.Groups[1].States[1].Overrides.Add(Set.Groups[0].States[1].Overrides[0]);
	TestFalse(TEXT("conflicting edit refused"), Plan());
	TestEqualSensitive(TEXT("refusal leaves text intact"), Updated, FString(Source));
	return true;
}

#endif
