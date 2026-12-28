// Copyright 2019-Present LexLiu. All Rights Reserved.

#include "Animation/MovieSceneDreamUIMaterialTrack.h"
#include "Animation/MovieSceneDreamUIComponentTypes.h"
#include "EntitySystem/BuiltInComponentTypes.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(MovieSceneDreamUIMaterialTrack)
#include "EntitySystem/MovieSceneEntitySystemLinker.h"

UMovieSceneDreamUIMaterialTrack::UMovieSceneDreamUIMaterialTrack(const FObjectInitializer& ObjectInitializer)
: Super(ObjectInitializer)
{

}

void UMovieSceneDreamUIMaterialTrack::PostLoad()
{
	Super::PostLoad();
	// Earlier builds stored the leaf name of Image.Brush.ResourceObject as the property name.
	if (PropertyName == FName(TEXT("ResourceObject")))
	{
		PropertyName = FName(TEXT("Brush.ResourceObject"));
		TrackName = PropertyName;
	}
}

bool UMovieSceneDreamUIMaterialTrack::SupportsType(TSubclassOf<UMovieSceneSection> SectionClass) const
{
	return SectionClass == UMovieSceneParameterSection::StaticClass();
}

UMovieSceneSection* UMovieSceneDreamUIMaterialTrack::CreateNewSection()
{
	UMovieSceneSection* NewSection = NewObject<UMovieSceneParameterSection>(this, NAME_None, RF_Transactional);
	NewSection->SetBlendType(EMovieSceneBlendType::Absolute);
	NewSection->SetRange(TRange<FFrameNumber>::All());
	return NewSection;
}

void UMovieSceneDreamUIMaterialTrack::ImportEntityImpl(UMovieSceneEntitySystemLinker* EntityLinker, const FEntityImportParams& Params, FImportedEntity* OutImportedEntity)
{
	// These tracks don't define any entities for themselves
	checkf(false, TEXT("This track should never have created entities for itself - this assertion indicates an error in the entity-component field"));
}

void UMovieSceneDreamUIMaterialTrack::ExtendEntityImpl(UMovieSceneParameterSection* Section, UMovieSceneEntitySystemLinker* EntityLinker, const UE::MovieScene::FEntityImportParams& Params, UE::MovieScene::FImportedEntity* OutImportedEntity)
{
	using namespace UE::MovieScene;

	FBuiltInComponentTypes* BuiltInComponents = FBuiltInComponentTypes::Get();
	FMovieSceneDreamUIComponentTypes* DreamUIComponents = FMovieSceneDreamUIComponentTypes::Get();

	// Material parameters are always absolute blends for the time being
	OutImportedEntity->AddBuilder(
		FEntityBuilder()
		.Add(DreamUIComponents->DreamUIMaterialPath, FDreamUIMaterialPath(PropertyName))
		.AddTagConditional(BuiltInComponents->Tags.AbsoluteBlend, !Section->GetBlendType().IsValid())
	);
}

bool UMovieSceneDreamUIMaterialTrack::PopulateEvaluationFieldImpl(const TRange<FFrameNumber>& EffectiveRange, const FMovieSceneEvaluationFieldEntityMetaData& InMetaData, FMovieSceneEntityComponentFieldBuilder* OutFieldBuilder)
{
	const FMovieSceneTrackEvaluationField& LocalEvaluationField = GetEvaluationField();

	// Define entities for every entry in our evaluation field
	for (const FMovieSceneTrackEvaluationFieldEntry& Entry : LocalEvaluationField.Entries)
	{
		UMovieSceneParameterSection* ParameterSection = Cast<UMovieSceneParameterSection>(Entry.Section);
		if (!ParameterSection || IsRowEvalDisabled(ParameterSection->GetRowIndex()))
		{
			continue;
		}

		TRange<FFrameNumber> SectionEffectiveRange = TRange<FFrameNumber>::Intersection(EffectiveRange, Entry.Range);
		if (!SectionEffectiveRange.IsEmpty())
		{
			FMovieSceneEvaluationFieldEntityMetaData SectionMetaData = InMetaData;
			SectionMetaData.Flags = Entry.Flags;
			SectionMetaData.Condition = MovieSceneHelpers::GetSequenceCondition(this, ParameterSection, true);

			ParameterSection->ExternalPopulateEvaluationField(SectionEffectiveRange, SectionMetaData, OutFieldBuilder);
		}
	}

	return true;
}

FName UMovieSceneDreamUIMaterialTrack::GetTrackName() const
{ 
	return TrackName;
}


#if WITH_EDITORONLY_DATA
FText UMovieSceneDreamUIMaterialTrack::GetDefaultDisplayName() const
{
	return FText::Format(NSLOCTEXT("DreamUIAnimation", "MaterialTrackFormat", "{0} Material"), FText::FromName( TrackName ) );
}
#endif


void UMovieSceneDreamUIMaterialTrack::SetPropertyName(FName InPropertyName)
{
	if (InPropertyName == FName(TEXT("ResourceObject")))
	{
		InPropertyName = FName(TEXT("Brush.ResourceObject"));
	}
	PropertyName = InPropertyName;
	TrackName = PropertyName;
}
