// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "DreamScreenWidgetTestTypes.h"
#include "Core/Components/DreamWidget.h"

int32 UDreamScreenWidgetTestRegisterBehaviour::RegisterCount = 0;
int32 UDreamScreenWidgetTestRegisterBehaviour::AwakeCount = 0;
bool UDreamScreenWidgetTestRegisterBehaviour::bTargetBoundAtRegister = false;
bool UDreamScreenWidgetTestRegisterBehaviour::bTargetBoundAtAwake = false;
TWeakObjectPtr<USceneComponent> UDreamScreenWidgetTestRegisterBehaviour::LastTargetAtRegister;

void UDreamScreenWidgetTestRegisterBehaviour::RecordTarget(bool& bOutBound, TWeakObjectPtr<USceneComponent>* OutTarget)
{
	bOutBound = false;
	if (OutTarget != nullptr)
	{
		*OutTarget = nullptr;
	}
	UDreamWidget* Widget = GetWidget();
	UDreamUserWidget* Owner = Widget != nullptr ? Widget->GetTypedOuter<UDreamUserWidget>() : nullptr;
	if (Owner != nullptr)
	{
		if (UDreamScreenWidgetTestTargetVM* VM = Cast<UDreamScreenWidgetTestTargetVM>(Owner->GetViewModel(TEXT("TargetVM"))))
		{
			bOutBound = VM->Target != nullptr;
			if (OutTarget != nullptr)
			{
				*OutTarget = VM->Target;
			}
		}
	}
}

void UDreamScreenWidgetTestRegisterBehaviour::OnRegister()
{
	Super::OnRegister();
	++RegisterCount;
	RecordTarget(bTargetBoundAtRegister, &LastTargetAtRegister);
}

void UDreamScreenWidgetTestRegisterBehaviour::Awake()
{
	Super::Awake();
	++AwakeCount;
	RecordTarget(bTargetBoundAtAwake, nullptr);
}
