// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Import/DreamPsdDuiMerge.h"
#include "Dom/JsonObject.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Text/DreamUIAst.h"
#include "Text/DreamUIDiagnostics.h"
#include "Text/DreamUISourceFile.h"
#include "Text/DreamUITextPatcher.h"

// ---------------------------------------------------------------------------------------------------------------------
// The manifest
// ---------------------------------------------------------------------------------------------------------------------

FDreamPsdImportManifest FDreamPsdImportManifest::FromTree(const FDreamPsdDuiNode& InRoot)
{
	FDreamPsdImportManifest M;
	M.Declarations = InRoot.Declarations;
	InRoot.ForEach([&M](const FDreamPsdDuiNode& Node, const FString&)
	{
		if (Node.LayerId < 0)
		{
			return;
		}
		FNode& Entry = M.Nodes.Add(Node.Id);
		Entry.LayerId = Node.LayerId;
		Entry.Type = Node.Type;
		for (const FDreamPsdDuiProperty& P : Node.Properties)
		{
			Entry.Properties.Add(P.Name, P.Value);
		}
		for (const FDreamPsdDuiComponent& C : Node.Components)
		{
			TMap<FString, FString>& Values = Entry.Components.Add(C.ClassName);
			for (const FDreamPsdDuiProperty& P : C.Properties)
			{
				Values.Add(P.Name, P.Value);
			}
		}
	});
	return M;
}

FString FDreamPsdImportManifest::ToJson() const
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("version"), 2);
	const TSharedRef<FJsonObject> Blocks = MakeShared<FJsonObject>();
	for (const auto& Block : Declarations) { Blocks->SetStringField(Block.Key, Block.Value); }
	Root->SetObjectField(TEXT("declarations"), Blocks);
	Root->SetStringField(TEXT("source"), SourceFile);
	Root->SetStringField(TEXT("textureFolder"), TextureFolder);
	Root->SetStringField(TEXT("blueprint"), BlueprintPath);
	TArray<TSharedPtr<FJsonValue>> TextureValues;
	for (const FString& T : Textures)
	{
		TextureValues.Add(MakeShared<FJsonValueString>(T));
	}
	Root->SetArrayField(TEXT("textures"), TextureValues);
	TSharedRef<FJsonObject> NodesObject = MakeShared<FJsonObject>();
	TArray<FString> Ids;
	Nodes.GetKeys(Ids);
	Ids.Sort();
	for (const FString& Id : Ids)
	{
		const FNode& N = Nodes[Id];
		TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetNumberField(TEXT("layer"), N.LayerId);
		Object->SetStringField(TEXT("type"), N.Type);
		TSharedRef<FJsonObject> Properties = MakeShared<FJsonObject>();
		for (const TPair<FString, FString>& P : N.Properties)
		{
			Properties->SetStringField(P.Key, P.Value);
		}
		Object->SetObjectField(TEXT("properties"), Properties);
		TSharedRef<FJsonObject> Components = MakeShared<FJsonObject>();
		for (const TPair<FString, TMap<FString, FString>>& C : N.Components)
		{
			TSharedRef<FJsonObject> Values = MakeShared<FJsonObject>();
			for (const TPair<FString, FString>& P : C.Value)
			{
				Values->SetStringField(P.Key, P.Value);
			}
			Components->SetObjectField(C.Key, Values);
		}
		Object->SetObjectField(TEXT("components"), Components);
		NodesObject->SetObjectField(Id, Object);
	}
	Root->SetObjectField(TEXT("nodes"), NodesObject);
	FString Out;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
	FJsonSerializer::Serialize(Root, Writer);
	return Out;
}

bool FDreamPsdImportManifest::FromJson(const FString& InJson, FDreamPsdImportManifest& Out)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(InJson);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		return false;
	}
	Out = FDreamPsdImportManifest();
	const TSharedPtr<FJsonObject>* Blocks;
	if (Root->TryGetObjectField(TEXT("declarations"), Blocks))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Block : (*Blocks)->Values)
		{
			FString Value;
			if (!Block.Value->TryGetString(Value)) { return false; }
			Out.Declarations.Add(Block.Key, Value);
		}
	}
	Out.SourceFile = Root->GetStringField(TEXT("source"));
	Out.TextureFolder = Root->GetStringField(TEXT("textureFolder"));
	Out.BlueprintPath = Root->GetStringField(TEXT("blueprint"));
	const TArray<TSharedPtr<FJsonValue>>* Textures = nullptr;
	if (Root->TryGetArrayField(TEXT("textures"), Textures))
	{
		for (const TSharedPtr<FJsonValue>& V : *Textures)
		{
			Out.Textures.Add(V->AsString());
		}
	}
	const TSharedPtr<FJsonObject>* Nodes = nullptr;
	if (Root->TryGetObjectField(TEXT("nodes"), Nodes))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : (*Nodes)->Values)
		{
			const TSharedPtr<FJsonObject> Object = Entry.Value->AsObject();
			if (!Object.IsValid())
			{
				continue;
			}
			FNode& N = Out.Nodes.Add(Entry.Key);
			N.LayerId = (int32)Object->GetNumberField(TEXT("layer"));
			N.Type = Object->GetStringField(TEXT("type"));
			const TSharedPtr<FJsonObject>* Properties = nullptr;
			if (Object->TryGetObjectField(TEXT("properties"), Properties))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& P : (*Properties)->Values)
				{
					N.Properties.Add(P.Key, P.Value->AsString());
				}
			}
			const TSharedPtr<FJsonObject>* Components = nullptr;
			if (Object->TryGetObjectField(TEXT("components"), Components))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& C : (*Components)->Values)
				{
					TMap<FString, FString>& Values = N.Components.Add(C.Key);
					const TSharedPtr<FJsonObject> ValuesObject = C.Value->AsObject();
					if (ValuesObject.IsValid())
					{
						for (const TPair<FString, TSharedPtr<FJsonValue>>& P : ValuesObject->Values)
						{
							Values.Add(P.Key, P.Value->AsString());
						}
					}
				}
			}
		}
	}
	return true;
}

FString FDreamPsdImportManifest::PathFor(const FString& InDuiFile)
{
	return InDuiFile + TEXT(".psdimport.json");
}

// ---------------------------------------------------------------------------------------------------------------------
// The merge
// ---------------------------------------------------------------------------------------------------------------------

namespace DreamPsdDuiMergeLocal
{
	/** The tree of a parsed file, by id (ids compare without case). */
	struct FIndex
	{
		struct FEntry
		{
			const FDreamUINode* Node = nullptr;
			FString ParentId;
		};
		TMap<FString, FEntry> ById;
		/** Layer id -> node id, for the generated nodes. */
		TMap<int32, FString> ByLayer;
		FString RootId;

		void Build(const FDreamUIAst& InAst)
		{
			ById.Reset();
			ByLayer.Reset();
			RootId = InAst.Root.Id;
			Walk(InAst.Root, FString());
		}

		void Walk(const FDreamUINode& InNode, const FString& InParent)
		{
			if (!InNode.Id.IsEmpty())
			{
				ById.Add(InNode.Id.ToLower(), { &InNode, InParent });
				int32 Layer = -1;
				if (DreamPsdDui::ParseGeneratedId(InNode.Id, Layer))
				{
					ByLayer.Add(Layer, InNode.Id);
				}
			}
			for (const FDreamUINode& Child : InNode.Children)
			{
				Walk(Child, InNode.Id.IsEmpty() ? InParent : InNode.Id);
			}
		}

		const FEntry* Find(const FString& InId) const { return ById.Find(InId.ToLower()); }
	};

	/** What a .dui value looks like once parsed: no quotes, no '#', no spaces in a tuple. */
	FString Normalize(const FString& InValueText)
	{
		FString V = InValueText.TrimStartAndEnd();
		if (V.Len() >= 2 && V.StartsWith(TEXT("\"")) && V.EndsWith(TEXT("\"")))
		{
			V = V.Mid(1, V.Len() - 2);
			V.ReplaceInline(TEXT("\\\""), TEXT("\""));
			V.ReplaceInline(TEXT("\\n"), TEXT("\n"));
			V.ReplaceInline(TEXT("\\t"), TEXT("\t"));
			V.ReplaceInline(TEXT("\\\\"), TEXT("\\"));
			return V;
		}
		if (V.StartsWith(TEXT("#")))
		{
			return V.Mid(1).ToUpper();
		}
		V.ReplaceInline(TEXT(" "), TEXT(""));
		return V;
	}

	FString CurrentText(const FDreamUIProperty& InProperty)
	{
		if (InProperty.Value.Kind == EDreamUIValueKind::ResourceRef)
		{
			return TEXT("@") + InProperty.Value.Raw;
		}
		if (InProperty.Value.Kind == EDreamUIValueKind::Tuple)
		{
			return TEXT("(") + FString::Join(InProperty.Value.Elements, TEXT(",")) + TEXT(")");
		}
		if (InProperty.Value.Kind == EDreamUIValueKind::HexColor)
		{
			return InProperty.Value.Raw.ToUpper();
		}
		return InProperty.Value.Raw;
	}

	struct FMerger
	{
		FString& Text;
		const FDreamPsdImportManifest* Last;
		const FDreamPsdDuiNode& NewRoot;
		FDreamPsdMergeReport& Report;
		FDreamUIAst Ast;
		FIndex Index;

		/** New tree, by layer: the node and its parent's id. */
		TMap<int32, TPair<const FDreamPsdDuiNode*, FString>> NewByLayer;

		FMerger(FString& InText, const FDreamPsdImportManifest* InLast, const FDreamPsdDuiNode& InNewRoot, FDreamPsdMergeReport& InReport)
			: Text(InText), Last(InLast), NewRoot(InNewRoot), Report(InReport) {}

		bool bKeepLocal = false;
		TSet<int32> Deleted;
		TMap<int32, const FDreamPsdImportManifest::FNode*> Baseline;

		bool Diff(const FString& Path, const FString* Base, const FString* Local, const FString* Incoming, bool bBound = false)
		{
			auto Same = [](const FString* A, const FString* B) { return A && B ? *A == *B : A == B; };
			if (Same(Local, Incoming) && !bBound) { return false; }
			const bool bEdited = bBound || !Same(Base, Local);
			const bool bKeep = bBound || (bKeepLocal && bEdited);
			const FString Row = FString::Printf(TEXT("%s | base=%s | local=%s | incoming=%s | %s"), *Path,
				Base ? **Base : TEXT("<absent>"), bBound ? TEXT("<binding>") : Local ? **Local : TEXT("<absent>"),
				Incoming ? **Incoming : TEXT("<removed>"), bKeep ? TEXT("keep local") : TEXT("take design"));
			(bEdited ? Report.Conflicts : Report.Changes).Add(Row);
			return !bKeep;
		}

		// Compare canonical literals, preserving spaces in quoted text and distinguishing resource references.
		bool WriteValue(const FString& Path, const FString* Before, const FDreamUIProperty* Current, const FString* Incoming)
		{
			const FString B = Before ? Normalize(*Before) : FString();
			const FString C = Current ? CurrentText(*Current) : FString();
			const FString N = Incoming ? Normalize(*Incoming) : FString();
			return Diff(Path, Before ? &B : nullptr, Current ? &C : nullptr, Incoming ? &N : nullptr,
				Current && (Current->IsBinding() || Current->IsEventBinding()));
		}

		bool LocalLines(const TArray<FDreamUIProperty>& Lines, const TMap<FString, FString>* Previous, bool bSlots = false) const
		{
			for (const auto& P : Lines)
			{
				if (P.bSynthesized) { continue; }
				const FString* Value = Previous ? Previous->Find(bSlots ? TEXT("@slot ") + P.Name : P.Name) : nullptr;
				if (P.IsBinding() || P.IsEventBinding() || (bKeepLocal && (!Value || Normalize(*Value) != CurrentText(P)))) { return true; }
			}
			return false;
		}

		bool Protected(const FDreamUINode& Node, int32 Layer) const
		{
			const auto* Prev = Baseline.FindRef(Layer);
			const auto* Values = Prev ? &Prev->Properties : nullptr;
			if (LocalLines(Node.Properties, Values) || LocalLines(Node.SlotProperties, Values, true)) { return true; }
			for (const auto& C : Node.Components)
			{
				const auto* Old = Prev ? Prev->Components.Find(C.ClassName) : nullptr;
				if ((bKeepLocal && !Old) || LocalLines(C.Properties, Old)) { return true; }
			}
			return bKeepLocal && (!Prev || Node.TypeName != Prev->Type || Node.StyleRefs.ContainsByPredicate([this, Layer](const auto& Ref)
			{
				return !Last || !Last->Declarations.Contains(Ref.Name) || !Ref.Name.EndsWith(TEXT("_") + FString::FromInt(Layer));
			}));
		}

		TMap<FString, FString> Retired;

		// The parser resolves a style every time the patcher reparses. Retire its declaration only after the
		// nodes that used to wear it have moved or gone. Hand-authored references keep the declaration alive.
		bool RetireDeclarations()
		{
			for (const auto& Entry : Retired)
			{
				const FString& Block = Entry.Value;
				if (Text.Contains(TEXT("@") + Entry.Key) || Text.Contains(TEXT(": ") + Entry.Key) || Text.Contains(TEXT(":") + Entry.Key))
				{
					Report.Conflicts.Add(Entry.Key + TEXT(" | still referenced | retained declaration"));
					continue;
				}
				Text.ReplaceInline(*Block, TEXT(""), ESearchCase::CaseSensitive);
			}
			return Retired.IsEmpty() || Parse();
		}

		bool UpdateStyleNames()
		{
			if (!Last || (Last->Declarations.IsEmpty() && NewRoot.Declarations.IsEmpty())) { return true; }
			// Locations in the AST are one-based. Work back from the last edit so that earlier offsets remain valid.
			TArray<int32> Starts = { 0 };
			for (int32 I = 0; I < Text.Len(); ++I) { if (Text[I] == TEXT('\n')) { Starts.Add(I + 1); } }
			auto Offset = [&Starts](FDreamUISourceLocation At) { return Starts[At.Line - 1] + At.Column - 1; };
			struct FEdit { int32 At; int32 Length; FString Replacement; };
			TArray<FEdit> Edits;
			for (const auto& Entry : NewByLayer)
			{
				const auto& New = *Entry.Value.Key;
				const auto* Existing = Index.Find(New.Id);
				if (!Existing) { continue; }
				const auto& Old = *Existing->Node;
				const auto* Ref = Old.StyleRefs.FindByPredicate([&](const auto& R)
				{
					return Last->Declarations.Contains(R.Name) && R.Name.EndsWith(TEXT("_") + FString::FromInt(New.LayerId));
				});
				if (Ref && Ref->Name != New.StyleName)
				{
					const int32 Begin = Offset(Ref->Location);
					int32 At = Begin;
					if (New.StyleName.IsEmpty())
					{
						while (At > 0 && FChar::IsWhitespace(Text[At - 1])) { --At; }
						if (At < 1 || Text[At - 1] != TEXT(':'))
						{
							Report.Errors.Add(TEXT("cannot safely remove the style clause on ") + New.Id);
							return false;
						}
						--At;
					}
					Edits.Add({ At, Begin + Ref->Name.Len() - At, New.StyleName });
				}
				else if (!Ref && !New.StyleName.IsEmpty() && !Old.StyleRefs.ContainsByPredicate([&](const auto& R) { return R.Name == New.StyleName; }))
				{
					if (bKeepLocal && Last->Declarations.Contains(New.StyleName))
					{
						Report.Conflicts.Add(New.Id + TEXT(" | local style removed | keep local"));
						continue;
					}
					const int32 At = Text.Find(TEXT("{"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Offset(Old.Location));
					if (At == INDEX_NONE) { Report.Errors.Add(TEXT("cannot locate header of ") + New.Id); return false; }
					Edits.Add({ At, 0, TEXT(" : ") + New.StyleName + TEXT(" ") });
				}
			}
			Edits.Sort([](const FEdit& A, const FEdit& B) { return A.At > B.At; });
			for (const auto& E : Edits)
			{
				Text.RemoveAt(E.At, E.Length);
				Text.InsertAt(E.At, E.Replacement);
			}
			return Edits.IsEmpty() || Parse();
		}

		bool MergeDeclarations()
		{
			if (!Last && NewRoot.Declarations.Num() > 0)
			{
				Report.Errors.Add(TEXT("cannot identify generated declarations without the import manifest"));
				return false;
			}
			if (!Last) { return true; }
			FString Added;
			for (const auto& Item : Last->Declarations)
			{
				const FString Start = TEXT("// import ") + Item.Key + TEXT("\n");
				const FString End = TEXT("\n// end import ") + Item.Key + TEXT("\n");
				const int32 At = Text.Find(Start, ESearchCase::CaseSensitive);
				const FString* Incoming = NewRoot.Declarations.Find(Item.Key);
				if (At == INDEX_NONE)
				{
					if (Diff(Item.Key, &Item.Value, nullptr, Incoming) && Incoming) { Added += DreamPsdDui::Declaration(Item.Key, *Incoming); }
					continue;
				}
				const int32 Finish = Text.Find(End, ESearchCase::CaseSensitive, ESearchDir::FromStart, At + Start.Len());
				if (Finish == INDEX_NONE)
				{
					Report.Errors.Add(TEXT("missing end marker for ") + Item.Key);
					return false;
				}
				const FString Current = Text.Mid(At + Start.Len(), Finish - At - Start.Len());
				if (Diff(Item.Key, &Item.Value, &Current, Incoming))
				{
					if (Incoming)
					{
						Text.RemoveAt(At, Finish + End.Len() - At);
						Text.InsertAt(At, DreamPsdDui::Declaration(Item.Key, *Incoming));
					}
					else
					{
						Retired.Add(Item.Key, Start + Current + End);
					}
				}
			}
			for (const auto& Item : NewRoot.Declarations)
			{
				if (!Last->Declarations.Contains(Item.Key))
				{
					if (Text.Contains(TEXT("// import ") + Item.Key + TEXT("\n")))
					{
						Report.Conflicts.Add(Item.Key + TEXT(" | previously retained declaration reused"));
						continue;
					}
					Added += DreamPsdDui::Declaration(Item.Key, Item.Value);
					Report.Changes.Add(TEXT("added ") + Item.Key);
				}
			}
			if (!Added.IsEmpty())
			{
				if (!Parse()) { return false; }
				int32 At = 0;
				for (int32 Line = 1; Line < Ast.Root.Location.Line; ++Line)
				{
					At = Text.Find(TEXT("\n"), ESearchCase::CaseSensitive, ESearchDir::FromStart, At) + 1;
				}
				Text.InsertAt(At, Added);
			}
			return true;
		}

		bool Parse()
		{
			FDreamUIDiagnosticBag Diagnostics;
			Ast = FDreamUIAst();
			const bool bOk = FDreamUISourceFile::Parse(Text, TEXT("import"), Ast, Diagnostics, FDreamUISourceFile::MakeFileImportReader());
			if (!bOk || !Ast.bHasRoot)
			{
				Report.Errors.Add(FString::Printf(TEXT("the .dui does not parse, so it cannot be merged into: %s"), *Diagnostics.ToString()));
				return false;
			}
			Index.Build(Ast);
			return true;
		}

		/** The new parent of a node, as an id in the file: the file's own root id stands for the import's root. */
		FString FileId(const FString& InNewId) const
		{
			return InNewId == NewRoot.Id ? Index.RootId : InNewId;
		}

		bool Apply(const TArray<FDreamUIStructuralEdit>& InEdits)
		{
			if (InEdits.Num() == 0)
			{
				return true;
			}
			FDreamUIDiagnosticBag Diagnostics;
			if (!FDreamUITextPatcher::ApplyStructuralEdits(Text, Ast, InEdits, Diagnostics))
			{
				Report.Errors.Add(FString::Printf(TEXT("a change to the file's structure was refused: %s"), *Diagnostics.ToString()));
				return false;
			}
			return Parse();
		}

		bool IsGenerated(const FString& InId) const
		{
			int32 Layer;
			return DreamPsdDui::ParseGeneratedId(InId, Layer);
		}

		/** What the last import wrote on the node of a layer -- by its layer, since a renamed layer's node has a new id. */
		const FDreamPsdImportManifest::FNode* FindLast(const FDreamPsdDuiNode& InNew) const
		{
			return Baseline.FindRef(InNew.LayerId);
		}

		bool Run()
		{
			if (!Parse())
			{
				return false;
			}
			if (Last)
			{
				for (const auto& Entry : Last->Nodes) { Baseline.Add(Entry.Value.LayerId, &Entry.Value); }
			}
			if (!MergeDeclarations() || !Parse()) { return false; }
			NewRoot.ForEach([this](const FDreamPsdDuiNode& Node, const FString& Parent)
			{
				if (Node.LayerId >= 0)
				{
					NewByLayer.Add(Node.LayerId, TPair<const FDreamPsdDuiNode*, FString>(&Node, Parent));
				}
			});
			return RemoveGone() && RenameAndRetype() && Restructure() && UpdateStyleNames() && UpdateComponents() && UpdateProperties() && RetireDeclarations();
		}

		/** Nodes whose layers are gone: what an author put inside them moves up, then they go. */
		bool RemoveGone()
		{
			TArray<FString> Gone;
			for (const TPair<int32, FString>& Entry : Index.ByLayer)
			{
				if (!NewByLayer.Contains(Entry.Key))
				{
					const FIndex::FEntry* Old = Index.Find(Entry.Value);
					if (Old && Protected(*Old->Node, Entry.Key))
					{
						Report.Conflicts.Add(Entry.Value + TEXT(" | incoming=<removed> | retained local edits or bindings"));
						continue;
					}
					Gone.Add(Entry.Value);
				}
			}
			if (Gone.Num() == 0)
			{
				return true;
			}
			TSet<FString> GoneSet;
			for (const FString& Id : Gone)
			{
				GoneSet.Add(Id.ToLower());
			}
			// Rescue, one move at a time: an author's node inside a gone node, and a generated node that is still in the
			// document, go up to the nearest ancestor that stays.
			bool bMoved = true;
			while (bMoved)
			{
				bMoved = false;
				for (const FString& Id : Gone)
				{
					const FIndex::FEntry* Entry = Index.Find(Id);
					if (Entry == nullptr)
					{
						continue;
					}
					for (const FDreamUINode& Child : Entry->Node->Children)
					{
						if (Child.Id.IsEmpty() || GoneSet.Contains(Child.Id.ToLower()))
						{
							continue;
						}
						FString Destination = Entry->ParentId;
						while (GoneSet.Contains(Destination.ToLower()))
						{
							const FIndex::FEntry* Up = Index.Find(Destination);
							Destination = Up != nullptr ? Up->ParentId : Index.RootId;
						}
						FDreamUIStructuralEdit Move;
						Move.Kind = EDreamUIStructuralEditKind::MoveNode;
						Move.NodeId = Child.Id;
						Move.ParentId = Destination == Index.RootId ? FString() : Destination;
						Move.BeforeId = Id;
						if (!IsGenerated(Child.Id))
						{
							Report.Conflicts.Add(FString::Printf(TEXT("%s was inside %s, whose layer is gone: it is kept, moved up to %s"),
								*Child.Id, *Id, *Destination));
						}
						if (!Apply({ Move }))
						{
							return false;
						}
						bMoved = true;
						break;
					}
					if (bMoved)
					{
						break;
					}
				}
			}
			TArray<FDreamUIStructuralEdit> Removes;
			for (const FString& Id : Gone)
			{
				const FIndex::FEntry* Entry = Index.Find(Id);
				if (Entry == nullptr || GoneSet.Contains(Entry->ParentId.ToLower()))
				{
					continue;
				}
				FDreamUIStructuralEdit Remove;
				Remove.Kind = EDreamUIStructuralEditKind::RemoveNode;
				Remove.NodeId = Id;
				Removes.Add(Remove);
				Report.Changes.Add(FString::Printf(TEXT("removed %s: its layer is no longer in the document"), *Id));
			}
			return Apply(Removes);
		}

		bool RenameAndRetype()
		{
			TArray<FDreamUIStructuralEdit> Edits;
			for (const TPair<int32, TPair<const FDreamPsdDuiNode*, FString>>& Entry : NewByLayer)
			{
				const FString* OldId = Index.ByLayer.Find(Entry.Key);
				if (OldId == nullptr)
				{
					continue;
				}
				const FDreamPsdDuiNode& New = *Entry.Value.Key;
				const FIndex::FEntry* Old = Index.Find(*OldId);
				if (Old != nullptr && !Old->Node->TypeName.Equals(New.Type))
				{
					FDreamUIStructuralEdit Retype;
					Retype.Kind = EDreamUIStructuralEditKind::RetypeNode;
					Retype.NodeId = *OldId;
					Retype.TypeName = New.Type;
					Edits.Add(Retype);
					Report.Changes.Add(FString::Printf(TEXT("%s is now a %s (was a %s)"), *New.Id, *New.Type, *Old->Node->TypeName));
				}
				if (!OldId->Equals(New.Id, ESearchCase::CaseSensitive))
				{
					FDreamUIStructuralEdit Rename;
					Rename.Kind = EDreamUIStructuralEditKind::RenameNode;
					Rename.NodeId = *OldId;
					Rename.NewId = New.Id;
					Edits.Add(Rename);
					Report.Changes.Add(FString::Printf(TEXT("renamed %s to %s, its layer having been renamed (the file says was: %s)"), **OldId, *New.Id, **OldId));
				}
			}
			// One at a time: a retype and a rename of the same node touch the same header line.
			for (const FDreamUIStructuralEdit& Edit : Edits)
			{
				if (!Apply({ Edit }))
				{
					return false;
				}
			}
			return true;
		}

		/** Every generated node under its parent, in the document's order, inserted where it is missing. */
		bool Restructure()
		{
			TArray<const FDreamPsdDuiNode*> Parents;
			NewRoot.ForEach([&Parents](const FDreamPsdDuiNode& Node, const FString&) { Parents.Add(&Node); });
			for (const FDreamPsdDuiNode* Parent : Parents)
			{
				const FString ParentId = FileId(Parent->Id);
				if (Deleted.Contains(Parent->LayerId))
				{
					for (const auto& Child : Parent->Children) { Deleted.Add(Child.LayerId); }
					continue;
				}
				FString Before;
				const int32 Count = Parent->Children.Num();
				// Last first: each child goes in front of the one after it, which is already where it belongs.
				for (int32 i = Count - 1; i >= 0; --i)
				{
					const FDreamPsdDuiNode& Child = Parent->Children[i];
					if (bKeepLocal && FindLast(Child) && !Index.Find(Child.Id))
					{
						Report.Conflicts.Add(Child.Id + TEXT(" | local=<deleted> | keep local"));
						Deleted.Add(Child.LayerId);
						continue;
					}
					const FString NextId = Before;
					Before = Child.Id;
					const FIndex::FEntry* Existing = Index.Find(Child.Id);
					FDreamUIStructuralEdit Edit;
					Edit.ParentId = ParentId == Index.RootId ? FString() : ParentId;
					Edit.BeforeId = NextId;
					if (Existing == nullptr)
					{
						Edit.Kind = EDreamUIStructuralEditKind::InsertNode;
						Edit.TypeName = Child.Type;
						Edit.NewId = Child.StyleName.IsEmpty() ? Child.Id : Child.Id + TEXT(" : ") + Child.StyleName;
						const bool bWasThere = FindLast(Child) != nullptr;
						if (bWasThere)
						{
							Report.Conflicts.Add(FString::Printf(TEXT("%s had been deleted from the file; it is back, as its layer is still in the document (put !skip in the layer's name to leave it out)"), *Child.Id));
						}
						else
						{
							Report.Changes.Add(FString::Printf(TEXT("added %s for a new layer"), *Child.Id));
						}
						if (!Apply({ Edit }))
						{
							return false;
						}
						continue;
					}
					const bool bRightParent = Existing->ParentId.Equals(ParentId, ESearchCase::IgnoreCase);
					bool bInOrder = bRightParent;
					if (bRightParent && !NextId.IsEmpty())
					{
						// In order when the next generated sibling follows it under the same parent.
						const FIndex::FEntry* Next = Index.Find(NextId);
						const FIndex::FEntry* ParentEntry = Index.Find(ParentId);
						if (Next != nullptr && ParentEntry != nullptr)
						{
							int32 Mine = INDEX_NONE, Theirs = INDEX_NONE;
							const TArray<FDreamUINode>& Siblings = ParentEntry->Node->Children;
							for (int32 s = 0; s < Siblings.Num(); ++s)
							{
								if (Siblings[s].Id.Equals(Child.Id, ESearchCase::IgnoreCase)) { Mine = s; }
								if (Siblings[s].Id.Equals(NextId, ESearchCase::IgnoreCase)) { Theirs = s; }
							}
							bInOrder = Mine != INDEX_NONE && Theirs != INDEX_NONE && Mine < Theirs;
						}
					}
					if (!bInOrder)
					{
						Edit.Kind = EDreamUIStructuralEditKind::MoveNode;
						Edit.NodeId = Existing->Node->Id;
						Report.Changes.Add(FString::Printf(TEXT("moved %s to where its layer now is"), *Child.Id));
						if (!Apply({ Edit }))
						{
							return false;
						}
					}
				}
			}
			return true;
		}

		/** The `+` blocks the importer owns: added where generated, removed where it made them last time and does not now. */
		bool UpdateComponents()
		{
			TArray<const FDreamPsdDuiNode*> Nodes;
			NewRoot.ForEach([&Nodes](const FDreamPsdDuiNode& Node, const FString&) { Nodes.Add(&Node); });
			for (const FDreamPsdDuiNode* New : Nodes)
			{
				const FIndex::FEntry* Old = Index.Find(FileId(New->Id));
				if (Old == nullptr)
				{
					continue;
				}
				const FDreamPsdImportManifest::FNode* LastNode = FindLast(*New);
				TArray<FDreamUIStructuralEdit> Edits;
				for (int32 c = Old->Node->Components.Num() - 1; c >= 0; --c)
				{
					const FString& Class = Old->Node->Components[c].ClassName;
					if (!DreamPsdDui::IsOwnedComponent(Class) || New->FindComponent(Class) != nullptr)
					{
						continue;
					}
					const bool bMadeLastTime = LastNode != nullptr && LastNode->Components.Contains(Class);
					if (bMadeLastTime)
					{
						if (LocalLines(Old->Node->Components[c].Properties, LastNode->Components.Find(Class)))
						{
							Report.Conflicts.Add(New->Id + TEXT(".") + Class + TEXT(" | incoming=<removed> | retained local edits or bindings"));
							continue;
						}
						FDreamUIStructuralEdit Remove;
						Remove.Kind = EDreamUIStructuralEditKind::RemoveComponent;
						Remove.NodeId = Old->Node->Id;
						Remove.ComponentIndex = c;
						Edits.Add(Remove);
						Report.Changes.Add(FString::Printf(TEXT("%s: removed + %s, which its layer no longer asks for"), *New->Id, *Class));
					}
				}
				for (const FDreamPsdDuiComponent& C : New->Components)
				{
					const bool bHas = Old->Node->Components.ContainsByPredicate([&C](const FDreamUIComponent& X) { return X.ClassName == C.ClassName; });
					if (!bHas)
					{
						if (bKeepLocal && LastNode && LastNode->Components.Contains(C.ClassName))
						{
							Report.Conflicts.Add(New->Id + TEXT(".") + C.ClassName + TEXT(" | local=<deleted> | keep local"));
							continue;
						}
						FDreamUIStructuralEdit Insert;
						Insert.Kind = EDreamUIStructuralEditKind::InsertComponent;
						Insert.NodeId = Old->Node->Id;
						Insert.ComponentClassName = C.ClassName;
						Edits.Add(Insert);
					}
				}
				for (const FDreamUIStructuralEdit& Edit : Edits)
				{
					if (!Apply({ Edit }))
					{
						return false;
					}
					Old = Index.Find(FileId(New->Id));
					if (Old == nullptr)
					{
						break;
					}
				}
			}
			return true;
		}

		/** The lines the importer owns, set or taken out; everything else is left as it is. */
		bool UpdateProperties()
		{
			TArray<const FDreamPsdDuiNode*> Nodes;
			NewRoot.ForEach([&Nodes](const FDreamPsdDuiNode& Node, const FString&) { Nodes.Add(&Node); });
			// Removals first (structure), then every value in one batch.
			TArray<FDreamUIStructuralEdit> Removes;
			for (const FDreamPsdDuiNode* New : Nodes)
			{
				const FIndex::FEntry* Old = Index.Find(FileId(New->Id));
				const FDreamPsdImportManifest::FNode* LastNode = FindLast(*New);
				if (Old == nullptr || LastNode == nullptr)
				{
					continue;
				}
				auto RemoveLines = [&](const TArray<FDreamUIProperty>& Lines, bool bSlot)
				{
					for (const auto& P : Lines)
					{
						const FString Key = bSlot ? TEXT("@slot ") + P.Name : P.Name;
						const FString* Previous = LastNode->Properties.Find(Key);
						if (P.bSynthesized || New->Find(Key) || !Previous || !WriteValue(New->Id + TEXT(".") + Key, Previous, &P, nullptr))
						{
							continue;
						}
						FDreamUIStructuralEdit Remove;
						Remove.Kind = EDreamUIStructuralEditKind::RemoveProperty;
						Remove.NodeId = Old->Node->Id;
						Remove.PropertyName = P.Name;
						Remove.PropertyTarget = bSlot ? EDreamUIPatchTarget::Slot : EDreamUIPatchTarget::Node;
						Removes.Add(Remove);
					}
				};
				RemoveLines(Old->Node->Properties, false);
				RemoveLines(Old->Node->SlotProperties, true);
				for (int32 c = 0; c < Old->Node->Components.Num(); ++c)
				{
					const FDreamUIComponent& OldComponent = Old->Node->Components[c];
					const FDreamPsdDuiComponent* NewComponent = New->FindComponent(OldComponent.ClassName);
					const TMap<FString, FString>* LastValues = LastNode->Components.Find(OldComponent.ClassName);
					if (NewComponent == nullptr || LastValues == nullptr)
					{
						continue;
					}
					for (const FDreamUIProperty& P : OldComponent.Properties)
					{
						const bool bStillWritten = NewComponent->Properties.ContainsByPredicate([&P](const FDreamPsdDuiProperty& X) { return X.Name == P.Name; });
						if (bStillWritten || !LastValues->Contains(P.Name)
							|| !WriteValue(New->Id + TEXT(".") + OldComponent.ClassName + TEXT(".") + P.Name, LastValues->Find(P.Name), &P, nullptr))
						{
							continue;
						}
						FDreamUIStructuralEdit Remove;
						Remove.Kind = EDreamUIStructuralEditKind::RemoveProperty;
						Remove.NodeId = Old->Node->Id;
						Remove.PropertyName = P.Name;
						Remove.PropertyTarget = EDreamUIPatchTarget::Component;
						Remove.ComponentIndex = c;
						Removes.Add(Remove);
					}
				}
			}
			for (const FDreamUIStructuralEdit& Remove : Removes)
			{
				if (!Apply({ Remove }))
				{
					return false;
				}
			}

			TArray<FDreamUIPropertyEdit> Edits;
			for (const FDreamPsdDuiNode* New : Nodes)
			{
				const FIndex::FEntry* Old = Index.Find(FileId(New->Id));
				if (Old == nullptr)
				{
					continue;
				}
				const FDreamPsdImportManifest::FNode* LastNode = FindLast(*New);
				auto Plan = [&](const FDreamPsdDuiProperty& P, const TArray<FDreamUIProperty>& InOldLines, EDreamUIPatchTarget InTarget, int32 InComponent,
					const TMap<FString, FString>* InLastValues)
				{
					FString Key = P.Name;
					Key.RemoveFromStart(TEXT("@slot "));
					const auto* Current = InOldLines.FindByPredicate([&Key](const FDreamUIProperty& X) { return X.Name == Key; });
					if ((Current && P.bSeedOnly) || (!Current && P.bSeedOnly && bKeepLocal)) { return; }
					const FString Component = InComponent != INDEX_NONE ? Old->Node->Components[InComponent].ClassName + TEXT(".") : FString();
					if (!WriteValue(New->Id + TEXT(".") + Component + P.Name, InLastValues ? InLastValues->Find(P.Name) : nullptr, Current, &P.Value))
					{
						return;
					}
					FDreamUIPropertyEdit Edit;
					Edit.NodeId = Old->Node->Id;
					Edit.Target = InTarget;
					Edit.ComponentIndex = InComponent;
					Edit.PropertyName = Key;
					Edit.NewValueText = P.Value;
					Edits.Add(Edit);
				};
				for (const FDreamPsdDuiProperty& P : New->Properties)
				{
					const bool bSlot = P.Name.StartsWith(TEXT("@slot "));
					Plan(P, bSlot ? Old->Node->SlotProperties : Old->Node->Properties,
						bSlot ? EDreamUIPatchTarget::Slot : EDreamUIPatchTarget::Node, INDEX_NONE, LastNode ? &LastNode->Properties : nullptr);
				}
				for (const FDreamPsdDuiComponent& C : New->Components)
				{
					const int32 Index_ = Old->Node->Components.IndexOfByPredicate([&C](const FDreamUIComponent& X) { return X.ClassName == C.ClassName; });
					if (Index_ == INDEX_NONE)
					{
						continue;
					}
					const TMap<FString, FString>* LastValues = LastNode != nullptr ? LastNode->Components.Find(C.ClassName) : nullptr;
					for (const FDreamPsdDuiProperty& P : C.Properties)
					{
						Plan(P, Old->Node->Components[Index_].Properties, EDreamUIPatchTarget::Component, Index_, LastValues);
					}
				}
			}
			if (Edits.Num() > 0)
			{
				FDreamUIDiagnosticBag Diagnostics;
				if (!FDreamUITextPatcher::SetProperties(Text, Ast, Edits, Diagnostics))
				{
					Report.Errors.Add(FString::Printf(TEXT("some values were not written: %s"), *Diagnostics.ToString()));
					return false;
				}
				Report.Changes.Add(FString::Printf(TEXT("%d values written"), Edits.Num()));
			}
			return Parse();
		}
	};
}

bool DreamPsdDuiMerge::Merge(const FString& InOldText, const FDreamPsdImportManifest* InLastImport, const FDreamPsdDuiNode& InNewRoot,
	FString& OutText, FDreamPsdMergeReport& OutReport, EDreamDesignMergePolicy InPolicy)
{
	const bool bCRLF = InOldText.Contains(TEXT("\r\n"));
	OutText = InOldText.Replace(TEXT("\r\n"), TEXT("\n"));
	DreamPsdDuiMergeLocal::FMerger Merger(OutText, InLastImport, InNewRoot, OutReport);
	Merger.bKeepLocal = InPolicy == EDreamDesignMergePolicy::KeepLocal;
	if (!Merger.Run())
	{
		OutText = InOldText;
		return false;
	}
	if (bCRLF) { OutText.ReplaceInline(TEXT("\n"), TEXT("\r\n")); }
	return true;
}
