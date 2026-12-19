// PRESSURE - first-person arms. Uses the same grips as the full body, scaled for the camera.

#pragma once

#include "CoreMinimal.h"
#include "PressureBodyMesh.h"
#include "PressureViewArms.generated.h"

UCLASS()
class PRESSURE_API UPressureViewArms : public UPressureBodyMesh
{
	GENERATED_BODY()

public:
	UPressureViewArms() { HandScale = 0.8f; } // the mannequin's hands are big next to the weapon models
	/** The whole body is shown (look-down, inspect) rather than just the arms. */
	void SetFullBody(bool bFull) { if (bFullBody != bFull) { bFullBody = bFull; Refresh(); } }
	/** A weapon is held in view, so the arms draw. */
	void SetHolding(bool bHold) { if (bHolding != bHold) { bHolding = bHold; Refresh(); } }

private:
	void Refresh();

	bool bFullBody = false;
	bool bHolding = false;
};
