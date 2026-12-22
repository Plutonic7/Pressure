#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "PressureMapPicker.generated.h"

class UTextBlock;
class UVerticalBox;
class UPressureMapPicker;

/** Each button holds the world package it represents, independent of display order. */
UCLASS()
class UPressureMapButton : public UButton
{
	GENERATED_BODY()

public:
	void Init(UPressureMapPicker* InPicker, FName InPackage);
	FName GetMapPackage() const { return Package; }

private:
	UFUNCTION() void Choose();
	TWeakObjectPtr<UPressureMapPicker> Picker;
	FName Package;
};

/** Local map travel from the pause menu. The asset registry supplies names without loading worlds. */
UCLASS()
class UPressureMapPicker : public UUserWidget
{
	GENERATED_BODY()

public:
	void ShowMaps();
	void Choose(FName Package);
	bool HandleShortcut(const FKey& Key);
	static TArray<FName> InstalledMaps();
	static FString DisplayName(FName Package);

protected:
	virtual void NativeOnInitialized() override;

private:
	UPressureMapButton* MakeChoice(FName Package, bool bFeatured);
	UPROPERTY() TObjectPtr<UVerticalBox> List;
	UPROPERTY() TObjectPtr<UTextBlock> Status;
	UPROPERTY() TArray<TObjectPtr<UPressureMapButton>> Choices;
	FString CurrentLevel;
	bool bLocal = false;
	bool bTravelling = false;
};
