// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "MCP/DreamGUIMCPActions.h"
#include "MCP/DreamGUIMCPCompile.h"
#include "MCP/DreamGUIMCPEndpoint.h"
#include "MCP/DreamGUIMCPLayout.h"
#include "MCP/DreamGUIMCPPreviewStats.h"
#include "MCP/DreamGUIMCPResult.h"
#include "Text/DreamUIDiagnostics.h"
#include "Text/DreamUIPaths.h"
#include "Text/DreamUISourceWatcher.h"

#include "AssetCompilingManager.h"
#include "Containers/Ticker.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "HttpServerModule.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Interfaces/IPluginManager.h"
#include "IPAddress.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Modules/ModuleManager.h"
#include "ShaderCompiler.h"
#include "SocketSubsystem.h"
#include "Sockets.h"

/*
 * DreamGUI.MCP.*: the DreamMCP endpoint (protocol 1) and what `layout` and `preview` say about a screen.
 *
 * Every test but the socket ones drives FEndpoint::Handle() with no socket: the real manifest, the real actions, the real
 * compiler, and TickJobs() stepped by hand so a long action's states can be watched one at a time. The Socket tests bind a
 * real listener and talk HTTP to it, which is also where the loopback-only promise and the port two plugins share are
 * checked. The layout rules are tested twice: on snapshots made by hand (one case that must be reported and one that must
 * not, per rule) and end to end on compiled screens whose rects are known. DreamGUI.MCP.Render.* draws and needs a real RHI.
 */
namespace DreamMCPTestLocal
{
	using namespace DreamGUIMCP;

	static const TCHAR* const TestToken = TEXT("dreammcp-test-token-0123456789abcdef");

	/** The real manifest and actions, no socket, no discovery file, no ticker: Handle() and TickJobs() by hand. */
	struct FTestEndpoint
	{
		FEndpoint Endpoint;

		FTestEndpoint(FAutomationTestBase& Test, const EEndpointMode Mode, const bool bCanRender = false)
		{
			RegisterDreamGUIMCPActions(Endpoint);
			FEndpointOptions Options;
			Options.Mode = Mode;
			Options.Token = TestToken;
			Options.bListen = false;
			Options.bPublishDiscovery = false;
			Options.bRegisterTicker = false;
			Options.bCanRender = bCanRender;
			Options.StepBudgetSeconds = 0.0;
			FString Error;
			Test.TestTrue(FString::Printf(TEXT("the endpoint starts (%s)"), *Error), Endpoint.Start(Options, Error));
		}

		~FTestEndpoint()
		{
			Endpoint.Stop();
			ResetDreamGUIMCPActionState();
		}
	};

	static FHttpReply Send(FEndpoint& Endpoint, const TCHAR* Verb, const FString& Route, const FString& Body = FString(),
		const TCHAR* Token = TestToken, const bool bOrigin = false)
	{
		FHttpExchange Exchange;
		Exchange.Verb = Verb;
		Exchange.Path = FString(TEXT("/dream/gui")) + Route;
		if (Token)
		{
			Exchange.Headers.Add(TEXT("x-dream-token"), Token);
		}
		if (bOrigin)
		{
			Exchange.Headers.Add(TEXT("origin"), TEXT("http://localhost:3000"));
		}
		Exchange.Body = Body;
		return Endpoint.Handle(Exchange);
	}

	static FString CallBody(const FString& Action, const FString& ArgsJson = TEXT("{}"), const FString& Id = TEXT("t-1"))
	{
		return FString::Printf(TEXT("{\"id\":\"%s\",\"action\":\"%s\",\"args\":%s}"), *Id, *Action, *ArgsJson);
	}

	static FString JsonString(const FString& Text)
	{
		return Text.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\""));
	}

	static TSharedPtr<FJsonObject> ParseReply(FAutomationTestBase& Test, const FHttpReply& Reply)
	{
		TSharedPtr<FJsonObject> Object = ParseJsonObject(Reply.Body);
		Test.TestTrue(FString::Printf(TEXT("the reply is a JSON object: %s"), *Reply.Body.Left(300)), Object.IsValid());
		return Object.IsValid() ? Object : MakeShared<FJsonObject>();
	}

	static FString Field(const TSharedPtr<FJsonObject>& Object, const TCHAR* Name)
	{
		FString Value;
		if (Object.IsValid())
		{
			Object->TryGetStringField(Name, Value);
		}
		return Value;
	}

	static double Number(const TSharedPtr<FJsonObject>& Object, const TCHAR* Name)
	{
		double Value = 0.0;
		if (Object.IsValid())
		{
			Object->TryGetNumberField(Name, Value);
		}
		return Value;
	}

	static TSharedPtr<FJsonObject> ObjectField(const TSharedPtr<FJsonObject>& Object, const TCHAR* Name)
	{
		const TSharedPtr<FJsonObject>* Child = nullptr;
		if (Object.IsValid() && Object->TryGetObjectField(Name, Child) && Child)
		{
			return *Child;
		}
		return MakeShared<FJsonObject>();
	}

	static TArray<TSharedPtr<FJsonValue>> ArrayField(const TSharedPtr<FJsonObject>& Object, const TCHAR* Name)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Object.IsValid() && Object->TryGetArrayField(Name, Values) && Values)
		{
			return *Values;
		}
		return TArray<TSharedPtr<FJsonValue>>();
	}

	/** The codes of a result's diagnostics, in order. */
	static TArray<FString> Codes(const TSharedPtr<FJsonObject>& Result)
	{
		TArray<FString> Out;
		for (const TSharedPtr<FJsonValue>& Value : ArrayField(Result, TEXT("diagnostics")))
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			if (Value->TryGetObject(Object))
			{
				Out.Add(Field(*Object, TEXT("code")));
			}
		}
		return Out;
	}

	static void ExpectRefused(FAutomationTestBase& Test, const TCHAR* What, const FHttpReply& Reply, const int32 Status, const TCHAR* Reason)
	{
		Test.TestEqual(FString::Printf(TEXT("%s: status"), What), Reply.Status, Status);
		const TSharedPtr<FJsonObject> Body = ParseReply(Test, Reply);
		bool bOk = true;
		Body->TryGetBoolField(TEXT("ok"), bOk);
		Test.TestFalse(FString::Printf(TEXT("%s: ok is false"), What), bOk);
		Test.TestEqual(FString::Printf(TEXT("%s: outcome"), What), Field(Body, TEXT("outcome")), FString(TEXT("refused")));
		Test.TestEqual(FString::Printf(TEXT("%s: reason"), What), Field(Body, TEXT("reason")), FString(Reason));
		Test.TestFalse(FString::Printf(TEXT("%s: has a summary"), What), Field(Body, TEXT("summary")).IsEmpty());
	}

	/** A long call run to its end: the 202, then TickJobs and a poll per tick until the job finishes. The job, or null. */
	static TSharedPtr<FJsonObject> RunToEnd(FAutomationTestBase& Test, FEndpoint& Endpoint, const FString& Body, TArray<FString>* OutStatesSeen = nullptr)
	{
		const FHttpReply Accepted = Send(Endpoint, TEXT("POST"), TEXT("/call"), Body);
		if (!Test.TestEqual(FString::Printf(TEXT("a long action answers 202 (%s)"), *Accepted.Body.Left(300)), Accepted.Status, 202))
		{
			return nullptr;
		}
		const FString Job = Field(ParseReply(Test, Accepted), TEXT("job"));
		const double Deadline = FPlatformTime::Seconds() + 240.0;
		while (FPlatformTime::Seconds() < Deadline)
		{
			const TSharedPtr<FJsonObject> Polled = ParseJsonObject(Send(Endpoint, TEXT("GET"), TEXT("/jobs/") + Job).Body);
			const FString State = Field(Polled, TEXT("state"));
			if (OutStatesSeen && (OutStatesSeen->IsEmpty() || OutStatesSeen->Last() != State))
			{
				OutStatesSeen->Add(State);
			}
			if (State == TEXT("done") || State == TEXT("failed") || State == TEXT("cancelled"))
			{
				return Polled;
			}
			Endpoint.TickJobs();
			// A preview waits for shaders that compile on worker processes: let their results land, as a frame would.
			FAssetCompilingManager::Get().ProcessAsyncTasks(true);
			if (GShaderCompilingManager != nullptr)
			{
				GShaderCompilingManager->ProcessAsyncResults(/*bLimitExecutionTime*/ false, /*bBlockOnGlobalShaderCompletion*/ false);
			}
			FPlatformProcess::Sleep(0.0f);
		}
		Test.AddError(FString::Printf(TEXT("The job %s never finished."), *Job));
		return nullptr;
	}

	static TSharedPtr<FJsonObject> ResultOf(const TSharedPtr<FJsonObject>& Job)
	{
		return ObjectField(Job, TEXT("result"));
	}

	/**
	 * .dui files of one test, under Saved/DreamGUITests/MCP_<guid>/, and the package root their class lines name: a mount of
	 * its own (a class line may not name /Temp, which is read-only to a compile, as /Engine is), taken down afterwards. The
	 * endpoints of these tests are editors, which keep what they compile in memory: nothing is saved under it.
	 */
	struct FScopedSources
	{
		FString Directory;
		FString PackageRoot;
		FString MountRoot;
		FString MountDirectory;

		FScopedSources()
		{
			const FString Unique = FGuid::NewGuid().ToString(EGuidFormats::Digits);
			Directory = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamGUITests"), TEXT("MCP_") + Unique));
			FPaths::NormalizeDirectoryName(Directory);
			IFileManager::Get().MakeDirectory(*Directory, true);
			MountRoot = TEXT("/DreamMCPTests_") + Unique + TEXT("/");
			MountDirectory = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamGUITests"), TEXT("MCPAssets_") + Unique)) + TEXT("/");
			IFileManager::Get().MakeDirectory(*MountDirectory, true);
			FPackageName::RegisterMountPoint(MountRoot, MountDirectory);
			PackageRoot = MountRoot.LeftChop(1);
		}

		~FScopedSources()
		{
			FPackageName::UnRegisterMountPoint(MountRoot, MountDirectory);
			IFileManager::Get().DeleteDirectory(*MountDirectory, false, true);
			IFileManager::Get().DeleteDirectory(*Directory, false, true);
		}

		/** Writes Name.dui with InBody below a `class <root>/WBP_<Name>` line (unless InBody has its own). The absolute path. */
		FString Write(const FString& InName, const FString& InBody, const bool bClassLine = true) const
		{
			const FString Path = FPaths::Combine(Directory, InName + TEXT(".dui"));
			const FString Text = bClassLine ? FString::Printf(TEXT("class %s/WBP_%s\n\n%s"), *PackageRoot, *InName, *InBody) : InBody;
			FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			return Path;
		}
	};

	/** A full-screen root and the lines of its children. */
	static FString Screen(const FString& InChildren)
	{
		return FString::Printf(TEXT(
			"Widget Root {\n"
			"    AnchorData.AnchorMin = (0, 0)\n"
			"    AnchorData.AnchorMax = (1, 1)\n"
			"    AnchorData.SizeDelta = (0, 0)\n"
			"%s\n"
			"}\n"), *InChildren);
	}

	/** The screen whose rects are known (Docs/tools/dreammcp.md walks through the same arithmetic). */
	static const TCHAR* const GoldenScreen = TEXT(
		"    Image Panel {\n"
		"        AnchorData.SizeDelta = (400, 200)\n"
		"        Brush.TintColor = #FF0000\n"
		"    }\n"
		"    Image TopLeft {\n"
		"        AnchorData.AnchorMin = (0, 1)\n"
		"        AnchorData.AnchorMax = (0, 1)\n"
		"        AnchorData.Pivot = (0, 1)\n"
		"        AnchorData.SizeDelta = (100, 50)\n"
		"        AnchorData.AnchoredPosition = (20, -30)\n"
		"        Brush.TintColor = #00FF00\n"
		"    }\n"
		"    Widget Column {\n"
		"        AnchorData.AnchorMin = (1, 0)\n"
		"        AnchorData.AnchorMax = (1, 1)\n"
		"        AnchorData.Pivot = (1, 0.5)\n"
		"        AnchorData.SizeDelta = (300, 0)\n"
		"        + VerticalBox {\n"
		"            Spacing = 10\n"
		"            Padding = (20, 20, 20, 20)\n"
		"        }\n"
		"        Image RowA {\n"
		"            Brush.TintColor = #0000FF\n"
		"            @slot HorizontalAlignment = Fill\n"
		"            @slot SizeRule = Auto\n"
		"        }\n"
		"        Image RowB {\n"
		"            Brush.TintColor = #FFFFFF\n"
		"            @slot HorizontalAlignment = Fill\n"
		"            @slot SizeRule = Auto\n"
		"        }\n"
		"    }\n");

	/** A test that compiles sources meant to fail: their errors reach the log, and must not fail the test. */
	class FQuietTestBase : public FAutomationTestBase
	{
	public:
		FQuietTestBase(const FString& InName, const bool bInComplexTask) : FAutomationTestBase(InName, bInComplexTask) {}
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	/** The node of a layout result's tree at a path, searched depth first. */
	static TSharedPtr<FJsonObject> FindTreeNode(const TSharedPtr<FJsonObject>& InNode, const FString& InPath)
	{
		if (Field(InNode, TEXT("path")) == InPath)
		{
			return InNode;
		}
		for (const TSharedPtr<FJsonValue>& Child : ArrayField(InNode, TEXT("children")))
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			if (Child->TryGetObject(Object))
			{
				if (TSharedPtr<FJsonObject> Found = FindTreeNode(*Object, InPath))
				{
					return Found;
				}
			}
		}
		return nullptr;
	}

	static void ExpectRect(FAutomationTestBase& Test, const TSharedPtr<FJsonObject>& InTree, const TCHAR* InPath, int32 X, int32 Y, int32 W, int32 H)
	{
		const TSharedPtr<FJsonObject> Node = FindTreeNode(InTree, InPath);
		if (!Test.TestTrue(FString::Printf(TEXT("the tree has %s"), InPath), Node.IsValid()))
		{
			return;
		}
		const TSharedPtr<FJsonObject> Rect = ObjectField(Node, TEXT("rect"));
		Test.TestEqual(FString::Printf(TEXT("%s: x"), InPath), static_cast<int32>(Number(Rect, TEXT("x"))), X);
		Test.TestEqual(FString::Printf(TEXT("%s: y"), InPath), static_cast<int32>(Number(Rect, TEXT("y"))), Y);
		Test.TestEqual(FString::Printf(TEXT("%s: w"), InPath), static_cast<int32>(Number(Rect, TEXT("w"))), W);
		Test.TestEqual(FString::Printf(TEXT("%s: h"), InPath), static_cast<int32>(Number(Rect, TEXT("h"))), H);
	}

	// ------------------------------------------------------------------------------- snapshots made by hand

	/** A 1000x600 viewport with a root that fills it. Add returns the new node's index. */
	struct FSnapshotBuilder
	{
		FLayoutSnapshot Snapshot;

		FSnapshotBuilder()
		{
			Snapshot.Viewport = FIntPoint(1000, 600);
			Add(INDEX_NONE, TEXT("Root"), TEXT("Widget"), 0, 0, 1000, 600);
		}

		int32 Add(int32 Parent, const TCHAR* Name, const TCHAR* Type, double X, double Y, double W, double H)
		{
			const int32 Index = Snapshot.Nodes.AddDefaulted();
			FLayoutNode& Node = Snapshot.Nodes[Index];
			Node.Parent = Parent;
			Node.Depth = Parent == INDEX_NONE ? 0 : Snapshot.Nodes[Parent].Depth + 1;
			Node.Name = Name;
			Node.Type = Type;
			Node.Path = Parent == INDEX_NONE ? FString(Name) : Snapshot.Nodes[Parent].Path + TEXT("/") + Name;
			Node.bAuthored = true;
			Node.Line = Index + 1;
			Node.File = TEXT("DUI/Test.dui");
			Node.X = Node.VisX = X;
			Node.Y = Node.VisY = Y;
			Node.W = Node.VisW = W;
			Node.H = Node.VisH = H;
			Node.Order = Index;
			Node.Visual = FCString::Strcmp(Type, TEXT("Widget")) == 0 ? FString() : FString(Type);
			if (Parent != INDEX_NONE)
			{
				Snapshot.Nodes[Parent].Children.Add(Index);
			}
			return Index;
		}

		TArray<FLayoutIssue> Lint() const
		{
			TArray<FLayoutIssue> Issues;
			LintLayout(Snapshot, Issues);
			return Issues;
		}
	};

	static int32 CountCode(const TArray<FLayoutIssue>& Issues, EDreamUIDiagnosticCode Code)
	{
		int32 Count = 0;
		for (const FLayoutIssue& Issue : Issues)
		{
			Count += Issue.Code == static_cast<int32>(Code) ? 1 : 0;
		}
		return Count;
	}

	// ------------------------------------------------------------------------------------- a raw HTTP client

	struct FRawReply
	{
		int32 Status = 0;
		FString Body;
	};

	/** One HTTP/1.1 request over a real TCP connection to 127.0.0.1:Port, ticking the HTTP server between reads. */
	static bool SendRaw(const int32 Port, const FString& RequestText, FRawReply& OutReply, FString& OutError)
	{
		ISocketSubsystem* const Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
		TSharedRef<FInternetAddr> Address = Sockets->CreateInternetAddr();
		bool bValid = false;
		Address->SetIp(TEXT("127.0.0.1"), bValid);
		Address->SetPort(Port);
		FSocket* const Socket = Sockets->CreateSocket(NAME_Stream, TEXT("DreamMCPTestClient"), Address->GetProtocolType());
		if (!Socket || !Socket->Connect(*Address))
		{
			OutError = TEXT("could not connect to 127.0.0.1");
			if (Socket) { Sockets->DestroySocket(Socket); }
			return false;
		}
		Socket->SetNonBlocking(true);
		const FTCHARToUTF8 Utf8(*RequestText);
		int32 Sent = 0;
		Socket->Send(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length(), Sent);

		TArray<uint8> Received;
		bool bComplete = false;
		const double Deadline = FPlatformTime::Seconds() + 10.0;
		while (!bComplete && FPlatformTime::Seconds() < Deadline)
		{
			static_cast<FTSTickerObjectBase&>(FHttpServerModule::Get()).Tick(0.01f);
			uint8 Buffer[4096];
			int32 Read = 0;
			if (Socket->Recv(Buffer, sizeof(Buffer), Read) && Read > 0)
			{
				Received.Append(Buffer, Read);
			}
			const FUTF8ToTCHAR Decoded(reinterpret_cast<const ANSICHAR*>(Received.GetData()), Received.Num());
			const FString Text(Decoded.Length(), Decoded.Get());
			const int32 HeaderEnd = Text.Find(TEXT("\r\n\r\n"));
			if (HeaderEnd != INDEX_NONE)
			{
				TArray<FString> Lines;
				Text.Left(HeaderEnd).ParseIntoArrayLines(Lines);
				int32 ContentLength = -1;
				for (const FString& Line : Lines)
				{
					if (Line.StartsWith(TEXT("content-length:"), ESearchCase::IgnoreCase))
					{
						ContentLength = FCString::Atoi(*Line.RightChop(15).TrimStartAndEnd());
					}
				}
				const FString Body = Text.RightChop(HeaderEnd + 4);
				if (ContentLength >= 0 && FTCHARToUTF8(*Body).Length() >= ContentLength)
				{
					TArray<FString> StatusParts;
					Lines[0].ParseIntoArrayWS(StatusParts);
					OutReply.Status = StatusParts.Num() > 1 ? FCString::Atoi(*StatusParts[1]) : 0;
					OutReply.Body = Body;
					bComplete = true;
				}
			}
			FPlatformProcess::Sleep(0.001f);
		}
		Socket->Close();
		Sockets->DestroySocket(Socket);
		if (!bComplete)
		{
			OutError = TEXT("no complete answer within 10 s");
		}
		return bComplete;
	}

	static FString HelloRequest(const TCHAR* InRoute)
	{
		return FString::Printf(TEXT("GET %s/hello HTTP/1.1\r\nHost: 127.0.0.1\r\nX-Dream-Token: %s\r\nConnection: close\r\n\r\n"), InRoute, TestToken);
	}

	/** Ticks the HTTP server and asks the endpoint to publish until it has, or 10 s. */
	static bool PumpUntilPublished(FEndpoint& Endpoint)
	{
		const double Deadline = FPlatformTime::Seconds() + 10.0;
		while (!Endpoint.IsDiscoveryPublished() && FPlatformTime::Seconds() < Deadline)
		{
			static_cast<FTSTickerObjectBase&>(FHttpServerModule::Get()).Tick(0.01f);
			Endpoint.UpdateDiscovery();
			FPlatformProcess::Sleep(0.005f);
		}
		return Endpoint.IsDiscoveryPublished();
	}
}

using namespace DreamGUIMCP;
using namespace DreamMCPTestLocal;

// ------------------------------------------------------------------------------------------------ protocol

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPHelloTest,
	"DreamGUI.MCP.Protocol.HelloOffersEveryActionOfTheManifest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPHelloTest::RunTest(const FString& Parameters)
{
	FTestEndpoint Test(*this, EEndpointMode::Editor);
	const FHttpReply Reply = Send(Test.Endpoint, TEXT("GET"), TEXT("/hello"));
	TestEqual(TEXT("hello answers 200"), Reply.Status, 200);
	const TSharedPtr<FJsonObject> Body = ParseReply(*this, Reply);
	TestEqual(TEXT("protocol 1"), static_cast<int32>(Number(Body, TEXT("protocol"))), 1);
	TestEqual(TEXT("id"), Field(Body, TEXT("id")), FString(TEXT("gui")));
	TestEqual(TEXT("mode"), Field(Body, TEXT("mode")), FString(TEXT("editor")));
	TestFalse(TEXT("plugin version"), Field(Body, TEXT("plugin")).IsEmpty());
	TestFalse(TEXT("engine version"), Field(Body, TEXT("engine")).IsEmpty());
	TestTrue(TEXT("ws is null without a WebSocket"), Body->HasTypedField<EJson::Null>(TEXT("ws")));
	TestEqual(TEXT("the route is /dream/gui"), Test.Endpoint.GetManifest().Route, FString(TEXT("/dream/gui")));

	TArray<FString> Offered;
	for (const TSharedPtr<FJsonValue>& Value : ArrayField(Body, TEXT("actions")))
	{
		Offered.Add(Value->AsString());
	}
	TArray<FString> Declared;
	for (const FManifestAction& Action : Test.Endpoint.GetManifest().Actions)
	{
		Declared.Add(Action.Name);
	}
	TestEqual(TEXT("hello offers every action of the manifest"), FString::Join(Offered, TEXT(",")), FString::Join(Declared, TEXT(",")));
	TestEqual(TEXT("the actions, in order"), FString::Join(Declared, TEXT(",")), FString(TEXT("check,compile,diagnostics,lookup,layout,preview,info")));

	// `long` in the manifest and the shape of the answer agree: a short action answers 200, a long one 202.
	for (const FManifestAction& Action : Test.Endpoint.GetManifest().Actions)
	{
		const FString Args = Action.Name == TEXT("lookup") ? TEXT("{\"name\":\"Text\"}")
			: (Action.Name == TEXT("compile") || Action.Name == TEXT("layout") || Action.Name == TEXT("preview")) ? TEXT("{\"file\":\"DUI/DoesNotExist.dui\"}")
			: TEXT("{}");
		const FHttpReply Answer = Send(Test.Endpoint, TEXT("POST"), TEXT("/call"), CallBody(Action.Name, Args, Action.Name));
		TestEqual(FString::Printf(TEXT("%s answers %s"), *Action.Name, Action.bLong ? TEXT("202") : TEXT("200")), Answer.Status, Action.bLong ? 202 : 200);
	}
	// Layout reads no pixels: a process that cannot draw still lays screens out. Preview draws.
	TestEqual(TEXT("layout needs only an engine"), Test.Endpoint.GetManifest().FindAction(TEXT("layout"))->Needs, FString(TEXT("engine")));
	TestEqual(TEXT("preview needs a renderer"), Test.Endpoint.GetManifest().FindAction(TEXT("preview"))->Needs, FString(TEXT("render")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPAuthTest,
	"DreamGUI.MCP.Protocol.TokensAndOriginsAreChecked",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPAuthTest::RunTest(const FString& Parameters)
{
	FTestEndpoint Test(*this, EEndpointMode::Editor);
	ExpectRefused(*this, TEXT("no token"), Send(Test.Endpoint, TEXT("GET"), TEXT("/hello"), FString(), nullptr), 401, TEXT("bad-token"));
	ExpectRefused(*this, TEXT("a wrong token"), Send(Test.Endpoint, TEXT("GET"), TEXT("/hello"), FString(), TEXT("dreammcp-test-token-0123456789abcdeX")), 401, TEXT("bad-token"));
	ExpectRefused(*this, TEXT("a shorter token"), Send(Test.Endpoint, TEXT("GET"), TEXT("/hello"), FString(), TEXT("dreammcp")), 401, TEXT("bad-token"));
	ExpectRefused(*this, TEXT("a call without a token"), Send(Test.Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("info")), nullptr), 401, TEXT("bad-token"));
	ExpectRefused(*this, TEXT("an Origin with the right token"), Send(Test.Endpoint, TEXT("GET"), TEXT("/hello"), FString(), TestToken, true), 403, TEXT("origin-not-allowed"));
	ExpectRefused(*this, TEXT("an Origin without a token"), Send(Test.Endpoint, TEXT("GET"), TEXT("/hello"), FString(), nullptr, true), 403, TEXT("origin-not-allowed"));
	TestEqual(TEXT("the right token passes"), Send(Test.Endpoint, TEXT("GET"), TEXT("/hello")).Status, 200);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPRefusalTest,
	"DreamGUI.MCP.Protocol.RefusalsHaveTheirStatusAndReason",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPRefusalTest::RunTest(const FString& Parameters)
{
	FTestEndpoint Editor(*this, EEndpointMode::Editor);
	FEndpoint& Endpoint = Editor.Endpoint;

	const FHttpReply Unknown = Send(Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("explode")));
	ExpectRefused(*this, TEXT("an unknown action"), Unknown, 404, TEXT("unknown-action"));
	TArray<FString> Listed;
	for (const TSharedPtr<FJsonValue>& Value : ArrayField(ObjectField(ParseReply(*this, Unknown), TEXT("data")), TEXT("actions")))
	{
		Listed.Add(Value->AsString());
	}
	TestTrue(TEXT("the unknown-action answer lists the actions"), Listed.Contains(TEXT("layout")));
	ExpectRefused(*this, TEXT("a body that is not JSON"), Send(Endpoint, TEXT("POST"), TEXT("/call"), TEXT("check please")), 400, TEXT("bad-request"));
	ExpectRefused(*this, TEXT("args that are not an object"), Send(Endpoint, TEXT("POST"), TEXT("/call"), TEXT("{\"action\":\"check\",\"args\":[1]}")), 400, TEXT("bad-args"));
	ExpectRefused(*this, TEXT("an argument the action does not take"), Send(Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("check"), TEXT("{\"path\":\"x.dui\"}"))), 400, TEXT("bad-args"));
	ExpectRefused(*this, TEXT("an argument of the wrong type"), Send(Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("check"), TEXT("{\"file\":3}"))), 400, TEXT("bad-args"));
	ExpectRefused(*this, TEXT("a required argument missing"), Send(Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("layout"))), 400, TEXT("bad-args"));
	ExpectRefused(*this, TEXT("a value outside its enum"), Send(Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("lookup"), TEXT("{\"name\":\"x\",\"kind\":\"teapot\"}"))), 400, TEXT("bad-args"));
	ExpectRefused(*this, TEXT("an integer that is not one"), Send(Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("layout"), TEXT("{\"file\":\"a.dui\",\"width\":800.5}"))), 400, TEXT("bad-args"));
	ExpectRefused(*this, TEXT("a number below its minimum"), Send(Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("layout"), TEXT("{\"file\":\"a.dui\",\"width\":10}"))), 400, TEXT("bad-args"));
	ExpectRefused(*this, TEXT("an unknown route"), Send(Endpoint, TEXT("GET"), TEXT("/status")), 404, TEXT("unknown-route"));
	ExpectRefused(*this, TEXT("a route under another prefix"), [&]() { FHttpExchange E; E.Verb = TEXT("GET"); E.Path = TEXT("/dream/shader/hello"); E.Headers.Add(TEXT("x-dream-token"), TestToken); return Endpoint.Handle(E); }(), 404, TEXT("unknown-route"));
	ExpectRefused(*this, TEXT("the wrong verb"), Send(Endpoint, TEXT("GET"), TEXT("/call")), 405, TEXT("bad-method"));
	ExpectRefused(*this, TEXT("an unknown job"), Send(Endpoint, TEXT("GET"), TEXT("/jobs/nope")), 404, TEXT("unknown-job"));
	ExpectRefused(*this, TEXT("cancelling an unknown job"), Send(Endpoint, TEXT("POST"), TEXT("/jobs/nope/cancel")), 404, TEXT("unknown-job"));
	ExpectRefused(*this, TEXT("shutdown of an editor"), Send(Endpoint, TEXT("POST"), TEXT("/shutdown")), 409, TEXT("not-a-host"));
	TestFalse(TEXT("an editor does not shut down"), Endpoint.IsShutdownRequested());

	// A long action stays long when it is refused before it starts: 202, and a job whose result is the refusal.
	const TSharedPtr<FJsonObject> NoRenderer = ResultOf(RunToEnd(*this, Endpoint, CallBody(TEXT("preview"), TEXT("{\"file\":\"DUI/a.dui\"}"), TEXT("r-1"))));
	TestEqual(TEXT("preview without a renderer is refused"), Field(NoRenderer, TEXT("reason")), FString(TEXT("render-unavailable")));
	const TSharedPtr<FJsonObject> Missing = ResultOf(RunToEnd(*this, Endpoint, CallBody(TEXT("layout"), TEXT("{\"file\":\"DUI/DoesNotExist.dui\"}"), TEXT("r-2"))));
	TestEqual(TEXT("layout of a file that is not there is refused"), Field(Missing, TEXT("reason")), FString(TEXT("not-found")));
	const TSharedPtr<FJsonObject> BadSizes = ResultOf(RunToEnd(*this, Endpoint, CallBody(TEXT("layout"), TEXT("{\"file\":\"DUI/a.dui\",\"sizes\":\"wide\"}"), TEXT("r-3"))));
	TestEqual(TEXT("sizes that do not read are refused"), Field(BadSizes, TEXT("reason")), FString(TEXT("bad-args")));

	FTestEndpoint Host(*this, EEndpointMode::Host);
	const FHttpReply Shutdown = Send(Host.Endpoint, TEXT("POST"), TEXT("/shutdown"));
	TestEqual(TEXT("a host accepts shutdown"), Shutdown.Status, 200);
	TestTrue(TEXT("and says so to its lifetime"), Host.Endpoint.IsShutdownRequested());
	return true;
}

// ------------------------------------------------------------------------------------------------------ jobs

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FDreamMCPJobsTest,
	FQuietTestBase,
	"DreamGUI.MCP.Jobs.APolledJobRunsAndACancelledOneStops",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPJobsTest::RunTest(const FString& Parameters)
{
	FTestEndpoint Test(*this, EEndpointMode::Editor);
	FEndpoint& Endpoint = Test.Endpoint;
	FScopedSources Sources;
	const FString File = Sources.Write(TEXT("Jobs"), Screen(TEXT("    Text Label { Text = \"Hi\" }")));
	const FString Args = FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(File));
	const auto Job = [this](const FHttpReply& Reply) { return Field(ParseReply(*this, Reply), TEXT("job")); };
	const auto State = [this, &Endpoint](const FString& Id) { return Field(ParseReply(*this, Send(Endpoint, TEXT("GET"), TEXT("/jobs/") + Id)), TEXT("state")); };
	const auto Busy = [this, &Endpoint]() { bool bBusy = false; ParseReply(*this, Send(Endpoint, TEXT("GET"), TEXT("/hello")))->TryGetBoolField(TEXT("busy"), bBusy); return bBusy; };

	const FString A = Job(Send(Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("check"), Args, TEXT("job-a"))));
	TestEqual(TEXT("a repeated call id answers with the same job"), Job(Send(Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("check"), Args, TEXT("job-a")))), A);
	const FString B = Job(Send(Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("check"), Args, TEXT("job-b"))));
	TestFalse(TEXT("another call id is another job"), A == B);
	TestEqual(TEXT("a new job is queued"), State(A), FString(TEXT("queued")));
	TestTrue(TEXT("hello is busy while jobs wait"), Busy());

	bool bCancelled = false;
	ParseReply(*this, Send(Endpoint, TEXT("POST"), TEXT("/jobs/") + B + TEXT("/cancel")))->TryGetBoolField(TEXT("cancelled"), bCancelled);
	TestTrue(TEXT("a queued job is cancelled"), bCancelled);
	TestEqual(TEXT("and stays cancelled"), State(B), FString(TEXT("cancelled")));

	// A layout of several sizes is several steps: it can be stopped between them.
	const FString L = Job(Send(Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("layout"),
		FString::Printf(TEXT("{\"file\":\"%s\",\"sizes\":\"800x600, 1280x720\"}"), *JsonString(File)), TEXT("job-l"))));
	Endpoint.TickJobs(); // runs A to its end (one file is one step)
	TestEqual(TEXT("the check is done"), State(A), FString(TEXT("done")));
	Endpoint.TickJobs(); // starts the layout: its compile
	TestEqual(TEXT("the layout runs"), State(L), FString(TEXT("running")));
	const TSharedPtr<FJsonObject> Progress = ObjectField(ParseReply(*this, Send(Endpoint, TEXT("GET"), TEXT("/jobs/") + L)), TEXT("progress"));
	TestTrue(TEXT("a running job reports a progress message"), !Field(Progress, TEXT("message")).IsEmpty());
	bool bPending = false;
	ParseReply(*this, Send(Endpoint, TEXT("POST"), TEXT("/jobs/") + L + TEXT("/cancel")))->TryGetBoolField(TEXT("pending"), bPending);
	TestTrue(TEXT("cancelling a running job is pending"), bPending);
	Endpoint.TickJobs();
	TestEqual(TEXT("the next step stops it"), State(L), FString(TEXT("cancelled")));
	TestFalse(TEXT("hello is idle again"), Busy());

	// A layout is a compile, a step per size and the words: polled, it is seen queued, running, then done.
	TArray<FString> Seen;
	const TSharedPtr<FJsonObject> Done = RunToEnd(*this, Endpoint, CallBody(TEXT("layout"), Args, TEXT("job-c")), &Seen);
	TestEqual(TEXT("a polled job passes through queued, running and done"), FString::Join(Seen, TEXT(",")), FString(TEXT("queued,running,done")));
	TestEqual(TEXT("a job description echoes the call id"), Field(Done, TEXT("id")), FString(TEXT("job-c")));
	TestEqual(TEXT("and names its action"), Field(Done, TEXT("action")), FString(TEXT("layout")));
	TestEqual(TEXT("and carries its result"), Field(ResultOf(Done), TEXT("outcome")), FString(TEXT("ok")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPBusyEndpointsTest,
	"DreamGUI.MCP.Jobs.TheIdleFrameCapWaitsForEveryDreamEndpoint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPBusyEndpointsTest::RunTest(const FString& Parameters)
{
	IConsoleVariable* Shared = BusyEndpoints::Find();
	if (!TestNotNull(TEXT("DreamMCP.BusyEndpoints exists"), Shared))
	{
		return false;
	}
	TestTrue(TEXT("under the name every Dream plugin looks for"), IConsoleManager::Get().FindConsoleVariable(TEXT("DreamMCP.BusyEndpoints")) == Shared);
	TestTrue(TEXT("found again, not registered twice"), BusyEndpoints::Find() == Shared);
	const int32 Before = Shared->GetInt();
	Shared->Set(0, ECVF_SetByCode);
	ON_SCOPE_EXIT { Shared->Set(Before, ECVF_SetByCode); };
	TestEqual(TEXT("every endpoint idle: fifteen frames a second"), BusyEndpoints::HostFrameCap(), 15);

	// Another Dream plugin's endpoint in the process takes a job and counts itself in, as its own code does.
	Shared->Set(Shared->GetInt() + 1, ECVF_SetByCode);
	TestEqual(TEXT("another plugin busy: no cap, though DreamGUI's endpoint is idle"), BusyEndpoints::HostFrameCap(), 0);

	FScopedSources Sources;
	const FString File = Sources.Write(TEXT("Busy"), Screen(TEXT("    Text Label { Text = \"Busy\" }")));
	const FString Args = FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(File));
	{
		FTestEndpoint Test(*this, EEndpointMode::Editor);
		TestEqual(TEXT("a queued job is accepted"), Send(Test.Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("check"), Args, TEXT("b-1"))).Status, 202);
		TestEqual(TEXT("and counts DreamGUI in"), Shared->GetInt(), 2);
		for (int32 Tick = 0; Tick < 100 && Test.Endpoint.IsBusy(); ++Tick)
		{
			Test.Endpoint.TickJobs();
		}
		TestFalse(TEXT("the job ends"), Test.Endpoint.IsBusy());
		TestEqual(TEXT("and counts DreamGUI out"), Shared->GetInt(), 1);
		TestEqual(TEXT("the other plugin still busy: still no cap"), BusyEndpoints::HostFrameCap(), 0);

		Shared->Set(Shared->GetInt() - 1, ECVF_SetByCode);
		TestEqual(TEXT("the other plugin idle too: the cap comes back"), BusyEndpoints::HostFrameCap(), 15);

		TestEqual(TEXT("another job"), Send(Test.Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("check"), Args, TEXT("b-2"))).Status, 202);
		TestEqual(TEXT("counts DreamGUI in again"), Shared->GetInt(), 1);
	}
	TestEqual(TEXT("an endpoint stopped with a job queued takes its count back"), Shared->GetInt(), 0);
	BusyEndpoints::Add(-1);
	TestEqual(TEXT("and the count never goes below 0"), Shared->GetInt(), 0);
	return true;
}

// ---------------------------------------------------------------------------------------------------- socket

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPSocketTest,
	"DreamGUI.MCP.Socket.AnswersOnLoopbackOnlyAndPublishesOnceItAnswers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPSocketTest::RunTest(const FString& Parameters)
{
	const FString DiscoveryDirectory = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamGUITests"), TEXT("MCPDiscovery")));
	FEndpoint Endpoint;
	RegisterDreamGUIMCPActions(Endpoint);
	FEndpointOptions Options;
	Options.Mode = EEndpointMode::Host;
	Options.Port = 47960;
	Options.PortAttempts = 30;
	Options.Token = TestToken;
	Options.bRegisterTicker = false;
	Options.DiscoveryDirectory = DiscoveryDirectory;
	FString Error;
	if (!TestTrue(FString::Printf(TEXT("a real listener starts (%s)"), *Error), Endpoint.Start(Options, Error)))
	{
		return false;
	}
	ON_SCOPE_EXIT { Endpoint.Stop(); ResetDreamGUIMCPActionState(); IFileManager::Get().DeleteDirectory(*DiscoveryDirectory, false, true); };
	const int32 Port = Endpoint.GetPort();

	TestFalse(TEXT("no discovery file before it has answered"), IFileManager::Get().FileExists(*Endpoint.GetDiscoveryFilePath()));
	Endpoint.UpdateDiscovery();
	TestFalse(TEXT("nor while its own hello waits for the HTTP server to tick"), Endpoint.IsDiscoveryPublished());
	TestTrue(TEXT("published once its own hello is answered"), PumpUntilPublished(Endpoint));
	TestEqual(TEXT("as gui.json"), FPaths::GetCleanFilename(Endpoint.GetDiscoveryFilePath()), FString(TEXT("gui.json")));
	FString DiscoveryText;
	FFileHelper::LoadFileToString(DiscoveryText, *Endpoint.GetDiscoveryFilePath());
	const TSharedPtr<FJsonObject> Discovery = ParseJsonObject(DiscoveryText);
	if (TestTrue(TEXT("the discovery file is JSON"), Discovery.IsValid()))
	{
		TestEqual(TEXT("its pid"), static_cast<int64>(Number(Discovery, TEXT("pid"))), static_cast<int64>(FPlatformProcess::GetCurrentProcessId()));
		TestEqual(TEXT("its port"), static_cast<int32>(Number(Discovery, TEXT("port"))), Port);
		TestEqual(TEXT("its id"), Field(Discovery, TEXT("id")), FString(TEXT("gui")));
		TestEqual(TEXT("its route"), Field(Discovery, TEXT("route")), FString(TEXT("/dream/gui")));
		TestEqual(TEXT("its mode"), Field(Discovery, TEXT("mode")), FString(TEXT("host")));
		TestEqual(TEXT("its token"), Field(Discovery, TEXT("token")), FString(TestToken));
	}

	FRawReply Reply;
	TestTrue(FString::Printf(TEXT("hello over HTTP (%s)"), *Error), SendRaw(Port, HelloRequest(TEXT("/dream/gui")), Reply, Error));
	TestEqual(TEXT("answers 200"), Reply.Status, 200);
	FRawReply Denied;
	SendRaw(Port, TEXT("GET /dream/gui/hello HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n"), Denied, Error);
	TestEqual(TEXT("a request without the token over HTTP is 401"), Denied.Status, 401);
	FRawReply Called;
	const FString Body = CallBody(TEXT("info"));
	SendRaw(Port, FString::Printf(TEXT("POST /dream/gui/call HTTP/1.1\r\nHost: 127.0.0.1\r\nX-Dream-Token: %s\r\nContent-Type: application/json\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s"),
		TestToken, FTCHARToUTF8(*Body).Length(), *Body), Called, Error);
	TestEqual(TEXT("a short call over HTTP is 200"), Called.Status, 200);

	FString Exposed;
	TestTrue(FString::Printf(TEXT("nothing answers on a non-loopback address (%s)"), *Exposed), FEndpoint::ProveLoopbackOnly(Port, Exposed));
	const FString DiscoveryPath = Endpoint.GetDiscoveryFilePath();
	Endpoint.Stop();
	TestFalse(TEXT("stopping deletes the discovery file"), IFileManager::Get().FileExists(*DiscoveryPath));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPSharedPortTest,
	"DreamGUI.MCP.Socket.SharesItsPortWithAnotherDreamPlugin",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPSharedPortTest::RunTest(const FString& Parameters)
{
	// Another Dream plugin's endpoint in the same process, as DreamShader's is: its own manifest and route, the same port.
	static const TCHAR* const OtherManifest = TEXT(
		"{\"schema\":1,\"protocol\":1,\"id\":\"other\",\"plugin\":\"OtherPlugin\",\"route\":\"/dream/other\","
		"\"actions\":[{\"name\":\"info\",\"needs\":\"engine\",\"args\":{\"type\":\"object\",\"properties\":{}}}]}");
	const FString DiscoveryDirectory = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamGUITests"), TEXT("MCPSharedPort")));
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*DiscoveryDirectory, false, true); };

	FEndpoint Gui;
	RegisterDreamGUIMCPActions(Gui);
	FEndpoint Other;
	FActionHandler OtherInfo;
	OtherInfo.Run = [](const FActionCall&) { return FResult::MakeOk(TEXT("other")); };
	Other.RegisterAction(TEXT("info"), MoveTemp(OtherInfo));

	FEndpointOptions Options;
	Options.Mode = EEndpointMode::Host;
	// Let the OS choose a free loopback port. A failed HTTP bind logs an automation error even if a retry succeeds.
	ISocketSubsystem* const Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	TSharedRef<FInternetAddr> Loopback = Sockets->CreateInternetAddr();
	Loopback->SetLoopbackAddress();
	Loopback->SetPort(0);
	FUniqueSocket Probe = Sockets->CreateUniqueSocket(NAME_Stream, TEXT("DreamMCPPortProbe"), Loopback->GetProtocolType());
	if (!TestTrue(TEXT("bind a temporary loopback port"), Probe && Probe->Bind(*Loopback)))
	{
		return false;
	}
	Options.Port = Probe->GetPortNo();
	Probe.Reset();
	Options.PortAttempts = 1;
	Options.Token = TestToken;
	Options.bRegisterTicker = false;
	Options.DiscoveryDirectory = DiscoveryDirectory;
	FString Error;
	if (!TestTrue(FString::Printf(TEXT("the other plugin's endpoint starts first (%s)"), *Error), [&]() { FEndpointOptions O = Options; O.ManifestText = OtherManifest; return Other.Start(O, Error); }()))
	{
		return false;
	}
	ON_SCOPE_EXIT { Other.Stop(); };
	if (!TestTrue(FString::Printf(TEXT("DreamGUI's starts beside it (%s)"), *Error), Gui.Start(Options, Error)))
	{
		return false;
	}
	ON_SCOPE_EXIT { Gui.Stop(); ResetDreamGUIMCPActionState(); };
	TestEqual(TEXT("both listen on one port"), Gui.GetPort(), Other.GetPort());
	TestTrue(TEXT("DreamGUI publishes"), PumpUntilPublished(Gui));
	TestTrue(TEXT("the other publishes"), PumpUntilPublished(Other));
	TestEqual(TEXT("two discovery files: gui.json"), FPaths::GetCleanFilename(Gui.GetDiscoveryFilePath()), FString(TEXT("gui.json")));
	TestEqual(TEXT("and other.json"), FPaths::GetCleanFilename(Other.GetDiscoveryFilePath()), FString(TEXT("other.json")));
	TestTrue(TEXT("both files are there"), IFileManager::Get().FileExists(*Gui.GetDiscoveryFilePath()) && IFileManager::Get().FileExists(*Other.GetDiscoveryFilePath()));

	FRawReply GuiHello;
	FRawReply OtherHello;
	SendRaw(Gui.GetPort(), HelloRequest(TEXT("/dream/gui")), GuiHello, Error);
	SendRaw(Gui.GetPort(), HelloRequest(TEXT("/dream/other")), OtherHello, Error);
	TestEqual(TEXT("the port answers DreamGUI's route"), Field(ParseJsonObject(GuiHello.Body), TEXT("id")), FString(TEXT("gui")));
	TestEqual(TEXT("and the other's"), Field(ParseJsonObject(OtherHello.Body), TEXT("id")), FString(TEXT("other")));

	// One stopping takes only its own route and file.
	const FString OtherFile = Other.GetDiscoveryFilePath();
	Other.Stop();
	TestFalse(TEXT("the other's file goes with it"), IFileManager::Get().FileExists(*OtherFile));
	TestTrue(TEXT("DreamGUI's stays"), IFileManager::Get().FileExists(*Gui.GetDiscoveryFilePath()));
	FRawReply StillThere;
	SendRaw(Gui.GetPort(), HelloRequest(TEXT("/dream/gui")), StillThere, Error);
	TestEqual(TEXT("and DreamGUI still answers"), StillThere.Status, 200);
	return true;
}

// --------------------------------------------------------------------------------------------------- actions

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FDreamMCPCheckTest,
	FQuietTestBase,
	"DreamGUI.MCP.Actions.CheckReportsErrorsAtTheirLinesAndWritesNothing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPCheckTest::RunTest(const FString& Parameters)
{
	FTestEndpoint Test(*this, EEndpointMode::Editor);
	FScopedSources Sources;
	const FString Good = Sources.Write(TEXT("Good"), Screen(TEXT("    Text Label { Text = \"Hello\" }")));
	const FString Bad = Sources.Write(TEXT("Bad"), Screen(TEXT("    Text Label { Text = \"Hello\" }\n    Text Label { Text = \"Twice\" }\n    Wobble Nope { }")));

	const TSharedPtr<FJsonObject> Clean = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("check"), FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(Good)))));
	TestEqual(TEXT("a good file checks ok"), Field(Clean, TEXT("outcome")), FString(TEXT("ok")));
	TestEqual(TEXT("with its nodes counted"), static_cast<int32>(Number(ObjectField(Clean, TEXT("data")), TEXT("checked"))), 1);

	const TSharedPtr<FJsonObject> Broken = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("check"), FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(Bad)), TEXT("t-2"))));
	TestEqual(TEXT("a broken file is a source error"), Field(Broken, TEXT("outcome")), FString(TEXT("source-error")));
	const TArray<TSharedPtr<FJsonValue>> Diagnostics = ArrayField(Broken, TEXT("diagnostics"));
	if (TestTrue(TEXT("with diagnostics"), Diagnostics.Num() >= 1))
	{
		const TSharedPtr<FJsonObject> First = Diagnostics[0]->AsObject();
		TestTrue(TEXT("a diagnostic has a DUI code"), Field(First, TEXT("code")).StartsWith(TEXT("DUI")));
		TestEqual(TEXT("and is an error"), Field(First, TEXT("severity")), FString(TEXT("error")));
		TestTrue(TEXT("at a line"), Number(First, TEXT("line")) > 0);
		TestTrue(TEXT("with its page in the manual"), Field(First, TEXT("doc")).StartsWith(TEXT("https://gui.toolchain.64hz.cn/en/docs/diagnostics/dui")));
		TestFalse(TEXT("and no absolute path in its file"), Field(First, TEXT("file")).Contains(TEXT(":/")));
	}
	TestTrue(TEXT("the duplicate id is DUI3001"), Codes(Broken).Contains(TEXT("DUI3001")));
	TestFalse(TEXT("check builds no Blueprint"), FPackageName::DoesPackageExist(Sources.PackageRoot + TEXT("/WBP_Good")) || FindPackage(nullptr, *(Sources.PackageRoot + TEXT("/WBP_Good"))) != nullptr);
	TestTrue(TEXT("and says so"), Field(Clean, TEXT("summary")).Contains(TEXT("Nothing was built")));

	// The two spellings of the middle: a text's own alignment says Middle, a slot's says Center. The error names the other.
	const FString Aligned = Sources.Write(TEXT("Aligned"), Screen(TEXT("    Text Label { Text = \"Hello\"  VAlign = Center }")));
	const TArray<TSharedPtr<FJsonValue>> AlignDiagnostics = ArrayField(ResultOf(RunToEnd(*this, Test.Endpoint,
		CallBody(TEXT("check"), FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(Aligned)), TEXT("t-3")))), TEXT("diagnostics"));
	TestTrue(TEXT("VAlign = Center on a text suggests Middle"), AlignDiagnostics.Num() > 0
		&& Field(AlignDiagnostics[0]->AsObject(), TEXT("message")).Contains(TEXT("did you mean 'Middle'")));

	// One misspelt line in a style that three texts wear: one error, which says how many nodes it was raised for.
	const FString Worn = Sources.Write(TEXT("Worn"), FString(TEXT("style Label {\n    FontSize = 20\n    Colr = #FFFFFF\n}\n\n"))
		+ Screen(TEXT("    Text A : Label { Text = \"A\" }\n    Text B : Label { Text = \"B\" }\n    Text C : Label { Text = \"C\" }")));
	const TSharedPtr<FJsonObject> WornResult = ResultOf(RunToEnd(*this, Test.Endpoint,
		CallBody(TEXT("check"), FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(Worn)), TEXT("t-4"))));
	const TArray<TSharedPtr<FJsonValue>> WornDiagnostics = ArrayField(WornResult, TEXT("diagnostics"));
	if (TestEqual(TEXT("a style's error worn by three nodes is one entry"), WornDiagnostics.Num(), 1))
	{
		TestTrue(TEXT("which says how often it was raised"), Field(WornDiagnostics[0]->AsObject(), TEXT("message")).Contains(TEXT("raised 3 times by this one line")));
	}
	TestTrue(FString::Printf(TEXT("and is counted once: %s"), *Field(WornResult, TEXT("summary"))), Field(WornResult, TEXT("summary")).Contains(TEXT("1 error,")));

	// A library -- styles and resources, no root, no class line -- is read and not built, and its having no root is no error.
	const FString Library = Sources.Write(TEXT("Library"),
		TEXT("resources {\n    Color Ink = #E6E9F0\n}\n\nstyle Body {\n    FontSize = 18\n    Color = @Ink\n}\n"), /*bClassLine*/ false);
	const TSharedPtr<FJsonObject> LibraryResult = ResultOf(RunToEnd(*this, Test.Endpoint,
		CallBody(TEXT("check"), FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(Library)), TEXT("t-5"))));
	TestEqual(FString::Printf(TEXT("a library checks ok: %s"), *Field(LibraryResult, TEXT("summary"))), Field(LibraryResult, TEXT("outcome")), FString(TEXT("ok")));
	TestEqual(TEXT("with no diagnostic"), ArrayField(LibraryResult, TEXT("diagnostics")).Num(), 0);
	TestTrue(TEXT("and is said to be a library"), Field(LibraryResult, TEXT("summary")).Contains(TEXT("a library")));
	// A class line says the file is a screen: one with no root is still told so.
	const FString Rootless = Sources.Write(TEXT("Rootless"), TEXT("style Body {\n    FontSize = 18\n}\n"));
	const TSharedPtr<FJsonObject> RootlessResult = ResultOf(RunToEnd(*this, Test.Endpoint,
		CallBody(TEXT("check"), FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(Rootless)), TEXT("t-6"))));
	TestTrue(TEXT("a file with a class line and no root is DUI2006"), Codes(RootlessResult).Contains(TEXT("DUI2006")));

	// A value a library's style gets wrong is reported in the library, at the style's line -- not at that line number of
	// the screen that wears the style.
	const FString BadLibrary = Sources.Write(TEXT("BrokenLibrary"),
		TEXT("// a library\n\nstyle Rounded {\n    CornerRadius = (4, 4)\n}\n"), /*bClassLine*/ false);
	const FString Wearer = Sources.Write(TEXT("Wearer"), FString::Printf(TEXT("use \"%s\"\n\n%s"), *BadLibrary,
		*Screen(TEXT("    RectBlock Face : Rounded { }"))));
	const TSharedPtr<FJsonObject> WearerResult = ResultOf(RunToEnd(*this, Test.Endpoint,
		CallBody(TEXT("check"), FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(Wearer)), TEXT("t-7"))));
	const TArray<TSharedPtr<FJsonValue>> WearerDiagnostics = ArrayField(WearerResult, TEXT("diagnostics"));
	if (TestEqual(FString::Printf(TEXT("the style's wrong value is one error: %s"), *Field(WearerResult, TEXT("summary"))), WearerDiagnostics.Num(), 1))
	{
		const TSharedPtr<FJsonObject> Wrong = WearerDiagnostics[0]->AsObject();
		TestEqual(TEXT("a tuple of the wrong length is DUI4004"), Field(Wrong, TEXT("code")), FString(TEXT("DUI4004")));
		TestTrue(FString::Printf(TEXT("reported in the library (%s)"), *Field(Wrong, TEXT("file"))), Field(Wrong, TEXT("file")).EndsWith(TEXT("BrokenLibrary.dui")));
		TestEqual(TEXT("at the style's line"), static_cast<int32>(Number(Wrong, TEXT("line"))), 4);
	}
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FDreamMCPCompileTest,
	FQuietTestBase,
	"DreamGUI.MCP.Actions.CompileBuildsTheComponentsAScreenPlacesFirst",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPCompileTest::RunTest(const FString& Parameters)
{
	FTestEndpoint Test(*this, EEndpointMode::Editor);
	FScopedSources Sources;
	const FString Card = Sources.Write(TEXT("Card"), TEXT(
		"Widget Root {\n"
		"    AnchorData.SizeDelta = (200, 100)\n"
		"    Image Face { AnchorData.AnchorMin = (0, 0)  AnchorData.AnchorMax = (1, 1)  AnchorData.SizeDelta = (0, 0) }\n"
		"}\n"));
	const FString Menu = Sources.Write(TEXT("Menu"), FString::Printf(TEXT("use \"%s\" as Card\n\n%s"), *Card,
		*Screen(TEXT("    Card First { AnchorData.AnchoredPosition = (0, 100) }\n    Card Second { AnchorData.AnchoredPosition = (0, -100) }"))));

	const TSharedPtr<FJsonObject> Built = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("compile"), FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(Menu)))));
	TestEqual(TEXT("the screen compiles"), Field(Built, TEXT("outcome")), FString(TEXT("ok")));
	TArray<FString> Order;
	for (const TSharedPtr<FJsonValue>& Asset : ArrayField(ObjectField(Built, TEXT("data")), TEXT("assets")))
	{
		Order.Add(FPackageName::GetLongPackageAssetName(Field(Asset->AsObject(), TEXT("asset"))));
	}
	TestEqual(TEXT("the component before the screen that places it"), FString::Join(Order, TEXT(",")), FString(TEXT("WBP_Card,WBP_Menu")));
	const TArray<TSharedPtr<FJsonValue>> Writes = ArrayField(Built, TEXT("writes"));
	TestEqual(TEXT("both are written"), Writes.Num(), 2);
	if (Writes.Num() > 0)
	{
		TestEqual(TEXT("in the user's editor, in memory"), Field(Writes[0]->AsObject(), TEXT("state")), FString(TEXT("memory")));
	}

	const TSharedPtr<FJsonObject> Again = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("compile"), FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(Menu)), TEXT("t-2"))));
	TestEqual(TEXT("unchanged sources are not compiled again"), ArrayField(Again, TEXT("writes")).Num(), 0);

	const FString NoClass = Sources.Write(TEXT("NoClass"), Screen(TEXT("    Text Label { Text = \"x\" }")), /*bClassLine*/ false);
	const TSharedPtr<FJsonObject> Refused = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("compile"), FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(NoClass)), TEXT("t-3"))));
	TestEqual(TEXT("a file with no class line is refused"), Field(Refused, TEXT("reason")), FString(TEXT("no-class-line")));
	TestFalse(TEXT("and told what to write"), ArrayField(Refused, TEXT("next")).IsEmpty());

	const FString Broken = Sources.Write(TEXT("Broken"), Screen(TEXT("    Text Label { Text = \"x\" ")));
	const TSharedPtr<FJsonObject> Failed = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("compile"), FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(Broken)), TEXT("t-4"))));
	TestEqual(TEXT("a file that does not parse is a source error"), Field(Failed, TEXT("outcome")), FString(TEXT("source-error")));

	// diagnostics: what the engine holds, errors first, without compiling.
	const FHttpReply Held = Send(Test.Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("diagnostics"), TEXT("{}"), TEXT("t-5")));
	TestEqual(TEXT("diagnostics is short"), Held.Status, 200);
	const TSharedPtr<FJsonObject> HeldBody = ParseReply(*this, Held);
	const TArray<TSharedPtr<FJsonValue>> HeldDiagnostics = ArrayField(HeldBody, TEXT("diagnostics"));
	if (TestTrue(TEXT("it holds the broken file's error"), HeldDiagnostics.Num() > 0))
	{
		TestEqual(TEXT("errors first"), Field(HeldDiagnostics[0]->AsObject(), TEXT("severity")), FString(TEXT("error")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPHoldsTheWatcherTest,
	"DreamGUI.MCP.Actions.TheSourceWatcherWaitsWhileAJobLooksAtAScreen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * The source watcher rebuilds a .dui a moment after it changes. When a library a screen used had just changed, its
 * rebuild landed in the frames a preview spent settling the screen it had put on its stage, reinstanced it there, and
 * the picture came out empty ("draws almost nothing"); the next preview was fine. The endpoint now builds what the
 * watcher has queued before a job starts and holds the watcher's queue until it is idle again.
 */
bool FDreamMCPHoldsTheWatcherTest::RunTest(const FString& Parameters)
{
	FTestEndpoint Test(*this, EEndpointMode::Editor);
	FScopedSources Sources;
	const FString File = Sources.Write(TEXT("Held"), Screen(TEXT("    Text Label { Text = \"Hello\" }")));
	TestFalse(TEXT("idle, the watcher's queue is free"), FDreamUISourceWatcher::IsQueueHeld());

	const FHttpReply Accepted = Send(Test.Endpoint, TEXT("POST"), TEXT("/call"),
		CallBody(TEXT("layout"), FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(File)), TEXT("held-1")));
	if (!TestEqual(TEXT("the layout is accepted"), Accepted.Status, 202))
	{
		return false;
	}
	TestTrue(TEXT("with a job queued, the watcher's queue is held"), FDreamUISourceWatcher::IsQueueHeld());
	const FString Job = Field(ParseReply(*this, Accepted), TEXT("job"));
	FString State;
	for (int32 Tick = 0; Tick < 2000; ++Tick)
	{
		State = Field(ParseJsonObject(Send(Test.Endpoint, TEXT("GET"), TEXT("/jobs/") + Job).Body), TEXT("state"));
		if (State == TEXT("done") || State == TEXT("failed") || State == TEXT("cancelled"))
		{
			break;
		}
		TestTrue(TEXT("...and stays held while the job runs"), FDreamUISourceWatcher::IsQueueHeld());
		Test.Endpoint.TickJobs();
	}
	TestEqual(TEXT("the layout finishes"), State, FString(TEXT("done")));
	TestFalse(TEXT("idle again, the watcher's queue is free"), FDreamUISourceWatcher::IsQueueHeld());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPCheckBeforeCompileTest,
	"DreamGUI.MCP.Actions.CheckingAScreenFirstLeavesItsComponentsToCompile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPCheckBeforeCompileTest::RunTest(const FString& Parameters)
{
	FTestEndpoint Test(*this, EEndpointMode::Editor);
	FScopedSources Sources;
	const TCHAR* const CardBody = TEXT(
		"Widget Root {\n"
		"    AnchorData.SizeDelta = (200, 100)\n"
		"    Image Face { AnchorData.AnchorMin = (0, 0)  AnchorData.AnchorMax = (1, 1)  AnchorData.SizeDelta = (0, 0) }\n"
		"}\n");
	// Placed directly, and through a library under a namespace: the two ways a screen names a component.
	const FString Card = Sources.Write(TEXT("FreshCard"), CardBody);
	const FString Direct = Sources.Write(TEXT("FreshDirect"), FString::Printf(TEXT("use \"%s\" as Card\n\n%s"), *Card,
		*Screen(TEXT("    Card First { AnchorData.AnchoredPosition = (0, 100) }\n    Card Second { AnchorData.AnchoredPosition = (0, -100) }"))));
	const FString Row = Sources.Write(TEXT("FreshRow"), CardBody);
	const FString Library = Sources.Write(TEXT("FreshLibrary"), FString::Printf(TEXT("use \"%s\" as Row\n"), *Row), /*bClassLine*/ false);
	const FString Namespaced = Sources.Write(TEXT("FreshNamespaced"), FString::Printf(TEXT("use \"%s\" as ui\n\n%s"), *Library,
		*Screen(TEXT("    ui.Row Only { }"))));

	int32 Call = 0;
	const auto Run = [&](const TCHAR* InAction, const FString& InFile)
	{
		return ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(InAction, FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(InFile)),
			FString::Printf(TEXT("fresh-%d"), ++Call))));
	};
	for (const FString& Host : { Direct, Namespaced })
	{
		const FString Name = FPaths::GetBaseFilename(Host);
		// check first, as the guide says: the component has no Blueprint yet, which is no fault of the source.
		const TSharedPtr<FJsonObject> Checked = Run(TEXT("check"), Host);
		TestEqual(FString::Printf(TEXT("%s: a component not compiled yet is not an error of the source"), *Name), Field(Checked, TEXT("outcome")), FString(TEXT("ok")));
		TestTrue(FString::Printf(TEXT("%s: the summary says it is not compiled yet: %s"), *Name, *Field(Checked, TEXT("summary"))),
			Field(Checked, TEXT("summary")).Contains(TEXT("not compiled yet")));
		const TArray<TSharedPtr<FJsonValue>> CheckNext = ArrayField(Checked, TEXT("next"));
		TestTrue(FString::Printf(TEXT("%s: next says the source is fine and layout compiles the component first"), *Name),
			CheckNext.Num() > 0 && CheckNext[0]->AsString().StartsWith(TEXT("The source is fine. Run layout")));
		for (const TSharedPtr<FJsonValue>& Value : ArrayField(Checked, TEXT("diagnostics")))
		{
			TestEqual(FString::Printf(TEXT("%s: its DUI5018 is an info"), *Name), Field(Value->AsObject(), TEXT("severity")), FString(TEXT("info")));
		}
		const TSharedPtr<FJsonObject> Laid = Run(TEXT("layout"), Host);
		TestEqual(FString::Printf(TEXT("%s: layout afterwards compiles the component and the screen"), *Name), Field(Laid, TEXT("outcome")), FString(TEXT("ok")));
		const TSharedPtr<FJsonObject> Again = Run(TEXT("compile"), Host);
		TestEqual(FString::Printf(TEXT("%s: and a compile after that is fine"), *Name), Field(Again, TEXT("outcome")), FString(TEXT("ok")));
	}
	// The component itself, checked and then compiled on its own: nothing a check of its host did stands in the way.
	const FString Lone = Sources.Write(TEXT("LoneCard"), CardBody);
	const FString LoneHost = Sources.Write(TEXT("LoneHost"), FString::Printf(TEXT("use \"%s\" as Card\n\n%s"), *Lone, *Screen(TEXT("    Card Only { }"))));
	Run(TEXT("check"), LoneHost);
	TestEqual(TEXT("a component its host's check named compiles on its own"), Field(Run(TEXT("compile"), Lone), TEXT("outcome")), FString(TEXT("ok")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPLookupTest,
	"DreamGUI.MCP.Actions.LookupFindsNodeTypesComponentsAndProperties",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPLookupTest::RunTest(const FString& Parameters)
{
	FTestEndpoint Test(*this, EEndpointMode::Editor);
	const auto Lookup = [this, &Test](const FString& Args) { return ParseReply(*this, Send(Test.Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("lookup"), Args))); };

	const TSharedPtr<FJsonObject> Text = Lookup(TEXT("{\"name\":\"Text\"}"));
	const TSharedPtr<FJsonObject> TextData = ObjectField(Text, TEXT("data"));
	bool bExact = false;
	TextData->TryGetBoolField(TEXT("exact"), bExact);
	TestTrue(TEXT("Text is an exact node type"), bExact);
	TestEqual(TEXT("of the node kind"), Field(ObjectField(TextData, TEXT("entry")), TEXT("kind")), FString(TEXT("node")));
	bool bHasFontSize = false;
	for (const TSharedPtr<FJsonValue>& Line : ArrayField(ObjectField(TextData, TEXT("entry")), TEXT("properties")))
	{
		bHasFontSize |= Line->AsString().StartsWith(TEXT("FontSize:"));
	}
	TestTrue(TEXT("its properties include FontSize with its type"), bHasFontSize);
	const FString TextLines = Field(Text, TEXT("text"));
	TestTrue(TEXT("the text heads the entry with its name and class"), TextLines.StartsWith(TEXT("Text (DreamText)")));
	TestTrue(TEXT("and lists the properties, one a line"), TextLines.Contains(TEXT("\nproperties:\n")) && TextLines.Contains(TEXT("\n  FontSize: ")));

	const TSharedPtr<FJsonObject> One =ObjectField(Lookup(TEXT("{\"name\":\"Text.FontSize\"}")), TEXT("data"));
	const TArray<TSharedPtr<FJsonValue>> OneLines = ArrayField(ObjectField(One, TEXT("entry")), TEXT("properties"));
	TestTrue(TEXT("Type.Property narrows to that property"), OneLines.Num() >= 1 && OneLines.Num() <= 3);

	// What every node takes, narrowed the same way; and kind=property asking for one type's properties.
	const TSharedPtr<FJsonObject> Common = ObjectField(Lookup(TEXT("{\"name\":\"Widget.RenderRotation\"}")), TEXT("data"));
	TestTrue(TEXT("Widget.RenderRotation narrows what every node takes"), ArrayField(ObjectField(Common, TEXT("entry")), TEXT("properties")).Num() >= 1);
	const TSharedPtr<FJsonObject> SlotLine = ObjectField(Lookup(TEXT("{\"name\":\"slot.HorizontalAlignment\"}")), TEXT("data"));
	TestTrue(TEXT("slot.HorizontalAlignment narrows what @slot takes"), ArrayField(ObjectField(SlotLine, TEXT("entry")), TEXT("properties")).Num() >= 1);
	const TSharedPtr<FJsonObject> AsProperty = ObjectField(Lookup(TEXT("{\"name\":\"Native.Button.Style\",\"kind\":\"property\"}")), TEXT("data"));
	TestTrue(TEXT("kind=property with Type.Property gives that type's properties"), ArrayField(ObjectField(AsProperty, TEXT("entry")), TEXT("properties")).Num() >= 1);

	const TSharedPtr<FJsonObject> Box = ObjectField(Lookup(TEXT("{\"name\":\"VerticalBox\",\"kind\":\"component\"}")), TEXT("data"));
	TestEqual(TEXT("VerticalBox is a component"), Field(ObjectField(Box, TEXT("entry")), TEXT("kind")), FString(TEXT("component")));

	const TSharedPtr<FJsonObject> Partial = ObjectField(Lookup(TEXT("{\"name\":\"Anchor\",\"limit\":5}")), TEXT("data"));
	bool bPartialExact = true;
	Partial->TryGetBoolField(TEXT("exact"), bPartialExact);
	TestFalse(TEXT("part of a name lists matches"), bPartialExact);
	TestTrue(TEXT("at most the limit"), ArrayField(Partial, TEXT("matches")).Num() <= 5);
	TestTrue(TEXT("of a total that may be larger"), Number(Partial, TEXT("total")) >= ArrayField(Partial, TEXT("matches")).Num());
	TestTrue(TEXT("the text names each match and its kind"), Field(Lookup(TEXT("{\"name\":\"Anchor\",\"limit\":5}")), TEXT("text")).Contains(TEXT(" (")));

	// Wire text does not depend on the editor's language: the tooltips are their source's.
	const FString About = Field(ObjectField(TextData, TEXT("entry")), TEXT("about"));
	bool bAscii = true;
	for (const TCHAR Char : About)
	{
		bAscii &= Char < 0x2E80; // no CJK
	}
	TestTrue(FString::Printf(TEXT("the description is the source's, not a translation: %s"), *About.Left(80)), bAscii);

	const TSharedPtr<FJsonObject> Info = ParseReply(*this, Send(Test.Endpoint, TEXT("POST"), TEXT("/call"), CallBody(TEXT("info"))));
	TestEqual(TEXT("info is ok"), Field(Info, TEXT("outcome")), FString(TEXT("ok")));
	TestEqual(TEXT("info names the mode"), Field(ObjectField(Info, TEXT("data")), TEXT("mode")), FString(TEXT("editor")));
	TestFalse(TEXT("and the plugin's version"), Field(ObjectField(Info, TEXT("data")), TEXT("pluginVersion")).IsEmpty());
	return true;
}

// ---------------------------------------------------------------------------------------------------- layout

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FDreamMCPLayoutGoldenTest,
	FQuietTestBase,
	"DreamGUI.MCP.Layout.KnownScreensComeOutAtTheirKnownRects",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPLayoutGoldenTest::RunTest(const FString& Parameters)
{
	FTestEndpoint Test(*this, EEndpointMode::Editor);
	FScopedSources Sources;
	const FString Golden = Sources.Write(TEXT("Golden"), Screen(GoldenScreen));
	const TSharedPtr<FJsonObject> Laid = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("layout"), FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(Golden)))));
	TestEqual(TEXT("the screen lays out"), Field(Laid, TEXT("outcome")), FString(TEXT("ok")));
	const TSharedPtr<FJsonObject> Tree = ObjectField(ObjectField(Laid, TEXT("data")), TEXT("tree"));
	// 1920x1080: a point-anchored 400x200 in the middle; a top-left anchor and pivot 20 px in and 30 down (Y is up in
	// DreamGUI, so -30 is down); a column stretched up the right edge, 300 wide, whose box pads its rows by 20 and spaces
	// them by 10, each row as tall as its texture (the default white, 4 px).
	ExpectRect(*this, Tree, TEXT("Root"), 0, 0, 1920, 1080);
	ExpectRect(*this, Tree, TEXT("Root/Panel"), 760, 440, 400, 200);
	ExpectRect(*this, Tree, TEXT("Root/TopLeft"), 20, 30, 100, 50);
	ExpectRect(*this, Tree, TEXT("Root/Column"), 1620, 0, 300, 1080);
	ExpectRect(*this, Tree, TEXT("Root/Column/RowA"), 1640, 20, 260, 4);
	ExpectRect(*this, Tree, TEXT("Root/Column/RowB"), 1640, 34, 260, 4);
	TestEqual(TEXT("the column says its box"), Field(FindTreeNode(Tree, TEXT("Root/Column")), TEXT("container")), FString(TEXT("VerticalBox")));
	TestEqual(TEXT("its rows say what places them"), Field(FindTreeNode(Tree, TEXT("Root/Column/RowA")), TEXT("placedBy")), FString(TEXT("VerticalBox")));
	TestTrue(TEXT("every node has its line"), Number(FindTreeNode(Tree, TEXT("Root/Panel")), TEXT("line")) > 0);
	const FString Summary = Field(Laid, TEXT("summary"));
	TestFalse(TEXT("the summary is one line"), Summary.Contains(TEXT("\n")));
	TestTrue(TEXT("and names the file and the viewport"), Summary.Contains(TEXT("at 1920x1080")));
	const FString Text = Field(Laid, TEXT("text"));
	TestTrue(TEXT("the text carries the tree, a node a line"), Text.Contains(TEXT("Image Panel  x=760 y=440 w=400 h=200")));
	TestTrue(TEXT("children indented under their parent"), Text.Contains(TEXT("\n    Image RowA  x=1640 y=20 w=260 h=4")));

	// Another viewport: the same file follows its anchors.
	const TSharedPtr<FJsonObject> Small = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("layout"),
		FString::Printf(TEXT("{\"file\":\"%s\",\"width\":1280,\"height\":720,\"root\":\"Column\",\"depth\":1}"), *JsonString(Golden)), TEXT("t-2"))));
	const TSharedPtr<FJsonObject> SmallTree = ObjectField(ObjectField(Small, TEXT("data")), TEXT("tree"));
	TestEqual(TEXT("root= starts the tree at that node"), Field(SmallTree, TEXT("path")), FString(TEXT("Root/Column")));
	ExpectRect(*this, SmallTree, TEXT("Root/Column"), 980, 0, 300, 720);
	ExpectRect(*this, SmallTree, TEXT("Root/Column/RowB"), 1000, 34, 260, 4);

	// Text: what it says and whether it fits.
	const FString Words = Sources.Write(TEXT("Words"), Screen(TEXT(
		"    Text Fits { AnchorData.SizeDelta = (600, 60)  Text = \"Short\"  FontSize = 24 }\n"
		"    Text Cramped { AnchorData.SizeDelta = (60, 30)  AnchorData.AnchoredPosition = (0, 200)  Text = \"A label far too long for this box\"  FontSize = 24 }")));
	const TSharedPtr<FJsonObject> WordsResult = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("layout"), FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(Words)), TEXT("t-3"))));
	const TSharedPtr<FJsonObject> WordsTree = ObjectField(ObjectField(WordsResult, TEXT("data")), TEXT("tree"));
	const TSharedPtr<FJsonObject> FitsText = ObjectField(FindTreeNode(WordsTree, TEXT("Root/Fits")), TEXT("text"));
	TestEqual(TEXT("a text node says what it says"), Field(FitsText, TEXT("text")), FString(TEXT("Short")));
	bool bOverflows = true;
	FitsText->TryGetBoolField(TEXT("overflows"), bOverflows);
	TestFalse(TEXT("a short text fits"), bOverflows);
	bool bCrampedOverflows = false;
	ObjectField(FindTreeNode(WordsTree, TEXT("Root/Cramped")), TEXT("text"))->TryGetBoolField(TEXT("overflows"), bCrampedOverflows);
	TestTrue(TEXT("a long text in a small box does not"), bCrampedOverflows);
	TestTrue(TEXT("and that is DUI8002"), Codes(WordsResult).Contains(TEXT("DUI8002")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPLintOffScreenTest,
	"DreamGUI.MCP.Layout.OffTheScreenIsReportedOncePerBranch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPLintOffScreenTest::RunTest(const FString& Parameters)
{
	FSnapshotBuilder Inside;
	Inside.Add(0, TEXT("Panel"), TEXT("Image"), 100, 100, 800, 400);
	Inside.Add(0, TEXT("Edge"), TEXT("Image"), 900, 0, 100, 600);
	TestEqual(TEXT("a node inside the viewport, edge to edge, is not off the screen"), CountCode(Inside.Lint(), EDreamUIDiagnosticCode::LayoutOffScreen), 0);

	FSnapshotBuilder Outside;
	const int32 Panel = Outside.Add(0, TEXT("Panel"), TEXT("Image"), 900, 100, 300, 200);
	Outside.Add(Panel, TEXT("Child"), TEXT("Text"), 950, 120, 200, 40);
	Outside.Add(0, TEXT("Gone"), TEXT("Image"), -400, 100, 200, 200);
	const TArray<FLayoutIssue> Issues = Outside.Lint();
	TestEqual(TEXT("one finding for the panel past the right edge and one for the node wholly left of the screen, none for the child"),
		CountCode(Issues, EDreamUIDiagnosticCode::LayoutOffScreen), 2);
	TestTrue(TEXT("the message says by how much"), Issues.ContainsByPredicate([](const FLayoutIssue& I) { return I.Message.Contains(TEXT("200 px past the right edge")); }));

	FSnapshotBuilder Clipped;
	const int32 Scroll = Clipped.Add(0, TEXT("Scroll"), TEXT("Widget"), 100, 100, 400, 300);
	const int32 Item = Clipped.Add(Scroll, TEXT("Item"), TEXT("Image"), 100, 500, 400, 300);
	Clipped.Snapshot.Nodes[Item].bClipped = true;
	Clipped.Snapshot.Nodes[Item].VisW = 0.0;
	Clipped.Snapshot.Nodes[Item].VisH = 0.0;
	TestEqual(TEXT("what a clipping parent cuts away is not off the screen"), CountCode(Clipped.Lint(), EDreamUIDiagnosticCode::LayoutOffScreen), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPLintTextTest,
	"DreamGUI.MCP.Layout.TextThatDoesNotFitIsReported",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPLintTextTest::RunTest(const FString& Parameters)
{
	FSnapshotBuilder Fits;
	const int32 Ok = Fits.Add(0, TEXT("Label"), TEXT("Text"), 100, 100, 300, 40);
	Fits.Snapshot.Nodes[Ok].bHasText = true;
	Fits.Snapshot.Nodes[Ok].Text = TEXT("Start");
	Fits.Snapshot.Nodes[Ok].TextNeeded = FVector2f(80, 30);
	Fits.Snapshot.Nodes[Ok].TextBox = FVector2f(300, 40);
	TestEqual(TEXT("a text that fits is not reported"), CountCode(Fits.Lint(), EDreamUIDiagnosticCode::LayoutTextOverflow), 0);

	FSnapshotBuilder Cut;
	const int32 Long = Cut.Add(0, TEXT("Label"), TEXT("Text"), 100, 100, 60, 30);
	Cut.Snapshot.Nodes[Long].bHasText = true;
	Cut.Snapshot.Nodes[Long].Text = TEXT("A label far too long");
	Cut.Snapshot.Nodes[Long].bTextOverflows = true;
	Cut.Snapshot.Nodes[Long].TextNeeded = FVector2f(60, 190);
	Cut.Snapshot.Nodes[Long].TextBox = FVector2f(60, 30);
	const TArray<FLayoutIssue> Issues = Cut.Lint();
	TestEqual(TEXT("a text past its box is reported"), CountCode(Issues, EDreamUIDiagnosticCode::LayoutTextOverflow), 1);
	TestTrue(TEXT("with what it needs and what it has"), Issues.Num() > 0 && Issues[0].Message.Contains(TEXT("needs 60x190 px and has 60x30")));

	// The same text centred in a box near the top: what spills upward leaves the screen, which is a second finding.
	FSnapshotBuilder High;
	const int32 Squeezed = High.Add(0, TEXT("Squeezed"), TEXT("Text"), 100, 5, 120, 24);
	High.Snapshot.Nodes[Squeezed].bHasText = true;
	High.Snapshot.Nodes[Squeezed].Text = TEXT("A sentence that needs five lines");
	High.Snapshot.Nodes[Squeezed].bTextOverflows = true;
	High.Snapshot.Nodes[Squeezed].TextNeeded = FVector2f(120, 129);
	High.Snapshot.Nodes[Squeezed].TextBox = FVector2f(120, 24);
	const TArray<FLayoutIssue> Spilled = High.Lint();
	TestEqual(TEXT("it does not fit"), CountCode(Spilled, EDreamUIDiagnosticCode::LayoutTextOverflow), 1);
	TestEqual(TEXT("and what spills goes off the top of the screen"), CountCode(Spilled, EDreamUIDiagnosticCode::LayoutOffScreen), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPLintSizeTest,
	"DreamGUI.MCP.Layout.ZeroSizeAndSmallControlsAreReported",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPLintSizeTest::RunTest(const FString& Parameters)
{
	FSnapshotBuilder Fine;
	const int32 Button = Fine.Add(0, TEXT("Play"), TEXT("Native.Button"), 100, 100, 200, 48);
	Fine.Snapshot.Nodes[Button].bInteractive = true;
	Fine.Add(0, TEXT("Marker"), TEXT("Widget"), 500, 300, 0, 0);
	TestEqual(TEXT("a 200x48 button and an empty zero-sized marker are not reported"), CountCode(Fine.Lint(), EDreamUIDiagnosticCode::LayoutTooSmall), 0);

	FSnapshotBuilder Small;
	const int32 Tiny = Small.Add(0, TEXT("Tiny"), TEXT("Native.Button"), 100, 100, 16, 16);
	Small.Snapshot.Nodes[Tiny].bInteractive = true;
	Small.Add(0, TEXT("Flat"), TEXT("Image"), 300, 100, 200, 0);
	const TArray<FLayoutIssue> Issues = Small.Lint();
	TestEqual(TEXT("a 16 px button and an image of no height are reported"), CountCode(Issues, EDreamUIDiagnosticCode::LayoutTooSmall), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPLintOverlapTest,
	"DreamGUI.MCP.Layout.ControlsOnTopOfEachOtherAreReported",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPLintOverlapTest::RunTest(const FString& Parameters)
{
	FSnapshotBuilder Apart;
	const int32 A = Apart.Add(0, TEXT("A"), TEXT("Native.Button"), 100, 100, 200, 48);
	const int32 B = Apart.Add(0, TEXT("B"), TEXT("Native.Button"), 100, 158, 200, 48);
	Apart.Snapshot.Nodes[A].bInteractive = true;
	Apart.Snapshot.Nodes[B].bInteractive = true;
	const int32 Image = Apart.Add(0, TEXT("Under"), TEXT("Image"), 100, 100, 200, 48);
	(void)Image;
	TestEqual(TEXT("buttons 10 px apart, and an image under one, are not reported"), CountCode(Apart.Lint(), EDreamUIDiagnosticCode::LayoutOverlappingControls), 0);

	FSnapshotBuilder Stacked;
	const int32 C = Stacked.Add(0, TEXT("C"), TEXT("Native.Button"), 100, 100, 200, 48);
	const int32 D = Stacked.Add(0, TEXT("D"), TEXT("Native.Button"), 220, 100, 200, 48);
	Stacked.Snapshot.Nodes[C].bInteractive = true;
	Stacked.Snapshot.Nodes[D].bInteractive = true;
	const TArray<FLayoutIssue> Issues = Stacked.Lint();
	TestEqual(TEXT("buttons overlapping by 80 px are reported"), CountCode(Issues, EDreamUIDiagnosticCode::LayoutOverlappingControls), 1);
	TestTrue(TEXT("naming the one on top"), Issues.Num() > 0 && Issues.Last().Message.StartsWith(TEXT("Native.Button D lies over Native.Button C")));

	// Each button in a group of its own, its pressable face a level below the button: the tree is no excuse.
	FSnapshotBuilder Grouped;
	const int32 GroupA = Grouped.Add(0, TEXT("GroupA"), TEXT("Widget"), 0, 0, 960, 540);
	const int32 GroupB = Grouped.Add(0, TEXT("GroupB"), TEXT("Widget"), 0, 0, 960, 540);
	const int32 Accept = Grouped.Add(GroupA, TEXT("Accept"), TEXT("Native.Button"), 540, 321, 240, 38);
	const int32 Decline = Grouped.Add(GroupB, TEXT("Decline"), TEXT("Native.Button"), 720, 321, 240, 38);
	const int32 AcceptFace = Grouped.Add(Accept, TEXT("Face"), TEXT("RectBlock"), 540, 321, 240, 38);
	const int32 DeclineFace = Grouped.Add(Decline, TEXT("Face"), TEXT("RectBlock"), 720, 321, 240, 38);
	Grouped.Snapshot.Nodes[AcceptFace].bInteractive = true;
	Grouped.Snapshot.Nodes[DeclineFace].bInteractive = true;
	TestEqual(TEXT("buttons in different groups overlapping by 60 px are reported"), CountCode(Grouped.Lint(), EDreamUIDiagnosticCode::LayoutOverlappingControls), 1);

	// A button wholly on a much larger pressable card is layered on purpose.
	FSnapshotBuilder Layered;
	const int32 Card = Layered.Add(0, TEXT("Card"), TEXT("Native.Button"), 100, 100, 400, 300);
	const int32 OnCard = Layered.Add(0, TEXT("Close"), TEXT("Native.Button"), 440, 110, 48, 48);
	Layered.Snapshot.Nodes[Card].bInteractive = true;
	Layered.Snapshot.Nodes[OnCard].bInteractive = true;
	TestEqual(TEXT("a small button wholly on a large pressable card is not reported"), CountCode(Layered.Lint(), EDreamUIDiagnosticCode::LayoutOverlappingControls), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPLintAlignTest,
	"DreamGUI.MCP.Layout.EdgesThatNearlyLineUpAreReported",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPLintAlignTest::RunTest(const FString& Parameters)
{
	FSnapshotBuilder Aligned;
	Aligned.Add(0, TEXT("A"), TEXT("Image"), 100, 100, 300, 80);
	Aligned.Add(0, TEXT("B"), TEXT("Image"), 100, 200, 300, 80);
	Aligned.Add(0, TEXT("C"), TEXT("Image"), 100, 300, 300, 80);
	Aligned.Add(0, TEXT("Far"), TEXT("Image"), 600, 100, 100, 100);
	TestEqual(TEXT("edges that line up exactly, or are far apart, are not reported"), CountCode(Aligned.Lint(), EDreamUIDiagnosticCode::LayoutNearlyAligned), 0);

	FSnapshotBuilder Missed;
	Missed.Add(0, TEXT("A"), TEXT("Image"), 100, 100, 300, 80);
	Missed.Add(0, TEXT("B"), TEXT("Image"), 102, 200, 300, 80);
	const TArray<FLayoutIssue> Issues = Missed.Lint();
	TestTrue(TEXT("left edges 2 px apart are reported"), CountCode(Issues, EDreamUIDiagnosticCode::LayoutNearlyAligned) >= 1);
	TestTrue(TEXT("as an info"), Issues.Num() > 0 && Issues[0].Severity == TEXT("info"));

	FSnapshotBuilder Gaps;
	Gaps.Add(0, TEXT("A"), TEXT("Image"), 100, 100, 300, 50);
	Gaps.Add(0, TEXT("B"), TEXT("Image"), 100, 166, 300, 50);
	Gaps.Add(0, TEXT("C"), TEXT("Image"), 100, 234, 300, 50);
	const TArray<FLayoutIssue> GapIssues = Gaps.Lint();
	TestTrue(TEXT("a column with gaps of 16 and 18 is reported"), GapIssues.ContainsByPredicate([](const FLayoutIssue& I) { return I.Message.Contains(TEXT("gaps of 16, 18")); }));

	// The parts of an icon drawn from shapes -- a coin and its rim, 2 px apart on purpose -- are not compared: in a box no
	// bigger than an icon, plain visuals are a drawing. The same two in a card are, and so are two texts in the icon box.
	FSnapshotBuilder Icon;
	const int32 Glyph = Icon.Add(0, TEXT("Glyph"), TEXT("Widget"), 100, 100, 64, 64);
	Icon.Add(Glyph, TEXT("Disc"), TEXT("RectBlock"), 109, 109, 46, 46);
	Icon.Add(Glyph, TEXT("Rim"), TEXT("Ring"), 111, 111, 42, 42);
	TestEqual(TEXT("the parts of a 64 px icon are not reported"), CountCode(Icon.Lint(), EDreamUIDiagnosticCode::LayoutNearlyAligned), 0);

	FSnapshotBuilder Card;
	const int32 Box = Card.Add(0, TEXT("Card"), TEXT("Widget"), 100, 100, 400, 200);
	Card.Add(Box, TEXT("Disc"), TEXT("RectBlock"), 109, 109, 46, 46);
	Card.Add(Box, TEXT("Rim"), TEXT("Ring"), 111, 111, 42, 42);
	TestTrue(TEXT("the same two in a 400 px card are"), CountCode(Card.Lint(), EDreamUIDiagnosticCode::LayoutNearlyAligned) >= 1);

	FSnapshotBuilder Words;
	const int32 Small = Words.Add(0, TEXT("Badge"), TEXT("Widget"), 100, 100, 120, 60);
	const int32 First = Words.Add(Small, TEXT("Count"), TEXT("Text"), 108, 110, 40, 20);
	const int32 Second = Words.Add(Small, TEXT("Unit"), TEXT("Text"), 110, 132, 40, 20);
	Words.Snapshot.Nodes[First].bHasText = true;
	Words.Snapshot.Nodes[Second].bHasText = true;
	TestTrue(TEXT("two texts in a small box still are"), CountCode(Words.Lint(), EDreamUIDiagnosticCode::LayoutNearlyAligned) >= 1);
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FDreamMCPLintSizesTest,
	FQuietTestBase,
	"DreamGUI.MCP.Layout.WhatBreaksAtOnlySomeSizesIsReported",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPLintSizesTest::RunTest(const FString& Parameters)
{
	FTestEndpoint Test(*this, EEndpointMode::Editor);
	FScopedSources Sources;
	// A panel 700 px right of the middle: inside at 1920 wide, off the right edge at 1280.
	const FString Fixed = Sources.Write(TEXT("Fixed"), Screen(TEXT("    Image Side { AnchorData.SizeDelta = (300, 200)  AnchorData.AnchoredPosition = (700, 0) }")));
	const TSharedPtr<FJsonObject> Breaks = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("layout"),
		FString::Printf(TEXT("{\"file\":\"%s\",\"sizes\":\"1280x720\"}"), *JsonString(Fixed)))));
	TestEqual(TEXT("a panel that leaves the screen at 1280 only is DUI8006, not DUI8001"), FString::Join(Codes(Breaks), TEXT(",")), FString(TEXT("DUI8006")));
	const TArray<TSharedPtr<FJsonValue>> Diagnostics = ArrayField(Breaks, TEXT("diagnostics"));
	TestTrue(TEXT("naming the size"), Diagnostics.Num() > 0 && Field(Diagnostics[0]->AsObject(), TEXT("message")).StartsWith(TEXT("at 1280x720 only")));

	// Anchored to the right edge instead: inside at both sizes.
	const FString Anchored = Sources.Write(TEXT("Anchored"), Screen(TEXT(
		"    Image Side { AnchorData.AnchorMin = (1, 0.5)  AnchorData.AnchorMax = (1, 0.5)  AnchorData.Pivot = (1, 0.5)  AnchorData.SizeDelta = (300, 200)  AnchorData.AnchoredPosition = (-20, 0) }")));
	const TSharedPtr<FJsonObject> Holds = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("layout"),
		FString::Printf(TEXT("{\"file\":\"%s\",\"sizes\":\"1280x720, 2560x1440\"}"), *JsonString(Anchored)), TEXT("t-2"))));
	TestEqual(TEXT("a panel anchored to its edge holds at every size"), Codes(Holds).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPLintContrastTest,
	"DreamGUI.MCP.Layout.TextThatDoesNotStandOutIsReported",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPLintContrastTest::RunTest(const FString& Parameters)
{
	// The picture is made by hand: the rule reads pixels around a text's box, wherever they came from.
	const auto Picture = [](FColor Background)
	{
		TArray<FColor> Pixels;
		Pixels.Init(Background, 1000 * 600);
		return Pixels;
	};
	FSnapshotBuilder Readable;
	const int32 White = Readable.Add(0, TEXT("Title"), TEXT("Text"), 100, 100, 400, 40);
	Readable.Snapshot.Nodes[White].bHasText = true;
	Readable.Snapshot.Nodes[White].Text = TEXT("Readable");
	Readable.Snapshot.Nodes[White].Color = FColor(230, 233, 240, 255);
	Readable.Snapshot.Nodes[White].FontSize = 16;
	TArray<FLayoutIssue> Fine;
	LintContrast(Readable.Snapshot, Picture(FColor(28, 30, 38, 255)), FIntPoint(1000, 600), Fine);
	TestEqual(TEXT("light text on a dark backdrop is not reported"), Fine.Num(), 0);

	FSnapshotBuilder Faint;
	const int32 Grey = Faint.Add(0, TEXT("Hint"), TEXT("Text"), 100, 100, 400, 40);
	Faint.Snapshot.Nodes[Grey].bHasText = true;
	Faint.Snapshot.Nodes[Grey].Text = TEXT("Barely visible");
	Faint.Snapshot.Nodes[Grey].Color = FColor(42, 46, 54, 255);
	Faint.Snapshot.Nodes[Grey].FontSize = 16;
	TArray<FLayoutIssue> Issues;
	LintContrast(Faint.Snapshot, Picture(FColor(32, 36, 44, 255)), FIntPoint(1000, 600), Issues);
	TestEqual(TEXT("grey text on a grey backdrop is reported"), CountCode(Issues, EDreamUIDiagnosticCode::LayoutLowContrast), 1);
	TestTrue(TEXT("as a warning, with the ratio"), Issues.Num() > 0 && Issues[0].Severity == TEXT("warning") && Issues[0].Message.Contains(TEXT("to 1")));

	// A toggle that is off paints its tick the colour of its box: a control's own part, hidden on purpose.
	FSnapshotBuilder Toggle;
	const int32 Box = Toggle.Add(0, TEXT("Mute"), TEXT("Native.Toggle"), 100, 100, 40, 40);
	const int32 Tick = Toggle.Add(Box, TEXT("Tick"), TEXT("Text"), 104, 104, 32, 32);
	Toggle.Snapshot.Nodes[Tick].bAuthored = false;
	Toggle.Snapshot.Nodes[Tick].bHasText = true;
	Toggle.Snapshot.Nodes[Tick].Text = TEXT("v");
	Toggle.Snapshot.Nodes[Tick].Color = FColor(47, 52, 63, 255);
	Toggle.Snapshot.Nodes[Tick].FontSize = 16;
	TArray<FLayoutIssue> Hidden;
	LintContrast(Toggle.Snapshot, Picture(FColor(47, 52, 63, 255)), FIntPoint(1000, 600), Hidden);
	TestEqual(TEXT("a control's own part the colour of what is behind it is not reported"), Hidden.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPLintOutsideFrameTest,
	"DreamGUI.MCP.Layout.ANodeDrawnOutsideItsPanelIsReported",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPLintOutsideFrameTest::RunTest(const FString& Parameters)
{
	FSnapshotBuilder Inside;
	const int32 Panel = Inside.Add(0, TEXT("Panel"), TEXT("RectBlock"), 100, 100, 400, 300);
	Inside.Add(Panel, TEXT("Icon"), TEXT("Image"), 120, 120, 100, 100);
	TestEqual(TEXT("an image inside its panel is not reported"), CountCode(Inside.Lint(), EDreamUIDiagnosticCode::LayoutOutsideFrame), 0);

	const auto Spilling = [](bool bBleed, bool bClip)
	{
		FSnapshotBuilder Build;
		const int32 Card = Build.Add(0, TEXT("Card"), TEXT("RectBlock"), 100, 100, 400, 300);
		Build.Snapshot.Nodes[Card].bClipsChildren = bClip;
		const int32 Badge = Build.Add(Card, TEXT("Badge"), TEXT("Image"), 380, 120, 200, 100);
		Build.Snapshot.Nodes[Badge].bBleed = bBleed;
		return Build.Lint();
	};
	const TArray<FLayoutIssue> Issues = Spilling(false, false);
	TestEqual(TEXT("an image 80 px past the right edge of its card is reported"), CountCode(Issues, EDreamUIDiagnosticCode::LayoutOutsideFrame), 1);
	TestTrue(TEXT("as a warning that says which edge and how far"), Issues.Num() > 0 && Issues[0].Severity == TEXT("warning")
		&& Issues[0].Message.Contains(TEXT("80 px past its right edge")) && Issues[0].Hint.Contains(TEXT("@tag Bleed")));
	TestEqual(TEXT("the same image tagged Bleed is not reported"), CountCode(Spilling(true, false), EDreamUIDiagnosticCode::LayoutOutsideFrame), 0);
	TestEqual(TEXT("nor inside a card that clips it"), CountCode(Spilling(false, true), EDreamUIDiagnosticCode::LayoutOutsideFrame), 0);

	// An overlay of a plate and its content: the plate, an earlier sibling that fills the parent, is the frame.
	FSnapshotBuilder Overlay;
	const int32 Slot = Overlay.Add(0, TEXT("Slot"), TEXT("Widget"), 100, 100, 200, 200);
	const int32 Plate = Overlay.Add(Slot, TEXT("Plate"), TEXT("RectBlock"), 100, 100, 200, 200);
	Overlay.Add(Slot, TEXT("Portrait"), TEXT("Image"), 150, 110, 80, 230);
	Overlay.Add(Slot, TEXT("Glow"), TEXT("RectBlock"), 90, 90, 220, 220);
	const TArray<FLayoutIssue> Layers = Overlay.Lint();
	TestEqual(TEXT("a portrait 40 px below the plate it sits on is reported, a glow the size of the plate is not"),
		CountCode(Layers, EDreamUIDiagnosticCode::LayoutOutsideFrame), 1);
	TestTrue(TEXT("against the plate"), Layers.Num() > 0 && Layers[0].Other == Plate && Layers[0].Message.Contains(TEXT("40 px below its bottom")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPLintCoversTextTest,
	"DreamGUI.MCP.Layout.AVisualDrawnOverTextIsReported",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPLintCoversTextTest::RunTest(const FString& Parameters)
{
	// A title, then what is drawn after it: Order is the index, so what is added later is drawn over.
	const auto Title = [](FSnapshotBuilder& Build)
	{
		const int32 Text = Build.Add(0, TEXT("Title"), TEXT("Text"), 100, 100, 300, 40);
		FLayoutNode& Node = Build.Snapshot.Nodes[Text];
		Node.bHasText = true;
		Node.Text = TEXT("HALCYON");
		Node.TextNeeded = FVector2f(200.0f, 40.0f);
		Node.TextSpillX = 1;
		Node.TextSpillY = 1;
		return Text;
	};
	const auto Count = [](const FSnapshotBuilder& Build) { return CountCode(Build.Lint(), EDreamUIDiagnosticCode::LayoutCoversText); };

	FSnapshotBuilder Over;
	const int32 Text = Title(Over);
	const int32 Block = Over.Add(0, TEXT("Accent"), TEXT("RectBlock"), 150, 105, 100, 30);
	const TArray<FLayoutIssue> Issues = Over.Lint();
	TestEqual(TEXT("a block drawn after a text, over its letters, is reported"), CountCode(Issues, EDreamUIDiagnosticCode::LayoutCoversText), 1);
	TestTrue(TEXT("naming both"), Issues.Num() > 0 && Issues[0].Node == Block && Issues[0].Other == Text && Issues[0].Message.Contains(TEXT("HALCYON")));

	FSnapshotBuilder Under;
	Under.Add(0, TEXT("Plate"), TEXT("RectBlock"), 90, 95, 320, 50);
	Title(Under);
	TestEqual(TEXT("a block drawn before the text that holds it is its backplate"), Count(Under), 0);

	FSnapshotBuilder Tagged;
	Title(Tagged);
	Tagged.Snapshot.Nodes[Tagged.Add(0, TEXT("Sheen"), TEXT("RectBlock"), 150, 105, 100, 30)].bBleed = true;
	TestEqual(TEXT("one tagged Bleed is not reported"), Count(Tagged), 0);

	FSnapshotBuilder Pressable;
	Title(Pressable);
	Pressable.Snapshot.Nodes[Pressable.Add(0, TEXT("Play"), TEXT("Native.Button"), 150, 105, 100, 30)].bInteractive = true;
	TestEqual(TEXT("a control is DUI8004's business, not this rule's"), Count(Pressable), 0);

	FSnapshotBuilder Outline;
	Title(Outline);
	Outline.Snapshot.Nodes[Outline.Add(0, TEXT("Ring"), TEXT("RectBlock"), 90, 90, 320, 60)].bHollow = true;
	TestEqual(TEXT("an outline with no body hides nothing"), Count(Outline), 0);

	FSnapshotBuilder Scrim;
	Title(Scrim);
	Scrim.Add(0, TEXT("Vignette"), TEXT("RectBlock"), 0, 0, 1000, 600);
	TestEqual(TEXT("a scrim over the whole screen is about no text in particular"), Count(Scrim), 0);

	FSnapshotBuilder Touching;
	Title(Touching);
	Touching.Add(0, TEXT("Rule"), TEXT("RectBlock"), 100, 138, 300, 2);
	TestEqual(TEXT("a rule touching the text's bottom edge is two things touching"), Count(Touching), 0);

	FSnapshotBuilder Crowding;
	Title(Crowding);
	Crowding.Add(0, TEXT("Underline"), TEXT("RectBlock"), 110, 126, 60, 8);
	const TArray<FLayoutIssue> Crowded = Crowding.Lint();
	TestEqual(TEXT("a small bar lying in the text's line is reported"), CountCode(Crowded, EDreamUIDiagnosticCode::LayoutCoversText), 1);
	TestTrue(TEXT("as over its line"), Crowded.Num() > 0 && Crowded[0].Message.Contains(TEXT("over the line of")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPLintTextAcrossAShapeTest,
	"DreamGUI.MCP.Layout.ATextLaidAcrossTheEdgeOfAShapeUnderItIsReported",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPLintTextAcrossAShapeTest::RunTest(const FString& Parameters)
{
	// A label, its glyphs 200 x 40 at (100, 100); what is added before it is drawn under it.
	const auto Label = [](FSnapshotBuilder& Build, int32 InParent)
	{
		const int32 Text = Build.Add(InParent, TEXT("Name"), TEXT("Text"), 100, 100, 300, 40);
		FLayoutNode& Node = Build.Snapshot.Nodes[Text];
		Node.bHasText = true;
		Node.Text = TEXT("Cinder Lance");
		Node.TextNeeded = FVector2f(200.0f, 40.0f);
		Node.TextSpillX = 1;
		Node.TextSpillY = 1;
		return Text;
	};
	const auto Count = [](const FSnapshotBuilder& Build) { return CountCode(Build.Lint(), EDreamUIDiagnosticCode::LayoutCoversText); };

	// The next node's badge, drawn before the label, under the lower half of its letters.
	FSnapshotBuilder Across;
	const int32 Seal = Across.Add(0, TEXT("SealB1"), TEXT("Widget"), 150, 120, 100, 100);
	const int32 Shell = Across.Add(Seal, TEXT("Shell"), TEXT("Polygon"), 150, 120, 100, 100);
	const int32 Text = Label(Across, 0);
	const TArray<FLayoutIssue> Issues = Across.Lint();
	TestEqual(TEXT("a text half on the next node's badge, drawn under it, is reported"), CountCode(Issues, EDreamUIDiagnosticCode::LayoutCoversText), 1);
	TestTrue(TEXT("on the text, naming the shape and the node it belongs to"), Issues.Num() > 0 && Issues[0].Node == Text && Issues[0].Other == Shell
		&& Issues[0].Message.Contains(TEXT("lies across the edge of Polygon Shell (in Widget SealB1)")) && Issues[0].Message.Contains(TEXT("25%")));

	FSnapshotBuilder Holds;
	Holds.Add(0, TEXT("Chip"), TEXT("RectBlock"), 90, 95, 320, 50);
	Label(Holds, 0);
	TestEqual(TEXT("a shape that holds the whole text is its plate"), Count(Holds), 0);

	FSnapshotBuilder Backdrop;
	Backdrop.Add(0, TEXT("Glow"), TEXT("RectBlock"), 200, 0, 600, 300);
	Label(Backdrop, 0);
	TestEqual(TEXT("a backdrop shape far bigger than the text is what the text is laid over"), Count(Backdrop), 0);

	FSnapshotBuilder Plated;
	Plated.Add(0, TEXT("Badge"), TEXT("Polygon"), 150, 120, 100, 100);
	const int32 Tag = Plated.Add(0, TEXT("Tag"), TEXT("Widget"), 90, 95, 320, 50);
	Plated.Add(Tag, TEXT("TagFace"), TEXT("RectBlock"), 90, 95, 320, 50);
	Label(Plated, Tag);
	TestEqual(TEXT("a text on a plate of its own, drawn over the shape, reads on its plate"), Count(Plated), 0);

	FSnapshotBuilder Tagged;
	Tagged.Snapshot.Nodes[Tagged.Add(0, TEXT("Swash"), TEXT("Polygon"), 150, 120, 100, 100)].bBleed = true;
	Label(Tagged, 0);
	TestEqual(TEXT("a shape tagged Bleed is meant to run under the text"), Count(Tagged), 0);

	FSnapshotBuilder Lines;
	Lines.Add(0, TEXT("Link"), TEXT("Line"), 150, 120, 100, 100);
	Lines.Add(0, TEXT("Halo"), TEXT("Ring"), 150, 120, 100, 100);
	Label(Lines, 0);
	TestEqual(TEXT("a line or a ring is an outline: its box is not what it draws"), Count(Lines), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPFacesWordsTest,
	"DreamGUI.MCP.Layout.TurnedFacesSayWhichWayTheyFace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPFacesWordsTest::RunTest(const FString& Parameters)
{
	// Faces as the capture leaves them: a normal in the screen's frame and the drawn length of each edge.
	FSnapshotBuilder Build;
	const auto Turned = [&Build](int32 InParent, const TCHAR* Name, double X, double W, const FVector& Normal, double LeftEdge, double RightEdge, double TopEdge, double BottomEdge)
	{
		const int32 Index = Build.Add(InParent, Name, TEXT("RectBlock"), X, 100, W, 400);
		FLayoutNode& Node = Build.Snapshot.Nodes[Index];
		Node.b3D = true;
		Node.Normal = Normal.GetSafeNormal();
		Node.Facing.bValid = true;
		Node.Facing.Length[FLayoutFacing::Left] = LeftEdge;
		Node.Facing.Length[FLayoutFacing::Right] = RightEdge;
		Node.Facing.Length[FLayoutFacing::Top] = TopEdge;
		Node.Facing.Length[FLayoutFacing::Bottom] = BottomEdge;
		Node.Facing.Centre = FVector2D(X + W * 0.5, 300);
		return Index;
	};
	const FVector Yaw20(FMath::Cos(FMath::DegreesToRadians(20.0)), FMath::Sin(FMath::DegreesToRadians(20.0)), 0.0);
	const int32 RosterLeft = Turned(0, TEXT("RosterLeft"), 40, 260, Yaw20, 400, 360, 250, 250);
	Turned(RosterLeft, TEXT("Row"), 60, 200, Yaw20, 60, 54, 190, 190); // on the roster's face: part of it
	Turned(0, TEXT("RosterRight"), 700, 260, Yaw20, 400, 360, 250, 250);
	const FVector Pitch30(FMath::Cos(FMath::DegreesToRadians(30.0)), 0.0, FMath::Sin(FMath::DegreesToRadians(30.0)));
	Turned(0, TEXT("Board"), 380, 240, Pitch30, 380, 380, 200, 240);
	Build.Add(0, TEXT("Flat"), TEXT("RectBlock"), 400, 520, 200, 40);

	TArray<FLayoutFace> Faces;
	DescribeFaces(Build.Snapshot, Faces);
	TestEqual(TEXT("three faces turned: a node on a listed face, and a flat one, are not listed"), Faces.Num(), 3);
	if (Faces.Num() == 3)
	{
		TestEqual(TEXT("the left roster, its right edge drawn shorter, faces the centre"), Faces[0].Words,
			FString(TEXT("turned 20 degrees: faces toward the screen centre (right edge farther)")));
		TestEqual(TEXT("the right roster turned the same way faces away from it"), Faces[1].Words,
			FString(TEXT("turned 20 degrees: faces away from the screen centre (right edge farther)")));
		TestTrue(TEXT("and says so as data"), Faces[1].TowardCentre == -1 && Faces[1].TurnFarther == TEXT("right") && Faces[1].Side == TEXT("right"));
		TestEqual(TEXT("the board, its top edge drawn narrower, is tilted back"), Faces[2].Words,
			FString(TEXT("tilted back 30 degrees: top edge farther and narrower")));
	}
	const FString Lines = FormatFaces(Build.Snapshot, Faces);
	TestTrue(TEXT("one line a face, with where it is"), Lines.Contains(TEXT("\n  RectBlock RosterLeft, on the left: turned 20 degrees")));
	TestEqual(TEXT("the summary names each face in a few words"), SummarizeFaces(Faces),
		FString(TEXT(" In 3D: RosterLeft faces toward the centre, RosterRight faces away from the centre, Board tilted back.")));
	TestEqual(TEXT("as data, one entry a face"), FacesToJson(Build.Snapshot, Faces).Num(), 3);

	// Drawn alike (no perspective): which edge is farther comes from depth.
	FSnapshotBuilder Flat;
	const int32 Card = Flat.Add(0, TEXT("Card"), TEXT("RectBlock"), 420, 100, 160, 300);
	FLayoutNode& CardNode = Flat.Snapshot.Nodes[Card];
	CardNode.Normal = Yaw20.GetSafeNormal();
	CardNode.Facing.bValid = true;
	for (double& Length : CardNode.Facing.Length) { Length = 300.0; }
	CardNode.Facing.Depth[FLayoutFacing::Left] = 30.0;
	CardNode.Facing.Centre = FVector2D(500, 250);
	DescribeFaces(Flat.Snapshot, Faces);
	TestTrue(TEXT("a card in the middle with its left edge deeper faces left"), Faces.Num() == 1 && Faces[0].Words == TEXT("turned 20 degrees: faces left (left edge farther)"));
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FDreamMCPLayoutFacesTest,
	FQuietTestBase,
	"DreamGUI.MCP.Layout.TurnedFacesAreToldAsTheCanvasDrawsThem",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPLayoutFacesTest::RunTest(const FString& Parameters)
{
	// The signs as the canvas draws them: a negative yaw pushes the right edge back, a negative pitch the top edge.
	FTestEndpoint Test(*this, EEndpointMode::Editor);
	FScopedSources Sources;
	const FString File = Sources.Write(TEXT("Faces"), Screen(TEXT(
		"    RectBlock RosterLeft {\n"
		"        AnchorData.AnchorMin = (0, 0.5)\n"
		"        AnchorData.AnchorMax = (0, 0.5)\n"
		"        AnchorData.Pivot = (0, 0.5)\n"
		"        AnchorData.AnchoredPosition = (80, 0)\n"
		"        AnchorData.SizeDelta = (360, 480)\n"
		"        RenderRotation = (0, -20, 0)\n"
		"        RectBlock Row { AnchorData.SizeDelta = (240, 48) }\n"
		"    }\n"
		"    RectBlock RosterRight {\n"
		"        AnchorData.AnchorMin = (1, 0.5)\n"
		"        AnchorData.AnchorMax = (1, 0.5)\n"
		"        AnchorData.Pivot = (1, 0.5)\n"
		"        AnchorData.AnchoredPosition = (-80, 0)\n"
		"        AnchorData.SizeDelta = (360, 480)\n"
		"        RenderRotation = (0, 20, 0)\n"
		"    }\n"
		"    RectBlock Board {\n"
		"        AnchorData.SizeDelta = (600, 400)\n"
		"        RenderRotation = (-30, 0, 0)\n"
		"    }")));
	const TSharedPtr<FJsonObject> Laid = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("layout"), FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(File)))));
	TestEqual(TEXT("the screen lays out"), Field(Laid, TEXT("outcome")), FString(TEXT("ok")));
	const FString Text = Field(Laid, TEXT("text"));
	TestTrue(TEXT("a negative yaw on the left faces the centre"), Text.Contains(TEXT("RectBlock RosterLeft, on the left: turned 20 degrees: faces toward the screen centre (right edge farther)")));
	TestTrue(TEXT("a positive yaw on the right faces it too"), Text.Contains(TEXT("RectBlock RosterRight, on the right: turned 20 degrees: faces toward the screen centre (left edge farther)")));
	TestTrue(TEXT("a negative pitch tilts back"), Text.Contains(TEXT("RectBlock Board, in the middle: tilted back 30 degrees: top edge farther and narrower")));
	TestFalse(TEXT("a row on the roster's face is part of it"), Text.Contains(TEXT("RectBlock Row,")));
	TestTrue(TEXT("the summary says it in a few words"), Field(Laid, TEXT("summary")).Contains(TEXT(" In 3D: RosterLeft faces toward the centre, RosterRight faces toward the centre, Board tilted back.")));
	const TArray<TSharedPtr<FJsonValue>> Faces = ArrayField(ObjectField(Laid, TEXT("data")), TEXT("faces"));
	TestEqual(TEXT("data.faces has one entry a face"), Faces.Num(), 3);
	if (Faces.Num() == 3)
	{
		const TSharedPtr<FJsonObject> Turn = ObjectField(Faces[0]->AsObject(), TEXT("turn"));
		bool bToward = false;
		TestTrue(TEXT("the turn as data"), Turn.IsValid() && Number(Turn, TEXT("degrees")) == 20 && Field(Turn, TEXT("fartherEdge")) == TEXT("right")
			&& Turn->TryGetBoolField(TEXT("towardCentre"), bToward) && bToward);
		TestEqual(TEXT("the tilt as data"), Field(ObjectField(Faces[2]->AsObject(), TEXT("tilt")), TEXT("leans")), FString(TEXT("back")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPLintUnbalancedTest,
	"DreamGUI.MCP.Layout.APanelWithItsContentToOneSideIsAnInfo",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPLintUnbalancedTest::RunTest(const FString& Parameters)
{
	const auto Row = [](FSnapshotBuilder& Build, int32 Parent, const TCHAR* Name, double X, double Y, double W, double H)
	{
		const int32 Index = Build.Add(Parent, Name, TEXT("Text"), X, Y, W, H);
		Build.Snapshot.Nodes[Index].bHasText = true;
		Build.Snapshot.Nodes[Index].Text = Name;
		return Index;
	};

	FSnapshotBuilder Top;
	const int32 Card = Top.Add(0, TEXT("Card"), TEXT("RectBlock"), 100, 50, 500, 400);
	Row(Top, Card, TEXT("Heading"), 120, 70, 460, 40);
	Row(Top, Card, TEXT("Line one"), 120, 120, 460, 24);
	Row(Top, Card, TEXT("Line two"), 120, 150, 460, 24);
	const TArray<FLayoutIssue> Issues = Top.Lint();
	TestEqual(TEXT("a card whose rows keep to its top third is reported"), CountCode(Issues, EDreamUIDiagnosticCode::LayoutUnbalanced), 1);
	TestTrue(TEXT("as an info that says where the room is"), Issues.Num() > 0 && Issues[0].Severity == TEXT("info") && Issues[0].Message.Contains(TEXT("bottom")));

	FSnapshotBuilder Even;
	const int32 Filled = Even.Add(0, TEXT("Card"), TEXT("RectBlock"), 100, 50, 500, 400);
	Row(Even, Filled, TEXT("Heading"), 120, 70, 460, 100);
	Row(Even, Filled, TEXT("Body"), 120, 190, 460, 100);
	Row(Even, Filled, TEXT("Footer"), 120, 310, 460, 120);
	TestEqual(TEXT("a card its rows fill is not reported"), CountCode(Even.Lint(), EDreamUIDiagnosticCode::LayoutUnbalanced), 0);

	// A footer: hints at the left end, buttons at the right, nothing between -- what a bar along an edge looks like.
	FSnapshotBuilder Bar;
	const int32 Footer = Bar.Add(0, TEXT("Footer"), TEXT("RectBlock"), 20, 400, 960, 160);
	Row(Bar, Footer, TEXT("Select"), 30, 460, 80, 40);
	Row(Bar, Footer, TEXT("Back"), 120, 460, 80, 40);
	Row(Bar, Footer, TEXT("Apply"), 800, 460, 170, 40);
	TestEqual(TEXT("a footer with an empty middle is not reported"), CountCode(Bar.Lint(), EDreamUIDiagnosticCode::LayoutUnbalanced), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPLintSmallTargetWordingTest,
	"DreamGUI.MCP.Layout.ASizeJustUnderTheMinimumDoesNotReadAsTheMinimum",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPLintSmallTargetWordingTest::RunTest(const FString& Parameters)
{
	FSnapshotBuilder Build;
	const int32 Drop = Build.Add(0, TEXT("WindowDrop"), TEXT("Native.Dropdown"), 100, 100, 198, 23.7);
	Build.Snapshot.Nodes[Drop].bInteractive = true;
	const int32 Exact = Build.Add(0, TEXT("Exact"), TEXT("Native.Button"), 100, 200, 120, 23.995);
	Build.Snapshot.Nodes[Exact].bInteractive = true;
	const TArray<FLayoutIssue> Issues = Build.Lint();
	TestEqual(TEXT("23.7 px is too small, a hair under 24 is not"), CountCode(Issues, EDreamUIDiagnosticCode::LayoutTooSmall), 1);
	TestTrue(TEXT("and 23.7 reads as 23.7, not as 24"), Issues.Num() > 0 && Issues[0].Message.Contains(TEXT("198x23.7 px")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPDuplicateDiagnosticsTest,
	"DreamGUI.MCP.Protocol.TheSameFindingIsListedOnce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPDuplicateDiagnosticsTest::RunTest(const FString& Parameters)
{
	FResult Result = FResult::MakeOk(TEXT("Checked."));
	FDiagnostic Style;
	Style.Code = TEXT("DUI4005");
	Style.File = TEXT("DUI/Menu.dui");
	Style.Line = 45;
	Style.Column = 16;
	Style.Message = TEXT("a value that does not fit");
	Result.Diagnostics = { Style, Style, Style, Style };
	FDiagnostic Small;
	Small.Code = TEXT("DUI8003");
	Small.Severity = TEXT("warning");
	Small.File = TEXT("DUI/Card.dui");
	Small.Line = 9;
	Small.Message = TEXT("Native.Toggle Mute can be pressed but is only 14x19 px");
	for (const TCHAR* Instance : { TEXT("Root/CardA/Mute"), TEXT("Root/CardB/Mute"), TEXT("Root/CardC/Mute") })
	{
		Small.Node = Instance;
		Result.Diagnostics.Add(Small);
	}
	const TArray<TSharedPtr<FJsonValue>> Listed = Result.ToJson()->GetArrayField(TEXT("diagnostics"));
	if (!TestEqual(TEXT("one entry for each finding"), Listed.Num(), 2))
	{
		return false;
	}
	TestTrue(TEXT("the repeated one says how often"), Field(Listed[0]->AsObject(), TEXT("message")).EndsWith(TEXT("(reported 4 times)")));
	TestTrue(TEXT("the one in several instances says where else"),
		Field(Listed[1]->AsObject(), TEXT("message")).EndsWith(TEXT("(the same at Root/CardB/Mute, Root/CardC/Mute)")));
	TestEqual(TEXT("and keeps the first instance as its node"), Field(Listed[1]->AsObject(), TEXT("node")), FString(TEXT("Root/CardA/Mute")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPPreviewStatsTest,
	"DreamGUI.MCP.Preview.ItsFiguresAndColourNamesReadTheirPixels",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPPreviewStatsTest::RunTest(const FString& Parameters)
{
	const auto Name = [](uint8 R, uint8 G, uint8 B) { return NameColor(FLinearColor(R / 255.0f, G / 255.0f, B / 255.0f)); };
	TestEqual(TEXT("pure red"), Name(255, 0, 0), FString(TEXT("red")));
	TestEqual(TEXT("near black"), Name(10, 10, 12), FString(TEXT("black")));
	TestEqual(TEXT("the default backdrop is a dark bluish grey"), Name(28, 30, 38), FString(TEXT("dark bluish grey")));
	TestEqual(TEXT("mid grey"), Name(128, 128, 128), FString(TEXT("grey")));
	TestEqual(TEXT("a dusty pink is a tinted grey"), Name(180, 134, 119), FString(TEXT("pinkish grey")));
	TestEqual(TEXT("dark orange is brown"), Name(107, 74, 42), FString(TEXT("brown")));

	// Half the picture covered by an opaque blue panel: the same over black and white there, the backdrop elsewhere.
	const int32 N = 100;
	TArray<FColor> Picture, OverBlack, OverWhite;
	for (int32 Index = 0; Index < N; ++Index)
	{
		const bool bPanel = Index < N / 2;
		Picture.Add(bPanel ? FColor(30, 60, 200, 255) : FColor(28, 30, 38, 255));
		OverBlack.Add(bPanel ? FColor(30, 60, 200, 255) : FColor::Black);
		OverWhite.Add(bPanel ? FColor(30, 60, 200, 255) : FColor::White);
	}
	FPreviewStats Stats;
	Stats.Add(Picture, OverBlack, OverWhite);
	TestEqual(TEXT("coverage is the panel's share"), Stats.GetCoverage(), 0.5, 1e-9);
	TestTrue(TEXT("one flat colour"), Stats.IsFlat());
	TestEqual(TEXT("its colour"), FormatHexColor(Stats.GetMeanColor()), FString(TEXT("#1E3CC8")));
	TArray<FString> Next;
	TestTrue(TEXT("and the sentence says so"), DescribePreview(Stats, Next).Contains(TEXT("#1E3CC8")));

	FPreviewStats Empty;
	TArray<FColor> Black;
	Black.Init(FColor::Black, N);
	TArray<FColor> Whites;
	Whites.Init(FColor::White, N);
	Empty.Add(Black, Black, Whites);
	TArray<FString> EmptyNext;
	TestTrue(TEXT("a screen that draws nothing is said to"), DescribePreview(Empty, EmptyNext).StartsWith(TEXT("The screen draws almost nothing")));
	TestFalse(TEXT("with what to do"), EmptyNext.IsEmpty());

	// Frames: a still screen, and the same screen with a few sparks moved -- too few to move the mean, enough to see.
	const int32 Big = 100 * 100;
	TArray<TArray<FColor>> Still;
	Still.Init(TArray<FColor>(), 3);
	for (TArray<FColor>& Frame : Still)
	{
		Frame.Init(FColor(28, 30, 38, 255), Big);
	}
	TArray<TArray<FColor>> Sparks = Still;
	for (int32 Frame = 0; Frame < Sparks.Num(); ++Frame)
	{
		for (int32 Spark = 0; Spark < 4; ++Spark)
		{
			Sparks[Frame][Frame * 7 + Spark * 2500] = FColor(200, 255, 230, 255);
		}
	}
	// A plain backdrop over the whole picture with a small control and its label drawn on it: not one flat colour.
	TArray<FColor> Plain;
	Plain.Init(FColor(28, 30, 38, 255), Big);
	TArray<FColor> PlainBlack = Plain;
	TArray<FColor> PlainWhite = Plain;
	FPreviewStats Empty2;
	Empty2.Add(Plain, PlainBlack, PlainWhite);
	TestTrue(TEXT("a plain backdrop alone is one flat colour"), Empty2.IsFlat());
	TArray<FColor> WithControl = Plain;
	for (int32 Y = 40; Y < 46; ++Y)
	{
		for (int32 X = 40; X < 52; ++X)
		{
			WithControl[Y * 100 + X] = FColor(230, 233, 240, 255);
		}
	}
	FPreviewStats Drawn;
	Drawn.Add(WithControl, WithControl, WithControl);
	TestFalse(TEXT("with a small control on it, it is not"), Drawn.IsFlat());
	TArray<FString> DrawnNext;
	const FString DrawnSentence = DescribePreview(Drawn, DrawnNext);
	TestTrue(FString::Printf(TEXT("and the sentence says something is drawn on it: %s"), *DrawnSentence), DrawnSentence.Contains(TEXT("drawn on it")));

	const TArray<FPreviewStats> NoStats;
	TestFalse(TEXT("identical frames do not animate"), AnalysePreviewAnimation(Still, NoStats).bChanges);
	const FPreviewAnimation Moving = AnalysePreviewAnimation(Sparks, NoStats);
	TestTrue(TEXT("a few sparks barely move the mean"), Moving.MaxDifference <= FPreviewStatsThresholds::SameFrameDifference);
	TestTrue(TEXT("but the share of changed pixels says they move"), Moving.bChanges);
	TestEqual(TEXT("eight pixels of ten thousand changed"), Moving.MaxChangedShare, 8.0 / Big, 1e-12);

	// A strip whose first frame is empty and the next half covered is not "almost nothing".
	const TArray<FPreviewStats> Strip = { Empty, Stats };
	FPreviewStats Together;
	Together.Add(Black, Black, Whites);
	Together.Add(Picture, OverBlack, OverWhite);
	TArray<FString> StripNext;
	const FString StripSentence = DescribePreviewFrames(Together, Strip, StripNext);
	TestFalse(FString::Printf(TEXT("the strip is described by all its frames: %s"), *StripSentence), StripSentence.Contains(TEXT("almost nothing")));
	TestTrue(FString::Printf(TEXT("naming how many: %s"), *StripSentence), StripSentence.StartsWith(TEXT("Over its 2 frames it covers")));
	TestTrue(TEXT("and the range of its coverage"), StripSentence.Contains(TEXT("most in frame 2")));
	return true;
}

// ------------------------------------------------------------------------------------------------- reference

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPPostProcessExampleTest,
	"DreamGUI.MCP.Reference.ThePostProcessExampleCompilesAndLaysOut",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMCPPostProcessExampleTest::RunTest(const FString& Parameters)
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamGUI"));
	if (!TestTrue(TEXT("the plugin is found"), Plugin.IsValid()))
	{
		return false;
	}
	FString Page;
	const FString Path = Plugin->GetBaseDir() / TEXT("Docs/features/rendering.md");
	if (!TestTrue(TEXT("the rendering guide is readable"), FFileHelper::LoadFileToString(Page, *Path)))
	{
		return false;
	}
	Page.ReplaceInline(TEXT("\r\n"), TEXT("\n"));
	const FString Header = TEXT("```dui\nclass /Game/UI/WBP_PostProcessCopy\n");
	const int32 Start = Page.Find(Header, ESearchCase::CaseSensitive);
	if (!TestTrue(TEXT("the guide has the capture example"), Start != INDEX_NONE))
	{
		return false;
	}
	const int32 Body = Start + Header.Len();
	const int32 End = Page.Find(TEXT("\n```"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Body);
	if (!TestTrue(TEXT("the example is complete"), End > Body))
	{
		return false;
	}

	// Let the editor compile under the test mount so no Blueprint is saved in the project.
	FScopedSources Sources;
	FTestEndpoint Test(*this, EEndpointMode::Editor);
	const FString File = Sources.Write(TEXT("PostProcessCopy"), Page.Mid(Body, End - Body));
	const FString Args = FString::Printf(TEXT("{\"file\":\"%s\",\"sizes\":\"640x360, 1280x720\"}"), *JsonString(File));
	const auto Result = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("layout"), Args, TEXT("post-process-copy"))));
	TestEqual(*Field(Result, TEXT("summary")), Field(Result, TEXT("outcome")), FString(TEXT("ok")));
	for (const TSharedPtr<FJsonValue>& Value : ArrayField(Result, TEXT("diagnostics")))
	{
		const auto Issue = Value->AsObject();
		TestEqual(*Field(Issue, TEXT("message")), Field(Issue, TEXT("severity")), FString(TEXT("info")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamMCPReferenceExamplesTest,
	"DreamGUI.MCP.Reference.EveryCompleteExampleCompilesAndLaysOutClean",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * The pages an agent is told to copy from (.skill/reference/, built from Docs/): every code block whose first line is
 * `// DreamSource/UI/<path>.dui` is a whole file, and the files of all the pages are one project -- the starter screens place the
 * building blocks, and both take their look from `DreamSource/UI/Theme.dui` on the presets page. Each is written out at its path,
 * its class lines moved under the test's own root and its `use` lines pointed at the files written; each file with a
 * class line compiles with no error and no warning, and each that no other file places as a component lays out with none.
 * When the files name a preset of the plugin's (`Plugin.DreamGUI:Presets/Default.dui`), they are written and checked
 * again with each of the other presets named instead: every preset declares the same names, so every one must do.
 */
bool FDreamMCPReferenceExamplesTest::RunTest(const FString& Parameters)
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamGUI"));
	if (!TestTrue(TEXT("the plugin is found"), Plugin.IsValid()))
	{
		return false;
	}
	const FString ReferenceDir = FPaths::ConvertRelativePathToFull(FPaths::Combine(Plugin->GetBaseDir(), TEXT(".skill"), TEXT("reference")));
	TArray<FString> Pages;
	IFileManager::Get().FindFiles(Pages, *FPaths::Combine(ReferenceDir, TEXT("*.md")), /*Files*/ true, /*Directories*/ false);
	Pages.Sort();
	FTestEndpoint Test(*this, EEndpointMode::Editor);
	int32 Call = 0;
	int32 FileCount = 0;
	const auto Run = [&](const TCHAR* InAction, const FString& InFile)
	{
		return ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(InAction, FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(InFile)),
			FString::Printf(TEXT("ref-%d"), ++Call))));
	};
	const auto Problems = [](const TSharedPtr<FJsonObject>& InResult)
	{
		TArray<FString> Out;
		for (const TSharedPtr<FJsonValue>& Value : ArrayField(InResult, TEXT("diagnostics")))
		{
			const TSharedPtr<FJsonObject> Diagnostic = Value->AsObject();
			if (Field(Diagnostic, TEXT("severity")) != TEXT("info"))
			{
				Out.Add(FString::Printf(TEXT("%s %s line %d: %s"), *Field(Diagnostic, TEXT("severity")), *Field(Diagnostic, TEXT("code")),
					static_cast<int32>(Number(Diagnostic, TEXT("line"))), *Field(Diagnostic, TEXT("message"))));
			}
		}
		return FString::Join(Out, TEXT("; "));
	};

	// Every page's files, in page order: one project. A path written on two pages must be the same file.
	TArray<TPair<FString, FString>> Files;
	TMap<FString, FString> PageOfFile;
	for (const FString& Page : Pages)
	{
		FString Markdown;
		FFileHelper::LoadFileToString(Markdown, *FPaths::Combine(ReferenceDir, Page));
		TArray<FString> Lines;
		Markdown.ParseIntoArrayLines(Lines, /*bCullEmpty*/ false);
		for (int32 Index = 0; Index < Lines.Num(); ++Index)
		{
			if (!Lines[Index].TrimStart().StartsWith(TEXT("```")))
			{
				continue;
			}
			int32 End = Index + 1;
			while (End < Lines.Num() && !Lines[End].TrimStart().StartsWith(TEXT("```")))
			{
				++End;
			}
			const FString First = Index + 1 < End ? Lines[Index + 1].TrimStartAndEnd() : FString();
			if (First.StartsWith(TEXT("// DreamSource/UI/")) && First.EndsWith(TEXT(".dui")))
			{
				FString Body;
				for (int32 Line = Index + 1; Line < End; ++Line)
				{
					Body += Lines[Line] + TEXT("\n");
				}
				const FString Path = First.RightChop(18);
				if (const FString* Earlier = PageOfFile.Find(Path))
				{
					const TPair<FString, FString>* Same = Files.FindByPredicate([&Path](const TPair<FString, FString>& InFile) { return InFile.Key == Path; });
					TestTrue(FString::Printf(TEXT("DreamSource/UI/%s on %s is the same file as on %s"), *Path, *Page, **Earlier), Same != nullptr && Same->Value == Body);
				}
				else
				{
					PageOfFile.Add(Path, Page);
					Files.Emplace(Path, Body);
				}
			}
			Index = End;
		}
	}

	// The presets the files can be checked under: the one they name, then every other preset of the plugin's.
	const FString NamedPreset = TEXT("Plugin.DreamGUI:Presets/Default.dui");
	TArray<FString> Presets = { FString() };
	if (Files.ContainsByPredicate([&NamedPreset](const TPair<FString, FString>& InFile) { return InFile.Value.Contains(NamedPreset); }))
	{
		TArray<FString> PresetFiles;
		IFileManager::Get().FindFiles(PresetFiles, *FPaths::Combine(Plugin->GetBaseDir(), DreamUIPaths::PluginSourceDirectory, TEXT("Presets"), TEXT("*.dui")), true, false);
		PresetFiles.Sort();
		TestTrue(TEXT("the plugin ships the preset the files name"), PresetFiles.Contains(TEXT("Default.dui")));
		for (const FString& PresetFile : PresetFiles)
		{
			if (PresetFile != TEXT("Default.dui"))
			{
				Presets.Add(FPaths::GetBaseFilename(PresetFile));
			}
		}
	}

	for (const FString& Preset : Presets)
	{
		FScopedSources Sources;
		TMap<FString, FString> Written;
		for (const TPair<FString, FString>& File : Files)
		{
			Written.Add(File.Key, FPaths::Combine(Sources.Directory, File.Key));
		}
		TSet<FString> WithClass;
		TSet<FString> Components;
		for (const TPair<FString, FString>& File : Files)
		{
			FString Body = File.Value.Replace(TEXT("\nclass /Game/"), *FString::Printf(TEXT("\nclass %s/"), *Sources.PackageRoot));
			if (!Preset.IsEmpty())
			{
				Body = Body.Replace(*NamedPreset, *FString::Printf(TEXT("Plugin.DreamGUI:Presets/%s.dui"), *Preset));
			}
			if (Body.Contains(TEXT("\nclass ")))
			{
				WithClass.Add(File.Key);
			}
			for (const TPair<FString, FString>& Target : Written)
			{
				const FString Quoted = FString::Printf(TEXT("use \"%s\""), *Target.Key);
				if (Body.Contains(Quoted))
				{
					if (Body.Contains(Quoted + TEXT(" as ")))
					{
						Components.Add(Target.Key); // placed by name: a component, when it has a class line
					}
					Body = Body.Replace(*Quoted, *FString::Printf(TEXT("use \"%s\""), *Target.Value));
				}
			}
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(Written[File.Key]), /*Tree*/ true);
			FFileHelper::SaveStringToFile(Body, *Written[File.Key], FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
		for (const TPair<FString, FString>& File : Files)
		{
			if (!WithClass.Contains(File.Key))
			{
				continue;
			}
			FileCount += Preset.IsEmpty() ? 1 : 0;
			const FString What = Preset.IsEmpty() ? FString::Printf(TEXT("%s: DreamSource/UI/%s"), *PageOfFile[File.Key], *File.Key)
				: FString::Printf(TEXT("%s: DreamSource/UI/%s with the %s preset"), *PageOfFile[File.Key], *File.Key, *Preset);
			const TSharedPtr<FJsonObject> Compiled = Run(TEXT("compile"), Written[File.Key]);
			const FString CompileProblems = Problems(Compiled);
			TestTrue(FString::Printf(TEXT("%s compiles (%s)"), *What, *Field(Compiled, TEXT("summary"))), Field(Compiled, TEXT("outcome")) == TEXT("ok"));
			TestTrue(FString::Printf(TEXT("%s compiles with no warning: %s"), *What, *CompileProblems), CompileProblems.IsEmpty());
			if (Components.Contains(File.Key))
			{
				continue;
			}
			const TSharedPtr<FJsonObject> Laid = Run(TEXT("layout"), Written[File.Key]);
			const FString LayoutProblems = Problems(Laid);
			TestTrue(FString::Printf(TEXT("%s lays out (%s)"), *What, *Field(Laid, TEXT("summary"))), Field(Laid, TEXT("outcome")) == TEXT("ok"));
			TestTrue(FString::Printf(TEXT("%s lays out with no problem: %s"), *What, *LayoutProblems), LayoutProblems.IsEmpty());
		}
	}
	TestTrue(FString::Printf(TEXT("the reference has complete examples to check (%d files with a class line)"), FileCount), FileCount >= 3);
	return true;
}

// ---------------------------------------------------------------------------------------------------- render

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FDreamMCPRenderPreviewTest,
	FQuietTestBase,
	"DreamGUI.MCP.Render.PreviewDrawsTheScreenWhereLayoutSaysItIs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamMCPRenderPreviewTest::RunTest(const FString& Parameters)
{
	FTestEndpoint Test(*this, EEndpointMode::Editor, /*bCanRender*/ true);
	FScopedSources Sources;
	const FString Golden = Sources.Write(TEXT("GoldenPicture"), Screen(GoldenScreen));
	const TSharedPtr<FJsonObject> Drawn = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("preview"), FString::Printf(TEXT("{\"file\":\"%s\"}"), *JsonString(Golden)))));
	if (!TestEqual(TEXT("the screen is drawn"), Field(Drawn, TEXT("outcome")), FString(TEXT("ok"))))
	{
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>> Artifacts = ArrayField(Drawn, TEXT("artifacts"));
	if (!TestEqual(TEXT("one image"), Artifacts.Num(), 1))
	{
		return false;
	}
	const FString Relative = Field(Artifacts[0]->AsObject(), TEXT("path"));
	TestTrue(TEXT("under Saved/DreamMCP/artifacts"), Relative.StartsWith(TEXT("Saved/DreamMCP/artifacts/")));
	TestTrue(TEXT("and named in the summary"), Field(Drawn, TEXT("summary")).Contains(Relative));
	const FString File = FPaths::Combine(FPaths::ProjectDir(), Relative);
	ON_SCOPE_EXIT { IFileManager::Get().Delete(*File, false, true, true); };

	TArray<uint8> Png;
	FFileHelper::LoadFileToArray(Png, *File);
	IImageWrapperModule& Wrappers = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	TSharedPtr<IImageWrapper> Reader = Wrappers.CreateImageWrapper(EImageFormat::PNG);
	TArray<uint8> Raw;
	if (!TestTrue(TEXT("the image reads as a PNG"), Reader.IsValid() && Reader->SetCompressed(Png.GetData(), Png.Num()) && Reader->GetRaw(ERGBFormat::BGRA, 8, Raw)))
	{
		return false;
	}
	TestEqual(TEXT("1920 wide"), static_cast<int32>(Reader->GetWidth()), 1920);
	TestEqual(TEXT("1080 high"), static_cast<int32>(Reader->GetHeight()), 1080);
	const auto At = [&Raw, &Reader](int32 X, int32 Y)
	{
		const int32 Offset = (Y * static_cast<int32>(Reader->GetWidth()) + X) * 4;
		return FColor(Raw[Offset + 2], Raw[Offset + 1], Raw[Offset + 0], Raw[Offset + 3]);
	};
	// The colours are the file's exactly (no second encoding), and the edges are where layout puts them.
	TestEqual(TEXT("the panel's middle is its red"), At(960, 540), FColor(255, 0, 0, 255));
	TestEqual(TEXT("its top left pixel is in"), At(760, 440), FColor(255, 0, 0, 255));
	TestEqual(TEXT("the pixel before it is the backdrop"), At(759, 440), FColor(28, 30, 38, 255));
	TestEqual(TEXT("its bottom right pixel is in"), At(1159, 639), FColor(255, 0, 0, 255));
	TestEqual(TEXT("the one after it is out"), At(1160, 640), FColor(28, 30, 38, 255));
	TestEqual(TEXT("the top-left block starts at 20, 30"), At(20, 30), FColor(0, 255, 0, 255));
	TestEqual(TEXT("and ends before 120, 80"), At(120, 80), FColor(28, 30, 38, 255));
	TestEqual(TEXT("the first row, 4 px from y=20"), At(1700, 23), FColor(0, 0, 255, 255));
	TestEqual(TEXT("not below it"), At(1700, 24), FColor(28, 30, 38, 255));

	const TSharedPtr<FJsonObject> Stats = ObjectField(ObjectField(Drawn, TEXT("data")), TEXT("stats"));
	// 400x200 + 100x50 + two 260x4 rows of a 1920x1080 picture.
	TestEqual(TEXT("coverage is what the screen draws"), Number(Stats, TEXT("coverage")), (400.0 * 200 + 100 * 50 + 2 * 260 * 4) / (1920.0 * 1080), 0.001);

	// A timeline the file declares, played and sampled: the card slides across (Y is right; X would be depth).
	const FString Slide = Sources.Write(TEXT("SlidePicture"), FString(TEXT(
		"timeline Slide {\n"
		"    duration = 1.0\n"
		"    loop     = Loop\n"
		"    Card.RenderTranslation : 0.0 = (0, -400, 0), 1.0 = (0, 400, 0)\n"
		"}\n\n"))
		+ Screen(TEXT("    Image Card {\n        AnchorData.SizeDelta = (200, 100)\n        Brush.TintColor = #FF0000\n    }")));
	const FString SlideArgs = FString::Printf(TEXT("{\"file\":\"%s\",\"width\":960,\"height\":540,\"timeline\":\"Slide\",\"frames\":3,\"duration\":0.5}"), *JsonString(Slide));
	const TSharedPtr<FJsonObject> Slid = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("preview"), SlideArgs, TEXT("t-slide"))));
	if (TestEqual(TEXT("a timeline is played"), Field(Slid, TEXT("outcome")), FString(TEXT("ok"))))
	{
		const TSharedPtr<FJsonObject> Animation = ObjectField(ObjectField(Slid, TEXT("data")), TEXT("animation"));
		bool bChanges = false;
		Animation->TryGetBoolField(TEXT("changes"), bChanges);
		TestTrue(TEXT("and its frames move"), bChanges);
		TestEqual(TEXT("the answer names it"), Field(ObjectField(Slid, TEXT("data")), TEXT("timeline")), FString(TEXT("Slide")));
		for (const TSharedPtr<FJsonValue>& Artifact : ArrayField(Slid, TEXT("artifacts")))
		{
			IFileManager::Get().Delete(*FPaths::Combine(FPaths::ProjectDir(), Field(Artifact->AsObject(), TEXT("path"))), false, true, true);
		}
	}
	const TSharedPtr<FJsonObject> Unknown = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("preview"),
		FString::Printf(TEXT("{\"file\":\"%s\",\"width\":960,\"height\":540,\"timeline\":\"Nope\"}"), *JsonString(Slide)), TEXT("t-nope"))));
	TestEqual(TEXT("a timeline the file does not declare is refused"), Field(Unknown, TEXT("reason")), FString(TEXT("no-such-timeline")));

	// A card turned 35 degrees about its vertical axis: layout's rect is where the picture shows it, within a pixel or two.
	const FString Tilted = Sources.Write(TEXT("TiltedPicture"), Screen(TEXT(
		"    Image Card {\n        AnchorData.SizeDelta = (600, 360)\n        RenderRotation = (0, 35, 0)\n        Brush.TintColor = #FF0000\n    }")));
	const FString TiltedArgs = FString::Printf(TEXT("{\"file\":\"%s\",\"width\":960,\"height\":540}"), *JsonString(Tilted));
	const TSharedPtr<FJsonObject> TiltedTree = ObjectField(ObjectField(ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("layout"), TiltedArgs, TEXT("t-tilt-l")))), TEXT("data")), TEXT("tree"));
	const TSharedPtr<FJsonObject> CardNode = FindTreeNode(TiltedTree, TEXT("Root/Card"));
	const TSharedPtr<FJsonObject> CardRect = ObjectField(CardNode, TEXT("rect"));
	bool bIn3D = false;
	if (CardNode.IsValid())
	{
		CardNode->TryGetBoolField(TEXT("in3d"), bIn3D);
	}
	TestTrue(TEXT("the turned card says so"), bIn3D);
	const TSharedPtr<FJsonObject> TiltedDrawn = ResultOf(RunToEnd(*this, Test.Endpoint, CallBody(TEXT("preview"), TiltedArgs, TEXT("t-tilt-p"))));
	const TArray<TSharedPtr<FJsonValue>> TiltedArtifacts = ArrayField(TiltedDrawn, TEXT("artifacts"));
	if (TestEqual(TEXT("the turned card is drawn"), TiltedArtifacts.Num(), 1) && CardRect.IsValid())
	{
		const FString TiltedFile = FPaths::Combine(FPaths::ProjectDir(), Field(TiltedArtifacts[0]->AsObject(), TEXT("path")));
		ON_SCOPE_EXIT { IFileManager::Get().Delete(*TiltedFile, false, true, true); };
		TArray<uint8> TiltedPng;
		FFileHelper::LoadFileToArray(TiltedPng, *TiltedFile);
		TSharedPtr<IImageWrapper> TiltedReader = Wrappers.CreateImageWrapper(EImageFormat::PNG);
		TArray<uint8> TiltedRaw;
		if (TestTrue(TEXT("it reads as a PNG"), TiltedReader.IsValid() && TiltedReader->SetCompressed(TiltedPng.GetData(), TiltedPng.Num()) && TiltedReader->GetRaw(ERGBFormat::BGRA, 8, TiltedRaw)))
		{
			const int32 PW = static_cast<int32>(TiltedReader->GetWidth());
			const int32 PH = static_cast<int32>(TiltedReader->GetHeight());
			int32 MinX = PW, MinY = PH, MaxX = -1, MaxY = -1;
			for (int32 Y = 0; Y < PH; ++Y)
			{
				for (int32 X = 0; X < PW; ++X)
				{
					const uint8* Pixel = &TiltedRaw[(Y * PW + X) * 4];
					if (Pixel[2] > 128 && Pixel[1] < 80 && Pixel[0] < 80) // red: the card
					{
						MinX = FMath::Min(MinX, X); MaxX = FMath::Max(MaxX, X);
						MinY = FMath::Min(MinY, Y); MaxY = FMath::Max(MaxY, Y);
					}
				}
			}
			const double RX = Number(CardRect, TEXT("x"));
			const double RY = Number(CardRect, TEXT("y"));
			const double RW = Number(CardRect, TEXT("w"));
			const double RH = Number(CardRect, TEXT("h"));
			const FString Seen = FString::Printf(TEXT("layout %.0f,%.0f %.0fx%.0f; drawn %d..%d x %d..%d"), RX, RY, RW, RH, MinX, MaxX, MinY, MaxY);
			TestTrue(FString::Printf(TEXT("its left edge (%s)"), *Seen), FMath::Abs(RX - MinX) <= 2.0);
			TestTrue(FString::Printf(TEXT("its right edge (%s)"), *Seen), FMath::Abs(RX + RW - (MaxX + 1)) <= 2.0);
			TestTrue(FString::Printf(TEXT("its top edge (%s)"), *Seen), FMath::Abs(RY - MinY) <= 2.0);
			TestTrue(FString::Printf(TEXT("its bottom edge (%s)"), *Seen), FMath::Abs(RY + RH - (MaxY + 1)) <= 2.0);
		}
	}
	return true;
}

#endif
