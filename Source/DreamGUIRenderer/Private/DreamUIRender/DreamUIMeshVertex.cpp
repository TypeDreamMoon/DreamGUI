// Copyright 2019-Present LexLiu. All Rights Reserved.

#include "DreamUIRender/DreamUIMeshVertex.h"
#include "DreamUIRender/DreamUIPostProcessVertex.h"
#include "DreamUIRender/DreamUIRectInstance.h"
#include "RHIResourceUtils.h"
#include "RHI.h"


void FDreamUIMeshVertexDeclaration::MakeElements(FVertexDeclarationElementList& OutElements)
{
	OutElements.Reset();
	uint32 Stride = sizeof(FDreamUIMeshVertex);
	uint16 Index = 0;
	OutElements.Add(FVertexElement(0, STRUCT_OFFSET(FDreamUIMeshVertex, Position), VET_Float3, Index++, Stride));
	OutElements.Add(FVertexElement(0, STRUCT_OFFSET(FDreamUIMeshVertex, Color), VET_Color, Index++, Stride));
	for (int i = 0; i < LEXUI_VERTEX_TEXCOORDINATE_COUNT; i++)
	{
		OutElements.Add(FVertexElement(0, STRUCT_OFFSET(FDreamUIMeshVertex, TextureCoordinate) + i * 8, VET_Float2, Index++, Stride));
	}
	OutElements.Add(FVertexElement(0, STRUCT_OFFSET(FDreamUIMeshVertex, TangentX), VET_PackedNormal, Index++, Stride));
	OutElements.Add(FVertexElement(0, STRUCT_OFFSET(FDreamUIMeshVertex, TangentZ), VET_PackedNormal, Index++, Stride));
	// Last, after the tangents, so that every attribute a shader read before kept its number: ATTRIBUTE8 to both vertex
	// shaders (DreamUIBase.usf, DreamUIShader.usf).
	OutElements.Add(FVertexElement(0, STRUCT_OFFSET(FDreamUIMeshVertex, UV4), VET_Float2, LEXUI_VERTEX_UV4_ATTRIBUTE, Stride));
}

void FDreamUIMeshVertexDeclaration::InitRHI(FRHICommandListBase& RHICmdList)
{
	FVertexDeclarationElementList Elements;
	MakeElements(Elements);
	VertexDeclarationRHI = RHICreateVertexDeclaration(Elements);
}
void FDreamUIMeshVertexDeclaration::ReleaseRHI()
{
	VertexDeclarationRHI.SafeRelease();
}
TGlobalResource<FDreamUIMeshVertexDeclaration> GDreamUIVertexDeclaration;
FVertexDeclarationRHIRef& GetDreamUIMeshVertexDeclaration()
{
	return GDreamUIVertexDeclaration.VertexDeclarationRHI;
}

void FDreamUIMeshVertexBuffer::InitRHI(FRHICommandListBase& RHICmdList)
{
	VertexBufferRHI = UE::RHIResourceUtils::CreateVertexBufferFromArray(
		RHICmdList, TEXT("DreamUIVertexBuffer"), EBufferUsageFlags::Dynamic, MakeConstArrayView(Vertices)
		);
	if (bAutoClearVerticesAfterInitRHI)
	{
		Vertices.Empty();
	}
}

void FDreamUIRectInstanceDeclaration::MakeElements(FVertexDeclarationElementList& OutElements)
{
	OutElements.Reset();
	constexpr uint16 Stride = sizeof(FDreamUIRectInstance);
	OutElements.Add(FVertexElement(0, STRUCT_OFFSET(FDreamUIPostProcessVertex, Position), VET_Float3, 0, sizeof(FDreamUIPostProcessVertex)));
	OutElements.Add(FVertexElement(1, STRUCT_OFFSET(FDreamUIRectInstance, OriginAndRow), VET_Float4, 1, Stride, true));
	OutElements.Add(FVertexElement(1, STRUCT_OFFSET(FDreamUIRectInstance, AxisUAndWidget), VET_Float4, 2, Stride, true));
	OutElements.Add(FVertexElement(1, STRUCT_OFFSET(FDreamUIRectInstance, AxisVAndLayer), VET_Float4, 3, Stride, true));
	OutElements.Add(FVertexElement(1, STRUCT_OFFSET(FDreamUIRectInstance, RectUV), VET_Float4, 4, Stride, true));
	OutElements.Add(FVertexElement(1, STRUCT_OFFSET(FDreamUIRectInstance, SpriteUV), VET_Float4, 5, Stride, true));
	OutElements.Add(FVertexElement(1, STRUCT_OFFSET(FDreamUIRectInstance, Color), VET_Color, 6, Stride, true));
	OutElements.Add(FVertexElement(1, STRUCT_OFFSET(FDreamUIRectInstance, Motion), VET_Float4, 7, Stride, true));
	OutElements.Add(FVertexElement(1, STRUCT_OFFSET(FDreamUIRectInstance, Position), VET_Float2, 8, Stride, true));
}

void FDreamUIRectInstanceDeclaration::InitRHI(FRHICommandListBase& RHICmdList)
{
	FVertexDeclarationElementList Elements;
	MakeElements(Elements);
	VertexDeclarationRHI = RHICreateVertexDeclaration(Elements);
}

void FDreamUIRectInstanceDeclaration::ReleaseRHI()
{
	VertexDeclarationRHI.SafeRelease();
}

TGlobalResource<FDreamUIRectInstanceDeclaration> GDreamUIRectInstanceDeclaration;
FVertexDeclarationRHIRef& GetDreamUIRectInstanceDeclaration()
{
	return GDreamUIRectInstanceDeclaration.VertexDeclarationRHI;
}
