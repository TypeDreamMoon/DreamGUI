// Copyright 2019-Present LexLiu. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectMacros.h"
#include "EntitySystem/IMovieSceneEntityProvider.h"
#include "Sections/MovieSceneParameterSection.h"
#include "Tracks/MovieSceneMaterialTrack.h"
#include "MovieSceneDreamUIMaterialTrack.generated.h"

/**
 * Material track for DreamGUI components. PropertyName holds a registered material slot id
 * (see FDreamUIMaterialSlots), such as Brush.ResourceObject or OverrideMaterial.
 */
UCLASS(MinimalAPI)
class UMovieSceneDreamUIMaterialTrack
	: public UMovieSceneMaterialTrack
	, public IMovieSceneEntityProvider
	, public IMovieSceneParameterSectionExtender
{
	GENERATED_BODY()

public:
	UMovieSceneDreamUIMaterialTrack(const FObjectInitializer& ObjectInitializer);

	virtual void PostLoad() override;

	// UMovieSceneTrack interface
	virtual FName GetTrackName() const override;

	virtual bool SupportsType(TSubclassOf<UMovieSceneSection> SectionClass) const override;
	virtual UMovieSceneSection* CreateNewSection() override;
	
	/*~ IMovieSceneEntityProvider */
	virtual void ImportEntityImpl(UMovieSceneEntitySystemLinker* EntityLinker, const FEntityImportParams& Params, FImportedEntity* OutImportedEntity) override;
	virtual bool PopulateEvaluationFieldImpl(const TRange<FFrameNumber>& EffectiveRange, const FMovieSceneEvaluationFieldEntityMetaData& InMetaData, FMovieSceneEntityComponentFieldBuilder* OutFieldBuilder) override;

	/*~ IMovieSceneParameterSectionExtender */
	virtual void ExtendEntityImpl(UMovieSceneParameterSection* Section, UMovieSceneEntitySystemLinker* EntityLinker, const UE::MovieScene::FEntityImportParams& Params, UE::MovieScene::FImportedEntity* OutImportedEntity) override;

#if WITH_EDITORONLY_DATA
	virtual FText GetDefaultDisplayName() const override;
#endif

public:

	/** Gets the material slot id on the bound object. */
	const FName& GetPropertyName() const { return PropertyName; }

	/** Sets the material slot id on the bound object. */
	DREAMGUI_API void SetPropertyName(FName InPropertyName);

private:

	/** The material slot id on the bound object (formerly the leaf property name of Image's brush). */
	UPROPERTY()
	FName PropertyName;
	/** The name of this track, generated from the material slot id. */
	UPROPERTY()
	FName TrackName;
};
