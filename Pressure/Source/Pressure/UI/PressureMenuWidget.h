// PRESSURE - the pause menu, built entirely in code (no widget assets).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Weapons/PressureArsenal.h"
#include "Weapons/PressureLoadout.h"
#include "PressureMenuWidget.generated.h"

class UButton;
class UEditableTextBox;
class UHorizontalBoxSlot;
class UImage;
class UTextBlock;
class UPanelWidget;
class UPressureLoadoutCell;
class UPressureMapPicker;
class UPressureSettingRow;
class UScrollBox;
class UVerticalBox;
class UWidget;
class UWidgetSwitcher;

/**
 *  Esc (or gamepad Start) opens it over the dimmed game. Laid out like a survival-horror inventory screen (2026-12-17):
 *  a row of tabs along the top (Q / E or the shoulder buttons switch), the open tab's page, and key hints along the bottom.
 *  - SYSTEM: resume, jump to another tab, or quit; the seven equipped weapons on the right.
 *  - LOADOUT: Slots 1-4 on top and 5-7 under them (click one to pick it),
 *    and below, the weapons the picked slot takes: click one to put it in the picked slot (one held elsewhere swaps places). A side
 *    panel examines the weapon under the cursor. Saved and sent to the server at once.
 *  - OPTIONS: Gameplay, Controls, Crosshair, Video and Audio sub-tabs. Changes apply at once, video with APPLY.
 *  - MULTIPLAYER: host, or join by address.
 *  - MAPS: switch standalone arenas or resume the current map.
 *  Esc backs out to SYSTEM, and from SYSTEM resumes. Everything is saved when the menu closes.
 */
UCLASS()
class PRESSURE_API UPressureMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void ShowPauseMenu();

	/**
	 *  Testing aid, behind the console command "pressure.MenuCapture <folder>" (not in shipping builds): shows SYSTEM, LOADOUT,
	 *  LOADOUT after picking slot 2, equipping the Flame Arm through its cell's click and hovering the Lightning Gun, then
	 *  OPTIONS, MULTIPLAYER and MAPS, saving a screenshot with the UI of each into Folder. Then puts the loadout back and closes the menu.
	 */
	void CaptureForReview(const FString& Folder);

protected:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	enum ETopTab : int32 { TabSystem, TabLoadout, TabOptions, TabMultiplayer, TabMaps, TabCount };

	void Build();
	UWidget* BuildHeader();
	UWidget* BuildFooter();
	UWidget* BuildSystemPage();
	UWidget* BuildLoadoutPage();
	UWidget* BuildOptionsPage();
	UWidget* BuildMultiplayerPage();
	UWidget* BuildDetailsPanel();
	UWidget* MakeKeyGlyph(const FText& Key);
	UWidget* MakeSectionLabel(const FText& Text);
	/** A stat line: label, bar, value. Returns the value text; OutFill/OutEmpty size the bar. */
	UTextBlock* AddStatRow(UVerticalBox* Parent, const FText& Label, TObjectPtr<UHorizontalBoxSlot>& OutFill, TObjectPtr<UHorizontalBoxSlot>& OutEmpty);
	/** A line in the SYSTEM page's command list. Returns its button. */
	UButton* AddCommand(UVerticalBox* List, const FText& Label, bool bDanger = false);
	UScrollBox* AddTabPage();
	UButton* MakeButton(const FText& Label, UPanelWidget* Parent);
	UPressureSettingRow* AddRow(UPanelWidget* Parent);
	void AddSectionHeader(UPanelWidget* Parent, const FText& Text);
	UPressureLoadoutCell* MakeCell(const FVector2D& Size, bool bInteractive);

	void SelectTopTab(int32 Index);
	void SelectTab(int32 Index);
	void OnSettingChanged();
	void RefreshRows();

	// ---- loadout
	void ReadLoadout(EPressureWeapon (&Out)[FPressureLoadoutRules::LoadoutSize]) const;
	/** Relabels every cell, the summary and the details from the saved loadout and the replicated slots. */
	void RefreshLoadout();
	void SelectSlot(int32 SlotIndex);
	/** Puts W in the picked slot, saves it, sends it to the server, and updates the note. */
	void EquipInSelectedSlot(EPressureWeapon W);
	/** The side panel: W's picture, name, type, stats and words. Count = the picked slot's weapon. */
	void ShowDetails(EPressureWeapon W);
	void SetLoadoutNote(bool bEquipped);

	UFUNCTION() void OnResumeClicked();
	UFUNCTION() void OnLoadoutClicked();
	UFUNCTION() void OnSettingsClicked();
	UFUNCTION() void OnQuitClicked();
	UFUNCTION() void OnMultiplayerClicked();
	UFUNCTION() void OnMapsClicked();
	UFUNCTION() void OnHostClicked();
	UFUNCTION() void OnJoinClicked();
	UFUNCTION() void OnApplyVideoClicked();
	UFUNCTION() void OnResetClicked();
	UFUNCTION() void OnResetYes();
	UFUNCTION() void OnResetNo();
	UFUNCTION() void OnTopTab0();
	UFUNCTION() void OnTopTab1();
	UFUNCTION() void OnTopTab2();
	UFUNCTION() void OnTopTab3();
	UFUNCTION() void OnTab0();
	UFUNCTION() void OnTab1();
	UFUNCTION() void OnTab2();
	UFUNCTION() void OnTab3();
	UFUNCTION() void OnTab4();

	UPROPERTY() TObjectPtr<UWidgetSwitcher> TopSwitcher;
	UPROPERTY() TObjectPtr<UPressureMapPicker> MapPicker;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> TopTabLabels;
	UPROPERTY() TArray<TObjectPtr<UWidget>> TopTabMarks;
	UPROPERTY() TObjectPtr<UWidget> ResetConfirm; // "Are you sure?" box over everything
	UPROPERTY() TObjectPtr<UEditableTextBox> AddressBox;
	UPROPERTY() TObjectPtr<UWidgetSwitcher> TabSwitcher;
	UPROPERTY() TArray<TObjectPtr<UButton>> TabButtons;
	UPROPERTY() TArray<TObjectPtr<UPressureSettingRow>> Rows;

	// ---- loadout
	UPROPERTY() TArray<TObjectPtr<UPressureLoadoutCell>> SlotCells;    // all seven slots
	UPROPERTY() TArray<TObjectPtr<UPressureLoadoutCell>> ArsenalCells; // every weapon a slot can take
	UPROPERTY() TArray<TObjectPtr<UWidget>> ArsenalGrids;               // light, intermediate, heavy
	UPROPERTY() TArray<TObjectPtr<UPressureLoadoutCell>> SummaryCells; // SYSTEM page: what is equipped
	UPROPERTY() TObjectPtr<UTextBlock> ArsenalHint;
	UPROPERTY() TObjectPtr<UImage> DetailPicture;
	UPROPERTY() TObjectPtr<UTextBlock> DetailName;
	UPROPERTY() TObjectPtr<UTextBlock> DetailType;
	UPROPERTY() TObjectPtr<UTextBlock> DetailBlurb;
	UPROPERTY() TObjectPtr<UTextBlock> DetailStatus;
	UPROPERTY() TObjectPtr<UTextBlock> DetailRate;
	UPROPERTY() TObjectPtr<UTextBlock> DetailRange;
	UPROPERTY() TObjectPtr<UHorizontalBoxSlot> RateFill;
	UPROPERTY() TObjectPtr<UHorizontalBoxSlot> RateEmpty;
	UPROPERTY() TObjectPtr<UHorizontalBoxSlot> RangeFill;
	UPROPERTY() TObjectPtr<UHorizontalBoxSlot> RangeEmpty;
	UPROPERTY() TObjectPtr<UTextBlock> LoadoutNote;
	int32 SelectedSlot = 0;
};
