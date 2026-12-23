// PRESSURE - one square of the pause menu's inventory grid.

#include "UI/PressureLoadoutCell.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "UI/PressureFont.h"
#include "UI/PressureMenuStyle.h"
#include "UI/PressureSettingRow.h"
#include "UI/PressureWeaponCard.h"

using namespace PressureMenuStyle;

void UPressureLoadoutCell::Init(const FVector2D& Size, bool bInteractive)
{
	USizeBox* Root = WidgetTree->ConstructWidget<USizeBox>();
	Root->SetWidthOverride(Size.X);
	Root->SetHeightOverride(Size.Y);
	WidgetTree->RootWidget = Root;

	Button = WidgetTree->ConstructWidget<UButton>();
	Button->SetStyle(CellButton(false));
	Button->SetIsEnabled(bInteractive);
	Root->AddChild(Button);
	if (bInteractive)
	{
		Button->OnClicked.AddDynamic(this, &UPressureLoadoutCell::HandleClicked);
		Button->OnHovered.AddDynamic(this, &UPressureLoadoutCell::HandleHovered);
		Button->OnUnhovered.AddDynamic(this, &UPressureLoadoutCell::HandleUnhovered);
	}

	UOverlay* Stack = WidgetTree->ConstructWidget<UOverlay>();
	if (UButtonSlot* StackSlot = Cast<UButtonSlot>(Button->AddChild(Stack)))
	{
		StackSlot->SetPadding(FMargin(8.f, 6.f));
		StackSlot->SetHorizontalAlignment(HAlign_Fill);
		StackSlot->SetVerticalAlignment(VAlign_Fill);
	}

	// The picture keeps the renders' 16:9, as big as fits above the caption.
	PictureSize.Y = FMath::Min(Size.Y - 44.f, (Size.X - 24.f) * 9.f / 16.f);
	PictureSize.X = PictureSize.Y * 16.f / 9.f;
	Picture = WidgetTree->ConstructWidget<UImage>();
	Picture->SetVisibility(ESlateVisibility::HitTestInvisible);
	UOverlaySlot* PictureSlot = Stack->AddChildToOverlay(Picture);
	PictureSlot->SetHorizontalAlignment(HAlign_Center);
	PictureSlot->SetVerticalAlignment(VAlign_Center);
	PictureSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 14.f));

	Corner = UPressureSettingRow::MakeText(WidgetTree, FText::GetEmpty(), 15, TextDim);
	UOverlaySlot* CornerSlot = Stack->AddChildToOverlay(Corner);
	CornerSlot->SetHorizontalAlignment(HAlign_Left);
	CornerSlot->SetVerticalAlignment(VAlign_Top);

	Caption = UPressureSettingRow::MakeText(WidgetTree, FText::GetEmpty(), 13, TextMain);
	FSlateFontInfo Spaced = PressureFont(13.f);
	Spaced.LetterSpacing = 120;
	Caption->SetFont(Spaced);
	UScaleBox* CaptionFit = WidgetTree->ConstructWidget<UScaleBox>(); // a long name shrinks to the cell instead of running into the next one
	CaptionFit->SetStretch(EStretch::ScaleToFit);
	CaptionFit->SetStretchDirection(EStretchDirection::DownOnly);
	CaptionFit->AddChild(Caption);
	UOverlaySlot* CaptionSlot = Stack->AddChildToOverlay(CaptionFit);
	CaptionSlot->SetHorizontalAlignment(HAlign_Fill);
	CaptionSlot->SetVerticalAlignment(VAlign_Bottom);

	Tag = WidgetTree->ConstructWidget<UBorder>();
	Tag->SetBrush(Box(Accent));
	Tag->SetPadding(FMargin(6.f, 1.f));
	TagText = UPressureSettingRow::MakeText(WidgetTree, FText::GetEmpty(), 12, FLinearColor(0.04f, 0.035f, 0.02f));
	Tag->SetContent(TagText);
	Tag->SetVisibility(ESlateVisibility::Collapsed);
	UOverlaySlot* TagSlot = Stack->AddChildToOverlay(Tag);
	TagSlot->SetHorizontalAlignment(HAlign_Right);
	TagSlot->SetVerticalAlignment(VAlign_Top);
}

void UPressureLoadoutCell::SetWeapon(EPressureWeapon W)
{
	Weapon = W;
	UTexture2D* Texture = W == EPressureWeapon::Count ? nullptr : PressureWeaponCard::Icon(W);
	if (Texture)
	{
		FSlateBrush Brush;
		Brush.SetResourceObject(Texture);
		Brush.ImageSize = PictureSize;
		Picture->SetBrush(Brush);
		Picture->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		Picture->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (W != EPressureWeapon::Count)
	{
		SetCaption(FText::FromString(FPressureArsenalRules::Spec(W).Name));
	}
}

void UPressureLoadoutCell::SetCorner(const FText& Text)
{
	Corner->SetText(Text);
}

void UPressureLoadoutCell::SetCaption(const FText& Text)
{
	Caption->SetText(Text);
	Caption->SetColorAndOpacity(FSlateColor(Weapon == EPressureWeapon::Count ? TextDim : TextMain));
}

void UPressureLoadoutCell::SetTag(const FText& Text)
{
	TagText->SetText(Text);
	Tag->SetVisibility(Text.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void UPressureLoadoutCell::SetSelected(bool bSelected)
{
	Button->SetStyle(CellButton(bSelected));
	Corner->SetColorAndOpacity(FSlateColor(bSelected ? Accent : TextDim));
}

void UPressureLoadoutCell::HandleClicked() { if (OnClick) { OnClick(); } }
void UPressureLoadoutCell::HandleHovered() { if (OnHover) { OnHover(); } }
void UPressureLoadoutCell::HandleUnhovered() { if (OnUnhover) { OnUnhover(); } }
