#include "UI/PressureMapPicker.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/PlatformProperties.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "PressurePlayerController.h"
#include "UI/PressureMenuStyle.h"
#include "UI/PressureSettingRow.h"

#define LOCTEXT_NAMESPACE "PressureMapPicker"
using namespace PressureMenuStyle;

namespace
{
	struct FArenaPreview
	{
		FName Package;
		const TCHAR* Picture;
		FText Description;
	};

	const TArray<FArenaPreview>& FeaturedMaps()
	{
		static const TArray<FArenaPreview> Maps = {
			{ TEXT("/Game/Maps/Lvl_DeadLetter"), TEXT("/Game/Pressure/UI/Maps/T_DeadLetter"),
				LOCTEXT("Post", "Wall-run the mail chutes or cut below.") },
			{ TEXT("/Game/Maps/Lvl_Nightbloom"), TEXT("/Game/Pressure/UI/Maps/T_Nightbloom"),
				LOCTEXT("Garden", "Dash between balconies above the pool.") },
			{ TEXT("/Game/Maps/Lvl_FalseFront"), TEXT("/Game/Pressure/UI/Maps/T_FalseFront"),
				LOCTEXT("Stage", "Shopfronts swap shortcuts every 75 s.") }
		};
		return Maps;
	}

	const FArenaPreview* FindPreview(FName Package)
	{
		return FeaturedMaps().FindByPredicate([Package](const FArenaPreview& Preview) { return Preview.Package == Package; });
	}
}

void UPressureMapButton::Init(UPressureMapPicker* InPicker, FName InPackage)
{
	Picker = InPicker;
	Package = InPackage;
	OnClicked.AddUniqueDynamic(this, &UPressureMapButton::Choose);
}

void UPressureMapButton::Choose()
{
	if (UPressureMapPicker* Owner = Picker.Get()) { Owner->Choose(Package); }
}

TArray<FName> UPressureMapPicker::InstalledMaps()
{
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(AssetRegistryConstants::ModuleName).Get();
	if (!FPlatformProperties::RequiresCookedData())
	{
		// Standalone -game skips the editor's initial content scan.
		Registry.ScanPathsSynchronous({ TEXT("/Game/Maps") });
	}
	TArray<FAssetData> Assets;
	Registry.GetAssetsByPath(TEXT("/Game/Maps"), Assets, false, true);
	TArray<FName> Found;
	for (const FAssetData& Asset : Assets)
	{
		if (Asset.AssetClassPath == UWorld::StaticClass()->GetClassPathName()
			&& Asset.AssetName.ToString().StartsWith(TEXT("Lvl_"))
			&& FPackageName::DoesPackageExist(Asset.PackageName.ToString()))
		{
			Found.AddUnique(Asset.PackageName);
		}
	}
	Found.Sort(FNameLexicalLess());

	// Keep the three featured shortcuts and Test Arena first, then list other installed maps by name.
	TArray<FName> Ordered;
	auto Take = [&](FName Package)
	{
		if (Found.Remove(Package)) { Ordered.Add(Package); }
	};
	for (const FArenaPreview& Preview : FeaturedMaps()) { Take(Preview.Package); }
	Take(TEXT("/Game/Maps/Lvl_TestArena"));
	Ordered.Append(Found);
	return Ordered;
}

FString UPressureMapPicker::DisplayName(FName Package)
{
	FString Name = FPackageName::GetShortName(Package);
	Name.RemoveFromStart(TEXT("Lvl_"));
	Name.RemoveFromStart(TEXT("Proto_"));
	return FName::NameToDisplayString(Name, false).ToUpper();
}

void UPressureMapPicker::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(1190.f);
	WidgetTree->RootWidget = Size;
	UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
	Size->AddChild(Scroll);
	UVerticalBox* Stack = WidgetTree->ConstructWidget<UVerticalBox>();
	Scroll->AddChild(Stack);
	Stack->AddChildToVerticalBox(UPressureSettingRow::MakeText(WidgetTree, LOCTEXT("MapsTitle", "MAPS"), 46, TextMain))
		->SetPadding(FMargin(0.f, 16.f, 0.f, 4.f));
	Status = UPressureSettingRow::MakeText(WidgetTree, FText::GetEmpty(), 17, TextMain);
	Stack->AddChildToVerticalBox(Status)->SetPadding(FMargin(0.f, 0.f, 0.f, 22.f));
	List = WidgetTree->ConstructWidget<UVerticalBox>();
	Stack->AddChildToVerticalBox(List);
}

UPressureMapButton* UPressureMapPicker::MakeChoice(FName Package, bool bFeatured)
{
	const bool bCurrent = FPackageName::GetShortName(Package) == CurrentLevel;
	UPressureMapButton* Entry = WidgetTree->ConstructWidget<UPressureMapButton>();
	Entry->Init(this, Package);
	Entry->SetStyle(CellButton(bCurrent));
	Entry->SetIsEnabled(bLocal || bCurrent);

	UVerticalBox* Stack = WidgetTree->ConstructWidget<UVerticalBox>();
	UButtonSlot* Content = CastChecked<UButtonSlot>(Entry->AddChild(Stack));
	Content->SetHorizontalAlignment(HAlign_Fill);
	Content->SetVerticalAlignment(VAlign_Fill);
	Content->SetPadding(FMargin(17.f, 14.f));

	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
	Stack->AddChildToVerticalBox(Header);
	const int32 Number = Choices.Num() + 1;
	const FText Shortcut = Number <= 9 ? FText::FromString(FString::Printf(TEXT("%02d"), Number)) : FText::GetEmpty();
	Header->AddChildToHorizontalBox(UPressureSettingRow::MakeText(WidgetTree, Shortcut, 15, Accent))
		->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	const FText Action = bCurrent ? LOCTEXT("Here", "CURRENT  /  RESUME") :
		(bLocal ? LOCTEXT("Travel", "OPEN") : LOCTEXT("Online", "SOLO ONLY"));
	Header->AddChildToHorizontalBox(UPressureSettingRow::MakeText(WidgetTree, Action, 14, bCurrent ? Accent : TextDim));

	const FArenaPreview* Preview = bFeatured ? FindPreview(Package) : nullptr;
	if (Preview)
	{
		USizeBox* Frame = WidgetTree->ConstructWidget<USizeBox>();
		Frame->SetWidthOverride(320.f);
		Frame->SetHeightOverride(180.f);
		Stack->AddChildToVerticalBox(Frame)->SetHorizontalAlignment(HAlign_Center);
		if (FPackageName::DoesPackageExist(Preview->Picture))
		{
			UImage* Image = WidgetTree->ConstructWidget<UImage>();
			Image->SetBrushFromTexture(LoadObject<UTexture2D>(nullptr, Preview->Picture));
			Frame->AddChild(Image);
		}
	}
	UTextBlock* Title = UPressureSettingRow::MakeText(WidgetTree, FText::FromString(DisplayName(Package)), 23, bCurrent ? Accent : TextMain);
	Title->SetAutoWrapText(true);
	Stack->AddChildToVerticalBox(Title)->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
	if (Preview)
	{
		UTextBlock* Note = UPressureSettingRow::MakeText(WidgetTree, Preview->Description, 15, TextMain);
		Note->SetAutoWrapText(true);
		Stack->AddChildToVerticalBox(Note)->SetPadding(FMargin(0.f, 4.f, 0.f, 3.f));
	}
	Choices.Add(Entry);
	return Entry;
}

void UPressureMapPicker::ShowMaps()
{
	CurrentLevel = UGameplayStatics::GetCurrentLevelName(this, true);
	bLocal = GetOwningPlayer() && GetOwningPlayer()->GetNetMode() == NM_Standalone;
	Status->SetText(bLocal
		? LOCTEXT("Help", "Click a map or press its number to start a fresh solo session. Your loadout stays equipped.")
		: LOCTEXT("Solo", "Map switching is available in solo play. Select the current map to resume."));
	List->ClearChildren();
	Choices.Reset();
	UHorizontalBox* Row = nullptr;
	int32 Columns = 0;
	bool bShowingOther = false;
	for (FName Package : InstalledMaps())
	{
		const bool bFeatured = FindPreview(Package) != nullptr;
		if (!bFeatured && !bShowingOther)
		{
			List->AddChildToVerticalBox(UPressureSettingRow::MakeText(WidgetTree,
				LOCTEXT("Others", "OTHER ARENAS"), 17, Accent))->SetPadding(FMargin(0.f, 16.f, 0.f, 9.f));
			bShowingOther = true;
			Row = nullptr;
		}
		if (!Row || Columns == 3)
		{
			Row = WidgetTree->ConstructWidget<UHorizontalBox>();
			List->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 0.f, 0.f, 12.f));
			Columns = 0;
		}
		USizeBox* Cell = WidgetTree->ConstructWidget<USizeBox>();
		Cell->SetWidthOverride(376.f);
		Cell->AddChild(MakeChoice(Package, bFeatured));
		Row->AddChildToHorizontalBox(Cell)->SetPadding(FMargin(0.f, 0.f, 14.f, 0.f));
		++Columns;
	}
	if (Choices.IsEmpty())
	{
		Status->SetText(LOCTEXT("MissingAll", "No installed arenas were found. Press Esc to go back."));
	}
}

bool UPressureMapPicker::HandleShortcut(const FKey& Key)
{
	const FKey Keys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five,
		EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
	for (int32 i = 0; i < UE_ARRAY_COUNT(Keys); ++i)
	{
		if (Key == Keys[i] && Choices.IsValidIndex(i))
		{
			Choose(Choices[i]->GetMapPackage());
			return true;
		}
	}
	return false;
}

void UPressureMapPicker::Choose(FName Package)
{
	APressurePlayerController* PC = Cast<APressurePlayerController>(GetOwningPlayer());
	if (!PC || bTravelling || !PC->IsLocalPlayerController()) { return; }
	if (!Choices.ContainsByPredicate([Package](const auto& Choice) { return Choice->GetMapPackage() == Package; })) { return; }
	if (FPackageName::GetShortName(Package) == UGameplayStatics::GetCurrentLevelName(this, true))
	{
		PC->CloseMenu();
		return;
	}
	if (PC->GetNetMode() != NM_Standalone) { return; }
	if (!FPackageName::DoesPackageExist(Package.ToString()))
	{
		Status->SetText(LOCTEXT("Missing", "This map is no longer installed. Reopen Maps to refresh the list."));
		return;
	}
	bTravelling = true;
	PC->CloseMenu();
	UGameplayStatics::OpenLevel(PC, Package, true);
}

#undef LOCTEXT_NAMESPACE
