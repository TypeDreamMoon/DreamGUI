// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Text/DreamUIVisualStateWriteBack.h"

#include "Core/DreamWidgetTree.h"
#include "Text/DreamUISourceFile.h"
#include "Text/DreamUITextBuilder.h"
#include "Text/DreamUIValueFormat.h"
#include "UObject/UnrealType.h"

namespace DreamVisualStateWriteBackLocal
{
	FString Print(const FDreamVisualOverride& Item)
	{
		FString Literal;
		if (const FProperty* Field = Item.ValueField())
		{
			DreamUIValueFormat::Print(Field, Field->ContainerPtrToValuePtr<void>(&Item), Literal);
		}
		else if (Item.Property == EDreamVisualStateProperty::Shown)
		{
			Literal = Item.bShown ? TEXT("true") : TEXT("false");
		}
		else
		{
			Literal = DreamUIValueFormat::PrintScalar(Item.Opacity, true);
		}
		const FString Property = StaticEnum<EDreamVisualStateProperty>()->GetNameStringByValue(static_cast<int64>(Item.Property));
		return FString::Printf(TEXT("%s.%s = %s"), *Item.Target.ToString(), *Property, *Literal);
	}

	FString Print(const FDreamVisualTransition& Edge)
	{
		return FString::Printf(TEXT("transition %s -> %s = %s ease %s"), *Edge.From.ToString(), *Edge.To.ToString(),
			*DreamUIValueFormat::PrintScalar(Edge.Duration, true),
			*StaticEnum<EDreamTweenEase>()->GetNameStringByValue(static_cast<int64>(Edge.Ease)));
	}

	FString Print(const FDreamVisualTrigger& Trigger)
	{
		return FString::Printf(TEXT("on %s.%s -> %s"), *Trigger.Target.ToString(), *Trigger.Event.ToString(), *Trigger.To.ToString());
	}

	FString Print(const FDreamVisualState& State)
	{
		FString Result = FString::Printf(TEXT("state %s {"), *State.Name.ToString());
		for (const auto& Item : State.Overrides)
		{
			Result += TEXT("\n        ") + Print(Item);
		}
		return Result + (State.Overrides.IsEmpty() ? TEXT("}") : TEXT("\n    }"));
	}

	FString Print(const FDreamVisualStateGroup& Group)
	{
		FString Result = TEXT("states ") + Group.Name.ToString();
		if (!Group.Binding.IsEmpty())
		{
			Result += TEXT(" <- ") + Group.Binding;
		}
		Result += TEXT(" {");
		for (const auto& State : Group.States)
		{
			Result += TEXT("\n    ") + Print(State);
		}
		for (const auto& Edge : Group.Transitions)
		{
			Result += TEXT("\n    ") + Print(Edge);
		}
		for (const auto& Trigger : Group.Triggers)
		{
			Result += TEXT("\n    ") + Print(Trigger);
		}
		return Result + TEXT("\n}");
	}

	struct FEdit
	{
		int32 Start;
		int32 End;
		FString Text;
	};

	// Work against original token offsets. Appends to the same closing brace are accumulated in source order.
	struct FPlanner
	{
		TArray<FEdit> Edits;
		void Replace(int32 Start, int32 End, const FString& Text)
		{
			Edits.Add(FEdit{Start, End, Text});
		}

		template<typename TSpan, typename TData>
		void Diff(const TArray<TSpan>& Spans, const TArray<TData>& Before, const TArray<TData>& After,
			const TCHAR* Prefix, FString& Tail)
		{
			for (int32 Index = 0; Index < Spans.Num(); ++Index)
			{
				const auto& Span = Spans[Index];
				if (!After.IsValidIndex(Index))
				{
					Replace(Span.Start, Span.End, FString());
				}
				else if (Print(Before[Index]) != Print(After[Index]))
				{
					Change(Span, Before[Index], After[Index]);
				}
			}
			for (int32 Index = Spans.Num(); Index < After.Num(); ++Index)
			{
				Tail += Prefix + Print(After[Index]);
			}
		}

		template<typename TSpan, typename TData>
		void Change(const TSpan& Span, const TData&, const TData& New)
		{
			Replace(Span.Start, Span.End, Print(New));
		}

		void Change(const FDreamUIVisualGroup::FState& Span, const FDreamVisualState& Old, const FDreamVisualState& New)
		{
			if (Old.Name != New.Name)
			{
				return Replace(Span.Start, Span.End, Print(New));
			}
			FString Tail;
			Diff(Span.Overrides, Old.Overrides, New.Overrides, TEXT("\n        "), Tail);
			if (!Tail.IsEmpty())
			{
				Replace(Span.End - 1, Span.End - 1, Tail + TEXT("\n    "));
			}
		}

		void Change(const FDreamUIVisualGroup& Span, const FDreamVisualStateGroup& Old, const FDreamVisualStateGroup& New)
		{
			if (Old.Name != New.Name || Old.Binding != New.Binding)
			{
				return Replace(Span.Start, Span.End, Print(New));
			}
			FString Tail;
			Diff(Span.States, Old.States, New.States, TEXT("\n    "), Tail);
			Diff(Span.Transitions, Old.Transitions, New.Transitions, TEXT("\n    "), Tail);
			Diff(Span.Triggers, Old.Triggers, New.Triggers, TEXT("\n    "), Tail);
			if (!Tail.IsEmpty())
			{
				Replace(Span.End - 1, Span.End - 1, Tail + TEXT("\n"));
			}
		}
	};
}

FString FDreamUIVisualStateWriteBack::Describe(const FDreamVisualStateSet& Set)
{
	FString Result;
	for (const FDreamVisualStateGroup& Group : Set.Groups)
	{
		Result += DreamVisualStateWriteBackLocal::Print(Group) + TEXT("\n");
	}
	return Result;
}

bool FDreamUIVisualStateWriteBack::Plan(const FString& Source, const FString& Filename, const UDreamWidgetTree& Tree,
	TConstArrayView<FDreamWidgetPropertyBinding> Bindings, const FDreamVisualStateSet& Desired, FString& Updated, FString& Error)
{
	using namespace DreamVisualStateWriteBackLocal;
	Updated = Source;
	int32 BadGroup;
	if (!Desired.Validate(Tree, nullptr, Error, BadGroup))
	{
		return false;
	}
	auto Read = [&](const FString& Text, FDreamUIAst& Ast, FDreamVisualStateSet& Values)
	{
		FDreamUIDiagnosticBag Bag;
		if (!FDreamUISourceFile::Parse(Text, Filename, Ast, Bag, FDreamUISourceFile::MakeFileImportReader())
			|| !FDreamUITextBuilder::BuildVisualStates(Ast, Tree, Bindings, Values, Bag))
		{
			const auto* Problem = Bag.Diagnostics.FindByPredicate([](const auto& Item) { return Item.IsError(); });
			Error = Problem ? Problem->ToString() : TEXT("Cannot read visual states in this source.");
			return false;
		}
		return true;
	};
	FDreamUIAst Ast;
	FDreamVisualStateSet Before;
	if (!Read(Source, Ast, Before))
	{
		return false;
	}
	if (Describe(Before) != Describe(Tree.VisualStates))
	{
		Error = TEXT("The source and the template have different visual states. Compile and reload before applying edits.");
		return false;
	}
	FPlanner Planner;
	FString Tail;
	Planner.Diff(Ast.VisualGroups, Before.Groups, Desired.Groups, TEXT("\n\n"), Tail);
	if (!Tail.IsEmpty())
	{
		Planner.Replace(Source.Len(), Source.Len(), Tail + TEXT("\n"));
	}
	FString Candidate = Source;
	const bool bCRLF = Source.Contains(TEXT("\r\n"));
	Planner.Edits.Sort([](const FEdit& A, const FEdit& B) { return A.Start > B.Start; });
	for (const FEdit& Edit : Planner.Edits)
	{
		Candidate.RemoveAt(Edit.Start, Edit.End - Edit.Start, EAllowShrinking::No);
		Candidate.InsertAt(Edit.Start, bCRLF ? Edit.Text.Replace(TEXT("\n"), TEXT("\r\n")) : Edit.Text);
	}
	FDreamUIAst Check;
	FDreamVisualStateSet RoundTrip;
	if (!Read(Candidate, Check, RoundTrip))
	{
		return false;
	}
	if (Describe(RoundTrip) != Describe(Desired))
	{
		Error = TEXT("The edited states would change on reload. No source was written.");
		return false;
	}
	Updated = MoveTemp(Candidate);
	return true;
}
