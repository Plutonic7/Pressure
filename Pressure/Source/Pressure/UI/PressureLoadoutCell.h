// PRESSURE - one square of the pause menu's inventory grid: a weapon picture in a framed cell, built in code.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Weapons/PressureArsenal.h"
#include "PressureLoadoutCell.generated.h"

class UBorder;
class UButton;
class UImage;
class UTextBlock;

/**
 *  A cell: the weapon's picture, a corner label (the slot number), a caption (its name) and an optional gold tag
 *  (such as "SLOT 2"). Selected cells get the gold frame. Clicks and hovers go to the TFunctions, so the menu needs no
 *  UFUNCTION per cell. A cell with no weapon (EPressureWeapon::Count) shows only its caption, dimmed: the earned and
 *  found slots, which the loadout does not choose.
 */
UCLASS()
class PRESSURE_API UPressureLoadoutCell : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Builds the cell. Size is the whole cell in slate units; the picture fills the middle. */
	void Init(const FVector2D& Size, bool bInteractive);
	void SetWeapon(EPressureWeapon W);
	EPressureWeapon GetWeapon() const { return Weapon; }
	void SetCorner(const FText& Text);
	void SetCaption(const FText& Text);
	/** Empty hides the tag. */
	void SetTag(const FText& Text);
	void SetSelected(bool bSelected);

	TFunction<void()> OnClick;
	TFunction<void()> OnHover;
	TFunction<void()> OnUnhover;

private:
	UFUNCTION() void HandleClicked();
	UFUNCTION() void HandleHovered();
	UFUNCTION() void HandleUnhovered();

	EPressureWeapon Weapon = EPressureWeapon::Count;
	FVector2D PictureSize = FVector2D::ZeroVector;

	UPROPERTY() TObjectPtr<UButton> Button;
	UPROPERTY() TObjectPtr<UImage> Picture;
	UPROPERTY() TObjectPtr<UTextBlock> Corner;
	UPROPERTY() TObjectPtr<UTextBlock> Caption;
	UPROPERTY() TObjectPtr<UBorder> Tag;
	UPROPERTY() TObjectPtr<UTextBlock> TagText;
};
