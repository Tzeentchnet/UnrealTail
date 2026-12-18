#include "TailfinSkyPalette.h"
#include "TailfinWeatherTypes.h"

namespace
{
	FORCEINLINE FLinearColor HexSRGB(const TCHAR* Hex)
	{
		return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
	}

	FORCEINLINE FLinearColor LerpColor(const FLinearColor& A, const FLinearColor& B, float Alpha)
	{
		return FMath::Lerp(A, B, Alpha);
	}

	const FLinearColor NightZenith = HexSRGB(TEXT("#080e1e"));
	const FLinearColor NightSky = HexSRGB(TEXT("#13213a"));
	const FLinearColor NightLimb = HexSRGB(TEXT("#25334d"));
	const FLinearColor NightBounce = HexSRGB(TEXT("#141926"));
	const FLinearColor TwilightZenith = HexSRGB(TEXT("#182541"));
	const FLinearColor TwilightMid = HexSRGB(TEXT("#445888"));
	const FLinearColor TwilightHorizon = HexSRGB(TEXT("#896b79"));
	const FLinearColor TwilightWarm = HexSRGB(TEXT("#f77543"));

	const FLinearColor DawnZenith = HexSRGB(TEXT("#1b2b51"));
	const FLinearColor GoldenZenith = HexSRGB(TEXT("#244675"));
	const FLinearColor NoonZenith = HexSRGB(TEXT("#234c86"));
	const FLinearColor StratosphereZenith = HexSRGB(TEXT("#102746"));
	const FLinearColor StormZenith = HexSRGB(TEXT("#131c2b"));

	const FLinearColor DawnMid = HexSRGB(TEXT("#54658c"));
	const FLinearColor GoldenMid = HexSRGB(TEXT("#39699e"));
	const FLinearColor NoonMid = HexSRGB(TEXT("#3578b4"));
	const FLinearColor StormMid = HexSRGB(TEXT("#233144"));

	const FLinearColor DawnHoriz = HexSRGB(TEXT("#ab877d"));
	const FLinearColor GoldenHoriz = HexSRGB(TEXT("#89aacd"));
	const FLinearColor NoonHoriz = HexSRGB(TEXT("#9ac2e6"));
	const FLinearColor StormHoriz = HexSRGB(TEXT("#4d5f73"));

	const FLinearColor DawnWarm = HexSRGB(TEXT("#ffa053"));
	const FLinearColor GoldenWarm = HexSRGB(TEXT("#ffca84"));
	const FLinearColor NoonWarm = HexSRGB(TEXT("#e8f3fc"));
	const FLinearColor StormWarm = HexSRGB(TEXT("#667789"));

	const FLinearColor DawnSun = HexSRGB(TEXT("#ffab60"));
	const FLinearColor GoldenSun = HexSRGB(TEXT("#ffdb9d"));
	const FLinearColor NoonSun = HexSRGB(TEXT("#fff8ed"));
	const FLinearColor StormSun = HexSRGB(TEXT("#b0c3d8"));

	const FLinearColor TopAmbGolden = HexSRGB(TEXT("#739ccd"));
	const FLinearColor TopAmbNoon = HexSRGB(TEXT("#83abd2"));
	const FLinearColor TopAmbStorm = HexSRGB(TEXT("#3e5066"));

	const FLinearColor BaseAmbGolden = HexSRGB(TEXT("#405372"));
	const FLinearColor BaseAmbNoon = HexSRGB(TEXT("#516b8c"));
	const FLinearColor BaseAmbStorm = HexSRGB(TEXT("#131b28"));

	const FLinearColor GroundClear = HexSRGB(TEXT("#455652"));
	const FLinearColor GroundGolden = HexSRGB(TEXT("#5f584d"));
	const FLinearColor GroundStorm = HexSRGB(TEXT("#151d26"));

	const FLinearColor DiffuseGrey = HexSRGB(TEXT("#8e9caa"));
	const FLinearColor HorizonGrey = HexSRGB(TEXT("#afbac0"));
	const FLinearColor CloudGrey = HexSRGB(TEXT("#98a7b2"));
	const FLinearColor ForestBounce = HexSRGB(TEXT("#596567"));
}

FVector3f FTailfinSkyPaletteMath::ComputeSunDirection(float ElevationDeg, float AzimuthDeg)
{
	const float El = FMath::DegreesToRadians(FMath::Clamp(ElevationDeg, -12.0f, 75.0f));
	const float Az = FMath::DegreesToRadians(AzimuthDeg);
	const float CosEl = FMath::Cos(El);
	return FVector3f(
		CosEl * FMath::Sin(Az),
		FMath::Sin(El),
		-CosEl * FMath::Cos(Az)).GetSafeNormal();
}

void FTailfinSkyPaletteMath::UpdateSkyPalette(
	FTailfinSkyPalette& OutPalette,
	float SunElevationDeg,
	float AltitudeMeters,
	float OvercastMix,
	float StormDarkening,
	float SunIntensityScale,
	float HemiIntensityScale)
{
	const float SafeAlt = FMath::Max(0.0f, AltitudeMeters);
	const float Dip = FMath::RadiansToDegrees(
		FMath::Acos(TailfinConstants::EarthRadiusM / (TailfinConstants::EarthRadiusM + SafeAlt)));
	const float El = SunElevationDeg;

	const float SolarDisc = TailfinMath::SmoothStep(El + Dip, -0.4f, 0.8f);
	const float AirMass = TailfinMath::SmoothStep(El + Dip, -0.5f, 6.0f);
	const float Twilight = TailfinMath::SmoothStep(El, -10.5f, -3.0f);
	const float Day = TailfinMath::SmoothStep(El, -3.0f, 5.0f);
	const float GoldenT = TailfinMath::SmoothStep(El, 2.0f, 16.0f);
	const float NoonT = TailfinMath::SmoothStep(El, 16.0f, 48.0f);

	const float HighAltT = TailfinMath::Clamp01((AltitudeMeters - 2500.0f) / 9500.0f);
	const float AltRayleighScale = FMath::Exp(-SafeAlt / 14500.0f);
	const float StormBlend = FMath::Clamp(OvercastMix * 0.65f + StormDarkening * 0.55f, 0.0f, 0.96f);

	OutPalette.ZenithColor = LerpColor(DawnZenith, GoldenZenith, GoldenT);
	OutPalette.ZenithColor = LerpColor(OutPalette.ZenithColor, NoonZenith, NoonT);
	OutPalette.ZenithColor = LerpColor(OutPalette.ZenithColor, StratosphereZenith, HighAltT * 0.88f);
	OutPalette.ZenithColor = LerpColor(OutPalette.ZenithColor, StormZenith, StormBlend);
	OutPalette.ZenithColor *= FMath::Lerp(1.0f, 0.72f, HighAltT) * (0.84f + 0.16f * AltRayleighScale) * (1.0f - StormDarkening * 0.44f);

	OutPalette.MidSkyColor = LerpColor(DawnMid, GoldenMid, GoldenT);
	OutPalette.MidSkyColor = LerpColor(OutPalette.MidSkyColor, NoonMid, NoonT);
	OutPalette.MidSkyColor = LerpColor(OutPalette.MidSkyColor, StormMid, StormBlend);
	OutPalette.MidSkyColor *= FMath::Lerp(1.0f, 0.78f, HighAltT) * (1.0f - StormDarkening * 0.4f);

	OutPalette.HorizonColor = LerpColor(DawnHoriz, GoldenHoriz, GoldenT);
	OutPalette.HorizonColor = LerpColor(OutPalette.HorizonColor, NoonHoriz, NoonT);
	OutPalette.HorizonColor = LerpColor(OutPalette.HorizonColor, StormHoriz, StormBlend);
	OutPalette.HorizonColor *= (1.0f - StormDarkening * 0.42f);

	OutPalette.HorizonWarmColor = LerpColor(DawnWarm, GoldenWarm, GoldenT);
	OutPalette.HorizonWarmColor = LerpColor(OutPalette.HorizonWarmColor, NoonWarm, NoonT);
	OutPalette.HorizonWarmColor = LerpColor(OutPalette.HorizonWarmColor, StormWarm, StormBlend);
	OutPalette.HorizonWarmColor *= (1.0f - StormDarkening * 0.46f);

	OutPalette.SunColor = LerpColor(DawnSun, GoldenSun, GoldenT);
	OutPalette.SunColor = LerpColor(OutPalette.SunColor, NoonSun, NoonT);
	OutPalette.SunColor = LerpColor(OutPalette.SunColor, StormSun, StormBlend * 0.82f);

	OutPalette.CloudTopAmbient = LerpColor(TopAmbGolden, TopAmbNoon, NoonT);
	OutPalette.CloudTopAmbient = LerpColor(OutPalette.CloudTopAmbient, TopAmbStorm, StormBlend);
	OutPalette.CloudTopAmbient *= (1.0f - StormDarkening * 0.34f);

	OutPalette.CloudBaseAmbient = LerpColor(BaseAmbGolden, BaseAmbNoon, NoonT);
	OutPalette.CloudBaseAmbient = LerpColor(OutPalette.CloudBaseAmbient, BaseAmbStorm, StormBlend);
	OutPalette.CloudBaseAmbient *= (1.0f - StormDarkening * 0.48f);

	OutPalette.GroundBounceColor = LerpColor(GroundGolden, GroundClear, NoonT);
	OutPalette.GroundBounceColor = LerpColor(OutPalette.GroundBounceColor, GroundStorm, StormBlend);

	const float Ceiling = TailfinMath::SmoothStep(OvercastMix, 0.22f, 0.88f);
	const float Diffuse = Ceiling * (1.0f - StormDarkening * 0.51f);
	const float GreyLight = Diffuse * (0.4f + 0.6f * TailfinMath::SmoothStep(El, -3.0f, 20.0f));

	OutPalette.ZenithColor = LerpColor(OutPalette.ZenithColor, DiffuseGrey, GreyLight * 0.82f);
	OutPalette.MidSkyColor = LerpColor(OutPalette.MidSkyColor, DiffuseGrey, GreyLight * 0.91f);
	OutPalette.HorizonColor = LerpColor(OutPalette.HorizonColor, HorizonGrey, GreyLight * 0.9f);
	OutPalette.HorizonWarmColor = LerpColor(OutPalette.HorizonWarmColor, HorizonGrey, GreyLight * 0.82f);
	OutPalette.CloudBaseAmbient = LerpColor(OutPalette.CloudBaseAmbient, CloudGrey, Diffuse * 0.94f);
	OutPalette.CloudTopAmbient = LerpColor(OutPalette.CloudTopAmbient, HorizonGrey, Diffuse * 0.91f);
	OutPalette.GroundBounceColor = LerpColor(OutPalette.GroundBounceColor, ForestBounce, Diffuse);

	const float Daylight = 0.086f + Twilight * 0.136f + Day * 0.68f;
	const float SunTransmission = SolarDisc * (0.24f + 0.76f * AirMass);
	OutPalette.SunColor *= SunTransmission;

	OutPalette.ZenithColor = LerpColor(LerpColor(OutPalette.ZenithColor, TwilightZenith, 1.0f - Day), NightZenith, 1.0f - Twilight);
	OutPalette.MidSkyColor = LerpColor(LerpColor(OutPalette.MidSkyColor, TwilightMid, 1.0f - Day), NightSky, 1.0f - Twilight);
	OutPalette.HorizonColor = LerpColor(LerpColor(OutPalette.HorizonColor, TwilightHorizon, 1.0f - Day), NightLimb, 1.0f - Twilight);
	OutPalette.HorizonWarmColor = LerpColor(LerpColor(OutPalette.HorizonWarmColor, TwilightWarm, 1.0f - Day), NightLimb, 1.0f - Twilight);

	const float Grey = StormBlend * (1.0f - Day);
	OutPalette.HorizonWarmColor = LerpColor(OutPalette.HorizonWarmColor, OutPalette.MidSkyColor, Grey * 0.88f);
	OutPalette.HorizonColor = LerpColor(OutPalette.HorizonColor, OutPalette.MidSkyColor, Grey * 0.68f);

	OutPalette.CloudTopAmbient = LerpColor(OutPalette.CloudTopAmbient * Daylight, NightSky, (1.0f - Twilight) * 0.43f);
	OutPalette.CloudBaseAmbient = LerpColor(OutPalette.CloudBaseAmbient * Daylight, NightBounce, (1.0f - Twilight) * 0.38f);
	OutPalette.GroundBounceColor = LerpColor(OutPalette.GroundBounceColor * Daylight, NightBounce, (1.0f - Twilight) * 0.62f);

	const float ElIntensity = FMath::Lerp(2.35f, 4.05f, GoldenT * 0.55f + NoonT * 0.45f);
	OutPalette.SunLightIntensity = ElIntensity * SunIntensityScale;
	OutPalette.HemiIntensity = FMath::Lerp(0.76f, 1.12f, GoldenT * 0.5f + NoonT * 0.5f) * HemiIntensityScale;
}
