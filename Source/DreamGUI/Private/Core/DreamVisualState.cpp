// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Core/DreamVisualState.h"

#include "Core/Components/DreamVisual.h"
#include "Core/DreamUserWidget.h"
#include "Core/DreamWidgetTree.h"
#include "UObject/UnrealType.h"

namespace DreamVisualStateLocal
{
	using EProp = EDreamVisualStateProperty;

	bool Identifier(FName Name)
	{
		const FString Text = Name.ToString();
		return !Name.IsNone() && UDreamWidgetTree::SanitizeIdentifier(Text) == Text;
	}

	TArray<FName> ParsePath(const FString& Binding)
	{
		TArray<FString> Words;
		Binding.ParseIntoArray(Words, TEXT("."), false);
		TArray<FName> Path;
		for (const FString& Word : Words)
		{
			if (Word.Len() >= NAME_SIZE)
			{
				return {};
			}
			Path.Emplace(*Word);
		}
		return Path;
	}

	const FMulticastDelegateProperty* FindTrigger(const UDreamWidget* Widget, FName Event)
	{
		const FMulticastDelegateProperty* Delegate = Widget ? FindFProperty<FMulticastDelegateProperty>(Widget->GetClass(), Event) : nullptr;
		return Delegate && Delegate->HasAnyPropertyFlags(CPF_BlueprintAssignable) && Delegate->SignatureFunction
			&& Delegate->SignatureFunction->NumParms == 0 ? Delegate : nullptr;
	}

	bool ValidatePath(const UClass* Scope, const FDreamVisualStateGroup& Group)
	{
		if (Group.Binding.IsEmpty())
		{
			return true;
		}
		const TArray<FName> Path = ParsePath(Group.Binding);
		for (int32 Index = 0; Index < Path.Num(); ++Index)
		{
			if (!Identifier(Path[Index]))
			{
				return false;
			}
			if (!Scope)
			{
				continue; // The text builder has no generated owner class yet.
			}
			const FProperty* Field = Scope->FindPropertyByName(Path[Index]);
			if (!Field || !Field->HasAnyPropertyFlags(CPF_BlueprintVisible) || Field->ArrayDim != 1)
			{
				return false;
			}
			if (Index == Path.Num() - 1)
			{
				const FByteProperty* Byte = CastField<FByteProperty>(Field);
				return Field->IsA<FNameProperty>() || Field->IsA<FStrProperty>() || Field->IsA<FEnumProperty>()
					|| (Byte && Byte->Enum) || (Field->IsA<FBoolProperty>() && Group.States.Num() == 2);
			}
			const FObjectProperty* Object = CastField<FObjectProperty>(Field);
			if (!Object)
			{
				return false;
			}
			Scope = Object->PropertyClass;
		}
		return Path.Num() > 0;
	}

	FName ReadState(UObject* Owner, FName Key, const FDreamVisualStateGroup& Group)
	{
		if (!IsValid(Owner))
		{
			return NAME_None;
		}
		const FProperty* Field = Owner->GetClass()->FindPropertyByName(Key);
		if (!Field || !Field->HasAnyPropertyFlags(CPF_BlueprintVisible))
		{
			return NAME_None;
		}
		if (const FNameProperty* Name = CastField<FNameProperty>(Field))
		{
			return Name->GetPropertyValue_InContainer(Owner);
		}
		if (const FStrProperty* String = CastField<FStrProperty>(Field))
		{
			const FString Value = String->GetPropertyValue_InContainer(Owner);
			return Value.Len() < NAME_SIZE ? FName(*Value, FNAME_Find) : NAME_None;
		}
		if (const FBoolProperty* Bool = CastField<FBoolProperty>(Field))
		{
			return Group.States.Num() == 2 ? Group.States[Bool->GetPropertyValue_InContainer(Owner) ? 1 : 0].Name : NAME_None;
		}
		if (const FEnumProperty* Enum = CastField<FEnumProperty>(Field))
		{
			const int64 Value = Enum->GetUnderlyingProperty()->GetSignedIntPropertyValue(Enum->ContainerPtrToValuePtr<void>(Owner));
			return FName(*Enum->GetEnum()->GetNameStringByValue(Value));
		}
		if (const FByteProperty* Byte = CastField<FByteProperty>(Field))
		{
			if (Byte->Enum)
			{
				return FName(*Byte->Enum->GetNameStringByValue(Byte->GetPropertyValue_InContainer(Owner)));
			}
		}
		return NAME_None;
	}

	FVector4 Channels(const FDreamVisualOverride& Value)
	{
		switch (Value.Property)
		{
		case EProp::RenderOpacity: return FVector4(Value.Opacity, 0, 0, 0);
		case EProp::RenderScale: return FVector4(Value.Scale, 0);
		case EProp::RenderTranslation: return FVector4(Value.Translation, 0);
		case EProp::RenderRotation: return FVector4(Value.Rotation.Pitch, Value.Rotation.Yaw, Value.Rotation.Roll, 0);
		case EProp::Color:
		{
			const FLinearColor Linear = FLinearColor::FromSRGBColor(Value.Color);
			return FVector4(Linear.R, Linear.G, Linear.B, Linear.A);
		}
		case EProp::Shown: return FVector4(static_cast<uint8>(Value.bShown ? EDreamWidgetVisibility::Visible : EDreamWidgetVisibility::Collapsed), 0, 0, 0);
		}
		return FVector4(0, 0, 0, 0);
	}

	void Write(UDreamWidget& Widget, EProp Prop, const FVector4& Values)
	{
		switch (Prop)
		{
		case EProp::RenderOpacity: Widget.SetRenderOpacity(FMath::Clamp(static_cast<float>(Values.X), 0.f, 1.f)); break;
		case EProp::RenderScale: Widget.SetRenderScale(FVector(Values)); break;
		case EProp::RenderTranslation: Widget.SetRenderTranslation(FVector(Values)); break;
		case EProp::RenderRotation: Widget.SetRenderRotation(FRotator(Values.X, Values.Y, Values.Z)); break;
		case EProp::Color:
			if (UDreamVisual* Visual = Widget.GetVisual())
			{
				Visual->SetColor(FLinearColor(Values.X, Values.Y, Values.Z, Values.W).ToFColorSRGB());
			}
			break;
		case EProp::Shown: Widget.SetVisibility(static_cast<EDreamWidgetVisibility>(static_cast<uint8>(Values.X))); break;
		}
	}
}

const FProperty* FDreamVisualOverride::ValueField() const
{
	using EProp = EDreamVisualStateProperty;
	switch (Property)
	{
	case EProp::RenderScale: return StaticStruct()->FindPropertyByName(GET_MEMBER_NAME_CHECKED(FDreamVisualOverride, Scale));
	case EProp::RenderTranslation: return StaticStruct()->FindPropertyByName(GET_MEMBER_NAME_CHECKED(FDreamVisualOverride, Translation));
	case EProp::RenderRotation: return StaticStruct()->FindPropertyByName(GET_MEMBER_NAME_CHECKED(FDreamVisualOverride, Rotation));
	case EProp::Color: return StaticStruct()->FindPropertyByName(GET_MEMBER_NAME_CHECKED(FDreamVisualOverride, Color));
	default: return nullptr;
	}
}

void FDreamVisualOverride::Capture(const UDreamWidget& Widget)
{
	Target = UDreamWidgetTree::MakeWidgetVariableName(&Widget);
	Opacity = Widget.GetRenderOpacity();
	Scale = Widget.GetRenderScale();
	Translation = Widget.GetRenderTranslation();
	Rotation = Widget.GetRenderRotation();
	bShown = Widget.GetShown();
	if (const UDreamVisual* Visual = Widget.GetVisual())
	{
		Color = Visual->GetColor();
	}
}

const FDreamVisualState* FDreamVisualStateGroup::Find(FName State) const
{
	return States.FindByPredicate([State](const FDreamVisualState& Entry) { return Entry.Name == State; });
}

const FDreamVisualTransition* FDreamVisualStateGroup::Route(FName From, FName To, bool& bReverse) const
{
	const FDreamVisualTransition* Winner = nullptr;
	int32 Best = 0;
	bReverse = false;
	for (const FDreamVisualTransition& Edge : Transitions)
	{
		// Exact directed pair, its reverse, destination wildcard, source wildcard, catch-all.
		const int32 Rank = Edge.From == From && Edge.To == To ? 5
			: Edge.From == To && Edge.To == From ? 4
			: Edge.From == TEXT("Any") && Edge.To == To ? 3
			: Edge.From == From && Edge.To == TEXT("Any") ? 2
			: Edge.From == TEXT("Any") && Edge.To == TEXT("Any") ? 1 : 0;
		if (Rank > Best)
		{
			Winner = &Edge;
			Best = Rank;
			bReverse = Rank == 4;
		}
	}
	return Winner;
}

bool FDreamVisualStateSet::Validate(const UDreamWidgetTree& Tree, const UClass* OwnerClass, FString& Error, int32& BadGroup) const
{
	using namespace DreamVisualStateLocal;
	TSet<FName> Names;
	TMap<TPair<FName, EProp>, FName> Owners;
	TMap<FName, TWeakObjectPtr<UDreamWidget>> Targets;
	Tree.BuildVariableNameIndex(Targets);
	for (int32 Index = 0; Index < Groups.Num(); ++Index)
	{
		BadGroup = Index;
		const FDreamVisualStateGroup& Group = Groups[Index];
		auto Fail = [&](const FString& Reason)
		{
			Error = FString::Printf(TEXT("states %s: %s"), *Group.Name.ToString(), *Reason);
			return false;
		};
		if (!Identifier(Group.Name) || Names.Contains(Group.Name) || Group.States.IsEmpty())
		{
			return Fail(TEXT("use a unique group name and declare at least one state"));
		}
		Names.Add(Group.Name);
		if (!ValidatePath(OwnerClass, Group))
		{
			return Fail(FString::Printf(TEXT("'%s' must be a Blueprint-visible name, string, enum or a bool for exactly two states"), *Group.Binding));
		}
		TSet<FName> StateNames;
		for (const FDreamVisualState& State : Group.States)
		{
			if (!Identifier(State.Name) || State.Name == TEXT("Any") || State.Name == TEXT("Next") || StateNames.Contains(State.Name))
			{
				return Fail(FString::Printf(TEXT("invalid or repeated state '%s' (Any and Next are reserved)"), *State.Name.ToString()));
			}
			StateNames.Add(State.Name);
			TSet<TPair<FName, EProp>> Written;
			for (const FDreamVisualOverride& Override : State.Overrides)
			{
				const UDreamWidget* Widget = Targets.FindRef(Override.Target).Get();
				const FString Key = Override.Target.ToString() + TEXT(".") + StaticEnum<EProp>()->GetNameStringByValue(static_cast<int64>(Override.Property));
				if (!Widget || (Override.Property == EProp::Color && !Widget->GetVisual()))
				{
					return Fail(Key + TEXT(" has no matching widget or visual"));
				}
				if (Channels(Override).ContainsNaN() || (Override.Property == EProp::RenderOpacity && (Override.Opacity < 0 || Override.Opacity > 1)))
				{
					return Fail(Key + TEXT(" requires finite values and opacity from 0 to 1"));
				}
				const TPair<FName, EProp> Id(Override.Target, Override.Property);
				if (Written.Contains(Id))
				{
					return Fail(Key + TEXT(" occurs twice in ") + State.Name.ToString());
				}
				Written.Add(Id);
				if (const FName* Existing = Owners.Find(Id); Existing && *Existing != Group.Name)
				{
					return Fail(Key + TEXT(" is already driven by group ") + Existing->ToString());
				}
				Owners.Add(Id, Group.Name);
			}
		}
		TSet<TPair<FName, FName>> Routes;
		for (const FDreamVisualTransition& Edge : Group.Transitions)
		{
			const TPair<FName, FName> Id(Edge.From, Edge.To);
			if ((Edge.From != TEXT("Any") && !Group.Find(Edge.From)) || (Edge.To != TEXT("Any") && !Group.Find(Edge.To))
				|| Routes.Contains(Id) || Edge.Duration < 0 || !FMath::IsFinite(Edge.Duration) || Edge.Ease >= EDreamTweenEase::CurveFloat)
			{
				return Fail(TEXT("use a unique transition between known states, a non-negative duration and a named ease"));
			}
			Routes.Add(Id);
		}
		Routes.Reset();
		for (const FDreamVisualTrigger& Trigger : Group.Triggers)
		{
			const TPair<FName, FName> Id(Trigger.Target, Trigger.Event);
			if (!FindTrigger(Targets.FindRef(Trigger.Target).Get(), Trigger.Event) || Routes.Contains(Id)
				|| (Trigger.To != TEXT("Next") && !Group.Find(Trigger.To)))
			{
				return Fail(Trigger.Target.ToString() + TEXT(".") + Trigger.Event.ToString()
					+ TEXT(" needs a unique no-argument assignable event and a known state or Next"));
			}
			Routes.Add(Id);
		}
	}
	BadGroup = INDEX_NONE;
	Error.Reset();
	return true;
}

void UDreamVisualStateListener::Fire()
{
	if (UDreamVisualStatePlayer* Player = Cast<UDreamVisualStatePlayer>(GetOuter()))
	{
		Player->Set(Group, Destination, true);
	}
}

void UDreamVisualStatePlayer::Initialize(UDreamUserWidget& InOwner, const FDreamVisualStateSet& InSet, bool bPreview)
{
	using namespace DreamVisualStateLocal;
	UDreamWidgetTree* Tree = InOwner.GetWidgetTree();
	if (!Tree || !Cursors.IsEmpty())
	{
		return;
	}
	Owner = &InOwner;
	bPreviewOnly = bPreview;
	SetData = InSet;
	Observer.Initialize(&InOwner, this, FDreamUIBindingObserver::FOnClientChanged::CreateUObject(this, &UDreamVisualStatePlayer::UpdateBinding));
	TMap<FName, TWeakObjectPtr<UDreamWidget>> Targets;
	Tree->BuildVariableNameIndex(Targets);
	Cursors.SetNum(SetData.Groups.Num());
	for (int32 Index = 0; Index < Cursors.Num(); ++Index)
	{
		FCursor& Cursor = Cursors[Index];
		const FDreamVisualStateGroup& Group = SetData.Groups[Index];
		TSet<TPair<FName, EProp>> Seen;
		for (const FDreamVisualState& State : Group.States)
		{
			for (const FDreamVisualOverride& Value : State.Overrides)
			{
				const TPair<FName, EProp> Id(Value.Target, Value.Property);
				UDreamWidget* Target = Targets.FindRef(Value.Target).Get();
				if (!Target || Seen.Contains(Id))
				{
					continue;
				}
				Seen.Add(Id);
				FChannel& Channel = Cursor.Channels.AddDefaulted_GetRef();
				Channel.Target = Target;
				Channel.Base.Property = Value.Property;
				Channel.Base.Capture(*Target);
				Channel.BaseVisibility = static_cast<uint8>(Target->GetVisibility());
			}
		}
		if (!Group.States.IsEmpty())
		{
			Set(Group.Name, Group.States[0].Name, false);
		}
		if (bPreview)
		{
			continue;
		}
		for (const FDreamVisualTrigger& Trigger : Group.Triggers)
		{
			UDreamWidget* Target = Targets.FindRef(Trigger.Target).Get();
			if (const FMulticastDelegateProperty* Event = FindTrigger(Target, Trigger.Event))
			{
				UDreamVisualStateListener* Listener = NewObject<UDreamVisualStateListener>(this);
				Listeners.Add(Listener);
				Listener->Group = Group.Name;
				Listener->Destination = Trigger.To;
				FScriptDelegate Callback;
				Callback.BindUFunction(Listener, GET_FUNCTION_NAME_CHECKED(UDreamVisualStateListener, Fire));
				Event->AddDelegate(MoveTemp(Callback), Target);
			}
		}
		if (!Group.Binding.IsEmpty())
		{
			Cursor.Path = ParsePath(Group.Binding);
			Cursor.bPoll = !DreamUIBindingPath::CanNotifyAlong(InOwner.GetClass(), Cursor.Path);
			if (!Cursor.bPoll)
			{
				Observer.AddPath(Cursor.Path, Index);
			}
			ReadBinding(Index, false);
		}
	}
	Observer.Start();
	SyncTick();
}

void UDreamVisualStatePlayer::ReadBinding(int32 Index, bool bAnimate)
{
	const FCursor& Cursor = Cursors[Index];
	const FDreamVisualStateGroup& Group = SetData.Groups[Index];
	if (!Cursor.Path.IsEmpty() && !Group.States.IsEmpty())
	{
		UObject* Source = DreamUIBindingPath::ResolveOwner(Owner.Get(), Cursor.Path);
		const FName Name = DreamVisualStateLocal::ReadState(Source, Cursor.Path.Last(), Group);
		Set(Group.Name, Group.Find(Name) ? Name : Group.States[0].Name, bAnimate);
	}
}

void UDreamVisualStatePlayer::UpdateBinding(int32 Index)
{
	ReadBinding(Index, true);
}

int32 UDreamVisualStatePlayer::IndexOf(FName Group) const
{
	return SetData.Groups.IndexOfByPredicate([Group](const FDreamVisualStateGroup& Entry) { return Entry.Name == Group; });
}

FName UDreamVisualStatePlayer::Current(FName Group) const
{
	const int32 Index = IndexOf(Group);
	return Cursors.IsValidIndex(Index) ? Cursors[Index].Current : NAME_None;
}

bool UDreamVisualStatePlayer::Playing(FName Group) const
{
	const int32 Index = IndexOf(Group);
	return Cursors.IsValidIndex(Index) && Cursors[Index].Duration > 0;
}

bool UDreamVisualStatePlayer::Set(FName Group, FName State, bool bAnimate)
{
	using namespace DreamVisualStateLocal;
	const int32 Index = IndexOf(Group);
	if (bApplying || !Cursors.IsValidIndex(Index))
	{
		return false;
	}
	FCursor& Cursor = Cursors[Index];
	const FDreamVisualStateGroup& Definition = SetData.Groups[Index];
	if (State == TEXT("Next") && !Definition.States.IsEmpty())
	{
		const int32 Now = Definition.States.IndexOfByPredicate([&](const FDreamVisualState& Item) { return Item.Name == Cursor.Current; });
		State = Definition.States[(Now + 1) % Definition.States.Num()].Name;
	}
	const FDreamVisualState* Destination = Definition.Find(State);
	if (!Destination)
	{
		return false;
	}
	if (State == Cursor.Current && bAnimate)
	{
		return true;
	}
	// Reversing an uninterrupted edge retraces its actual sampled easing curve. A third destination starts
	// from the current rendered values instead, including values changed by an intervening gesture.
	bool bReverse = false;
	const FDreamVisualTransition* Edge = bAnimate ? Definition.Route(Cursor.Current, State, bReverse) : nullptr;
	const bool bRetrace = Edge && Cursor.bCanRetrace && Cursor.Duration > 0 && State == Cursor.Previous;
	const bool bInterrupted = Cursor.Duration > 0;
	Swap(Cursor.Current, Cursor.Previous);
	Cursor.Current = State;
	if (bRetrace)
	{
		Cursor.Elapsed = FMath::Max(0.f, Cursor.Duration - Cursor.Elapsed);
		Cursor.bReverse = !Cursor.bReverse;
		for (FChannel& Channel : Cursor.Channels)
		{
			Swap(Channel.Start, Channel.End);
		}
	}
	else
	{
		Cursor.bCanRetrace = !bInterrupted;
		Cursor.Elapsed = 0;
		Cursor.Duration = Edge ? Edge->Duration : 0;
		Cursor.bReverse = bReverse;
		if (Cursor.Duration > 0)
		{
			Cursor.Curve = UDreamTweener::GetEaseFunction(Edge->Ease);
		}
		for (FChannel& Channel : Cursor.Channels)
		{
			const UDreamWidget* Target = Channel.Target.Get();
			if (!Target)
			{
				continue;
			}
			const FDreamVisualOverride* End = Destination->Overrides.FindByPredicate([&](const FDreamVisualOverride& Item)
			{
				return Item.Target == Channel.Base.Target && Item.Property == Channel.Base.Property;
			});
			FDreamVisualOverride Start;
			Start.Property = Channel.Base.Property;
			Start.Capture(*Target);
			Channel.Start = Channels(Start);
			// A preview starts on a running instance. Its displayed default can itself be an override.
			// Use the original group's baseline for omissions, keeping our snapshot for Stop preview.
			const FChannel* Baseline = &Channel;
			if (!End && bPreviewOnly && Owner.IsValid() && Owner->VisualStatePlayer)
			{
				for (const FCursor& Live : Owner->VisualStatePlayer->Cursors)
				{
					const auto* Match = Live.Channels.FindByPredicate([&](const FChannel& Candidate)
					{
						return Candidate.Target == Channel.Target && Candidate.Base.Property == Channel.Base.Property;
					});
					if (Match)
					{
						Baseline = Match;
						break;
					}
				}
			}
			Channel.End = Channels(End ? *End : Baseline->Base);
			if (Start.Property == EProp::Shown)
			{
				Channel.Start.X = static_cast<uint8>(Target->GetVisibility());
				if (!End)
				{
					Channel.End.X = Baseline->BaseVisibility;
				}
			}
		}
	}
	if (Cursor.Elapsed >= Cursor.Duration)
	{
		Cursor.Duration = 0;
		Apply(Cursor, 1.f);
	}
	SyncTick();
	return true;
}

void UDreamVisualStatePlayer::Apply(FCursor& Cursor, float Alpha)
{
	using namespace DreamVisualStateLocal;
	TGuardValue<bool> Guard(bApplying, true);
	float T = Alpha;
	if (Alpha > 0 && Alpha < 1 && Cursor.Curve.IsBound())
	{
		const float Value = Cursor.Curve.Execute(1.f, 0.f, Cursor.bReverse ? 1.f - Alpha : Alpha, 1.f);
		T = Cursor.bReverse ? 1.f - Value : Value;
	}
	for (const FChannel& Channel : Cursor.Channels)
	{
		if (UDreamWidget* Target = Channel.Target.Get())
		{
			// Discrete properties switch at the end. Never interpolate between visibility enum ordinals.
			if (Alpha >= 1.f)
			{
				Write(*Target, Channel.Base.Property, Channel.End);
			}
			else if (Channel.Base.Property != EProp::Shown)
			{
				Write(*Target, Channel.Base.Property, Channel.Start + (Channel.End - Channel.Start) * T);
			}
		}
	}
}

void UDreamVisualStatePlayer::Restore()
{
	TGuardValue<bool> Guard(bApplying, true);
	for (FCursor& Cursor : Cursors)
	{
		Cursor.Duration = 0;
		for (const FChannel& Channel : Cursor.Channels)
		{
			if (UDreamWidget* Target = Channel.Target.Get())
			{
				if (Channel.Base.Property == EDreamVisualStateProperty::Shown)
				{
					Target->SetVisibility(static_cast<EDreamWidgetVisibility>(Channel.BaseVisibility));
				}
				else
				{
					DreamVisualStateLocal::Write(*Target, Channel.Base.Property, DreamVisualStateLocal::Channels(Channel.Base));
				}
			}
		}
	}
	SyncTick();
}

void UDreamVisualStatePlayer::SyncTick()
{
	const bool bTick = Cursors.ContainsByPredicate([](const FCursor& Cursor) { return Cursor.bPoll || Cursor.Duration > 0; });
	if (bTick != bNeedsTick)
	{
		bNeedsTick = bTick;
		if (!bPreviewOnly && Owner.IsValid())
		{
			Owner->SyncVisualStateTick();
		}
	}
}

void UDreamVisualStatePlayer::Advance(float DeltaTime)
{
	if (!bNeedsTick || bApplying || !FMath::IsFinite(DeltaTime) || DeltaTime < 0)
	{
		return;
	}
	for (int32 Index = 0; Index < Cursors.Num(); ++Index)
	{
		FCursor& Cursor = Cursors[Index];
		if (Cursor.bPoll)
		{
			ReadBinding(Index, true);
		}
		if (Cursor.Duration > 0)
		{
			Cursor.Elapsed += DeltaTime;
			const float Alpha = FMath::Min(Cursor.Elapsed / Cursor.Duration, 1.f);
			if (Alpha >= 1)
			{
				Cursor.Duration = 0;
			}
			Apply(Cursor, Alpha);
		}
	}
	SyncTick();
}

void UDreamUserWidget::InitializeVisualStates()
{
	if (IsValid(WidgetTree) && !WidgetTree->VisualStates.Groups.IsEmpty())
	{
		VisualStatePlayer = NewObject<UDreamVisualStatePlayer>(this);
		VisualStatePlayer->Initialize(*this, WidgetTree->VisualStates);
	}
}

bool UDreamUserWidget::SetVisualState(FName Group, FName State, bool bAnimate)
{
	return VisualStatePlayer && VisualStatePlayer->Set(Group, State, bAnimate);
}

FName UDreamUserWidget::GetVisualState(FName Group) const
{
	return VisualStatePlayer ? VisualStatePlayer->Current(Group) : NAME_None;
}

bool UDreamUserWidget::IsVisualStateTransitioning(FName Group) const
{
	return VisualStatePlayer && VisualStatePlayer->Playing(Group);
}

TArray<FName> UDreamUserWidget::GetVisualStateGroups() const
{
	TArray<FName> Result;
	if (IsValid(WidgetTree))
	{
		for (const FDreamVisualStateGroup& Group : WidgetTree->VisualStates.Groups)
		{
			Result.Add(Group.Name);
		}
	}
	return Result;
}

TArray<FName> UDreamUserWidget::GetVisualStates(FName Group) const
{
	TArray<FName> Result;
	if (IsValid(WidgetTree))
	{
		for (const FDreamVisualStateGroup& Entry : WidgetTree->VisualStates.Groups)
		{
			if (Entry.Name == Group)
			{
				for (const FDreamVisualState& State : Entry.States)
				{
					Result.Add(State.Name);
				}
			}
		}
	}
	return Result;
}

void UDreamUserWidget::AdvanceVisualStates(float DeltaTime)
{
	if (VisualStatePlayer)
	{
		VisualStatePlayer->Advance(DeltaTime);
	}
}

bool UDreamUserWidget::NeedsVisualStateTick() const
{
	return VisualStatePlayer && VisualStatePlayer->NeedsTick();
}

void UDreamUserWidget::SyncVisualStateTick()
{
	if (UDreamUserWidgetEventBridge* Bridge = GetComponent<UDreamUserWidgetEventBridge>())
	{
		Bridge->SyncTickEnabled(GetWantsTick() || NeedsVisualStateTick());
	}
}
