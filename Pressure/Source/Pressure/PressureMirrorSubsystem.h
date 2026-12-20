// PRESSURE - draws planar mirrors only while the local player can see into them.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PressureMirrorSubsystem.generated.h"

class UPlanarReflectionComponent;

/** When a mirror is worth drawing. Pure, so it can be tested without a world. */
struct PRESSURE_API FPressureMirrorRules
{
	/** A mirror switches on inside this distance (cm)... */
	static constexpr float Range = 1800.f;
	/** ...and off again this much further out, so standing on the line doesn't flicker. */
	static constexpr float RangeSlack = 150.f;
	/** Half the size of the arena mirror's glass (2 x 2.4 m), along the reflection's own X and Y. */
	static constexpr float HalfX = 100.f;
	static constexpr float HalfY = 120.f;
	/** Closer than this to the middle of the glass, always draw. */
	static constexpr float CloseUp = 170.f;
	/** The corner of the screen sees further than the side: 1.25 is a 4:3 screen, wider ones need less. */
	static constexpr float CornerScale = 1.25f;
	/** Extra view angle in degrees, because the check runs just before the camera's final turn of the frame. */
	static constexpr float AngleSlack = 8.f;

	/**
	 *  @param Eye, Look      the camera's position and unit view direction
	 *  @param FieldOfView    horizontal field of view in degrees
	 *  @param Glass          the middle of the glass; its up axis is the direction it faces
	 *  @param bWasDrawing    whether the mirror is drawn now
	 */
	static bool ShouldDraw(const FVector& Eye, const FVector& Look, float FieldOfView, const FTransform& Glass, bool bWasDrawing);
};

/**
 *  The engine redraws the whole scene for every visible planar reflection, every frame, wherever you
 *  look. In the test arena that was the largest single cost in the frame. This hides each mirror's
 *  reflection unless the local player is in front of it, near it and facing it.
 */
UCLASS()
class PRESSURE_API UPressureMirrorSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return Mirrors.Num() > 0; }

private:
	TArray<TWeakObjectPtr<UPlanarReflectionComponent>> Mirrors;
};
