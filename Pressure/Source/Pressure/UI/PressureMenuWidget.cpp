// PRESSURE - the pause menu.

#include "UI/PressureMenuWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WidgetSwitcherSlot.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Containers/Ticker.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Combat/PressureComboComponent.h"
#include "PressureCharacter.h"
#include "PressureGameUserSettings.h"
#include "PressurePlayerController.h"
#include "UI/PressureCrosshairPreview.h"
#include "UI/PressureFont.h"
#include "UI/PressureLoadoutCell.h"
#include "UI/PressureMenuStyle.h"
#include "UI/PressureMapPicker.h"
#include "UI/PressureSettingRow.h"
#include "UI/PressureWeaponCard.h"
#include "Weapons/PressureArsenalComponent.h"

#define LOCTEXT_NAMESPACE "PressureMenu"

using namespace PressureMenuStyle;

namespace
{
	TAutoConsoleVariable<int32> CVarMenuStartTab(TEXT("pressure.MenuStartTab"), 0,
		TEXT("Testing aid: opens the pause menu straight on a page. 1-5 an OPTIONS sub-tab (1 Gameplay ... 5 Audio), 6 LOADOUT, 7 MULTIPLAYER, 8 MAPS. 0 = SYSTEM."));

	/** A solid strip (rules, underlines, bars). */
	UWidget* MakeStrip(UWidgetTree* Tree, const FLinearColor& Color, float Width, float Height)
	{
		USizeBox* Size = Tree->ConstructWidget<USizeBox>();
		if (Width > 0.f) { Size->SetWidthOverride(Width); }
		if (Height > 0.f) { Size->SetHeightOverride(Height); }
		UBorder* Fill = Tree->ConstructWidget<UBorder>();
		Fill->SetBrush(Box(Color));
		Size->AddChild(Fill);
		return Size;
	}

	/** Spaced-out capitals, the menu's label voice. */
	UTextBlock* Spaced(UWidgetTree* Tree, const FText& Text, float Size, const FLinearColor& Color, int32 Spacing)
	{
		UTextBlock* Block = UPressureSettingRow::MakeText(Tree, Text, 0, Color);
		FSlateFontInfo Font = PressureFont(Size);
		Font.LetterSpacing = Spacing;
		Block->SetFont(Font);
		return Block;
	}

	const FVector2D SlotCellSize(232.f, 150.f);
	const FVector2D ArsenalCellSize(186.f, 134.f);
	const FVector2D SummaryCellSize(220.f, 128.f);
	const FVector2D DetailPictureSize(512.f, 288.f);

#if !UE_BUILD_SHIPPING
	/** "pressure.MenuCapture [folder]": waits for the local player, opens the menu, and hands over to CaptureForReview. */
	void MenuCaptureCommand(const TArray<FString>& Args, UWorld* World)
	{
		const FString Folder = Args.Num() > 0 ? Args[0] : FPaths::ProjectSavedDir() / TEXT("MenuCapture");
		TWeakObjectPtr<UWorld> WeakWorld(World);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakWorld, Folder, Tries = 0](float) mutable
		{
			UWorld* W = WeakWorld.Get();
			APressurePlayerController* PC = W ? Cast<APressurePlayerController>(W->GetFirstPlayerController()) : nullptr;
			if (!PC || !PC->GetPawn())
			{
				return ++Tries < 60; // up to 30 s for the map and the pawn
			}
			TArray<UUserWidget*> Open;
			UWidgetBlueprintLibrary::GetAllWidgetsOfClass(W, Open, UPressureMenuWidget::StaticClass(), true);
			if (Open.IsEmpty())
			{
				PC->ToggleMenu();
				UWidgetBlueprintLibrary::GetAllWidgetsOfClass(W, Open, UPressureMenuWidget::StaticClass(), true);
			}
			if (UPressureMenuWidget* Menu = Open.IsEmpty() ? nullptr : Cast<UPressureMenuWidget>(Open[0]))
			{
				Menu->CaptureForReview(Folder);
			}
			return false;
		}), 0.5f);
	}
	FAutoConsoleCommandWithWorldAndArgs MenuCaptureCmd(TEXT("pressure.MenuCapture"),
		TEXT("Testing aid: opens the pause menu and saves a screenshot (with the UI) of each tab into [folder] (default Saved/MenuCapture)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&MenuCaptureCommand));
#endif
}

void UPressureMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);
	Build();
}

// ---------------------------------------------------------------- frame

void UPressureMenuWidget::Build()
{
	UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>();
	WidgetTree->RootWidget = Root;

	// The game stays faintly visible, blurred, behind a dark wash.
	UBackgroundBlur* Blur = WidgetTree->ConstructWidget<UBackgroundBlur>();
	Blur->SetBlurStrength(8.f);
	UOverlaySlot* BlurSlot = Root->AddChildToOverlay(Blur);
	BlurSlot->SetHorizontalAlignment(HAlign_Fill);
	BlurSlot->SetVerticalAlignment(VAlign_Fill);
	UBorder* Dim = WidgetTree->ConstructWidget<UBorder>();
	Dim->SetBrush(Box(Backdrop));
	UOverlaySlot* DimSlot = Root->AddChildToOverlay(Dim);
	DimSlot->SetHorizontalAlignment(HAlign_Fill);
	DimSlot->SetVerticalAlignment(VAlign_Fill);

	UVerticalBox* Main = WidgetTree->ConstructWidget<UVerticalBox>();
	UOverlaySlot* MainSlot = Root->AddChildToOverlay(Main);
	MainSlot->SetHorizontalAlignment(HAlign_Fill);
	MainSlot->SetVerticalAlignment(VAlign_Fill);
	MainSlot->SetPadding(FMargin(72.f, 30.f, 72.f, 24.f));

	Main->AddChildToVerticalBox(BuildHeader());
	Main->AddChildToVerticalBox(MakeStrip(WidgetTree, Edge, 0.f, 1.f))->SetPadding(FMargin(0.f, 0.f, 0.f, 26.f));

	TopSwitcher = WidgetTree->ConstructWidget<UWidgetSwitcher>();
	UVerticalBoxSlot* PagesSlot = Main->AddChildToVerticalBox(TopSwitcher);
	PagesSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	// Same order as ETopTab.
	TopSwitcher->AddChild(BuildSystemPage());
	TopSwitcher->AddChild(BuildLoadoutPage());
	TopSwitcher->AddChild(BuildOptionsPage());
	TopSwitcher->AddChild(BuildMultiplayerPage());
	MapPicker = CreateWidget<UPressureMapPicker>(this, UPressureMapPicker::StaticClass());
	TopSwitcher->AddChild(MapPicker);
	for (UWidget* Page : TopSwitcher->GetAllChildren())
	{
		if (UWidgetSwitcherSlot* PageSlot = Cast<UWidgetSwitcherSlot>(Page->Slot))
		{
			PageSlot->SetHorizontalAlignment(HAlign_Center);
			PageSlot->SetVerticalAlignment(VAlign_Fill);
		}
	}

	Main->AddChildToVerticalBox(MakeStrip(WidgetTree, Edge, 0.f, 1.f))->SetPadding(FMargin(0.f, 18.f, 0.f, 0.f));
	Main->AddChildToVerticalBox(BuildFooter())->SetPadding(FMargin(0.f, 12.f, 0.f, 0.f));

	// "Are you sure?" for Reset to defaults, over everything (Quinn 2026-12-13): Yes or No.
	UBorder* Confirm = WidgetTree->ConstructWidget<UBorder>();
	Confirm->SetBrush(Box(FLinearColor(0.f, 0.f, 0.f, 0.6f)));
	UBorder* Card = WidgetTree->ConstructWidget<UBorder>();
	Card->SetBrush(Box(Panel, Accent, 1.f));
	Card->SetPadding(FMargin(48.f, 30.f));
	UVerticalBox* Stack = WidgetTree->ConstructWidget<UVerticalBox>();
	UTextBlock* Ask = UPressureSettingRow::MakeText(WidgetTree, LOCTEXT("ResetAsk", "ARE YOU SURE?"), 34, TextMain);
	Stack->AddChildToVerticalBox(Ask)->SetHorizontalAlignment(HAlign_Center);
	UTextBlock* Sub = UPressureSettingRow::MakeText(WidgetTree, LOCTEXT("ResetSub", "Every setting goes back to its default."), 16, TextDim);
	UVerticalBoxSlot* SubSlot = Stack->AddChildToVerticalBox(Sub);
	SubSlot->SetHorizontalAlignment(HAlign_Center);
	SubSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 18.f));
	UHorizontalBox* Choices = WidgetTree->ConstructWidget<UHorizontalBox>();
	MakeButton(LOCTEXT("ResetYes", "YES"), Choices)->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnResetYes);
	Choices->AddChildToHorizontalBox(WidgetTree->ConstructWidget<USpacer>())->SetPadding(FMargin(6.f, 0.f));
	MakeButton(LOCTEXT("ResetNo", "NO"), Choices)->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnResetNo);
	Stack->AddChildToVerticalBox(Choices)->SetHorizontalAlignment(HAlign_Center);
	Card->SetContent(Stack);
	UOverlay* Center = WidgetTree->ConstructWidget<UOverlay>();
	UOverlaySlot* CardSlot = Center->AddChildToOverlay(Card);
	CardSlot->SetHorizontalAlignment(HAlign_Center);
	CardSlot->SetVerticalAlignment(VAlign_Center);
	Confirm->SetContent(Center);
	Confirm->SetVisibility(ESlateVisibility::Collapsed);
	UOverlaySlot* ConfirmSlot = Root->AddChildToOverlay(Confirm);
	ConfirmSlot->SetHorizontalAlignment(HAlign_Fill);
	ConfirmSlot->SetVerticalAlignment(VAlign_Fill);
	ResetConfirm = Confirm;

	SelectTopTab(TabSystem);
}

UWidget* UPressureMenuWidget::MakeKeyGlyph(const FText& Key)
{
	UBorder* Glyph = WidgetTree->ConstructWidget<UBorder>();
	Glyph->SetBrush(Box(FLinearColor(1.f, 1.f, 1.f, 0.05f), EdgeBright, 1.f));
	Glyph->SetPadding(FMargin(8.f, 2.f));
	Glyph->SetHorizontalAlignment(HAlign_Center);
	Glyph->SetContent(UPressureSettingRow::MakeText(WidgetTree, Key, 14, TextMain));
	return Glyph;
}

UWidget* UPressureMenuWidget::MakeSectionLabel(const FText& Text)
{
	UHorizontalBox* Label = WidgetTree->ConstructWidget<UHorizontalBox>();
	UHorizontalBoxSlot* MarkSlot = Label->AddChildToHorizontalBox(MakeStrip(WidgetTree, Accent, 4.f, 14.f));
	MarkSlot->SetVerticalAlignment(VAlign_Center);
	MarkSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
	Label->AddChildToHorizontalBox(Spaced(WidgetTree, Text, 15.f, TextDim, 260))->SetVerticalAlignment(VAlign_Center);
	return Label;
}

UWidget* UPressureMenuWidget::BuildHeader()
{
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>();

	UHorizontalBoxSlot* BrandSlot = Header->AddChildToHorizontalBox(Spaced(WidgetTree, LOCTEXT("Brand", "PRESSURE"), 22.f, TextDim, 700));
	BrandSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	BrandSlot->SetVerticalAlignment(VAlign_Center);

	// Q [tabs] E, like a pair of shoulder buttons.
	Header->AddChildToHorizontalBox(MakeKeyGlyph(LOCTEXT("PrevTabKey", "Q")))->SetVerticalAlignment(VAlign_Center);
	const FText Names[TabCount] = { LOCTEXT("TopSystem", "SYSTEM"), LOCTEXT("TopLoadout", "LOADOUT"),
		LOCTEXT("TopOptions", "OPTIONS"), LOCTEXT("TopMultiplayer", "MULTIPLAYER"), LOCTEXT("TopMaps", "MAPS") };
	for (int32 i = 0; i < TabCount; ++i)
	{
		UButton* Tab = WidgetTree->ConstructWidget<UButton>();
		Tab->SetStyle(TabButton());
		UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>();
		UTextBlock* Label = Spaced(WidgetTree, Names[i], 21.f, TextDim, 320);
		Content->AddChildToVerticalBox(Label)->SetHorizontalAlignment(HAlign_Center);
		UWidget* Mark = MakeStrip(WidgetTree, Accent, 0.f, 3.f);
		Content->AddChildToVerticalBox(Mark)->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
		if (UButtonSlot* ContentSlot = Cast<UButtonSlot>(Tab->AddChild(Content)))
		{
			ContentSlot->SetPadding(FMargin(17.f, 10.f, 17.f, 0.f));
		}
		Header->AddChildToHorizontalBox(Tab)->SetPadding(FMargin(i == 0 ? 14.f : 2.f, 0.f, i == TabCount - 1 ? 14.f : 2.f, 0.f));
		TopTabLabels.Add(Label);
		TopTabMarks.Add(Mark);
		switch (i)
		{
		case TabSystem:  Tab->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnTopTab0); break;
		case TabLoadout: Tab->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnTopTab1); break;
		case TabOptions: Tab->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnTopTab2); break;
		case TabMultiplayer: Tab->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnTopTab3); break;
		case TabMaps:    Tab->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnMapsClicked); break;
		}
	}
	Header->AddChildToHorizontalBox(MakeKeyGlyph(LOCTEXT("NextTabKey", "E")))->SetVerticalAlignment(VAlign_Center);

	// Online the match goes on behind the menu: say so.
	const bool bAlone = !GetOwningPlayer() || GetOwningPlayer()->GetNetMode() == NM_Standalone;
	UTextBlock* State = Spaced(WidgetTree, bAlone ? LOCTEXT("StatePaused", "PAUSED") : LOCTEXT("StateLive", "ONLINE - THE MATCH GOES ON"),
		15.f, bAlone ? TextDim : Accent, 260);
	UHorizontalBoxSlot* StateSlot = Header->AddChildToHorizontalBox(State);
	StateSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	StateSlot->SetHorizontalAlignment(HAlign_Right);
	StateSlot->SetVerticalAlignment(VAlign_Center);
	return Header;
}

UWidget* UPressureMenuWidget::BuildFooter()
{
	UHorizontalBox* Footer = WidgetTree->ConstructWidget<UHorizontalBox>();
	Footer->AddChildToHorizontalBox(WidgetTree->ConstructWidget<USpacer>())->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	auto Hint = [&](std::initializer_list<FText> Keys, const FText& What)
	{
		for (const FText& Key : Keys)
		{
			Footer->AddChildToHorizontalBox(MakeKeyGlyph(Key))->SetPadding(FMargin(0.f, 0.f, 4.f, 0.f));
		}
		UHorizontalBoxSlot* WhatSlot = Footer->AddChildToHorizontalBox(Spaced(WidgetTree, What, 14.f, TextDim, 200));
		WhatSlot->SetVerticalAlignment(VAlign_Center);
		WhatSlot->SetPadding(FMargin(6.f, 0.f, 30.f, 0.f));
	};
	Hint({ LOCTEXT("HintQ", "Q"), LOCTEXT("HintE", "E") }, LOCTEXT("HintSwitch", "SWITCH TAB"));
	Hint({ LOCTEXT("HintClick", "CLICK") }, LOCTEXT("HintSelect", "SELECT"));
	Hint({ LOCTEXT("HintEsc", "ESC") }, LOCTEXT("HintBack", "BACK / RESUME"));
	return Footer;
}

void UPressureMenuWidget::SelectTopTab(int32 Index)
{
	Index = (Index % TabCount + TabCount) % TabCount;
	if (TopSwitcher->GetActiveWidgetIndex() == TabOptions && Index != TabOptions)
	{
		if (UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get())
		{
			Settings->SaveSettings(); // leaving OPTIONS saves, as BACK used to
		}
	}
	TopSwitcher->SetActiveWidgetIndex(Index);
	if (Index == TabMaps) { MapPicker->ShowMaps(); }
	for (int32 i = 0; i < TopTabLabels.Num(); ++i)
	{
		TopTabLabels[i]->SetColorAndOpacity(FSlateColor(i == Index ? TextMain : TextDim));
		TopTabMarks[i]->SetVisibility(i == Index ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (Index == TabOptions)
	{
		RefreshRows();
		SelectTab(TabSwitcher->GetActiveWidgetIndex());
	}
	if (Index == TabSystem || Index == TabLoadout)
	{
		RefreshLoadout();
	}
}

// ---------------------------------------------------------------- SYSTEM

UButton* UPressureMenuWidget::AddCommand(UVerticalBox* List, const FText& Label, bool bDanger)
{
	UButton* Button = WidgetTree->ConstructWidget<UButton>();
	Button->SetStyle(ListButton());
	UTextBlock* Text = Spaced(WidgetTree, Label, 26.f, bDanger ? Danger : TextMain, 240);
	if (UButtonSlot* TextSlot = Cast<UButtonSlot>(Button->AddChild(Text)))
	{
		TextSlot->SetPadding(FMargin(22.f, 9.f));
		TextSlot->SetHorizontalAlignment(HAlign_Left);
	}
	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(460.f);
	Size->AddChild(Button);
	List->AddChildToVerticalBox(Size)->SetPadding(FMargin(0.f, 3.f));
	return Button;
}

UWidget* UPressureMenuWidget::BuildSystemPage()
{
	UHorizontalBox* Page = WidgetTree->ConstructWidget<UHorizontalBox>();

	UVerticalBox* Left = WidgetTree->ConstructWidget<UVerticalBox>();
	Page->AddChildToHorizontalBox(Left)->SetPadding(FMargin(0.f, 40.f, 120.f, 0.f));
	Left->AddChildToVerticalBox(UPressureSettingRow::MakeText(WidgetTree, LOCTEXT("PausedTitle", "PAUSED"), 64, TextMain));
	Left->AddChildToVerticalBox(MakeStrip(WidgetTree, Accent, 120.f, 3.f))->SetPadding(FMargin(0.f, 6.f, 0.f, 34.f));

	UButton* Button = AddCommand(Left, LOCTEXT("Resume", "RESUME"));
	Button->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnResumeClicked);
	Button = AddCommand(Left, LOCTEXT("CmdMaps", "MAPS"));
	Button->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnMapsClicked);
	Button = AddCommand(Left, LOCTEXT("CmdLoadout", "LOADOUT"));
	Button->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnLoadoutClicked);
	Button = AddCommand(Left, LOCTEXT("CmdOptions", "OPTIONS"));
	Button->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnSettingsClicked);
	Button = AddCommand(Left, LOCTEXT("CmdMultiplayer", "MULTIPLAYER"));
	Button->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnMultiplayerClicked);
	Left->AddChildToVerticalBox(MakeStrip(WidgetTree, Edge, 460.f, 1.f))->SetPadding(FMargin(0.f, 12.f));
	if (APressurePlayerController* PC = Cast<APressurePlayerController>(GetOwningPlayer()); PC && !PC->IsOnShipHub())
	{
		const FText Label = PC->GetNetMode() == NM_ListenServer
			? LOCTEXT("PartyHub", "RETURN PARTY TO HUB") : LOCTEXT("Hub", "RETURN TO HUB");
		Button = AddCommand(Left, Label);
		Button->OnClicked.AddDynamic(PC, &APressurePlayerController::ReturnToShip);
	}
	Button = AddCommand(Left, LOCTEXT("QuitGame", "QUIT GAME"), true);
	Button->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnQuitClicked);

	// What you are carrying, at a glance: click one to change it.
	UVerticalBox* Right = WidgetTree->ConstructWidget<UVerticalBox>();
	Page->AddChildToHorizontalBox(Right)->SetPadding(FMargin(0.f, 52.f, 0.f, 0.f));
	Right->AddChildToVerticalBox(MakeSectionLabel(LOCTEXT("SummaryHeader", "EQUIPPED")))->SetPadding(FMargin(0.f, 0.f, 0.f, 14.f));
	UHorizontalBox* SummaryRows[3] = { WidgetTree->ConstructWidget<UHorizontalBox>(), WidgetTree->ConstructWidget<UHorizontalBox>(), WidgetTree->ConstructWidget<UHorizontalBox>() };
	for (int32 i = 0; i < FPressureLoadoutRules::LoadoutSize; ++i)
	{
		UPressureLoadoutCell* Cell = MakeCell(SummaryCellSize, true);
		Cell->SetCorner(FText::AsNumber(i + 1));
		Cell->OnClick = [this, i]() { SelectTopTab(TabLoadout); SelectSlot(i); };
		SummaryRows[i / 3]->AddChildToHorizontalBox(Cell)->SetPadding(FMargin(0.f, 0.f, 10.f, 10.f));
		SummaryCells.Add(Cell);
	}
	Right->AddChildToVerticalBox(SummaryRows[0]);
	Right->AddChildToVerticalBox(SummaryRows[1]);
	Right->AddChildToVerticalBox(SummaryRows[2]);
	UTextBlock* SummaryHint = UPressureSettingRow::MakeText(WidgetTree, LOCTEXT("SummaryHint", "Click a weapon to change it."), 14, TextDim);
	Right->AddChildToVerticalBox(SummaryHint)->SetPadding(FMargin(0.f, 4.f, 0.f, 0.f));
	return Page;
}

// ---------------------------------------------------------------- LOADOUT

UPressureLoadoutCell* UPressureMenuWidget::MakeCell(const FVector2D& Size, bool bInteractive)
{
	UPressureLoadoutCell* Cell = CreateWidget<UPressureLoadoutCell>(this, UPressureLoadoutCell::StaticClass());
	Cell->Init(Size, bInteractive);
	return Cell;
}

UWidget* UPressureMenuWidget::BuildLoadoutPage()
{
	UHorizontalBox* Page = WidgetTree->ConstructWidget<UHorizontalBox>();
	UVerticalBox* Left = WidgetTree->ConstructWidget<UVerticalBox>();
	Page->AddChildToHorizontalBox(Left)->SetPadding(FMargin(0.f, 0.f, 40.f, 0.f));

	// All seven slots are yours to choose: 1-4 light, 5 and 6 intermediate, 7 heavy (2026-12-21).
	auto AddSlotRow = [this, Left](const FText& Header, int32 First, int32 End, float Top)
	{
		Left->AddChildToVerticalBox(MakeSectionLabel(Header))->SetPadding(FMargin(0.f, Top, 0.f, 12.f));
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		Left->AddChildToVerticalBox(Row);
		for (int32 i = First; i < End; ++i)
		{
			UPressureLoadoutCell* Cell = MakeCell(SlotCellSize, true);
			Cell->SetCorner(FText::AsNumber(i + 1));
			Cell->OnClick = [this, i]() { SelectSlot(i); };
			Cell->OnHover = [this, Cell]() { ShowDetails(Cell->GetWeapon()); };
			Cell->OnUnhover = [this]() { ShowDetails(EPressureWeapon::Count); };
			Row->AddChildToHorizontalBox(Cell)->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
			SlotCells.Add(Cell);
		}
	};
	AddSlotRow(LOCTEXT("SlotsHeader", "EQUIPPED  /  SLOTS 1-4"), 0, FPressureLoadoutRules::LightSlots, 0.f);
	AddSlotRow(LOCTEXT("ExtraHeader", "SLOTS 5-6 INTERMEDIATE  /  SLOT 7 HEAVY"), FPressureLoadoutRules::LightSlots, FPressureLoadoutRules::LoadoutSize, 22.f);

	// Every light weapon: click one to put it in the picked slot.
	UHorizontalBox* ArsenalLabel = WidgetTree->ConstructWidget<UHorizontalBox>();
	ArsenalLabel->AddChildToHorizontalBox(MakeSectionLabel(LOCTEXT("ArsenalHeader", "ARSENAL")))->SetVerticalAlignment(VAlign_Center);
	ArsenalHint = UPressureSettingRow::MakeText(WidgetTree, FText::GetEmpty(), 14, Accent);
	UHorizontalBoxSlot* HintSlot = ArsenalLabel->AddChildToHorizontalBox(ArsenalHint);
	HintSlot->SetVerticalAlignment(VAlign_Center);
	HintSlot->SetPadding(FMargin(24.f, 0.f, 0.f, 0.f));
	Left->AddChildToVerticalBox(ArsenalLabel)->SetPadding(FMargin(0.f, 22.f, 0.f, 12.f));

	// One grid for each class of slot; RefreshLoadout shows the one the picked slot takes.
	constexpr int32 Columns = 5; // 13 light weapons fit in three rows under the two rows of slots
	for (const int32 PoolSlot : { 0, FPressureLoadoutRules::LightSlots, FPressureLoadoutRules::LoadoutSize - 1 })
	{
		UVerticalBox* Grid = WidgetTree->ConstructWidget<UVerticalBox>();
		Left->AddChildToVerticalBox(Grid);
		ArsenalGrids.Add(Grid);
		const TArrayView<const EPressureWeapon> Pool = FPressureLoadoutRules::Choices(PoolSlot);
		UHorizontalBox* GridRow = nullptr;
		for (int32 i = 0; i < Pool.Num(); ++i)
		{
			if (i % Columns == 0)
			{
				GridRow = WidgetTree->ConstructWidget<UHorizontalBox>();
				Grid->AddChildToVerticalBox(GridRow)->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
			}
			const EPressureWeapon W = Pool[i];
			UPressureLoadoutCell* Cell = MakeCell(ArsenalCellSize, true);
			Cell->SetWeapon(W);
			Cell->OnClick = [this, W]() { EquipInSelectedSlot(W); };
			Cell->OnHover = [this, W]() { ShowDetails(W); };
			Cell->OnUnhover = [this]() { ShowDetails(EPressureWeapon::Count); };
			GridRow->AddChildToHorizontalBox(Cell)->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
			ArsenalCells.Add(Cell);
		}
	}

	Page->AddChildToHorizontalBox(BuildDetailsPanel());
	return Page;
}

UTextBlock* UPressureMenuWidget::AddStatRow(UVerticalBox* Parent, const FText& Label, TObjectPtr<UHorizontalBoxSlot>& OutFill, TObjectPtr<UHorizontalBoxSlot>& OutEmpty)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	USizeBox* LabelBox = WidgetTree->ConstructWidget<USizeBox>();
	LabelBox->SetWidthOverride(92.f);
	LabelBox->AddChild(Spaced(WidgetTree, Label, 14.f, TextDim, 200));
	Row->AddChildToHorizontalBox(LabelBox)->SetVerticalAlignment(VAlign_Center);

	USizeBox* BarBox = WidgetTree->ConstructWidget<USizeBox>();
	BarBox->SetWidthOverride(280.f);
	BarBox->SetHeightOverride(8.f);
	UHorizontalBox* Bar = WidgetTree->ConstructWidget<UHorizontalBox>();
	BarBox->AddChild(Bar);
	UBorder* Fill = WidgetTree->ConstructWidget<UBorder>();
	Fill->SetBrush(Box(Accent));
	OutFill = Bar->AddChildToHorizontalBox(Fill);
	UBorder* Empty = WidgetTree->ConstructWidget<UBorder>();
	Empty->SetBrush(Box(FLinearColor(1.f, 1.f, 1.f, 0.1f)));
	OutEmpty = Bar->AddChildToHorizontalBox(Empty);
	Row->AddChildToHorizontalBox(BarBox)->SetVerticalAlignment(VAlign_Center);

	UTextBlock* Value = UPressureSettingRow::MakeText(WidgetTree, FText::GetEmpty(), 15, TextMain);
	UHorizontalBoxSlot* ValueSlot = Row->AddChildToHorizontalBox(Value);
	ValueSlot->SetVerticalAlignment(VAlign_Center);
	ValueSlot->SetPadding(FMargin(16.f, 0.f, 0.f, 0.f));
	Parent->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 5.f));
	return Value;
}

UWidget* UPressureMenuWidget::BuildDetailsPanel()
{
	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(DetailPictureSize.X + 56.f);
	UBorder* Frame = WidgetTree->ConstructWidget<UBorder>();
	Frame->SetBrush(Box(Panel, Edge, 1.f));
	Frame->SetPadding(FMargin(28.f, 22.f));
	Size->AddChild(Frame);
	UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>();
	Frame->SetContent(Col);

	Col->AddChildToVerticalBox(MakeSectionLabel(LOCTEXT("ExamineHeader", "EXAMINE")));

	// The picture on a faint floor, like an item turned over in the hand.
	UOverlay* Stage = WidgetTree->ConstructWidget<UOverlay>();
	UBorder* Floor = WidgetTree->ConstructWidget<UBorder>();
	Floor->SetBrush(Box(FLinearColor(1.f, 1.f, 1.f, 0.025f)));
	UOverlaySlot* FloorSlot = Stage->AddChildToOverlay(Floor);
	FloorSlot->SetHorizontalAlignment(HAlign_Fill);
	FloorSlot->SetVerticalAlignment(VAlign_Fill);
	DetailPicture = WidgetTree->ConstructWidget<UImage>();
	DetailPicture->SetDesiredSizeOverride(DetailPictureSize);
	Stage->AddChildToOverlay(DetailPicture)->SetHorizontalAlignment(HAlign_Center);
	Col->AddChildToVerticalBox(Stage)->SetPadding(FMargin(0.f, 14.f, 0.f, 16.f));

	DetailName = UPressureSettingRow::MakeText(WidgetTree, FText::GetEmpty(), 34, TextMain);
	Col->AddChildToVerticalBox(DetailName);
	DetailType = Spaced(WidgetTree, FText::GetEmpty(), 15.f, Accent, 220);
	Col->AddChildToVerticalBox(DetailType)->SetPadding(FMargin(0.f, 4.f, 0.f, 12.f));
	Col->AddChildToVerticalBox(MakeStrip(WidgetTree, Edge, 0.f, 1.f))->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));

	DetailRate = AddStatRow(Col, LOCTEXT("StatRate", "RATE"), RateFill, RateEmpty);
	DetailRange = AddStatRow(Col, LOCTEXT("StatRange", "RANGE"), RangeFill, RangeEmpty);
	Col->AddChildToVerticalBox(MakeStrip(WidgetTree, Edge, 0.f, 1.f))->SetPadding(FMargin(0.f, 10.f, 0.f, 12.f));

	DetailBlurb = UPressureSettingRow::MakeText(WidgetTree, FText::GetEmpty(), 16, FLinearColor(0.62f, 0.62f, 0.6f));
	DetailBlurb->SetAutoWrapText(true);
	DetailBlurb->SetLineHeightPercentage(1.15f);
	Col->AddChildToVerticalBox(DetailBlurb);

	Col->AddChildToVerticalBox(WidgetTree->ConstructWidget<USpacer>())->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	DetailStatus = Spaced(WidgetTree, FText::GetEmpty(), 15.f, TextDim, 220);
	Col->AddChildToVerticalBox(DetailStatus)->SetPadding(FMargin(0.f, 16.f, 0.f, 4.f));
	LoadoutNote = UPressureSettingRow::MakeText(WidgetTree, FText::GetEmpty(), 14, TextDim);
	Col->AddChildToVerticalBox(LoadoutNote);
	return Size;
}

void UPressureMenuWidget::ReadLoadout(EPressureWeapon (&Out)[FPressureLoadoutRules::LoadoutSize]) const
{
	FPressureLoadoutRules::DefaultLoadout(Out);
	if (const UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get())
	{
		Settings->GetLoadout(Out);
	}
}

void UPressureMenuWidget::RefreshLoadout()
{
	EPressureWeapon Loadout[FPressureLoadoutRules::LoadoutSize];
	ReadLoadout(Loadout);
	for (int32 i = 0; i < SlotCells.Num(); ++i)
	{
		SlotCells[i]->SetWeapon(Loadout[i]);
		SlotCells[i]->SetSelected(i == SelectedSlot);
		SlotCells[i]->SetTag(i == SelectedSlot ? LOCTEXT("SlotPicked", "CHANGING") : FText::GetEmpty());
	}
	for (int32 i = 0; i < SummaryCells.Num(); ++i)
	{
		SummaryCells[i]->SetWeapon(Loadout[i]);
	}
	for (UPressureLoadoutCell* Cell : ArsenalCells)
	{
		int32 Held = INDEX_NONE;
		for (int32 i = 0; i < FPressureLoadoutRules::LoadoutSize; ++i) { if (Loadout[i] == Cell->GetWeapon()) { Held = i; } }
		Cell->SetSelected(Held == SelectedSlot);
		Cell->SetTag(Held == INDEX_NONE ? FText::GetEmpty() : FText::Format(LOCTEXT("InSlot", "SLOT {0}"), Held + 1));
	}
	if (ArsenalHint)
	{
		ArsenalHint->SetText(FText::Format(LOCTEXT("ArsenalHint", "CHOOSE A WEAPON FOR SLOT {0}"), SelectedSlot + 1));
	}

	const TArrayView<const EPressureWeapon> Pool = FPressureLoadoutRules::Choices(SelectedSlot);
	for (int32 i = 0; i < ArsenalGrids.Num(); ++i)
	{
		const int32 PoolSlot = i == 0 ? 0 : i == 1 ? FPressureLoadoutRules::LightSlots : FPressureLoadoutRules::LoadoutSize - 1;
		ArsenalGrids[i]->SetVisibility(Pool.GetData() == FPressureLoadoutRules::Choices(PoolSlot).GetData()
			? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}

	// Server truth: the replicated slots say whether the pick is on yet.
	const APressureCharacter* Pawn = Cast<APressureCharacter>(GetOwningPlayerPawn());
	if (Pawn && Pawn->GetArsenal())
	{
		EPressureWeapon Slots[FPressureArsenalRules::NumSlots];
		Pawn->GetArsenal()->GetSlots(Slots);
		// A rack or map weapon also differs from the pick; only a combo makes a pick wait.
		const UPressureComboComponent* Combo = Pawn->GetCombo();
		SetLoadoutNote(FPressureLoadoutRules::IsEquipped(Loadout, Slots) || !Combo || FPressureLoadoutRules::CanApplyNow(Combo->Get().Rank));
	}
	ShowDetails(EPressureWeapon::Count);
}

void UPressureMenuWidget::SelectSlot(int32 SlotIndex)
{
	SelectedSlot = FMath::Clamp(SlotIndex, 0, FPressureLoadoutRules::LoadoutSize - 1);
	RefreshLoadout();
}

void UPressureMenuWidget::EquipInSelectedSlot(EPressureWeapon W)
{
	UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	if (!Settings)
	{
		return;
	}
	EPressureWeapon Loadout[FPressureLoadoutRules::LoadoutSize];
	Settings->GetLoadout(Loadout);
	if (!FPressureLoadoutRules::Assign(Loadout, SelectedSlot, W))
	{
		return;
	}
	Settings->SetLoadout(Loadout);
	RefreshLoadout();
	ShowDetails(W);

	// The new slots haven't replicated back yet, so this note predicts the server's rule.
	if (APressureCharacter* Pawn = Cast<APressureCharacter>(GetOwningPlayerPawn()))
	{
		Pawn->SendSavedLoadout();
		if (const UPressureComboComponent* Combo = Pawn->GetCombo())
		{
			SetLoadoutNote(FPressureLoadoutRules::CanApplyNow(Combo->Get().Rank));
		}
	}
}

void UPressureMenuWidget::ShowDetails(EPressureWeapon W)
{
	EPressureWeapon Loadout[FPressureLoadoutRules::LoadoutSize];
	ReadLoadout(Loadout);
	if (W == EPressureWeapon::Count)
	{
		W = Loadout[SelectedSlot];
	}
	if (!DetailName || W == EPressureWeapon::Count)
	{
		return;
	}
	if (UTexture2D* Texture = PressureWeaponCard::Icon(W))
	{
		FSlateBrush Brush;
		Brush.SetResourceObject(Texture);
		Brush.ImageSize = DetailPictureSize;
		DetailPicture->SetBrush(Brush);
		DetailPicture->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		DetailPicture->SetVisibility(ESlateVisibility::Hidden);
	}
	DetailName->SetText(FText::FromString(FPressureArsenalRules::Spec(W).Name));
	DetailType->SetText(PressureWeaponCard::TypeLine(W));
	DetailBlurb->SetText(PressureWeaponCard::Blurb(W));

	FNumberFormattingOptions OneDecimal;
	OneDecimal.MinimumFractionalDigits = 0;
	OneDecimal.MaximumFractionalDigits = 1;
	DetailRate->SetText(FText::Format(LOCTEXT("RateValue", "{0} / S"), FText::AsNumber(PressureWeaponCard::Rate(W), &OneDecimal)));
	DetailRange->SetText(FText::Format(LOCTEXT("RangeValue", "{0} M"), FText::AsNumber(PressureWeaponCard::RangeMetres(W), &OneDecimal)));
	auto Share = [](float Value)
	{
		FSlateChildSize Size(ESlateSizeRule::Fill);
		Size.Value = Value;
		return Size;
	};
	const float RateShare = PressureWeaponCard::RateBar(W), RangeShare = PressureWeaponCard::RangeBar(W);
	RateFill->SetSize(Share(RateShare));
	RateEmpty->SetSize(Share(1.f - RateShare));
	RangeFill->SetSize(Share(RangeShare));
	RangeEmpty->SetSize(Share(1.f - RangeShare));

	int32 Held = INDEX_NONE;
	for (int32 i = 0; i < FPressureLoadoutRules::LoadoutSize; ++i) { if (Loadout[i] == W) { Held = i; } }
	if (Held != INDEX_NONE)
	{
		DetailStatus->SetText(FText::Format(LOCTEXT("StatusHeld", "EQUIPPED IN SLOT {0}"), Held + 1));
		DetailStatus->SetColorAndOpacity(FSlateColor(Accent));
	}
	else if (FPressureLoadoutRules::Choices(SelectedSlot).Contains(W))
	{
		DetailStatus->SetText(FText::Format(LOCTEXT("StatusFree", "CLICK TO EQUIP IN SLOT {0}"), SelectedSlot + 1));
		DetailStatus->SetColorAndOpacity(FSlateColor(TextDim));
	}
	else
	{
		DetailStatus->SetText(LOCTEXT("StatusOtherSlot", "PICK A SLOT THAT TAKES IT"));
		DetailStatus->SetColorAndOpacity(FSlateColor(TextDim));
	}
}

void UPressureMenuWidget::SetLoadoutNote(bool bEquipped)
{
	if (LoadoutNote)
	{
		LoadoutNote->SetText(bEquipped ? LOCTEXT("LoadoutEquipped", "LOADOUT READY")
			: LOCTEXT("LoadoutWaiting", "CHANGES APPLY WHEN YOUR COMBO ENDS"));
		LoadoutNote->SetColorAndOpacity(FSlateColor(bEquipped ? TextDim : Accent));
	}
}

// ---------------------------------------------------------------- OPTIONS

UButton* UPressureMenuWidget::MakeButton(const FText& Label, UPanelWidget* Parent)
{
	UButton* Button = WidgetTree->ConstructWidget<UButton>();
	Button->SetStyle(PressureMenuStyle::Button());
	UTextBlock* Text = Spaced(WidgetTree, Label, 16.f, TextMain, 160);
	Text->SetJustification(ETextJustify::Center);
	if (UButtonSlot* TextSlot = Cast<UButtonSlot>(Button->AddChild(Text)))
	{
		TextSlot->SetPadding(FMargin(20.f, 6.f));
	}
	if (Parent)
	{
		Parent->AddChild(Button);
	}
	return Button;
}

UScrollBox* UPressureMenuWidget::AddTabPage()
{
	UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
	FScrollBarStyle Bar = Scroll->GetWidgetBarStyle();
	Bar.SetVerticalBackgroundImage(Box(FLinearColor(1.f, 1.f, 1.f, 0.04f)))
		.SetNormalThumbImage(Box(FLinearColor(1.f, 1.f, 1.f, 0.25f)))
		.SetHoveredThumbImage(Box(Accent))
		.SetDraggedThumbImage(Box(Accent));
	Scroll->SetWidgetBarStyle(Bar);
	TabSwitcher->AddChild(Scroll);
	return Scroll;
}

UPressureSettingRow* UPressureMenuWidget::AddRow(UPanelWidget* Parent)
{
	UPressureSettingRow* Row = CreateWidget<UPressureSettingRow>(this, UPressureSettingRow::StaticClass());
	Row->OnChanged = [this]() { OnSettingChanged(); };
	Parent->AddChild(Row);
	Rows.Add(Row);
	return Row;
}

void UPressureMenuWidget::AddSectionHeader(UPanelWidget* Parent, const FText& Text)
{
	if (UScrollBoxSlot* HeaderSlot = Cast<UScrollBoxSlot>(Parent->AddChild(MakeSectionLabel(Text))))
	{
		HeaderSlot->SetPadding(FMargin(0.f, 16.f, 0.f, 6.f));
	}
}

UWidget* UPressureMenuWidget::BuildOptionsPage()
{
	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(1100.f);
	UBorder* Frame = WidgetTree->ConstructWidget<UBorder>();
	Frame->SetBrush(Box(Panel, Edge, 1.f));
	Frame->SetPadding(FMargin(32.f, 22.f));
	Size->AddChild(Frame);
	UVerticalBox* Page = WidgetTree->ConstructWidget<UVerticalBox>();
	Frame->SetContent(Page);

	// Sub-tab bar.
	UHorizontalBox* Tabs = WidgetTree->ConstructWidget<UHorizontalBox>();
	Page->AddChildToVerticalBox(Tabs)->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
	const FText TabNames[] = { LOCTEXT("TabGameplay", "GAMEPLAY"), LOCTEXT("TabControls", "CONTROLS"),
		LOCTEXT("TabCrosshair", "CROSSHAIR"), LOCTEXT("TabVideo", "VIDEO"), LOCTEXT("TabAudio", "AUDIO") };
	for (const FText& Name : TabNames)
	{
		UButton* Tab = MakeButton(Name, nullptr);
		Tabs->AddChildToHorizontalBox(Tab)->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
		TabButtons.Add(Tab);
	}
	TabButtons[0]->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnTab0);
	TabButtons[1]->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnTab1);
	TabButtons[2]->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnTab2);
	TabButtons[3]->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnTab3);
	TabButtons[4]->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnTab4);

	TabSwitcher = WidgetTree->ConstructWidget<UWidgetSwitcher>();
	UVerticalBoxSlot* TabSlot = Page->AddChildToVerticalBox(TabSwitcher);
	TabSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	// ---- Gameplay
	{
		UScrollBox* P = AddTabPage();
		AddSectionHeader(P, LOCTEXT("View", "VIEW"));
		AddRow(P)->InitSlider(LOCTEXT("FOV", "Field of view (horizontal)"), TEXT("FieldOfView"), 60.f, 150.f, 1.f, 0);
		AddRow(P)->InitCheck(LOCTEXT("Tilt", "Camera tilt while wall running"), TEXT("bCameraTilt"));
		AddRow(P)->InitSlider(LOCTEXT("Shake", "Screen shake"), TEXT("ScreenShake"), 0.f, 1.f, 0.05f, 2);
		AddSectionHeader(P, LOCTEXT("Movement", "MOVEMENT"));
		AddRow(P)->InitCheck(LOCTEXT("HoldHop", "Hold jump to bunny hop"), TEXT("bHoldToBunnyHop"));
		AddRow(P)->InitCheck(LOCTEXT("ToggleGrapple", "Toggle grapple"), TEXT("bToggleGrapple"));
		AddRow(P)->InitCheck(LOCTEXT("ToggleSlide", "Toggle slide / crouch"), TEXT("bToggleSlide"));
		AddSectionHeader(P, LOCTEXT("HUD", "HUD"));
		AddRow(P)->InitCheck(LOCTEXT("Speedometer", "Show speedometer"), TEXT("bShowSpeedometer"));
		AddRow(P)->InitCheck(LOCTEXT("ShowFPS", "Show FPS counter"), TEXT("bShowFPS"));
		AddRow(P)->InitCheck(LOCTEXT("ReduceMotion", "Reduce motion and flashing"), TEXT("bReduceMotion"));
		AddRow(P)->InitCheck(LOCTEXT("Rumble", "Controller rumble"), TEXT("bRumble"));
	}

	// ---- Controls
	{
		UScrollBox* P = AddTabPage();
		AddSectionHeader(P, LOCTEXT("Look", "LOOK"));
		AddRow(P)->InitSlider(LOCTEXT("MouseSens", "Mouse sensitivity"), TEXT("MouseSensitivity"), 0.05f, 5.f, 0.05f, 2);
		AddRow(P)->InitSlider(LOCTEXT("PadSens", "Controller sensitivity"), TEXT("ControllerSensitivity"), 0.1f, 5.f, 0.05f, 2);
		AddRow(P)->InitCheck(LOCTEXT("InvertY", "Invert look up/down"), TEXT("bInvertLookY"));
		AddSectionHeader(P, LOCTEXT("Keys", "KEY BINDINGS  (click, then press a key)"));
		using S = UPressureGameUserSettings;
		AddRow(P)->InitKey(LOCTEXT("KeyFwd", "Move forward"), S::ActionMoveForward);
		AddRow(P)->InitKey(LOCTEXT("KeyBack", "Move backward"), S::ActionMoveBackward);
		AddRow(P)->InitKey(LOCTEXT("KeyLeft", "Move left"), S::ActionMoveLeft);
		AddRow(P)->InitKey(LOCTEXT("KeyRight", "Move right"), S::ActionMoveRight);
		AddRow(P)->InitKey(LOCTEXT("KeyJump", "Jump"), S::ActionJump);
		AddRow(P)->InitKey(LOCTEXT("KeySlide", "Slide / crouch"), S::ActionSlide);
		AddRow(P)->InitKey(LOCTEXT("KeyDash", "Dash"), S::ActionDash);
		AddRow(P)->InitKey(LOCTEXT("KeyAttack", "Attack"), S::ActionAttack);
		AddRow(P)->InitKey(LOCTEXT("KeyMelee", "Shoto / parry"), S::ActionMelee);
		AddRow(P)->InitKey(LOCTEXT("KeyAltFire", "Alt fire (cleaver transform, shotgun core)"), S::ActionAltFire);
		AddSectionHeader(P, LOCTEXT("Weapons", "WEAPONS"));
		AddRow(P)->InitKey(LOCTEXT("KeyWeapon1", "Loadout weapon (1)"), S::ActionWeapon1);
		AddRow(P)->InitKey(LOCTEXT("KeyWeapon2", "Loadout weapon (2)"), S::ActionWeapon2);
		AddRow(P)->InitKey(LOCTEXT("KeyWeapon3", "Loadout weapon (3)"), S::ActionWeapon3);
		AddRow(P)->InitKey(LOCTEXT("KeyWeapon4", "Loadout weapon (4)"), S::ActionWeapon4);
		AddRow(P)->InitKey(LOCTEXT("KeyWeapon5", "Earned weapon (5)"), S::ActionWeapon5);
		AddRow(P)->InitKey(LOCTEXT("KeyWeapon6", "Earned weapon (6)"), S::ActionWeapon6);
		AddRow(P)->InitKey(LOCTEXT("KeyWeapon7", "Found weapon (7)"), S::ActionWeapon7);
		AddRow(P)->InitKey(LOCTEXT("KeyWeaponNext", "Next weapon"), S::ActionWeaponNext);
		AddRow(P)->InitKey(LOCTEXT("KeyWeaponPrev", "Previous weapon"), S::ActionWeaponPrev);
		P->AddChild(UPressureSettingRow::MakeText(WidgetTree,
			LOCTEXT("PadNote", "Controller: A jump, B slide, X dash, LB grapple, RT attack, R3 shoto, D-pad right reload, D-pad down drop, Start menu (not rebindable yet)"), 13, TextDim));
	}

	// ---- Crosshair
	{
		UScrollBox* P = AddTabPage();
		// Live preview: the same shape the HUD draws, from the same settings.
		USizeBox* PreviewSize = WidgetTree->ConstructWidget<USizeBox>();
		PreviewSize->SetWidthOverride(200.f);
		PreviewSize->SetHeightOverride(140.f);
		PreviewSize->AddChild(WidgetTree->ConstructWidget<UPressureCrosshairPreview>());
		P->AddChild(PreviewSize);
		AddRow(P)->InitIntCombo(LOCTEXT("XStyle", "Style"), TEXT("CrosshairStyle"),
			{TEXT("Cross"), TEXT("Dot"), TEXT("Cross + dot"), TEXT("Circle"), TEXT("T-shape")});
		TArray<FString> ColorNames;
		for (const auto& Color : UPressureGameUserSettings::GetCrosshairColors())
		{
			ColorNames.Add(Color.Key);
		}
		AddRow(P)->InitIntCombo(LOCTEXT("XColor", "Color"), TEXT("CrosshairColorIndex"), ColorNames);
		AddRow(P)->InitSlider(LOCTEXT("XSize", "Length"), TEXT("CrosshairSize"), 2.f, 40.f, 1.f, 0);
		AddRow(P)->InitSlider(LOCTEXT("XThick", "Thickness"), TEXT("CrosshairThickness"), 1.f, 10.f, 1.f, 0);
		AddRow(P)->InitSlider(LOCTEXT("XGap", "Gap"), TEXT("CrosshairGap"), 0.f, 30.f, 1.f, 0);
		AddRow(P)->InitSlider(LOCTEXT("XOpacity", "Opacity"), TEXT("CrosshairOpacity"), 0.1f, 1.f, 0.05f, 2);
		AddRow(P)->InitCheck(LOCTEXT("XOutline", "Black outline"), TEXT("bCrosshairOutline"));
	}

	// ---- Video (applied with the "Apply" button)
	{
		UScrollBox* P = AddTabPage();
		UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();

		AddRow(P)->InitCustomCombo(LOCTEXT("WindowMode", "Window mode"),
			{TEXT("Fullscreen"), TEXT("Windowed fullscreen"), TEXT("Windowed")},
			[Settings]() { return static_cast<int32>(Settings->GetFullscreenMode()); },
			[Settings](int32 Index) { Settings->SetFullscreenMode(static_cast<EWindowMode::Type>(Index)); });

		TArray<FIntPoint> Resolutions;
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
		Resolutions.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X * A.Y > B.X * B.Y; });
		TArray<FIntPoint> Unique;
		TArray<FString> ResolutionNames;
		for (const FIntPoint& R : Resolutions)
		{
			if (!Unique.Contains(R))
			{
				Unique.Add(R);
				ResolutionNames.Add(FString::Printf(TEXT("%d x %d"), R.X, R.Y));
			}
		}
		AddRow(P)->InitCustomCombo(LOCTEXT("Resolution", "Resolution"), ResolutionNames,
			[Settings, Unique]() { return Unique.IndexOfByKey(Settings->GetScreenResolution()); },
			[Settings, Unique](int32 Index) { if (Unique.IsValidIndex(Index)) { Settings->SetScreenResolution(Unique[Index]); } });

		AddRow(P)->InitCustomCombo(LOCTEXT("Quality", "Graphics quality"),
			{TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic"), TEXT("Cinematic")},
			[Settings]() { const int32 Level = Settings->GetOverallScalabilityLevel(); return Level < 0 ? 2 : Level; },
			[Settings](int32 Index) { Settings->SetOverallScalabilityLevel(Index); });

		static const float FrameLimits[] = { 30.f, 60.f, 120.f, 144.f, 165.f, 240.f, 0.f };
		AddRow(P)->InitCustomCombo(LOCTEXT("FrameLimit", "Frame rate limit"),
			{TEXT("30"), TEXT("60"), TEXT("120"), TEXT("144"), TEXT("165"), TEXT("240"), TEXT("Unlimited")},
			[Settings]()
			{
				for (int32 i = 0; i < UE_ARRAY_COUNT(FrameLimits); ++i)
				{
					if (FMath::IsNearlyEqual(Settings->GetFrameRateLimit(), FrameLimits[i])) { return i; }
				}
				return static_cast<int32>(UE_ARRAY_COUNT(FrameLimits)) - 1;
			},
			[Settings](int32 Index) { Settings->SetFrameRateLimit(FrameLimits[Index]); });

		AddRow(P)->InitCheck(LOCTEXT("VSync", "VSync"), TEXT("bUseVSync"));
		P->AddChild(UPressureSettingRow::MakeText(WidgetTree,
			LOCTEXT("VideoNote", "Video changes take effect when you press Apply."), 13, TextDim));
	}

	// ---- Audio
	{
		UScrollBox* P = AddTabPage();
		AddRow(P)->InitSlider(LOCTEXT("Volume", "Master volume"), TEXT("MasterVolume"), 0.f, 1.f, 0.05f, 2);
	}

	// Bottom bar.
	Page->AddChildToVerticalBox(MakeStrip(WidgetTree, Edge, 0.f, 1.f))->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
	UHorizontalBox* Bottom = WidgetTree->ConstructWidget<UHorizontalBox>();
	Page->AddChildToVerticalBox(Bottom)->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
	MakeButton(LOCTEXT("Reset", "RESET TO DEFAULTS"), Bottom)->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnResetClicked);
	Bottom->AddChildToHorizontalBox(WidgetTree->ConstructWidget<USpacer>())->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	MakeButton(LOCTEXT("ApplyVideo", "APPLY"), Bottom)->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnApplyVideoClicked);
	return Size;
}

// ---------------------------------------------------------------- MULTIPLAYER

UWidget* UPressureMenuWidget::BuildMultiplayerPage()
{
	UVerticalBox* Page = WidgetTree->ConstructWidget<UVerticalBox>();
	Page->AddChildToVerticalBox(UPressureSettingRow::MakeText(WidgetTree, LOCTEXT("MultiplayerTitle", "MULTIPLAYER"), 48, TextMain))
		->SetPadding(FMargin(0.f, 40.f, 0.f, 0.f));
	Page->AddChildToVerticalBox(MakeStrip(WidgetTree, Accent, 120.f, 3.f))->SetPadding(FMargin(0.f, 6.f, 0.f, 30.f));

	Page->AddChildToVerticalBox(MakeSectionLabel(LOCTEXT("HostHeader", "HOST")))->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
	Page->AddChildToVerticalBox(UPressureSettingRow::MakeText(WidgetTree,
		LOCTEXT("HostNote", "Opens the arena and lets friends join you."), 15, TextDim))->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
	UButton* Host = MakeButton(LOCTEXT("Host", "HOST GAME"), nullptr);
	Host->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnHostClicked);
	Page->AddChildToVerticalBox(Host)->SetHorizontalAlignment(HAlign_Left);

	Page->AddChildToVerticalBox(MakeSectionLabel(LOCTEXT("JoinHeader", "JOIN")))->SetPadding(FMargin(0.f, 34.f, 0.f, 10.f));
	UHorizontalBox* JoinRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	AddressBox = WidgetTree->ConstructWidget<UEditableTextBox>();
	AddressBox->SetHintText(LOCTEXT("AddressHint", "HOST ADDRESS"));
	FEditableTextBoxStyle AddressStyle = AddressBox->GetWidgetStyle();
	AddressStyle.TextStyle.SetFont(PressureFont(18.f));
	AddressStyle.SetBackgroundImageNormal(Box(CellFill, Edge, 1.f))
		.SetBackgroundImageHovered(Box(CellHover, EdgeBright, 1.f))
		.SetBackgroundImageFocused(Box(CellFill, Accent, 1.f))
		.SetForegroundColor(FSlateColor(TextMain))
		.SetFocusedForegroundColor(FSlateColor(TextMain))
		.SetPadding(FMargin(12.f, 8.f));
	AddressBox->SetWidgetStyle(AddressStyle);
	USizeBox* AddressSize = WidgetTree->ConstructWidget<USizeBox>();
	AddressSize->SetWidthOverride(420.f);
	AddressSize->AddChild(AddressBox);
	JoinRow->AddChildToHorizontalBox(AddressSize)->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
	MakeButton(LOCTEXT("Join", "JOIN"), JoinRow)->OnClicked.AddDynamic(this, &UPressureMenuWidget::OnJoinClicked);
	Page->AddChildToVerticalBox(JoinRow);
	return Page;
}

// ---------------------------------------------------------------- flow

void UPressureMenuWidget::ShowPauseMenu()
{
	SelectedSlot = 0;
	SelectTopTab(TabSystem);
	const int32 StartTab = CVarMenuStartTab.GetValueOnGameThread();
	if (StartTab >= 1 && StartTab <= TabButtons.Num())
	{
		SelectTopTab(TabOptions);
		SelectTab(StartTab - 1);
	}
	else if (StartTab == TabButtons.Num() + 1)
	{
		SelectTopTab(TabLoadout);
	}
	else if (StartTab == TabButtons.Num() + 2)
	{
		SelectTopTab(TabMultiplayer);
	}
	else if (StartTab == TabButtons.Num() + 3)
	{
		SelectTopTab(TabMaps);
	}
}

void UPressureMenuWidget::CaptureForReview(const FString& Folder)
{
	EPressureWeapon Original[FPressureLoadoutRules::LoadoutSize];
	ReadLoadout(Original);
	auto CellFor = [](const TArray<TObjectPtr<UPressureLoadoutCell>>& Cells, EPressureWeapon W) -> UPressureLoadoutCell*
	{
		for (UPressureLoadoutCell* Cell : Cells) { if (Cell->GetWeapon() == W) { return Cell; } }
		return nullptr;
	};
	struct FStep { FString File; TFunction<void(UPressureMenuWidget&)> Show; };
	TArray<FStep> Steps;
	Steps.Add({ TEXT("01-system.png"), [](UPressureMenuWidget& M) { M.SelectTopTab(TabSystem); } });
	Steps.Add({ TEXT("02-loadout.png"), [](UPressureMenuWidget& M) { M.SelectTopTab(TabLoadout); } });
	Steps.Add({ TEXT("03-loadout-equip.png"), [CellFor](UPressureMenuWidget& M)
	{
		M.SelectSlot(1);
		if (UPressureLoadoutCell* Flame = CellFor(M.ArsenalCells, EPressureWeapon::FlameArm)) { Flame->OnClick(); }
		if (UPressureLoadoutCell* Bolt = CellFor(M.ArsenalCells, EPressureWeapon::LightningGun)) { Bolt->OnHover(); }
	} });
	Steps.Add({ TEXT("06-loadout-slot5.png"), [](UPressureMenuWidget& M) { M.SelectSlot(4); } });
	Steps.Add({ TEXT("07-loadout-slot7.png"), [](UPressureMenuWidget& M) { M.SelectSlot(6); } });
	Steps.Add({ TEXT("04-options.png"), [](UPressureMenuWidget& M) { M.SelectTopTab(TabOptions); } });
	Steps.Add({ TEXT("05-multiplayer.png"), [](UPressureMenuWidget& M) { M.SelectTopTab(TabMultiplayer); } });
	Steps.Add({ TEXT("06-maps.png"), [](UPressureMenuWidget& M) { M.SelectTopTab(TabMaps); } });

	// Even ticks show a page, odd ticks shoot it, so the shot sees the laid-out page. Real time: the game is paused.
	TWeakObjectPtr<UPressureMenuWidget> Weak(this);
	TArray<EPressureWeapon> Restore(Original, FPressureLoadoutRules::LoadoutSize);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, Steps, Folder, Restore, Tick = 0](float) mutable
	{
		UPressureMenuWidget* Menu = Weak.Get();
		if (!Menu)
		{
			return false;
		}
		const int32 Index = Tick / 2;
		if (Index < Steps.Num())
		{
			if (Tick % 2 == 0)
			{
				Steps[Index].Show(*Menu);
			}
			else
			{
				FScreenshotRequest::RequestScreenshot(Folder / Steps[Index].File, true, false);
			}
			++Tick;
			return true;
		}
		if (UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get())
		{
			EPressureWeapon Loadout[FPressureLoadoutRules::LoadoutSize];
			FPressureLoadoutRules::FromArray(Restore, Loadout);
			Settings->SetLoadout(Loadout);
			if (APressureCharacter* Pawn = Cast<APressureCharacter>(Menu->GetOwningPlayerPawn())) { Pawn->SendSavedLoadout(); }
		}
		Menu->OnResumeClicked();
		UE_LOG(LogTemp, Display, TEXT("pressure.MenuCapture: %d shots in %s"), Steps.Num(), *Folder);
		return false;
	}), 0.6f);
}

void UPressureMenuWidget::SelectTab(int32 Index)
{
	TabSwitcher->SetActiveWidgetIndex(Index);
	for (int32 i = 0; i < TabButtons.Num(); ++i)
	{
		TabButtons[i]->SetStyle(PressureMenuStyle::Button(i == Index));
	}
}

void UPressureMenuWidget::OnSettingChanged()
{
	if (UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get())
	{
		Settings->ApplyGameplaySettings(GetOwningPlayer());
	}
	RefreshRows(); // key swaps change other rows
}

void UPressureMenuWidget::RefreshRows()
{
	for (UPressureSettingRow* Row : Rows)
	{
		Row->Refresh();
	}
}

FReply UPressureMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	const bool bConfirmOpen = ResetConfirm && ResetConfirm->GetVisibility() == ESlateVisibility::Visible;
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_Special_Right || Key == EKeys::Gamepad_FaceButton_Right)
	{
		if (bConfirmOpen)
		{
			OnResetNo(); // Esc answers No
		}
		else if (TopSwitcher->GetActiveWidgetIndex() != TabSystem)
		{
			SelectTopTab(TabSystem);
		}
		else
		{
			OnResumeClicked();
		}
		return FReply::Handled();
	}
	if (bConfirmOpen)
	{
		return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
	}

	// Typing an address must not flip tabs.
	const bool bTyping = AddressBox && (AddressBox->HasKeyboardFocus() || AddressBox->HasFocusedDescendants());
	if (!bTyping)
	{
		if (Key == EKeys::Q || Key == EKeys::Gamepad_LeftShoulder)
		{
			SelectTopTab(TopSwitcher->GetActiveWidgetIndex() - 1);
			return FReply::Handled();
		}
		if (Key == EKeys::E || Key == EKeys::Gamepad_RightShoulder)
		{
			SelectTopTab(TopSwitcher->GetActiveWidgetIndex() + 1);
			return FReply::Handled();
		}
		if (TopSwitcher->GetActiveWidgetIndex() == TabMaps && !InKeyEvent.IsRepeat() && MapPicker->HandleShortcut(Key))
		{
			return FReply::Handled();
		}
		// 1-4 pick a slot on the LOADOUT page.
		const FKey SlotKeys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four };
		for (int32 i = 0; i < UE_ARRAY_COUNT(SlotKeys); ++i)
		{
			if (Key == SlotKeys[i] && TopSwitcher->GetActiveWidgetIndex() == TabLoadout)
			{
				SelectSlot(i);
				return FReply::Handled();
			}
		}
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UPressureMenuWidget::OnResumeClicked()
{
	if (APressurePlayerController* PC = Cast<APressurePlayerController>(GetOwningPlayer()))
	{
		PC->CloseMenu();
	}
}

void UPressureMenuWidget::OnLoadoutClicked() { SelectTopTab(TabLoadout); }
void UPressureMenuWidget::OnSettingsClicked() { SelectTopTab(TabOptions); }
void UPressureMenuWidget::OnMultiplayerClicked() { SelectTopTab(TabMultiplayer); }
void UPressureMenuWidget::OnMapsClicked() { SelectTopTab(TabMaps); }

void UPressureMenuWidget::OnQuitClicked()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

void UPressureMenuWidget::OnHostClicked()
{
	OnResumeClicked();
	UGameplayStatics::OpenLevel(this, APressurePlayerController::HubMap(), true, TEXT("listen"));
}

void UPressureMenuWidget::OnJoinClicked()
{
	// Only a host name or IP[:port]: '/' or '?' would turn it into a map path or travel options.
	const FString Address = AddressBox->GetText().ToString().TrimStartAndEnd();
	int32 Unused;
	if (Address.IsEmpty() || Address.FindChar(TEXT(' '), Unused) || Address.FindChar(TEXT('?'), Unused) || Address.FindChar(TEXT('/'), Unused))
	{
		return;
	}
	APlayerController* PC = GetOwningPlayer();
	OnResumeClicked();
	if (PC)
	{
		PC->ClientTravel(Address, TRAVEL_Absolute);
	}
}

void UPressureMenuWidget::OnApplyVideoClicked()
{
	if (UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get())
	{
		Settings->ApplySettings(false); // applies and saves resolution, window mode, quality, vsync, frame limit
	}
	RefreshRows();
}

void UPressureMenuWidget::OnResetClicked()
{
	if (ResetConfirm) { ResetConfirm->SetVisibility(ESlateVisibility::Visible); } // asks first
}

void UPressureMenuWidget::OnResetNo()
{
	if (ResetConfirm) { ResetConfirm->SetVisibility(ESlateVisibility::Collapsed); }
}

void UPressureMenuWidget::OnResetYes()
{
	OnResetNo();
	if (UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get())
	{
		Settings->ResetPressureSettings();
		Settings->ApplyGameplaySettings(GetOwningPlayer());
	}
	RefreshRows();
}

void UPressureMenuWidget::OnTopTab0() { SelectTopTab(TabSystem); }
void UPressureMenuWidget::OnTopTab1() { SelectTopTab(TabLoadout); }
void UPressureMenuWidget::OnTopTab2() { SelectTopTab(TabOptions); }
void UPressureMenuWidget::OnTopTab3() { SelectTopTab(TabMultiplayer); }
void UPressureMenuWidget::OnTab0() { SelectTab(0); }
void UPressureMenuWidget::OnTab1() { SelectTab(1); }
void UPressureMenuWidget::OnTab2() { SelectTab(2); }
void UPressureMenuWidget::OnTab3() { SelectTab(3); }
void UPressureMenuWidget::OnTab4() { SelectTab(4); }

#undef LOCTEXT_NAMESPACE
