#pragma once

#include "Templates/Function.h"

class FSceneInterface;

namespace TailfinTests
{
	// Only installed while the PIE test draws its two viewports.
	inline TFunction<void(const FSceneInterface*, bool)> OnComposite;
}
