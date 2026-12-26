// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Extensions/DreamSpatialAnchor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/StaticMesh.h"
#include "Extensions/DreamSpatialAnchorQuery.h"
#include "GameFramework/Actor.h"
#include "ReferenceSkeleton.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "StaticMeshResources.h"

namespace DreamSpatialAnchorPrivate
{
	bool Usable(const FTransform& Transform)
	{
		return Transform.IsValid() && Transform.GetScale3D().GetAbsMin() > UE_DOUBLE_SMALL_NUMBER;
	}

	bool Readable(const FPositionVertexBuffer& Buffer)
	{
		return Buffer.GetAllowCPUAccess() && Buffer.GetVertexData() &&
			Buffer.GetNumVertices() > 0 && Buffer.GetNumVertices() <= uint32(MAX_int32);
	}

	// Only called on the game thread. Never carry a buffer pointer across a frame or into the snapshot.
	const FStaticMeshLODResources* StaticLOD(const UStaticMeshComponent* Target, int32 LODIndex)
	{
		if (!IsValid(Target) || Target->IsA<UInstancedStaticMeshComponent>() || Target->IsA<USplineMeshComponent>())
			return nullptr;
		const UStaticMesh* Mesh = Target->GetStaticMesh();
		if (!IsValid(Mesh) || Mesh->IsCompiling() || Mesh->HasPendingInitOrStreaming()) return nullptr;
		const FStaticMeshRenderData* Data = Mesh->GetRenderData();
		if (!Data || LODIndex < Data->CurrentFirstLODIdx || !Data->LODResources.IsValidIndex(LODIndex))
			return nullptr;
		const FStaticMeshLODResources& LOD = Data->LODResources[LODIndex];
		if (!Readable(LOD.VertexBuffers.PositionVertexBuffer) || !LOD.IndexBuffer.GetAllowCPUAccess())
			return nullptr;
		return &LOD;
	}

	bool StaticFace(const UStaticMeshComponent* Target, int32 LODIndex, int32 Triangle, FVector (&Points)[3])
	{
		const FStaticMeshLODResources* LOD = StaticLOD(Target, LODIndex);
		if (!LOD) return false;
		const FIndexArrayView Indices = LOD->IndexBuffer.GetArrayView();
		if (Triangle < 0 || Triangle >= Indices.Num() / 3) return false;
		const FPositionVertexBuffer& Positions = LOD->VertexBuffers.PositionVertexBuffer;
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			const uint32 Index = Indices[Triangle * 3 + Corner];
			if (Index >= Positions.GetNumVertices()) return false;
			Points[Corner] = FVector(Positions.VertexPosition(Index));
		}
		return true;
	}

	// The engine's per-vertex helper indexes the section map, inverse bind pose and component pose
	// directly. Validate the selected three vertices, including any leader mapping, before calling it.
	bool SkinnedFace(const USkinnedMeshComponent* Target, int32 LODIndex, int32 Triangle, FVector (&Points)[3])
	{
		if (!Target || Triangle < 0) return false;
		const USkinnedAsset* Mesh = Target->GetSkinnedAsset();
		if (!IsValid(Mesh) || Mesh->IsCompiling() || Mesh->HasPendingInitOrStreaming()) return false;
		const FSkeletalMeshRenderData* Data = Mesh->GetResourceForRendering();
		if (!Data || LODIndex < Data->CurrentFirstLODIdx || LODIndex < Data->PendingFirstLODIdx ||
			!Data->LODRenderData.IsValidIndex(LODIndex)) return false;

		const FSkeletalMeshLODRenderData& LOD = Data->LODRenderData[LODIndex];
		const FPositionVertexBuffer& Positions = LOD.StaticVertexBuffers.PositionVertexBuffer;
		if (!Readable(Positions) || !LOD.MultiSizeIndexContainer.IsIndexBufferValid()) return false;
		const auto* Indices = LOD.MultiSizeIndexContainer.GetIndexBuffer();
		const uint32 IndexSize = LOD.MultiSizeIndexContainer.GetDataTypeSize();
		if (!Indices->GetNeedsCPUAccess() || (IndexSize != 2 && IndexSize != 4) ||
			Triangle >= Indices->Num() / 3 || (int64(Triangle) + 1) * 3 * IndexSize > Indices->GetResourceDataSize())
			return false;
		FSkinWeightVertexBuffer* Weights = Target->GetSkinWeightBuffer(LODIndex);
		if (!Weights || !Weights->GetNeedsCPUAccess() || !Weights->GetDataVertexBuffer()->GetWeightData() ||
			Weights->GetNumVertices() != Positions.GetNumVertices() || Weights->GetMaxBoneInfluences() == 0)
			return false;
		if (Weights->GetVariableBonesPerVertex())
		{
			const auto* Lookup = Weights->GetLookupVertexBuffer();
			if (!Lookup->GetNeedsCPUAccess() || !Lookup->GetLookupData() || Lookup->GetNumVertices() != Weights->GetNumVertices())
				return false;
		}

		const USkinnedMeshComponent* Leader = Target->LeaderPoseComponent.Get();
		const TArray<int32>& Map = Target->GetLeaderBoneMap();
		if (Leader && Map.Num() != Mesh->GetRefSkeleton().GetNum()) return false;
		const auto& Pose = (Leader ? Leader : Target)->GetComponentSpaceTransforms();
		const auto& InverseBind = Mesh->GetRefBasesInvMatrix();
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			const uint32 Index = Indices->Get(Triangle * 3 + Corner);
			if (Index >= Positions.GetNumVertices()) return false;
			int32 SectionIndex, LocalIndex;
			LOD.GetSectionFromVertexIndex(Index, SectionIndex, LocalIndex);
			if (!LOD.RenderSections.IsValidIndex(SectionIndex)) return false;
			const FSkelMeshRenderSection& Section = LOD.RenderSections[SectionIndex];
			if (!Section.IsValid() || LocalIndex < 0 || LocalIndex >= Section.GetNumVertices() ||
				Section.BaseVertexIndex + LocalIndex != Index || uint32(Triangle * 3) < Section.BaseIndex ||
				(uint32(Triangle * 3) - Section.BaseIndex) / 3 >= Section.NumTriangles) return false;

			uint32 Offset, Count;
			Weights->GetVertexInfluenceOffsetCount(Index, Offset, Count);
			if (Count == 0 || Count > Weights->GetMaxBoneInfluences() ||
				uint64(Offset) + uint64(Count) * Weights->GetBoneIndexAndWeightByteSize() >
				Weights->GetDataVertexBuffer()->GetVertexDataSize()) return false;
			for (uint32 Influence = 0; Influence < Weights->GetMaxBoneInfluences(); ++Influence)
			{
				const int32 Slot = Weights->GetBoneIndex(Index, Influence);
				if (!Section.BoneMap.IsValidIndex(Slot)) return false;
				const int32 Bone = Section.BoneMap[Slot];
				if (!InverseBind.IsValidIndex(Bone) || (Leader && !Map.IsValidIndex(Bone))) return false;
				const int32 PoseIndex = Leader ? Map[Bone] : Bone;
				if (!Pose.IsValidIndex(PoseIndex) || !Pose[PoseIndex].IsValid()) return false;
			}
			// UE 5.8 takes a non-const component here but only reads the current pose.
			Points[Corner] = FVector(USkinnedMeshComponent::GetSkinnedVertexPosition(
				const_cast<USkinnedMeshComponent*>(Target), Index, LOD, *Weights));
		}
		return true;
	}

	bool AttachmentFrame(const FDreamSpatialAnchor& Anchor, const USceneComponent* Target, FTransform& Frame)
	{
		if (!IsInGameThread() || !IsValid(Target) || !Usable(Target->GetComponentTransform())) return false;
		const FTransform& Pose = Target->GetComponentTransform();
		FVector Points[3];
		switch (Anchor.Mode)
		{
		case EDreamSpatialAnchorMode::Component:
			if (!Anchor.SocketName.IsNone() && !Target->DoesSocketExist(Anchor.SocketName)) return false;
			if (!Anchor.SocketName.IsNone())
			{
				if (const auto* Skin = Cast<USkinnedMeshComponent>(Target))
				{
					// GetSocketTransform otherwise silently falls back to identity or the component.
					const auto* Leader = Skin->LeaderPoseComponent.Get();
					if (!Skin->IsRegistered() || (Leader && !Leader->IsRegistered()) ||
						Skin->GetBoneIndex(Skin->GetSocketBoneName(Anchor.SocketName)) == INDEX_NONE) return false;
				}
			}
			Frame = Anchor.SocketName.IsNone() ? Pose : Target->GetSocketTransform(Anchor.SocketName);
			return Usable(Frame);
		case EDreamSpatialAnchorMode::Spline:
		{
			const USplineComponent* Spline = Cast<USplineComponent>(Target);
			if (!Spline || Spline->GetNumberOfSplinePoints() < 2 || !FMath::IsFinite(Anchor.SplineDistance)) return false;
			const double Length = Spline->GetSplineLength();
			if (!FMath::IsFinite(Length) || Length <= UE_SMALL_NUMBER) return false;
			const double Distance = FMath::Clamp(Anchor.SplineDistance, 0., Length);
			Frame = Spline->GetTransformAtDistanceAlongSpline(float(Distance), ESplineCoordinateSpace::World, false);
			return Usable(Frame);
		}
		case EDreamSpatialAnchorMode::Triangle:
			Points[0] = Anchor.LocalA;
			Points[1] = Anchor.LocalB;
			Points[2] = Anchor.LocalC;
			break;
		case EDreamSpatialAnchorMode::StaticMeshTriangle:
			if (!StaticFace(Cast<UStaticMeshComponent>(Target), Anchor.LODIndex, Anchor.TriangleIndex, Points)) return false;
			break;
		case EDreamSpatialAnchorMode::SkinnedTriangle:
			if (!SkinnedFace(Cast<USkinnedMeshComponent>(Target), Anchor.LODIndex, Anchor.TriangleIndex, Points)) return false;
			break;
		default:
			return false;
		}

		const FVector& W = Anchor.Barycentric;
		if (W.ContainsNaN() || W.GetMin() < 0. || !FMath::IsNearlyEqual(W.X + W.Y + W.Z, 1., 1.e-6) ||
			Points[0].ContainsNaN() || Points[1].ContainsNaN() || Points[2].ContainsNaN()) return false;
		const FVector Local = (Points[0] * W.X + Points[1] * W.Y + Points[2] * W.Z) / (W.X + W.Y + W.Z);
		const FVector Edge = Pose.TransformVector(Points[1] - Points[0]);
		FVector Normal = FVector::CrossProduct(Edge, Pose.TransformVector(Points[2] - Points[0]));
		if (!Normal.Normalize(UE_DOUBLE_SMALL_NUMBER * UE_DOUBLE_SMALL_NUMBER) || Normal.ContainsNaN()) return false;
		// Compute in world space so the surface normal remains perpendicular under mirrored or nonuniform scale.
		const FQuat Orientation = FRotationMatrix::MakeFromXY(Anchor.bFlipNormal ? Normal : -Normal, Edge).ToQuat();
		Frame = FTransform(Orientation, Pose.TransformPosition(Local));
		return Usable(Frame);
	}
}

bool FDreamSpatialAnchor::Resolve(const USceneComponent* Target, FTransform& OutWorld) const
{
	FTransform Frame;
	if (LocalPosition.ContainsNaN() || LocalRotation.ContainsNaN() || Scale3D.ContainsNaN() ||
		!DreamSpatialAnchorPrivate::AttachmentFrame(*this, Target, Frame)) return false;
	const FTransform World(Frame.TransformRotation(LocalRotation.Quaternion()), Frame.TransformPosition(LocalPosition),
		Frame.GetScale3D() * Scale3D);
	if (!DreamSpatialAnchorPrivate::Usable(World)) return false;
	OutWorld = World;
	return true;
}

bool FDreamSpatialAnchor::SetFromWorld(const USceneComponent* Target, const FTransform& World)
{
	FTransform Frame;
	if (!DreamSpatialAnchorPrivate::Usable(World) || !DreamSpatialAnchorPrivate::AttachmentFrame(*this, Target, Frame))
		return false;
	const FVector Position = Frame.InverseTransformPosition(World.GetLocation());
	const FRotator Rotation = Frame.InverseTransformRotation(World.GetRotation()).Rotator();
	const FVector Scale = World.GetScale3D() / Frame.GetScale3D();
	if (Position.ContainsNaN() || Rotation.ContainsNaN() || Scale.ContainsNaN()) return false;
	LocalPosition = Position;
	LocalRotation = Rotation;
	Scale3D = Scale;
	return true;
}

bool UDreamSpatialSurfaceSnapshot::BuildTriangles(const TArray<FVector>& LocalVertices,
	const TArray<int32>& Indices, const TArray<int32>& TriangleTags)
{
	if (!IsInGameThread()) return false;
	if (!Query) Query = MakeShared<FDreamSpatialAnchorQuery>();
	return Query->BuildTriangles(LocalVertices, Indices, TriangleTags);
}

bool UDreamSpatialSurfaceSnapshot::BuildStaticMesh(const UStaticMeshComponent* Target, int32 LODIndex)
{
	if (!IsInGameThread()) return false;
	if (!Query) Query = MakeShared<FDreamSpatialAnchorQuery>();
	return Query->BuildStaticMesh(Target, LODIndex);
}

bool UDreamSpatialSurfaceSnapshot::Trace(const USceneComponent* Target, FVector Origin, FVector Direction, double Range,
	FDreamSpatialAnchor& OutAnchor, FDreamSpatialHit& OutHit) const
{
	return IsInGameThread() && Query && Query->Trace(Target, Origin, Direction, Range, OutAnchor, OutHit);
}

bool FDreamSpatialAnchorQuery::BuildTriangles(const TArray<FVector>& LocalVertices,
	const TArray<int32>& Indices, const TArray<int32>& TriangleTags)
{
	TArray<uint32> NewIndices;
	NewIndices.Reserve(Indices.Num());
	for (const int32 Index : Indices)
	{
		if (!LocalVertices.IsValidIndex(Index)) return false;
		NewIndices.Add(uint32(Index));
	}
	if (!Picker.Build(LocalVertices, NewIndices, TriangleTags)) return false;
	Positions = LocalVertices;
	VertexIndices = MoveTemp(NewIndices);
	SourceMesh.Reset();
	SourceLOD = INDEX_NONE;
	return true;
}

bool FDreamSpatialAnchorQuery::BuildStaticMesh(const UStaticMeshComponent* Target, int32 LODIndex)
{
	const FStaticMeshLODResources* LOD = DreamSpatialAnchorPrivate::StaticLOD(Target, LODIndex);
	if (!LOD) return false;
	const FPositionVertexBuffer& Buffer = LOD->VertexBuffers.PositionVertexBuffer;
	const FIndexArrayView Indices = LOD->IndexBuffer.GetArrayView();
	if (Indices.Num() < 3 || Indices.Num() % 3) return false;
	TArray<FVector> NewPositions;
	TArray<uint32> NewIndices;
	NewPositions.Reserve(Buffer.GetNumVertices());
	NewIndices.Reserve(Indices.Num());
	for (uint32 Index = 0; Index < Buffer.GetNumVertices(); ++Index)
		NewPositions.Add(FVector(Buffer.VertexPosition(Index)));
	for (int32 Index = 0; Index < Indices.Num(); ++Index)
		NewIndices.Add(Indices[Index]);
	if (!Picker.Build(NewPositions, NewIndices)) return false;
	Positions = MoveTemp(NewPositions);
	VertexIndices = MoveTemp(NewIndices);
	SourceMesh = Target->GetStaticMesh().Get();
	SourceLOD = LODIndex;
	return true;
}

bool FDreamSpatialAnchorQuery::Trace(const USceneComponent* Target, FVector Origin, FVector Direction, double Range,
	FDreamSpatialAnchor& OutAnchor, FDreamSpatialHit& OutHit) const
{
	if (!IsValid(Target)) return false;
	if (SourceLOD != INDEX_NONE)
	{
		const UStaticMeshComponent* Component = Cast<UStaticMeshComponent>(Target);
		if (!Component || !SourceMesh.IsValid() || Component->GetStaticMesh() != SourceMesh.Get() ||
			Component->IsA<UInstancedStaticMeshComponent>() || Component->IsA<USplineMeshComponent>()) return false;
	}
	FDreamSurfaceHit Hit;
	const FTransform& Pose = Target->GetComponentTransform();
	if (!Picker.Trace(Origin, Direction, Pose, Range, Hit)) return false;

	FDreamSpatialAnchor Anchor;
	Anchor.Mode = EDreamSpatialAnchorMode::Triangle;
	Anchor.LODIndex = SourceLOD == INDEX_NONE ? 0 : SourceLOD;
	Anchor.TriangleIndex = Hit.Triangle;
	const int32 First = Hit.Triangle * 3;
	Anchor.LocalA = Positions[VertexIndices[First]];
	Anchor.LocalB = Positions[VertexIndices[First + 1]];
	Anchor.LocalC = Positions[VertexIndices[First + 2]];
	const FVector AB = Anchor.LocalB - Anchor.LocalA;
	const FVector AC = Anchor.LocalC - Anchor.LocalA;
	const FVector AP = Hit.LocalPoint - Anchor.LocalA;
	const FVector N = FVector::CrossProduct(AB, AC);
	const double AreaSquared = N.SizeSquared();
	if (!FMath::IsFinite(AreaSquared) || AreaSquared <= 0.) return false;
	const double B = FVector::DotProduct(FVector::CrossProduct(AP, AC), N) / AreaSquared;
	const double C = FVector::DotProduct(FVector::CrossProduct(AB, AP), N) / AreaSquared;
	if (!FMath::IsFinite(B) || !FMath::IsFinite(C)) return false;
	// The picker accepts a small tolerance along shared edges. Keep exact edge hits reusable.
	const FVector Weights(FMath::Max(0., 1. - B - C), FMath::Max(0., B), FMath::Max(0., C));
	Anchor.Barycentric = Weights / (Weights.X + Weights.Y + Weights.Z);
	FVector Normal = FVector::CrossProduct(Pose.TransformVector(AB), Pose.TransformVector(AC));
	if (!Normal.Normalize(UE_DOUBLE_SMALL_NUMBER * UE_DOUBLE_SMALL_NUMBER) || Normal.ContainsNaN()) return false;
	Anchor.bFlipNormal = FVector::DotProduct(Normal, Direction) > 0.;
	OutAnchor = Anchor;
	OutHit.Distance = Hit.Distance;
	OutHit.WorldPoint = Hit.WorldPoint;
	OutHit.WorldNormal = Anchor.bFlipNormal ? -Normal : Normal;
	OutHit.LocalPoint = Hit.LocalPoint;
	OutHit.Barycentric = Anchor.Barycentric;
	OutHit.TriangleIndex = Hit.Triangle;
	OutHit.Tag = Hit.Tag;
	return true;
}

bool UDreamSpatialAnchorLibrary::ResolveAnchor(const FDreamSpatialAnchor& Anchor, const USceneComponent* Target,
	FTransform& OutWorld)
{
	return Anchor.Resolve(Target, OutWorld);
}

bool UDreamSpatialAnchorLibrary::ResolveActorAnchor(const FDreamSpatialAnchor& Anchor, const AActor* Actor,
	FTransform& OutWorld)
{
	return IsInGameThread() && IsValid(Actor) && Anchor.Resolve(Actor->GetRootComponent(), OutWorld);
}

bool UDreamSpatialAnchorLibrary::AnchorFromHit(const FHitResult& Hit, FDreamSpatialAnchor& OutAnchor)
{
	if (!IsInGameThread() || !Hit.IsValidBlockingHit() || Hit.ImpactPoint.ContainsNaN() ||
		Hit.ImpactNormal.ContainsNaN() || Hit.ImpactNormal.IsNearlyZero()) return false;
	FDreamSpatialAnchor Anchor;
	Anchor.SocketName = Hit.BoneName;
	const FTransform World(FRotationMatrix::MakeFromX(-FVector(Hit.ImpactNormal)).ToQuat(), Hit.ImpactPoint);
	if (!Anchor.SetFromWorld(Hit.GetComponent(), World)) return false;
	OutAnchor = Anchor;
	return true;
}

bool UDreamSpatialAnchorLibrary::TraceStaticMesh(const UStaticMeshComponent* Target, int32 LODIndex,
	FVector Origin, FVector Direction, double Range, FDreamSpatialAnchor& OutAnchor, FDreamSpatialHit& OutHit)
{
	if (!IsInGameThread() || !IsValid(Target)) return false;
	FDreamSpatialAnchorQuery Snapshot;
	return Snapshot.BuildStaticMesh(Target, LODIndex) &&
		Snapshot.Trace(Target, Origin, Direction, Range, OutAnchor, OutHit);
}
