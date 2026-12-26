#if WITH_DEV_AUTOMATION_TESTS

#include "TailfinAtmosphereViewExtension.h"
#include "TailfinCloudHistory.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "RenderGraphUtils.h"
#include "SceneViewExtensionContext.h"

#if WITH_EDITOR
#include "TailfinAtmosphereActor.h"
#include "TailfinCompositeProbe.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTailfinTwoWorldsTest, "Tailfin.Rendering.TwoPIEWorlds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FTailfinTwoWorldsTest::RunTest(const FString& Parameters)
{
	if (!GEditor || GEditor->PlayWorld || !GEditor->bAllowMultiplePIEWorlds)
	{
		AddError(TEXT("Requires an idle editor with multiple in-process PIE worlds enabled."));
		return false;
	}

	ULevelEditorPlaySettings* Settings = NewObject<ULevelEditorPlaySettings>();
	Settings->AddToRoot(); // Released by FStartPIEForAutomationCommand.
	Settings->SetRunUnderOneProcess(true);
	Settings->SetPlayNetMode(PIE_Standalone);
	Settings->SetPlayNumberOfClients(2);
	Settings->bLaunchSeparateServer = false;
	Settings->NewWindowWidth = 640;
	Settings->NewWindowHeight = 360;
	FRequestPlaySessionParams Params;
	Params.EditorPlaySettings = Settings;
	Params.bAllowOnlineSubsystem = false;
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIEForAutomationCommand(Params));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this]()
	{
		TArray<UWorld*> Worlds;
		for (const FWorldContext& Context : GEditor->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::PIE && Context.World() && Context.GameViewport && Context.GameViewport->Viewport)
			{
				Worlds.Add(Context.World());
			}
		}
		if (!TestEqual(TEXT("Two PIE viewports"), Worlds.Num(), 2))
		{
			return true;
		}

		for (int32 Index = 0; Index < Worlds.Num(); ++Index)
		{
			TActorIterator<ATailfinAtmosphereActor> It(Worlds[Index]);
			ATailfinAtmosphereActor* Actor = It ? *It : Worlds[Index]->SpawnActor<ATailfinAtmosphereActor>();
			if (!TestNotNull(TEXT("PIE atmosphere"), Actor))
			{
				return true;
			}
			Actor->bCloudsVisible = true;
			Actor->CloudCoverage = 0.75f;
			Actor->SetWeatherPreset(Index == 0 ? ETailfinWeatherPreset::SkyClear : ETailfinWeatherPreset::Thunderstorm);
			Actor->Tick(0.0f);
		}

		for (int32 Index = 0; Index < Worlds.Num(); ++Index)
		{
			UWorld* World = Worlds[Index];
			const FSceneInterface* Scene = World->Scene;
			TArray<bool> Draws;
			// Bound the probe lifetime to one explicit draw, excluding queued editor frames.
			FlushRenderingCommands();
			TailfinTests::OnComposite = [Scene, &Draws](const FSceneInterface* DrawScene, bool bClouds)
			{
				if (Scene == DrawScene)
				{
					Draws.Add(bClouds);
				}
			};
			World->GetGameViewport()->Viewport->Draw(false);
			FlushRenderingCommands();
			TailfinTests::OnComposite = nullptr;
			if (TestEqual(TEXT("Exactly one composite per single-player viewport"), Draws.Num(), 1))
			{
				TestEqual(TEXT("Only the storm world renders clouds"), Draws[0], Index == 1);
			}
		}
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTailfinWorldFilterTest, "Tailfin.Rendering.WorldFilter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FTailfinWorldFilterTest::RunTest(const FString& Parameters)
{
	UWorld* WorldA = UWorld::CreateWorld(EWorldType::Game, false);
	UWorld* WorldB = UWorld::CreateWorld(EWorldType::Game, false);
	{
		const auto ExtensionA = FSceneViewExtensions::NewExtension<FTailfinAtmosphereViewExtension>(WorldA);
		const auto ExtensionB = FSceneViewExtensions::NewExtension<FTailfinAtmosphereViewExtension>(WorldB);
		const FSceneViewExtensionContext ContextA(WorldA->Scene);
		const FSceneViewExtensionContext ContextB(WorldB->Scene);
		TestTrue(TEXT("A accepts its own world"), ExtensionA->IsActiveThisFrame(ContextA));
		TestFalse(TEXT("A rejects B"), ExtensionA->IsActiveThisFrame(ContextB));
		TestTrue(TEXT("B accepts its own world"), ExtensionB->IsActiveThisFrame(ContextB));
		TestFalse(TEXT("B rejects A"), ExtensionB->IsActiveThisFrame(ContextA));
	}
	WorldA->DestroyWorld(false);
	WorldB->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTailfinCloudHistoryTest, "Tailfin.Rendering.CloudHistory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FTailfinCloudHistoryTest::RunTest(const FString& Parameters)
{
	ENQUEUE_RENDER_COMMAND(TestTailfinCloudHistory)([this](FRHICommandListImmediate& RHICmdList)
	{
		FTailfinCloudHistoryCache Cache;
		FRDGBuilder GraphBuilder(RHICmdList);
		auto Store = [&](uint32 Key, const FTailfinCloudFrame& Frame, int32 Sample)
		{
			auto MakeTarget = [&](EPixelFormat Format)
			{
				const FRDGTextureDesc Desc = FRDGTextureDesc::Create2D(Frame.ResolveSize, Format, FClearValueBinding::Black,
					ETextureCreateFlags::RenderTargetable | ETextureCreateFlags::ShaderResource);
				FRDGTextureRef Target = GraphBuilder.CreateTexture(Desc, TEXT("Tailfin.HistoryTest"));
				AddClearRenderTargetPass(GraphBuilder, Target, FLinearColor::Black);
				return Target;
			};
			Cache.Store(Key, Frame, Sample, GraphBuilder, MakeTarget(PF_FloatRGBA), MakeTarget(PF_G8));
		};

		FTailfinCloudFrame A;
		A.RawSize = FIntPoint(8, 8);
		A.ResolveSize = FIntPoint(16, 16);
		FTailfinCloudFrame B = A;
		B.Orientation = FRotator(0, 180, 0).Quaternion();
		float Motion = 0.0f;
		TestNull(TEXT("First frame"), Cache.FindPrevious(1, A, false, Motion));
		Store(1, A, 2);
		Store(2, B, 7);
		Store(0, A, 0);
		TestNull(TEXT("Stateless views never accumulate"), Cache.FindPrevious(0, A, false, Motion));
		const auto* First = Cache.FindPrevious(1, A, false, Motion);
		const auto* Second = Cache.FindPrevious(2, B, false, Motion);
		if (TestNotNull(TEXT("View A"), First) && TestNotNull(TEXT("View B"), Second))
		{
			TestTrue(TEXT("Independent color"), First->Color != Second->Color);
			TestTrue(TEXT("Independent distance"), First->Distance != Second->Distance);
			TestEqual(TEXT("A advances independently"), First->NextSampleIndex, 3);
			TestEqual(TEXT("B advances independently"), Second->NextSampleIndex, 8);
		}

		TestNull(TEXT("Camera cut"), Cache.FindPrevious(1, A, true, Motion));
		auto CheckRecovery = [&](const FTailfinCloudFrame& AfterChange, bool bCut, const TCHAR* Reason)
		{
			Store(3, A, 7);
			TestNull(Reason, Cache.FindPrevious(3, AfterChange, bCut, Motion));
			Store(3, AfterChange, 0);
			FTailfinCloudFrame Stable = AfterChange;
			++Stable.FrameNumber;
			const auto* Recovered = Cache.FindPrevious(3, Stable, false, Motion);
			if (TestNotNull(TEXT("History returns on next stable frame"), Recovered))
			{
				TestEqual(TEXT("Jitter restarts after rejection"), Recovered->NextSampleIndex, 1);
			}
		};
		FTailfinCloudFrame Changed = A;
		Changed.ViewProjTF.M[0][0] = 0.75f;
		CheckRecovery(Changed, true, TEXT("Camera cut with FOV change"));
		Changed = A;
		Changed.Orientation = FRotator(0, 0, 90).Quaternion();
		CheckRecovery(Changed, false, TEXT("Roll in place"));
		Changed = A;
		Changed.RawSize.X *= 2;
		CheckRecovery(Changed, false, TEXT("Raw resize"));
		Changed = A;
		++Changed.ResetSequence;
		TestNull(TEXT("Explicit reset"), Cache.FindPrevious(1, Changed, false, Motion));
		Changed = A;
		Changed.PositionTF.X = 121.0f;
		TestNull(TEXT("Teleport"), Cache.FindPrevious(1, Changed, false, Motion));

		B.ResolveSize.X *= 2;
		B.FrameNumber = 1;
		TestNull(TEXT("Resolve resize"), Cache.FindPrevious(2, B, false, Motion));
		Store(2, B, 0);
		TestNotNull(TEXT("Resizing B preserves A"), Cache.FindPrevious(1, A, false, Motion));
		Cache.RetireUnused(61);
		TestNull(TEXT("Retire idle A"), Cache.FindPrevious(1, A, false, Motion));
		TestNotNull(TEXT("Keep newer B"), Cache.FindPrevious(2, B, false, Motion));
		Cache.Remove(2);
		TestNull(TEXT("Clear weather invalidates B"), Cache.FindPrevious(2, B, false, Motion));
		GraphBuilder.Execute();
	});
	FlushRenderingCommands();
	return true;
}

#endif
