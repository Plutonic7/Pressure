// PRESSURE - one round patch of floor or wall ice the Freeze Ray left (2026-12-21; rules: Weapons/PressureIce.h). The server spawns,
// refreshes and removes it; it replicates so every machine's movement agrees where the ice is. It ticks only while it grows (0.2 s)
// or fades (its last second); timers start the fade and remove it. Each one registers with UPressureIceSubsystem, which movement asks.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PressureIcePatch.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;

UCLASS()
class PRESSURE_API APressureIcePatch : public AActor
{
	GENERATED_BODY()

public:
	APressureIcePatch();

	/** Server: a fresh patch centred on a point of a floor or wall, lying flat on its Normal. Painter is whoever's Freeze Ray laid it. */
	static APressureIcePatch* ServerSpawn(UWorld* World, const FVector& At, const FVector& Normal, AActor* Painter);
	/** Server: painted again, so it lasts a full life from now. */
	void ServerRefresh();

	AActor* GetPainter() const { return Painter.Get(); }
	/** How far the floor under it goes each way (FPressureIceRules::HasFloor). */
	TConstArrayView<uint8> GetReach() const { return Reach; }
	/** Server time it was laid or last refreshed. */
	float GetBornAt() const { return BornAt; }
	/** Seconds since it was laid or last refreshed. */
	float GetAge() const { return ServerNow() - BornAt; }

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION()
	void OnRep_BornAt();
	/** Sets the fade and removal timers from BornAt, on every machine. */
	void Schedule();
	float ServerNow() const;
	/** Shows as much of the ice as its age allows. */
	void ShowFrost();

	/** Server: measures the floor round it once, as it is laid. */
	void MeasureFloor(const FVector& At, const FVector& Up);

	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Frost;
	/** Sent once with the patch, so every machine cuts it, and slides on it, exactly alike. */
	UPROPERTY(Replicated) TArray<uint8> Reach;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FrostPaint;
	UPROPERTY(ReplicatedUsing=OnRep_BornAt) float BornAt = 0.f;
	float LaidAt = 0.f; // this machine's time it first appeared here, for growing in
	TWeakObjectPtr<AActor> Painter;
	FTimerHandle FadeTimer;
	FTimerHandle EndTimer;
};
