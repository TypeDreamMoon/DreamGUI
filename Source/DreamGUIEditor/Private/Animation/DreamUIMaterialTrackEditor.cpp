// Copyright 2019-Present LexLiu. All Rights Reserved.

#include "DreamUIMaterialTrackEditor.h"

#include "Animation/DreamUIMaterialSlots.h"
#include "Animation/MovieSceneDreamUIMaterialTrack.h"


FDreamUIMaterialTrackEditor::FDreamUIMaterialTrackEditor( TSharedRef<ISequencer> InSequencer )
	: FMaterialTrackEditor( InSequencer )
{
}


TSharedRef<ISequencerTrackEditor> FDreamUIMaterialTrackEditor::CreateTrackEditor( TSharedRef<ISequencer> OwningSequencer )
{
	return MakeShareable( new FDreamUIMaterialTrackEditor( OwningSequencer ) );
}


bool FDreamUIMaterialTrackEditor::SupportsType( TSubclassOf<UMovieSceneTrack> Type ) const
{
	return Type == UMovieSceneDreamUIMaterialTrack::StaticClass();
}


UMaterialInterface* FDreamUIMaterialTrackEditor::GetMaterialInterfaceForTrack( FGuid ObjectBinding, UMovieSceneMaterialTrack* MaterialTrack )
{
	const UMovieSceneDreamUIMaterialTrack* DreamMaterialTrack = Cast<UMovieSceneDreamUIMaterialTrack>(MaterialTrack);
	if (DreamMaterialTrack == nullptr)
	{
		return nullptr;
	}
	for (TWeakObjectPtr<> WeakObjectPtr : GetSequencer()->FindObjectsInCurrentSequence(ObjectBinding))
	{
		if (UMaterialInterface* Material = FDreamUIMaterialSlots::GetMaterial(WeakObjectPtr.Get(), DreamMaterialTrack->GetPropertyName()))
		{
			return Material;
		}
	}
	return nullptr;
}
