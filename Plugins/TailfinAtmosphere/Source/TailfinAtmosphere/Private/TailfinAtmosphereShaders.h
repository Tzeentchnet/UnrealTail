#pragma once

#include "CoreMinimal.h"
#include "GlobalShader.h"
#include "ShaderParameterStruct.h"
#include "ScreenPass.h"
#include "SceneTexturesConfig.h"
#include "SceneRenderTargetParameters.h"

BEGIN_SHADER_PARAMETER_STRUCT(FTailfinAtmosphereShaderParams, )
	SHADER_PARAMETER(float, uElapsed)
	SHADER_PARAMETER(FVector3f, uSunDir)
	SHADER_PARAMETER(FVector3f, uSunColor)
	SHADER_PARAMETER(FVector3f, uLightDir)
	SHADER_PARAMETER(FVector3f, uLightColor)
	SHADER_PARAMETER(FVector3f, uZenithColor)
	SHADER_PARAMETER(FVector3f, uMidSkyColor)
	SHADER_PARAMETER(FVector3f, uHorizonColor)
	SHADER_PARAMETER(FVector3f, uHorizonWarmColor)
	SHADER_PARAMETER(FVector3f, uCloudTopAmbient)
	SHADER_PARAMETER(FVector3f, uCloudBaseAmbient)
	SHADER_PARAMETER(FVector3f, uGroundBounceColor)
	SHADER_PARAMETER(float, uEarthHorizonDip)
	SHADER_PARAMETER(FVector3f, uCameraPos)

	SHADER_PARAMETER(FMatrix44f, uPrevViewProj)

	SHADER_PARAMETER(float, uCloudBase)
	SHADER_PARAMETER(float, uCloudTop)
	SHADER_PARAMETER(float, uCloudCoverage)
	SHADER_PARAMETER(float, uCloudDensityMult)
	SHADER_PARAMETER(float, uCloudSigma)
	SHADER_PARAMETER(FVector2f, uWindOffset)
	SHADER_PARAMETER(FVector2f, uWindAdvectStep)
	SHADER_PARAMETER(FVector2f, uHeroClearPos)
	SHADER_PARAMETER(float, uImcCoreStrength)
	SHADER_PARAMETER(float, uImcNearStart)
	SHADER_PARAMETER(float, uLocalInCloud)
	SHADER_PARAMETER(float, uSkyCover)
	SHADER_PARAMETER(float, uOvercastMix)
	SHADER_PARAMETER(float, uStormDarkening)
	SHADER_PARAMETER(float, uSunVisibility)
	SHADER_PARAMETER(float, uCirrusStrength)
	SHADER_PARAMETER(float, uRainColumn)
	SHADER_PARAMETER(float, uAerialExtinction)
	SHADER_PARAMETER(float, uHeroClearance)
	SHADER_PARAMETER(float, uCloudsEnabled)

	SHADER_PARAMETER(FVector3f, uLightningAxis)
	SHADER_PARAMETER(FVector3f, uLightningPos)
	SHADER_PARAMETER(float, uLightningIntensity)
	SHADER_PARAMETER(float, uLightningChannelEnergy)

	SHADER_PARAMETER(float, uWingLights)
	SHADER_PARAMETER(float, uStrobePulse)
	SHADER_PARAMETER(FVector3f, uPortWingPos)
	SHADER_PARAMETER(FVector3f, uStbdWingPos)

	SHADER_PARAMETER(FVector3f, uAircraftFwd)
	SHADER_PARAMETER(float, uCockpitRainStrength)
	SHADER_PARAMETER(float, uAircraftSpeedNorm)

	SHADER_PARAMETER(float, uTemporalJitter)
	SHADER_PARAMETER(float, uHistoryValid)
	SHADER_PARAMETER(float, uMotionFactor)
	SHADER_PARAMETER(FVector2f, uCloudSubpixel)
	SHADER_PARAMETER(FVector2f, uResolveResolution)
	SHADER_PARAMETER(FVector2f, uCloudResolution)
	SHADER_PARAMETER(FVector2f, uCloudInvResolution)

	SHADER_PARAMETER(FVector3f, uCockpitRightTF)
	SHADER_PARAMETER(FVector3f, uCockpitUpTF)
	SHADER_PARAMETER(FVector3f, uCockpitBackTF)
	SHADER_PARAMETER(float, uFlowTime)
	SHADER_PARAMETER(float, uRainImpactRate)
	SHADER_PARAMETER(float, uWetness)

	SHADER_PARAMETER(FVector2f, uNearCascadeCenter)
	SHADER_PARAMETER(float, uNearCascadeSpan)
	SHADER_PARAMETER(FVector2f, uFarCascadeCenter)
	SHADER_PARAMETER(float, uFarCascadeSpan)
	SHADER_PARAMETER(float, uCascadeBase)
	SHADER_PARAMETER(float, uCascadeHeight)

	SHADER_PARAMETER(float, uEnableAerialPerspective)
	SHADER_PARAMETER(float, uEnableSkyDome)

	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, WeatherTexture)
	SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Noise3DTexture)
	SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Detail3DTexture)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SamplingTexture)

	SHADER_PARAMETER_SAMPLER(SamplerState, TailfinLinearRepeatSampler)
	SHADER_PARAMETER_SAMPLER(SamplerState, TailfinLinearClampSampler)
	SHADER_PARAMETER_SAMPLER(SamplerState, TailfinPointRepeatSampler)
	SHADER_PARAMETER_SAMPLER(SamplerState, TailfinPointClampSampler)

	SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters, View)
	SHADER_PARAMETER_STRUCT_INCLUDE(FSceneTextureShaderParameters, SceneTextures)
END_SHADER_PARAMETER_STRUCT()

class FTailfinBakeCloudFieldCS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTailfinBakeCloudFieldCS);
	SHADER_USE_PARAMETER_STRUCT(FTailfinBakeCloudFieldCS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT_INCLUDE(FTailfinAtmosphereShaderParams, Common)
		SHADER_PARAMETER(FIntVector, CascadeDims)
		SHADER_PARAMETER(FVector2f, CascadeCenter)
		SHADER_PARAMETER(float, CascadeSpan)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float4>, OutFieldTexture)
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
	}
};

class FTailfinBakeCloudLightCS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTailfinBakeCloudLightCS);
	SHADER_USE_PARAMETER_STRUCT(FTailfinBakeCloudLightCS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT_INCLUDE(FTailfinAtmosphereShaderParams, Common)
		SHADER_PARAMETER(FIntVector, CascadeDims)
		SHADER_PARAMETER(FVector2f, CascadeCenter)
		SHADER_PARAMETER(float, CascadeSpan)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, InFieldTexture)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float4>, OutLightTexture)
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
	}
};

class FTailfinCloudRaymarchPS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTailfinCloudRaymarchPS);
	SHADER_USE_PARAMETER_STRUCT(FTailfinCloudRaymarchPS, FGlobalShader);

	class FDenseImc : SHADER_PERMUTATION_BOOL("TAILFIN_DENSE_IMC");
	using FPermutationDomain = TShaderPermutationDomain<FDenseImc>;

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT_INCLUDE(FTailfinAtmosphereShaderParams, Common)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, CloudViewport)
		SHADER_PARAMETER(FScreenTransform, ViewportUVToSceneBufferUV)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, NearFieldTexture)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, NearLightTexture)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, FarFieldTexture)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, FarLightTexture)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
	}
};

class FTailfinCloudResolvePS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTailfinCloudResolvePS);
	SHADER_USE_PARAMETER_STRUCT(FTailfinCloudResolvePS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT_INCLUDE(FTailfinAtmosphereShaderParams, Common)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, ResolveViewport)
		SHADER_PARAMETER(FScreenTransform, ViewportUVToSceneBufferUV)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, RawCloudTexture)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, RawMetaTexture)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, PrevAccumTexture)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, PrevDistanceTexture)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
	}
};

class FTailfinCloudCompositePS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTailfinCloudCompositePS);
	SHADER_USE_PARAMETER_STRUCT(FTailfinCloudCompositePS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT_INCLUDE(FTailfinAtmosphereShaderParams, Common)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, SceneColorViewport)
		SHADER_PARAMETER(FScreenTransform, ViewportUVToSceneBufferUV)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SceneColorTexture)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, ResolvedCloudTexture)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
	}
};
