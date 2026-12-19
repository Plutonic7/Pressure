// PRESSURE - contact on a held mesh, in model centimetres. Shared by the view arms and world body.
#pragma once

#include "CoreMinimal.h"

struct FPressureGrip
{
	FVector Point;
	FVector Fwd;      // wrist towards the knuckles
	FVector Across;   // index towards pinky, along the handle
	float HalfDepth;  // from the centre to the front of the handle
	float HalfWidth;  // toward the palm, zero for a palm supporting the underside
};
