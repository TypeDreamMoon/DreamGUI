// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/DreamUIBindingObserver.h"
#include "DreamTweener.h"
#include "DreamVisualState.generated.h"

class UDreamWidget;
class UDreamUserWidget;
class UDreamWidgetTree;
class UDreamVisualStatePlayer;

/** Properties with paired live readers and invalidating setters. */
UENUM()
enum class EDreamVisualStateProperty : uint8
{
	RenderOpacity,
	RenderScale,
	RenderTranslation,
	RenderRotation,
	Color,
	Shown
};

USTRUCT()
struct DREAMGUI_API FDreamVisualOverride
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Visual States")
	FName Target;
	UPROPERTY(EditAnywhere, Category="Visual States")
	EDreamVisualStateProperty Property = EDreamVisualStateProperty::RenderOpacity;
	UPROPERTY(EditAnywhere, Category="Visual States", meta=(EditCondition="Property == EDreamVisualStateProperty::RenderOpacity", EditConditionHides, ClampMin="0", ClampMax="1"))
	float Opacity = 1.f;
	UPROPERTY(EditAnywhere, Category="Visual States", meta=(EditCondition="Property == EDreamVisualStateProperty::RenderScale", EditConditionHides))
	FVector Scale = FVector::OneVector;
	UPROPERTY(EditAnywhere, Category="Visual States", meta=(EditCondition="Property == EDreamVisualStateProperty::RenderTranslation", EditConditionHides))
	FVector Translation = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category="Visual States", meta=(EditCondition="Property == EDreamVisualStateProperty::RenderRotation", EditConditionHides))
	FRotator Rotation = FRotator::ZeroRotator;
	UPROPERTY(EditAnywhere, Category="Visual States", meta=(EditCondition="Property == EDreamVisualStateProperty::Color", EditConditionHides))
	FColor Color = FColor::White;
	UPROPERTY(EditAnywhere, Category="Visual States", meta=(EditCondition="Property == EDreamVisualStateProperty::Shown", EditConditionHides))
	bool bShown = true;

	void Capture(const UDreamWidget& Widget);
	const FProperty* ValueField() const;
};

USTRUCT()
struct DREAMGUI_API FDreamVisualState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Visual States")
	FName Name;
	UPROPERTY(EditAnywhere, Category="Visual States", meta=(TitleProperty="Target"))
	TArray<FDreamVisualOverride> Overrides;
};

USTRUCT()
struct DREAMGUI_API FDreamVisualTransition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Visual States")
	FName From = TEXT("Any");
	UPROPERTY(EditAnywhere, Category="Visual States")
	FName To = TEXT("Any");
	UPROPERTY(EditAnywhere, Category="Visual States", meta=(ClampMin="0", Units="s"))
	float Duration = 0.2f;
	UPROPERTY(EditAnywhere, Category="Visual States")
	EDreamTweenEase Ease = EDreamTweenEase::OutCubic;
};

USTRUCT()
struct DREAMGUI_API FDreamVisualTrigger
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Visual States")
	FName Target;
	UPROPERTY(EditAnywhere, Category="Visual States")
	FName Event = TEXT("OnClicked");
	UPROPERTY(EditAnywhere, Category="Visual States")
	FName To = TEXT("Next");
};

USTRUCT()
struct DREAMGUI_API FDreamVisualStateGroup
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Visual States")
	FName Name;
#if WITH_EDITORONLY_DATA
	UPROPERTY()
	int32 SourceLine = 0;
#endif
	/** Optional dotted path to a Blueprint-visible property, e.g. Equipment.bLocked. */
	UPROPERTY(EditAnywhere, Category="Visual States")
	FString Binding;
	/** First state is the default. An omitted property restores the value before the group started. */
	UPROPERTY(EditAnywhere, Category="Visual States", meta=(TitleProperty="Name"))
	TArray<FDreamVisualState> States;
	UPROPERTY(EditAnywhere, Category="Visual States", meta=(TitleProperty="To"))
	TArray<FDreamVisualTransition> Transitions;
	UPROPERTY(EditAnywhere, Category="Visual States", meta=(TitleProperty="Event"))
	TArray<FDreamVisualTrigger> Triggers;

	const FDreamVisualState* Find(FName State) const;
	const FDreamVisualTransition* Route(FName From, FName To, bool& bReverse) const;
};

USTRUCT()
struct DREAMGUI_API FDreamVisualStateSet
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Visual States", meta=(TitleProperty="Name"))
	TArray<FDreamVisualStateGroup> Groups;

	/** Shared by the compiler and by the designer before applying an edit. */
	bool Validate(const UDreamWidgetTree& Tree, const UClass* OwnerClass, FString& Error, int32& BadGroup) const;
};

UCLASS(Transient)
class UDreamVisualStateListener : public UObject
{
	GENERATED_BODY()

public:
	FName Group;
	FName Destination;

	UFUNCTION()
	void Fire();
};

/** Per-instance cursors. The editor can also play a working copy on its transient preview tree. */
UCLASS(Transient)
class DREAMGUI_API UDreamVisualStatePlayer : public UObject
{
	GENERATED_BODY()

public:
	void Initialize(UDreamUserWidget& InOwner, const FDreamVisualStateSet& InSet, bool bPreview = false);
	bool Set(FName Group, FName State, bool bAnimate);
	FName Current(FName Group) const;
	bool Playing(FName Group) const;
	void Advance(float DeltaTime);
	void Restore();
	bool NeedsTick() const { return bNeedsTick; }

private:
	struct FChannel
	{
		TWeakObjectPtr<UDreamWidget> Target;
		FDreamVisualOverride Base;
		FVector4 Start = FVector4(0, 0, 0, 0);
		FVector4 End = FVector4(0, 0, 0, 0);
		uint8 BaseVisibility = 0;
	};
	struct FCursor
	{
		TArray<FChannel> Channels;
		TArray<FName> Path;
		FName Current;
		FName Previous;
		float Elapsed = 0;
		float Duration = 0;
		FDreamTweenFunction Curve;
		bool bReverse = false;
		bool bPoll = false;
		bool bCanRetrace = false;
	};

	UPROPERTY(Transient)
	TArray<TObjectPtr<UDreamVisualStateListener>> Listeners;

	TWeakObjectPtr<UDreamUserWidget> Owner;
	FDreamVisualStateSet SetData;
	TArray<FCursor> Cursors;
	FDreamUIBindingObserver Observer;
	bool bNeedsTick = false;
	bool bPreviewOnly = false;
	bool bApplying = false;

	void UpdateBinding(int32 Index);
	void ReadBinding(int32 Index, bool bAnimate);
	void SyncTick();
	void Apply(FCursor& Cursor, float Alpha);
	int32 IndexOf(FName Group) const;
};
