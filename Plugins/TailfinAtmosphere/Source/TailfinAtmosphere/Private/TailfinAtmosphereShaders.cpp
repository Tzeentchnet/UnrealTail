#include "TailfinAtmosphereShaders.h"

IMPLEMENT_GLOBAL_SHADER(
	FTailfinBakeCloudFieldCS,
	"/Plugin/TailfinAtmosphere/Private/TailfinCloudVolumeCS.usf",
	"BakeCloudFieldCS",
	SF_Compute);

IMPLEMENT_GLOBAL_SHADER(
	FTailfinBakeCloudLightCS,
	"/Plugin/TailfinAtmosphere/Private/TailfinCloudVolumeCS.usf",
	"BakeCloudLightCS",
	SF_Compute);

IMPLEMENT_GLOBAL_SHADER(
	FTailfinCloudRaymarchPS,
	"/Plugin/TailfinAtmosphere/Private/TailfinCloudRaymarchPS.usf",
	"MainPS",
	SF_Pixel);

IMPLEMENT_GLOBAL_SHADER(
	FTailfinCloudResolvePS,
	"/Plugin/TailfinAtmosphere/Private/TailfinCloudResolvePS.usf",
	"MainPS",
	SF_Pixel);

IMPLEMENT_GLOBAL_SHADER(
	FTailfinCloudCompositePS,
	"/Plugin/TailfinAtmosphere/Private/TailfinCloudCompositePS.usf",
	"MainPS",
	SF_Pixel);
