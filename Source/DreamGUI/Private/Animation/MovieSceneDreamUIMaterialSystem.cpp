// Copyright 2019-Present LexLiu. All Rights Reserved.

#include "Animation/MovieSceneDreamUIMaterialSystem.h"

#include "Animation/MovieSceneDreamUIComponentTypes.h"
#include "Animation/DreamUIMaterialSlots.h"
#include "Evaluation/PreAnimatedState/MovieScenePreAnimatedStorageID.inl"

#include "Systems/FloatChannelEvaluatorSystem.h"
#include "Systems/MovieScenePiecewiseDoubleBlenderSystem.h"

#include "Materials/MaterialInstanceDynamic.h"
#include "Core/DreamUIRuntimeObject.h"

#include "DreamGUI.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(MovieSceneDreamUIMaterialSystem)

namespace UE::MovieScene
{

FDreamUIMaterialAccessor::FDreamUIMaterialAccessor(const FDreamUIMaterialKey& InKey)
	: Object(InKey.Object.ResolveObjectPtr())
	, MaterialHandle(InKey.MaterialHandle)
{
}

FDreamUIMaterialAccessor::FDreamUIMaterialAccessor(UObject* InObject, FDreamUIMaterialHandle InDreamGUIMaterialHandle)
	: Object(InObject)
	, MaterialHandle(MoveTemp(InDreamGUIMaterialHandle))
{
	// A complaint, not an assertion. The engine builds one of these for EVERY entity carrying a bound
	// object and a material handle and only then asks operator bool whether it is usable
	// (TApplyMaterialSwitchers::ForEachEntity, TInitializeBoundMaterials::InitializeBoundMaterial), so
	// a material track whose binding has come to rest on an object without the slot -- replaced with
	// another component class, or a sub-object path that now resolves elsewhere -- reaches this
	// constructor before anything could filter it out. UMG's FWidgetMaterialAccessor logs here too.
	if (InObject != nullptr && (!MaterialHandle.IsValid() || !FDreamUIMaterialSlots::HasSlot(InObject, MaterialHandle.GetSlotId())))
	{
		UE_LOG(DreamGUI, Warning, TEXT("A DreamUI material track is bound to '%s' (%s) with material slot '%s', which it does not expose, so it animates no material."),
			*InObject->GetName(), *InObject->GetClass()->GetName(), *MaterialHandle.GetSlotId().ToString());
	}
}

FDreamUIMaterialAccessor::operator bool() const
{
	return IsValid(Object) && MaterialHandle.IsValid()
		&& FDreamUIMaterialSlots::HasSlot(Object, MaterialHandle.GetSlotId());
}

FString FDreamUIMaterialAccessor::ToString() const
{
	return Object != nullptr
		? FString::Printf(TEXT("DreamUIMaterial %s (%s)"), *Object->GetPathName(), *MaterialHandle.GetSlotId().ToString())
		: TEXT("DreamUIMaterial <none>");
}

UMaterialInterface* FDreamUIMaterialAccessor::GetMaterial() const
{
	if (IsValid(Object))
	{
		return FDreamUIMaterialSlots::GetMaterial(Object, MaterialHandle.GetSlotId());
	}
	return nullptr;
}

void FDreamUIMaterialAccessor::SetMaterial(UMaterialInterface* InMaterial) const
{
	if (IsValid(Object))
	{
		FDreamUIMaterialSlots::SetMaterial(Object, MaterialHandle.GetSlotId(), InMaterial);
	}
}

UMaterialInstanceDynamic* FDreamUIMaterialAccessor::CreateDynamicMaterial(UMaterialInterface* InMaterial)
{
	if (InMaterial == nullptr || !IsValid(Object))
	{
		return nullptr;
	}
	// Need to create a new MID, either because the parent has changed, or because one doesn't already exist
	TStringBuilder<128> DynamicName;
	InMaterial->GetFName().ToString(DynamicName);
	DynamicName.Append(TEXT("_Animated"));
	FName UniqueDynamicName = MakeUniqueObjectName(Object, UMaterialInstanceDynamic::StaticClass(), DynamicName.ToString());

	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(InMaterial, Object, UniqueDynamicName);
	// The component keeps it in a property it saves: without the flags, animating an authored widget in
	// the designer would write the instance into the asset.
	MID->SetFlags(DreamUI::RuntimeObjectFlags);
	SetMaterial(MID);
	return MID;
}

FPreAnimatedDreamUIMaterial FPreAnimatedDreamUIMaterialTraits::CachePreAnimatedValue(UObject* Object, const FDreamUIMaterialHandle& Handle)
{
	FPreAnimatedDreamUIMaterial Value;
	const FDreamUIMaterialAccessor Accessor(Object, Handle);
	if (Accessor)
	{
		Value.bInherited = FDreamUIMaterialSlots::IsInherited(Object, Handle.GetSlotId());
		if (!Value.bInherited)
		{
			Value.Previous.SetMaterial(Accessor.GetMaterial());
		}
	}
	return Value;
}

void FPreAnimatedDreamUIMaterialTraits::RestorePreAnimatedValue(const KeyType& Key, const StorageType& Value, const FRestoreStateParams& Params)
{
	const FDreamUIMaterialAccessor Accessor(Key);
	if (Accessor)
	{
		if (Value.bInherited)
		{
			Accessor.SetMaterial(nullptr);
		}
		else if (UMaterialInterface* Previous = Value.Previous.GetMaterial())
		{
			Accessor.SetMaterial(Previous);
		}
	}
}

TAutoRegisterPreAnimatedStorageID<FPreAnimatedDreamUIMaterialSwitcherStorage> FPreAnimatedDreamUIMaterialSwitcherStorage::StorageID;
TAutoRegisterPreAnimatedStorageID<FPreAnimatedDreamUIMaterialParameterStorage> FPreAnimatedDreamUIMaterialParameterStorage::StorageID;

} // namespace UE::MovieScene

UMovieSceneDreamUIMaterialSystem::UMovieSceneDreamUIMaterialSystem(const FObjectInitializer& ObjInit)
	: Super(ObjInit)
{
	using namespace UE::MovieScene;

	FBuiltInComponentTypes*          BuiltInComponents = FBuiltInComponentTypes::Get();
	FMovieSceneDreamUIComponentTypes*    DreamGUIComponents  = FMovieSceneDreamUIComponentTypes::Get();
	FMovieSceneTracksComponentTypes* TracksComponents  = FMovieSceneTracksComponentTypes::Get();

	RelevantComponent = DreamGUIComponents->DreamUIMaterialHandle;
	Phase = ESystemPhase::Instantiation;

	if (HasAnyFlags(RF_ClassDefaultObject))
	{
		DefineComponentConsumer(GetClass(), BuiltInComponents->ObjectResult);
		DefineComponentConsumer(GetClass(), BuiltInComponents->BoundObject);
		DefineComponentProducer(GetClass(), TracksComponents->BoundMaterial);
		DefineImplicitPrerequisite(UMovieSceneCachePreAnimatedStateSystem::StaticClass(), GetClass());
	}
}

void UMovieSceneDreamUIMaterialSystem::OnLink()
{
	using namespace UE::MovieScene;

	FBuiltInComponentTypes*       BuiltInComponents = FBuiltInComponentTypes::Get();
	FMovieSceneDreamUIComponentTypes* DreamUIComponents  = FMovieSceneDreamUIComponentTypes::Get();

	SystemImpl.MaterialSwitcherStorage = Linker->PreAnimatedState.GetOrCreateStorage<FPreAnimatedDreamUIMaterialSwitcherStorage>();
	SystemImpl.MaterialParameterStorage = Linker->PreAnimatedState.GetOrCreateStorage<FPreAnimatedDreamUIMaterialParameterStorage>();

	SystemImpl.OnLink(Linker, BuiltInComponents->BoundObject, DreamUIComponents->DreamUIMaterialHandle);
}

void UMovieSceneDreamUIMaterialSystem::OnUnlink()
{
	SystemImpl.OnUnlink(Linker);
}

void UMovieSceneDreamUIMaterialSystem::OnRun(FSystemTaskPrerequisites& InPrerequisites, FSystemSubsequentTasks& Subsequents)
{
	using namespace UE::MovieScene;

	FBuiltInComponentTypes*       BuiltInComponents = FBuiltInComponentTypes::Get();
	FMovieSceneDreamUIComponentTypes* DreamUIComponents  = FMovieSceneDreamUIComponentTypes::Get();

	SystemImpl.OnRun(Linker, BuiltInComponents->BoundObject, DreamUIComponents->DreamUIMaterialHandle, InPrerequisites, Subsequents);
}

void UMovieSceneDreamUIMaterialSystem::SavePreAnimatedState(const FPreAnimationParameters& InParameters)
{
	using namespace UE::MovieScene;

	FBuiltInComponentTypes*       BuiltInComponents = FBuiltInComponentTypes::Get();
	FMovieSceneDreamUIComponentTypes* DreamUIComponents  = FMovieSceneDreamUIComponentTypes::Get();

	SystemImpl.SavePreAnimatedState(Linker, BuiltInComponents->BoundObject, DreamUIComponents->DreamUIMaterialHandle, InParameters);
}
