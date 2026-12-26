#if WITH_DEV_AUTOMATION_TESTS

#include "TailfinAtmosphereActor.h"
#include "TailfinAtmosphereViewExtension.h"
#include "TailfinViewWeather.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "ProceduralMeshComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTailfinLightningTransformTest, "Tailfin.Rendering.LightningTransform",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FTailfinLightningTransformTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ATailfinAtmosphereActor* Actor = World->SpawnActor<ATailfinAtmosphereActor>();
	UProceduralMeshComponent* Mesh = Actor->LightningBoltMesh;
	const FTailfinWeatherStyle& Storm = FTailfinWeatherPresets::ResolveWeatherStyle(ETailfinWeatherPreset::Thunderstorm);
	FTailfinCloudCpuParams Clouds;
	Clouds.CloudBase = Storm.CloudBase;
	Clouds.CloudTop = Storm.CloudTop;
	const FVector3f Camera(0, 1500, 0);
	FTailfinLightningState Lightning;
	auto Strike = [&]()
	{
		Lightning.ForceStrike(0, 0, Camera, FVector3f(1, 0, 0), Clouds.CloudBase, Clouds.CloudTop, false, false);
		Lightning.UpdateProceduralMesh(Mesh, Camera, Clouds, FTailfinCloudNoiseResources::Get());
		return Mesh->GetProcMeshSection(0);
	};
	const FProcMeshSection* Original = Strike();
	if (TestNotNull(TEXT("Seed zero produces a ribbon"), Original))
	{
		const TArray<FProcMeshVertex> Reference = Original->ProcVertexBuffer;
		const FVector3f Flash = Lightning.GetLightningPosTF();
		Actor->SetActorTransform(FTransform(FRotator(15, 70, 20), FVector(100000, 0, 0), FVector(2, 1, 0.5)));
		const FProcMeshSection* Moved = Strike();
		const FTransform& Transform = Mesh->GetComponentTransform();
		TestEqual(TEXT("Mesh moved 1 km"), Transform.GetTranslation().X, 100000.0);
		TestEqual(TEXT("Same flash center"), Lightning.GetLightningPosTF(), Flash);
		if (TestNotNull(TEXT("Moved ribbon"), Moved) &&
			TestEqual(TEXT("Same vertex count"), Moved->ProcVertexBuffer.Num(), Reference.Num()))
		{
			for (int32 Index = 0; Index < Reference.Num(); ++Index)
			{
				const FProcMeshVertex& Vertex = Moved->ProcVertexBuffer[Index];
				const FVector WorldNormal = Transform.TransformVectorNoScale(Vertex.Normal / Transform.GetScale3D()).GetSafeNormal();
				if (!TestTrue(TEXT("World position preserved"), Transform.TransformPosition(Vertex.Position).Equals(Reference[Index].Position, 0.01)) ||
					!TestTrue(TEXT("World normal preserved"), WorldNormal.Equals(Reference[Index].Normal, 0.0001)))
				{
					break;
				}
			}
		}
	}
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTailfinDenseImcTest, "Tailfin.Rendering.DenseIMC",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FTailfinDenseImcTest::RunTest(const FString& Parameters)
{
	FTailfinCloudCpuParams Clouds;
	const FTailfinCloudNoiseResources& Noise = FTailfinCloudNoiseResources::Get();
	Clouds.ImcCoreStrength = 0.85f;
	TestFalse(TEXT("At the threshold, keep the full march"), Clouds.IsDenseImc());
	TestEqual(TEXT("Below the deck, normal cloud contact is zero"), Noise.SampleCloudDensityOnCpu(Clouds, 0, 100, 0), 0.0f);
	Clouds.ImcCoreStrength = 0.851f;
	TestTrue(TEXT("Above the threshold, use the near march"), Clouds.IsDenseImc());
	TestEqual(TEXT("Dense fog is camera local"), Noise.SampleCloudDensityOnCpu(Clouds, 0, 100, 0), 0.96f);
	Clouds.bCloudsEnabled = false;
	TestFalse(TEXT("Disabling clouds overrides dense IMC"), Clouds.IsDenseImc());
	TestEqual(TEXT("Disabled clouds yield no contact"), Noise.SampleCloudDensityOnCpu(Clouds, 0, 100, 0), 0.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTailfinPresetChangeTest, "Tailfin.Rendering.PresetChange",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FTailfinPresetChangeTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ATailfinAtmosphereActor* Actor = World->SpawnActor<ATailfinAtmosphereActor>();
	Actor->bCockpitMode = true;
	auto EnterStorm = [&](bool bSetter)
	{
		Actor->WeatherPreset = ETailfinWeatherPreset::SkyClear;
		Actor->StepAtmosphere(0.0f);
		TestEqual(TEXT("Clear glass"), Actor->ReferenceWeather.Precipitation.Wetness, 0.0f);
		const int32 Before = Actor->ResetSequence;
		if (bSetter)
		{
			Actor->SetWeatherPreset(ETailfinWeatherPreset::ImcStorm);
			TestEqual(TEXT("Immediate wind change"), Actor->GetWindVelocityUE().X, 5200.0);
		}
		else
		{
			Actor->WeatherPreset = ETailfinWeatherPreset::ImcStorm;
		}
		Actor->StepAtmosphere(0.05f);
		TestEqual(TEXT("One history reset"), Actor->ResetSequence, Before + 1);
		return Actor->ReferenceWeather;
	};
	const FTailfinCameraWeather Setter = EnterStorm(true);
	const FTailfinCameraWeather Property = EnterStorm(false);
	TestEqual(TEXT("Immediate dense IMC"), Setter.LocalInCloud, 0.96f);
	TestEqual(TEXT("Immediate glass film"), Setter.Precipitation.Wetness, 0.82f);
	TestEqual(TEXT("Same density"), Property.LocalInCloud, Setter.LocalInCloud);
	TestEqual(TEXT("Same film"), Property.Precipitation.Wetness, Setter.Precipitation.Wetness);
	Actor->StepAtmosphere(0.05f);
	TestTrue(TEXT("Film continues accumulating"), Actor->ReferenceWeather.Precipitation.Wetness > Property.Precipitation.Wetness);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTailfinViewWeatherTest, "Tailfin.Rendering.ViewWeather",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTailfinViewWeatherTest::RunTest(const FString& Parameters)
{
	FTailfinViewWeatherCache Cache;
	FTailfinRenderSnapshot Snap;
	Snap.Style = FTailfinWeatherPresets::ResolveWeatherStyle(ETailfinWeatherPreset::OvercastRain);
	Snap.Clouds.CloudBase = Snap.Style.CloudBase;
	Snap.Clouds.CloudTop = Snap.Style.CloudTop;
	Snap.Clouds.OvercastMix = Snap.Style.OvercastMix;
	Snap.Clouds.StormDarkening = Snap.Style.StormDarkening;
	Snap.Clouds.HeroClearance = 0.0f;
	Snap.Clouds.CloudCoverage = 0.98f;
	Snap.bCockpitMode = true;
	Snap.WingConfig.bEnabled = true;
	Snap.AircraftVelocityTF = FVector3f(108, 0, 0);
	// Find a real patch of overcast without tying the test to a specific noise texel.
	FVector3f Inside(0, 4400, 0);
	const FTailfinCloudNoiseResources& Noise = FTailfinCloudNoiseResources::Get();
	while (Inside.X < 16000 && Noise.SampleCloudDensityOnCpu(Snap.Clouds, Inside.X, Inside.Y, Inside.Z) < 0.5f)
	{
		Inside.X += 500;
	}
	const FVector3f Below(0, 1200, 0);
	const FVector3f Above(0, 9000, 0);
	const FQuat Turn = FRotator(0, 180, 0).Quaternion();
	const FTailfinCameraWeather A = Cache.Update(1, 1, Snap, Inside, FQuat::Identity, false);
	const FTailfinCameraWeather B = Cache.Update(2, 1, Snap, Below, Turn, false);
	TestTrue(TEXT("In-cloud contact"), A.LocalInCloud > 0.12f);
	TestEqual(TEXT("Clear below deck"), B.LocalInCloud, 0.0f);
	TestTrue(TEXT("Rain below deck"), B.Precipitation.CockpitRainStrength > 0.0f);
	TestTrue(TEXT("Opposite wing offsets"), A.Precipitation.PortWingPosTF.Z > 0 && B.Precipitation.PortWingPosTF.Z < 0);
	TestTrue(TEXT("Opposite cockpit axes"), A.Precipitation.CockpitInvRotTF.M[2][0] < 0 && B.Precipitation.CockpitInvRotTF.M[2][0] > 0);

	Snap.Elapsed = 0.05f;
	const FTailfinCameraWeather Dry = Cache.Update(2, 2, Snap, Above, Turn, true);
	const FTailfinCameraWeather Wet = Cache.Update(1, 2, Snap, Above, FQuat::Identity, false);
	TestEqual(TEXT("Cut above deck clears glass"), Dry.Precipitation.Wetness, 0.0f);
	TestTrue(TEXT("Uncut view retains film and smoothing"), Wet.Precipitation.Wetness > 0 && Wet.LocalInCloud > 0 && Wet.LocalInCloud < A.LocalInCloud);
	TestTrue(TEXT("Sky follows camera altitude"), Dry.SkyCover < B.SkyCover && Dry.SunVisibility > B.SunVisibility);
	const FTailfinCameraWeather Repeat = Cache.Update(1, 2, Snap, Above, FQuat::Identity, false);
	TestEqual(TEXT("Same time does not advance film"), Repeat.Precipitation.Wetness, Wet.Precipitation.Wetness);
	Cache.Update(0, 2, Snap, Below, Turn, false);
	TestEqual(TEXT("Stateless film is temporary"), Cache.Update(0, 3, Snap, Above, Turn, false).Precipitation.Wetness, 0.0f);
	Cache.RetireUnused(63);
	TestEqual(TEXT("Idle film expires"), Cache.Update(1, 63, Snap, Above, Turn, false).Precipitation.Wetness, 0.0f);

	// A view may miss the exact frame of a preset change, including a zero-time update.
	Snap.Style = FTailfinWeatherPresets::ResolveWeatherStyle(ETailfinWeatherPreset::ImcStorm);
	Snap.Clouds.CloudBase = Snap.Style.CloudBase;
	Snap.Clouds.CloudTop = Snap.Style.CloudTop;
	Snap.Clouds.ImcCoreStrength = Snap.Style.ImcCoreStrength;
	++Snap.WeatherSequence;
	const FTailfinCameraWeather Storm = Cache.Update(1, 65, Snap, Below, Turn, false);
	TestEqual(TEXT("View observes IMC transition"), Storm.LocalInCloud, 0.96f);
	TestEqual(TEXT("View observes wetness transition"), Storm.Precipitation.Wetness, 0.82f);
	return true;
}

#endif
