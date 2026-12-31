// Copyright 2019-Present LexLiu. All Rights Reserved.

#pragma once

#include "EntitySystem/MovieSceneEntitySystem.h"
#include "Evaluation/PreAnimatedState/MovieScenePreAnimatedStateStorage.h"

#include "Systems/MovieSceneMaterialSystem.h"
#include "MovieSceneDreamUIComponentTypes.h"

#include "MovieSceneDreamUIMaterialSystem.generated.h"

class UMaterialInstanceDynamic;
class UMovieScenePiecewiseDoubleBlenderSystem;

namespace UE::MovieScene
{

struct FDreamUIMaterialKey
{
	FObjectKey Object;
	FDreamUIMaterialHandle MaterialHandle;

	friend uint32 GetTypeHash(const FDreamUIMaterialKey& In)
	{
		uint32 Accumulator = GetTypeHash(In.Object);
		Accumulator ^= GetTypeHash(In.MaterialHandle);
		return Accumulator;
	}
	friend bool operator==(const FDreamUIMaterialKey& A, const FDreamUIMaterialKey& B)
	{
		return A.Object == B.Object && A.MaterialHandle == B.MaterialHandle;
	}
};

struct DREAMGUI_API FDreamUIMaterialAccessor
{
	using KeyType = FDreamUIMaterialKey;

	/** Any bound object exposing the slot (Visual, Behaviour, ...), not only UDreamVisualBatchMesh. */
	UObject* Object = nullptr;
	FDreamUIMaterialHandle MaterialHandle;

	FDreamUIMaterialAccessor(const FDreamUIMaterialKey& InKey);
	FDreamUIMaterialAccessor(UObject* InObject, FDreamUIMaterialHandle InDreamGUIMaterialHandle);

	explicit operator bool() const;

	UMaterialInterface* GetMaterial() const;
	void SetMaterial(UMaterialInterface* InMaterial) const;
	UMaterialInstanceDynamic* CreateDynamicMaterial(UMaterialInterface* InMaterial);
	FString ToString() const;
};

/** Keep inherited slots distinct from explicit overrides, even when both resolve to the same material. */
struct FPreAnimatedDreamUIMaterial
{
	FMovieScenePreAnimatedMaterialParameters Previous;
	bool bInherited = false;

	friend void AddReferencedObjectForComponent(FReferenceCollector* Collector, FPreAnimatedDreamUIMaterial* Value)
	{
		UE::MovieScene::AddReferencedObjectForComponent(Collector, &Value->Previous);
	}
};

// The engine's default traits cache the resolved material and never restore null. For an inherited
// slot we still animate the resolved material, but release the override when the track finishes.
template<>
struct TPreAnimatedMaterialTraits<FDreamUIMaterialAccessor, UObject*, FDreamUIMaterialHandle> : FBoundObjectPreAnimatedStateTraits
{
	using KeyType = FDreamUIMaterialKey;
	using StorageType = FPreAnimatedDreamUIMaterial;
	static_assert(THasAddReferencedObjectForComponent<StorageType>::Value, "Sequencer must trace the saved material.");

	static StorageType CachePreAnimatedValue(UObject* Object, const FDreamUIMaterialHandle& Handle);
	static void RestorePreAnimatedValue(const KeyType& Key, const StorageType& Value, const FRestoreStateParams& Params);
};

using FPreAnimatedDreamUIMaterialTraits          = TPreAnimatedMaterialTraits<FDreamUIMaterialAccessor, UObject*, FDreamUIMaterialHandle>;
using FPreAnimatedDreamUIMaterialParameterTraits = TPreAnimatedMaterialParameterTraits<FDreamUIMaterialAccessor, UObject*, FDreamUIMaterialHandle>;

struct FPreAnimatedDreamUIMaterialSwitcherStorage
	: public TPreAnimatedStateStorage<TPreAnimatedMaterialTraits<FDreamUIMaterialAccessor, UObject*, FDreamUIMaterialHandle>>
{
	static TAutoRegisterPreAnimatedStorageID<FPreAnimatedDreamUIMaterialSwitcherStorage> StorageID;
};

struct FPreAnimatedDreamUIMaterialParameterStorage
	: public TPreAnimatedStateStorage<TPreAnimatedMaterialParameterTraits<FDreamUIMaterialAccessor, UObject*, FDreamUIMaterialHandle>>
{
	static TAutoRegisterPreAnimatedStorageID<FPreAnimatedDreamUIMaterialParameterStorage> StorageID;
};

} // namespace UE::MovieScene


UCLASS(MinimalAPI)
class UMovieSceneDreamUIMaterialSystem
	: public UMovieSceneEntitySystem
	, public IMovieScenePreAnimatedStateSystemInterface
{
public:

	GENERATED_BODY()

	UMovieSceneDreamUIMaterialSystem(const FObjectInitializer& ObjInit);

private:

	virtual void OnLink() override;
	virtual void OnUnlink() override;
	virtual void OnRun(FSystemTaskPrerequisites& InPrerequisites, FSystemSubsequentTasks& Subsequents) override;

	virtual void SavePreAnimatedState(const FPreAnimationParameters& InParameters) override;

private:

	UE::MovieScene::TMovieSceneMaterialSystem<UE::MovieScene::FDreamUIMaterialAccessor, UObject*, FDreamUIMaterialHandle> SystemImpl;
};
