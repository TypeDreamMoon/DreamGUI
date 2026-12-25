// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Extensions/DreamSurfacePicker.h"

bool FDreamSurfacePicker::Build(TConstArrayView<FVector> Vertices, TConstArrayView<uint32> Indices,
	TConstArrayView<int32> TriangleTags)
{
	if (Indices.IsEmpty() || Indices.Num() % 3 ||
		(!TriangleTags.IsEmpty() && TriangleTags.Num() != Indices.Num() / 3)) return false;
	TArray<FFace> Fresh;
	Fresh.Reserve(Indices.Num() / 3);
	for (int32 I = 0; I < Indices.Num(); I += 3)
	{
		const uint32 A = Indices[I], B = Indices[I+1], C = Indices[I+2];
		if (FMath::Max3(A, B, C) >= uint32(Vertices.Num())) return false;
		const FVector& P = Vertices[A];
		const FVector& Q = Vertices[B];
		const FVector& R = Vertices[C];
		if (P.ContainsNaN() || Q.ContainsNaN() || R.ContainsNaN()) return false;
		if (FVector::CrossProduct(Q-P, R-P).SizeSquared() <= UE_DOUBLE_SMALL_NUMBER * UE_DOUBLE_SMALL_NUMBER) continue;
		Fresh.Add(FFace{ P, Q, R, I / 3, TriangleTags.IsEmpty() ? 0 : TriangleTags[I/3] });
	}
	if (Fresh.IsEmpty()) return false;
	Faces = MoveTemp(Fresh);
	Nodes.Reset();
	Nodes.Reserve(Faces.Num()/3 + 1);
	Subdivide(0, Faces.Num(), 0);
	return true;
}

int32 FDreamSurfacePicker::Subdivide(int32 First, int32 Count, int32 Depth)
{
	const int32 Here = Nodes.AddDefaulted();
	FBox Bounds(ForceInit);
	for (int32 I = First; I < First + Count; ++I)
	{
		const auto& F = Faces[I];
		Bounds += F.A;
		Bounds += F.B;
		Bounds += F.C;
	}
	Nodes[Here].Bounds = Bounds;
	if (Count <= 8 || Depth >= 32)
	{
		Nodes[Here].First = First;
		Nodes[Here].Count = Count;
		return Here;
	}
	const FVector Size = Bounds.GetSize();
	const int32 Axis = Size.X >= FMath::Max(Size.Y, Size.Z) ? 0 : Size.Y >= Size.Z ? 1 : 2;
	const double Split = Bounds.GetCenter()[Axis] * 3.;
	int32 Mid = First;
	for (int32 I = First; I < First + Count; ++I)
	{
		const auto& F = Faces[I];
		if (F.A[Axis] + F.B[Axis] + F.C[Axis] < Split) Faces.Swap(I, Mid++);
	}
	if (Mid == First || Mid == First + Count) Mid = First + Count / 2;
	// Recursive appends may relocate Nodes. Keep only indices across a call.
	const int32 Left = Subdivide(First, Mid-First, Depth+1);
	const int32 Right = Subdivide(Mid, First+Count-Mid, Depth+1);
	Nodes[Here].Left = Left;
	Nodes[Here].Right = Right;
	return Here;
}

bool FDreamSurfacePicker::Trace(const FVector& Origin, const FVector& Direction, const FTransform& LocalToWorld,
	double Range, FDreamSurfaceHit& OutHit) const
{
	if (Nodes.IsEmpty() || !LocalToWorld.IsValid() || LocalToWorld.GetScale3D().GetAbsMin() <= UE_DOUBLE_SMALL_NUMBER ||
		Origin.ContainsNaN() || Direction.ContainsNaN() || !FMath::IsFinite(Range) || Range <= 0.) return false;
	const FVector Unit = Direction.GetSafeNormal();
	if (Unit.IsNearlyZero()) return false;
	const FVector Eye = LocalToWorld.InverseTransformPosition(Origin);
	// Do not normalize after the inverse scale: the local ray parameter is still world distance.
	const FVector Ray = LocalToWorld.InverseTransformVector(Unit);
	if (Eye.ContainsNaN() || Ray.ContainsNaN()) return false;
	const FFace* Nearest = nullptr;
	double Best = Range;
	auto Intersects = [&](const FBox& Box)
	{
		double Lo = 0., Hi = Best;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (Ray[Axis] == 0.)
			{
				if (Eye[Axis] < Box.Min[Axis] || Eye[Axis] > Box.Max[Axis]) return false;
				continue;
			}
			const double A = (Box.Min[Axis] - Eye[Axis]) / Ray[Axis];
			const double B = (Box.Max[Axis] - Eye[Axis]) / Ray[Axis];
			Lo = FMath::Max(Lo, FMath::Min(A, B));
			Hi = FMath::Min(Hi, FMath::Max(A, B));
			if (Lo > Hi) return false;
		}
		return true;
	};

	TArray<int32, TInlineAllocator<36>> Pending;
	Pending.Add(0);
	while (!Pending.IsEmpty())
	{
		const FNode& Node = Nodes[Pending.Pop(EAllowShrinking::No)];
		if (!Intersects(Node.Bounds)) continue;
		if (Node.Left != INDEX_NONE)
		{
			Pending.Add(Node.Right);
			Pending.Add(Node.Left);
			continue;
		}
		for (int32 Index = Node.First; Index < Node.First+Node.Count; ++Index)
		{
			const FFace& Face = Faces[Index];
			const FVector E1 = Face.B-Face.A, E2 = Face.C-Face.A;
			const FVector P = FVector::CrossProduct(Ray, E2);
			const double Det = FVector::DotProduct(P, E1);
			if (FMath::Abs(Det) < 1.e-14) continue;
			const FVector From = Eye-Face.A;
			const double U = FVector::DotProduct(From, P)/Det;
			if (U < -1.e-8 || U > 1.+1.e-8) continue;
			const FVector Q = FVector::CrossProduct(From, E1);
			const double V = FVector::DotProduct(Q, Ray)/Det;
			if (V < -1.e-8 || U+V > 1.+1.e-8) continue;
			const double T = FVector::DotProduct(Q, E2)/Det;
			if (!FMath::IsFinite(T) || T <= 0. || T > Best ||
				(Nearest && T == Best && Face.Index >= Nearest->Index)) continue;
			Best = T;
			Nearest = &Face;
		}
	}
	if (!Nearest) return false;
	FVector Normal = FVector::CrossProduct(LocalToWorld.TransformVector(Nearest->B-Nearest->A),
		LocalToWorld.TransformVector(Nearest->C-Nearest->A)).GetSafeNormal();
	if (FVector::DotProduct(Normal, Unit) > 0.) Normal *= -1.;
	OutHit = { Best, Eye+Ray*Best, Origin+Unit*Best, Normal, Nearest->Index, Nearest->Tag };
	return true;
}
