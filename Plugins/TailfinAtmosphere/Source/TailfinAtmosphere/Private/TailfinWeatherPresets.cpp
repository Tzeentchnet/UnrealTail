#include "TailfinWeatherTypes.h"

namespace
{
	const FTailfinWeatherStyle GSkyClearStyle = {
		/*CloudBase*/ 3200.0f,
		/*CloudTop*/ 6800.0f,
		/*CoverageBias*/ -1.0f,
		/*CoverageScale*/ 0.0f,
		/*DensityMultiplier*/ 0.0f,
		/*ExtinctionSigma*/ 1.2f,
		/*OvercastMix*/ 0.0f,
		/*StormDarkening*/ 0.0f,
		/*SunVisibility*/ 1.0f,
		/*CirrusStrength*/ 0.0f,
		/*AerialExtinction*/ 0.0000049f,
		/*RainIntensity*/ 0.0f,
		/*RainWetness*/ 0.0f,
		/*WindSpeedX*/ 10.0f,
		/*WindSpeedZ*/ -6.0f,
		/*HeroClearance*/ 1.0f,
		/*SunIntensityScale*/ 1.06f,
		/*HemiIntensityScale*/ 1.0f,
		/*ImcCoreStrength*/ 0.0f
	};

	const FTailfinWeatherStyle GGoldenCumulusStyle = {
		/*CloudBase*/ 2800.0f,
		/*CloudTop*/ 8400.0f,
		/*CoverageBias*/ 0.24f,
		/*CoverageScale*/ 0.92f,
		/*DensityMultiplier*/ 0.0235f,
		/*ExtinctionSigma*/ 1.22f,
		/*OvercastMix*/ 0.02f,
		/*StormDarkening*/ 0.0f,
		/*SunVisibility*/ 1.0f,
		/*CirrusStrength*/ 0.28f,
		/*AerialExtinction*/ 0.0000105f,
		/*RainIntensity*/ 0.0f,
		/*RainWetness*/ 0.0f,
		/*WindSpeedX*/ 20.0f,
		/*WindSpeedZ*/ -14.0f,
		/*HeroClearance*/ 0.62f,
		/*SunIntensityScale*/ 1.08f,
		/*HemiIntensityScale*/ 0.96f,
		/*ImcCoreStrength*/ 0.0f
	};

	const FTailfinWeatherStyle GClearAlpineStyle = {
		/*CloudBase*/ 3200.0f,
		/*CloudTop*/ 6800.0f,
		/*CoverageBias*/ -0.02f,
		/*CoverageScale*/ 0.6f,
		/*DensityMultiplier*/ 0.0186f,
		/*ExtinctionSigma*/ 1.16f,
		/*OvercastMix*/ 0.0f,
		/*StormDarkening*/ 0.0f,
		/*SunVisibility*/ 1.0f,
		/*CirrusStrength*/ 0.18f,
		/*AerialExtinction*/ 0.0000068f,
		/*RainIntensity*/ 0.0f,
		/*RainWetness*/ 0.0f,
		/*WindSpeedX*/ 14.0f,
		/*WindSpeedZ*/ -9.0f,
		/*HeroClearance*/ 0.7f,
		/*SunIntensityScale*/ 1.12f,
		/*HemiIntensityScale*/ 1.02f,
		/*ImcCoreStrength*/ 0.0f
	};

	const FTailfinWeatherStyle GOvercastRainStyle = {
		/*CloudBase*/ 3320.0f,
		/*CloudTop*/ 7150.0f,
		/*CoverageBias*/ 0.64f,
		/*CoverageScale*/ 0.94f,
		/*DensityMultiplier*/ 0.021f,
		/*ExtinctionSigma*/ 1.2f,
		/*OvercastMix*/ 0.88f,
		/*StormDarkening*/ 0.22f,
		/*SunVisibility*/ 0.5f,
		/*CirrusStrength*/ 0.08f,
		/*AerialExtinction*/ 0.000016f,
		/*RainIntensity*/ 0.74f,
		/*RainWetness*/ 0.88f,
		/*WindSpeedX*/ 30.0f,
		/*WindSpeedZ*/ -20.0f,
		/*HeroClearance*/ 0.0f,
		/*SunIntensityScale*/ 0.56f,
		/*HemiIntensityScale*/ 0.94f,
		/*ImcCoreStrength*/ 0.0f
	};

	const FTailfinWeatherStyle GThunderstormStyle = {
		/*CloudBase*/ 2500.0f,
		/*CloudTop*/ 15800.0f,
		/*CoverageBias*/ 0.12f,
		/*CoverageScale*/ 0.84f,
		/*DensityMultiplier*/ 0.023f,
		/*ExtinctionSigma*/ 1.36f,
		/*OvercastMix*/ 0.1f,
		/*StormDarkening*/ 0.58f,
		/*SunVisibility*/ 0.94f,
		/*CirrusStrength*/ 0.22f,
		/*AerialExtinction*/ 0.00001f,
		/*RainIntensity*/ 0.92f,
		/*RainWetness*/ 1.0f,
		/*WindSpeedX*/ 42.0f,
		/*WindSpeedZ*/ -28.0f,
		/*HeroClearance*/ 0.68f,
		/*SunIntensityScale*/ 0.9f,
		/*HemiIntensityScale*/ 0.88f,
		/*ImcCoreStrength*/ 0.0f
	};

	const FTailfinWeatherStyle GImcStormStyle = {
		/*CloudBase*/ 1400.0f,
		/*CloudTop*/ 18500.0f,
		/*CoverageBias*/ 0.76f,
		/*CoverageScale*/ 0.98f,
		/*DensityMultiplier*/ 0.022f,
		/*ExtinctionSigma*/ 1.58f,
		/*OvercastMix*/ 0.98f,
		/*StormDarkening*/ 0.9f,
		/*SunVisibility*/ 0.04f,
		/*CirrusStrength*/ 0.0f,
		/*AerialExtinction*/ 0.000055f,
		/*RainIntensity*/ 1.0f,
		/*RainWetness*/ 1.0f,
		/*WindSpeedX*/ 52.0f,
		/*WindSpeedZ*/ -34.0f,
		/*HeroClearance*/ 0.0f,
		/*SunIntensityScale*/ 0.14f,
		/*HemiIntensityScale*/ 0.36f,
		/*ImcCoreStrength*/ 1.0f
	};
}

const FTailfinWeatherStyle& FTailfinWeatherPresets::ResolveWeatherStyle(ETailfinWeatherPreset Preset)
{
	switch (Preset)
	{
	case ETailfinWeatherPreset::SkyClear:      return GSkyClearStyle;
	case ETailfinWeatherPreset::GoldenCumulus: return GGoldenCumulusStyle;
	case ETailfinWeatherPreset::ClearAlpine:   return GClearAlpineStyle;
	case ETailfinWeatherPreset::OvercastRain:  return GOvercastRainStyle;
	case ETailfinWeatherPreset::Thunderstorm:  return GThunderstormStyle;
	case ETailfinWeatherPreset::ImcStorm:      return GImcStormStyle;
	default:                                   return GGoldenCumulusStyle;
	}
}

void FTailfinWeatherPresets::GetTimeOfDayAngles(
	ETailfinTimeOfDayPreset Preset,
	float& OutSunElevationDeg,
	float& OutSunAzimuthDeg)
{
	switch (Preset)
	{
	case ETailfinTimeOfDayPreset::Dawn:
		OutSunElevationDeg = 6.0f;
		OutSunAzimuthDeg = 95.0f;
		break;
	case ETailfinTimeOfDayPreset::Midday:
		OutSunElevationDeg = 52.0f;
		OutSunAzimuthDeg = 180.0f;
		break;
	case ETailfinTimeOfDayPreset::Sunset:
		OutSunElevationDeg = 3.0f;
		OutSunAzimuthDeg = 263.0f;
		break;
	case ETailfinTimeOfDayPreset::Dusk:
		OutSunElevationDeg = -3.0f;
		OutSunAzimuthDeg = 268.0f;
		break;
	case ETailfinTimeOfDayPreset::Night:
		OutSunElevationDeg = TailfinConstants::SolarMinDeg;
		OutSunAzimuthDeg = 278.0f;
		break;
	default:
		OutSunElevationDeg = 52.0f;
		OutSunAzimuthDeg = 180.0f;
		break;
	}
}

void FTailfinWeatherPresets::BlendWeatherStyleInPlace(
	FTailfinWeatherStyle& CurrentStyle,
	const FTailfinWeatherStyle& TargetStyle,
	float EffectiveTargetTop,
	float DeltaSeconds)
{
	const float Blend = 1.0f - FMath::Exp(-DeltaSeconds * 3.4f);
	auto LerpNum = [Blend](float A, float B) { return A + (B - A) * Blend; };

	CurrentStyle.CloudBase = LerpNum(CurrentStyle.CloudBase, TargetStyle.CloudBase);
	CurrentStyle.CloudTop = LerpNum(CurrentStyle.CloudTop, EffectiveTargetTop);
	CurrentStyle.CoverageBias = LerpNum(CurrentStyle.CoverageBias, TargetStyle.CoverageBias);
	CurrentStyle.CoverageScale = LerpNum(CurrentStyle.CoverageScale, TargetStyle.CoverageScale);
	CurrentStyle.DensityMultiplier = LerpNum(CurrentStyle.DensityMultiplier, TargetStyle.DensityMultiplier);
	CurrentStyle.ExtinctionSigma = LerpNum(CurrentStyle.ExtinctionSigma, TargetStyle.ExtinctionSigma);
	CurrentStyle.OvercastMix = LerpNum(CurrentStyle.OvercastMix, TargetStyle.OvercastMix);
	CurrentStyle.StormDarkening = LerpNum(CurrentStyle.StormDarkening, TargetStyle.StormDarkening);
	CurrentStyle.SunVisibility = LerpNum(CurrentStyle.SunVisibility, TargetStyle.SunVisibility);
	CurrentStyle.CirrusStrength = LerpNum(CurrentStyle.CirrusStrength, TargetStyle.CirrusStrength);
	CurrentStyle.AerialExtinction = LerpNum(CurrentStyle.AerialExtinction, TargetStyle.AerialExtinction);
	CurrentStyle.RainIntensity = LerpNum(CurrentStyle.RainIntensity, TargetStyle.RainIntensity);
	CurrentStyle.RainWetness = LerpNum(CurrentStyle.RainWetness, TargetStyle.RainWetness);
	CurrentStyle.WindSpeedX = LerpNum(CurrentStyle.WindSpeedX, TargetStyle.WindSpeedX);
	CurrentStyle.WindSpeedZ = LerpNum(CurrentStyle.WindSpeedZ, TargetStyle.WindSpeedZ);
	CurrentStyle.HeroClearance = LerpNum(CurrentStyle.HeroClearance, TargetStyle.HeroClearance);
	CurrentStyle.SunIntensityScale = LerpNum(CurrentStyle.SunIntensityScale, TargetStyle.SunIntensityScale);
	CurrentStyle.HemiIntensityScale = LerpNum(CurrentStyle.HemiIntensityScale, TargetStyle.HemiIntensityScale);
	CurrentStyle.ImcCoreStrength = LerpNum(CurrentStyle.ImcCoreStrength, TargetStyle.ImcCoreStrength);
}
