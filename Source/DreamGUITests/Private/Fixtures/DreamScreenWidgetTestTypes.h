// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "Core/DreamUIBehaviour.h"
#include "Core/DreamUserWidget.h"
#include "ViewModel/DreamViewModel.h"
#include "DreamScreenWidgetTestTypes.generated.h"

class USceneComponent;
class UCameraComponent;

/**
 * Native stand-in for the ScreenSpaceIndicator example's VM_IndicatorTarget: exposes the
 * SetTarget(SceneComponent) helper the screen widget component binds to, plus deliberately
 * mismatched functions used to pin the setter-signature guard.
 */
UCLASS(BlueprintType, Transient)
class UDreamScreenWidgetTestTargetVM : public UDreamViewModel
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly, Category = "Test")
	TObjectPtr<USceneComponent> Target;

	UPROPERTY(BlueprintReadOnly, Category = "Test")
	int32 SetTargetCallCount = 0;

	UFUNCTION(BlueprintCallable, Category = "Test")
	void SetTarget(USceneComponent* InTarget)
	{
		Target = InTarget;
		++SetTargetCallCount;
	}

	mutable int32 ReadCount = 0;
	mutable bool bBoundOnFirstRead = false;

	UFUNCTION(BlueprintPure, Category = "Test")
	bool HasMarkerTarget() const
	{
		if (ReadCount++ == 0) { bBoundOnFirstRead = Target != nullptr; }
		return Target != nullptr;
	}

	/** Wrong arity: two object parameters instead of one. */
	UFUNCTION(BlueprintCallable, Category = "Test")
	void WrongArity(USceneComponent* InTarget, USceneComponent* InOther)
	{
		Target = InTarget;
		++SetTargetCallCount;
	}

	/** Has a return value. */
	UFUNCTION(BlueprintCallable, Category = "Test")
	int32 WrongReturn(USceneComponent* InTarget)
	{
		Target = InTarget;
		++SetTargetCallCount;
		return 1;
	}

	/** A camera is a scene component, but cannot receive the marker. */
	UFUNCTION(BlueprintCallable, Category = "Test")
	void WrongComponent(UCameraComponent* InCamera)
	{
		++SetTargetCallCount;
	}

	/** Wrong parameter type: not a SceneComponent. */
	UFUNCTION(BlueprintCallable, Category = "Test")
	void WrongType(UObject* InTarget)
	{
		++SetTargetCallCount;
	}
};

/**
 * A behaviour that records, at hierarchy registration (OnRegister) and again at Awake, whether
 * the viewmodel target was already bound. The getter above records the earlier binding evaluation.
 */
UCLASS(BlueprintType, Transient)
class UDreamScreenWidgetTestRegisterBehaviour : public UDreamUIBehaviour
{
	GENERATED_BODY()

public:
	static int32 RegisterCount;
	static int32 AwakeCount;
	static bool bTargetBoundAtRegister;
	static bool bTargetBoundAtAwake;
	static TWeakObjectPtr<USceneComponent> LastTargetAtRegister;

	virtual void OnRegister() override;
	virtual void Awake() override;

private:
	void RecordTarget(bool& bOutBound, TWeakObjectPtr<USceneComponent>* OutTarget);
};
