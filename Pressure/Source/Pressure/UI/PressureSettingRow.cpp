// PRESSURE - one row of the settings menu.

#include "UI/PressureSettingRow.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/InputKeySelector.h"
#include "Framework/Application/SlateApplication.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "PressureGameUserSettings.h"
#include "UI/PressureFont.h"
#include "UI/PressureMenuStyle.h"

using namespace PressureMenuStyle;

namespace
{
	FProperty* FindSetting(FName Name)
	{
		return UPressureGameUserSettings::StaticClass()->FindPropertyByName(Name);
	}

	/** The dropdown: a blocky button, a black list with a red outline, red rows on hover. */
	void StyleCombo(UComboBoxString* Combo)
	{
		FComboBoxStyle Style = Combo->GetWidgetStyle();
		Style.ComboButtonStyle.SetButtonStyle(PressureMenuStyle::Button());
		Style.ComboButtonStyle.SetMenuBorderBrush(Box(FLinearColor(0.02f, 0.024f, 0.028f, 0.98f), Accent, 1.f));
		Style.SetContentPadding(FMargin(10.f, 3.f));
		Combo->SetWidgetStyle(Style);

		FTableRowStyle Item = Combo->GetItemStyle();
		const FSlateBrush Clear = Box(FLinearColor::Transparent);
		const FSlateBrush Hot = Box(CellHover);
		Item.SetEvenRowBackgroundBrush(Clear).SetOddRowBackgroundBrush(Clear)
			.SetEvenRowBackgroundHoveredBrush(Hot).SetOddRowBackgroundHoveredBrush(Hot)
			.SetActiveBrush(Box(AccentDark)).SetActiveHoveredBrush(Box(AccentDark))
			.SetInactiveBrush(Box(FLinearColor::Transparent)).SetInactiveHoveredBrush(Hot);
		Combo->SetItemStyle(Item);
	}
}

UTextBlock* UPressureSettingRow::MakeText(UWidgetTree* Tree, const FText& Text, int32 Size, const FLinearColor& Color)
{
	UTextBlock* Block = Tree->ConstructWidget<UTextBlock>();
	Block->SetText(Text);
	// Page headings (PAUSED, SETTINGS) are big enough for the detailed weight.
	Block->SetFont(PressureFont(Size, Size >= 30));
	Block->SetColorAndOpacity(FSlateColor(Color));
	return Block;
}

UWidget* UPressureSettingRow::MakeComboEntry(FString Item)
{
	return MakeText(WidgetTree, FText::FromString(Item.ToUpper()), 15, TextMain);
}

UHorizontalBox* UPressureSettingRow::BuildFrame(const FText& Label)
{
	USizeBox* Root = WidgetTree->ConstructWidget<USizeBox>();
	Root->SetHeightOverride(44.f);
	WidgetTree->RootWidget = Root;

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Root->AddChild(Row);

	UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(MakeText(WidgetTree, FText::FromString(Label.ToString().ToUpper()), 16, TextMain));
	LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	LabelSlot->SetVerticalAlignment(VAlign_Center);
	return Row;
}

void UPressureSettingRow::InitSlider(const FText& Label, FName InProperty, float Min, float Max, float Step, int32 InDecimals)
{
	Kind = EKind::Slider;
	Property = InProperty;
	Decimals = InDecimals;
	UHorizontalBox* Row = BuildFrame(Label);

	USizeBox* SliderBox = WidgetTree->ConstructWidget<USizeBox>();
	SliderBox->SetWidthOverride(320.f);
	Slider = WidgetTree->ConstructWidget<USlider>();
	Slider->SetMinValue(Min);
	Slider->SetMaxValue(Max);
	Slider->SetStepSize(Step);
	Slider->MouseUsesStep = true; // snap to the step while dragging (no setter in 5.8)
	// A thin grey track and a gold block for a thumb (the bar/handle colours tint these, so keep them white).
	FSliderStyle SliderStyle = Slider->GetWidgetStyle();
	SliderStyle.SetNormalBarImage(Box(FLinearColor(1.f, 1.f, 1.f, 0.22f)))
		.SetHoveredBarImage(Box(FLinearColor(1.f, 1.f, 1.f, 0.4f)))
		.SetNormalThumbImage(Box(Accent, FLinearColor::Black, 1.f, FVector2D(12.f, 22.f)))
		.SetHoveredThumbImage(Box(FLinearColor::White, Accent, 1.f, FVector2D(12.f, 22.f)))
		.SetBarThickness(4.f);
	Slider->SetWidgetStyle(SliderStyle);
	Slider->SetSliderBarColor(FLinearColor::White);
	Slider->SetSliderHandleColor(FLinearColor::White);
	Slider->OnValueChanged.AddDynamic(this, &UPressureSettingRow::HandleSlider);
	Slider->OnMouseCaptureBegin.AddDynamic(this, &UPressureSettingRow::HandleSliderGrab);
	SliderBox->AddChild(Slider);
	Row->AddChildToHorizontalBox(SliderBox)->SetVerticalAlignment(VAlign_Center);

	USizeBox* ValueBox = WidgetTree->ConstructWidget<USizeBox>();
	ValueBox->SetWidthOverride(70.f);
	ValueText = MakeText(WidgetTree, FText::GetEmpty(), 16, Accent);
	ValueText->SetJustification(ETextJustify::Right);
	ValueBox->AddChild(ValueText);
	Row->AddChildToHorizontalBox(ValueBox)->SetVerticalAlignment(VAlign_Center);

	Refresh();
}

void UPressureSettingRow::InitCheck(const FText& Label, FName InProperty)
{
	Kind = EKind::Check;
	Property = InProperty;
	UHorizontalBox* Row = BuildFrame(Label);

	Check = WidgetTree->ConstructWidget<UCheckBox>();
	// A hard square: dark and outlined when off, solid gold when on.
	FCheckBoxStyle CheckStyle = Check->GetWidgetStyle();
	const FVector2D CheckSize(22.f, 22.f);
	CheckStyle.SetUncheckedImage(Box(FLinearColor(0.f, 0.f, 0.f, 0.8f), Edge, 1.f, CheckSize))
		.SetUncheckedHoveredImage(Box(FLinearColor(0.f, 0.f, 0.f, 0.8f), Accent, 1.f, CheckSize))
		.SetUncheckedPressedImage(Box(AccentDark, Accent, 1.f, CheckSize))
		.SetCheckedImage(Box(Accent, FLinearColor::White, 1.f, CheckSize))
		.SetCheckedHoveredImage(Box(FLinearColor(1.f, 0.86f, 0.56f), FLinearColor::White, 1.f, CheckSize))
		.SetCheckedPressedImage(Box(AccentDark, Accent, 1.f, CheckSize))
		.SetHoveredSound(UiSound(false))
		.SetCheckedSound(UiSound(true))
		.SetUncheckedSound(UiSound(true));
	Check->SetWidgetStyle(CheckStyle);
	Check->OnCheckStateChanged.AddDynamic(this, &UPressureSettingRow::HandleCheck);
	UHorizontalBoxSlot* CheckSlot = Row->AddChildToHorizontalBox(Check);
	CheckSlot->SetVerticalAlignment(VAlign_Center);
	CheckSlot->SetPadding(FMargin(0.f, 0.f, 70.f, 0.f));

	Refresh();
}

void UPressureSettingRow::InitIntCombo(const FText& Label, FName InProperty, const TArray<FString>& Options)
{
	Kind = EKind::IntCombo;
	Property = InProperty;
	UHorizontalBox* Row = BuildFrame(Label);

	USizeBox* ComboBox = WidgetTree->ConstructWidget<USizeBox>();
	ComboBox->SetWidthOverride(390.f);
	Combo = WidgetTree->ConstructWidget<UComboBoxString>();
	// The combo's own font is protected, so each entry is built as our text instead.
	Combo->OnGenerateWidgetEvent.BindDynamic(this, &UPressureSettingRow::MakeComboEntry);
	StyleCombo(Combo);
	for (const FString& Option : Options)
	{
		Combo->AddOption(Option);
	}
	Combo->OnSelectionChanged.AddDynamic(this, &UPressureSettingRow::HandleCombo);
	ComboBox->AddChild(Combo);
	Row->AddChildToHorizontalBox(ComboBox)->SetVerticalAlignment(VAlign_Center);

	Refresh();
}

void UPressureSettingRow::InitCustomCombo(const FText& Label, const TArray<FString>& Options, TFunction<int32()> Getter, TFunction<void(int32)> Setter)
{
	CustomGetter = MoveTemp(Getter);
	CustomSetter = MoveTemp(Setter);
	InitIntCombo(Label, NAME_None, Options);
	Kind = EKind::CustomCombo;
	Refresh();
}

void UPressureSettingRow::InitKey(const FText& Label, FName Action)
{
	Kind = EKind::Key;
	Property = Action;
	UHorizontalBox* Row = BuildFrame(Label);

	USizeBox* KeyBox = WidgetTree->ConstructWidget<USizeBox>();
	KeyBox->SetWidthOverride(390.f);
	KeySelector = WidgetTree->ConstructWidget<UInputKeySelector>();
	FTextBlockStyle KeyStyle = KeySelector->GetTextStyle();
	KeyStyle.SetFont(PressureFont(15));
	KeyStyle.SetColorAndOpacity(FSlateColor(TextMain));
	KeySelector->SetTextStyle(KeyStyle);
	KeySelector->SetButtonStyle(PressureMenuStyle::Button());
	KeySelector->SetAllowModifierKeys(false);
	KeySelector->SetAllowGamepadKeys(false);
	KeySelector->SetKeySelectionText(FText::FromString(TEXT("Press a key... (Esc cancels)")));
	KeySelector->SetEscapeKeys({EKeys::Escape});
	KeySelector->OnKeySelected.AddDynamic(this, &UPressureSettingRow::HandleKey);
	KeyBox->AddChild(KeySelector);
	Row->AddChildToHorizontalBox(KeyBox)->SetVerticalAlignment(VAlign_Center);

	Refresh();
}

void UPressureSettingRow::Refresh()
{
	UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	if (!Settings)
	{
		return;
	}
	TGuardValue<bool> Guard(bRefreshing, true);

	switch (Kind)
	{
	case EKind::Slider:
		if (const FFloatProperty* Prop = CastField<FFloatProperty>(FindSetting(Property)))
		{
			const float Value = Prop->GetPropertyValue_InContainer(Settings);
			Slider->SetValue(Value);
			UpdateValueText(Value);
		}
		break;
	case EKind::Check:
		if (const FBoolProperty* Prop = CastField<FBoolProperty>(FindSetting(Property)))
		{
			Check->SetIsChecked(Prop->GetPropertyValue_InContainer(Settings));
		}
		break;
	case EKind::IntCombo:
		if (const FIntProperty* Prop = CastField<FIntProperty>(FindSetting(Property)))
		{
			Combo->SetSelectedIndex(Prop->GetPropertyValue_InContainer(Settings));
		}
		break;
	case EKind::CustomCombo:
		if (CustomGetter)
		{
			Combo->SetSelectedIndex(CustomGetter());
		}
		break;
	case EKind::Key:
		KeySelector->SetSelectedKey(FInputChord(Settings->GetKey(Property)));
		break;
	default:
		break;
	}
}

void UPressureSettingRow::UpdateValueText(float Value)
{
	if (ValueText)
	{
		ValueText->SetText(FText::AsNumber(Value, &FNumberFormattingOptions().SetMinimumFractionalDigits(Decimals).SetMaximumFractionalDigits(Decimals)));
	}
}

void UPressureSettingRow::HandleSliderGrab()
{
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().PlaySound(UiSound(true));
	}
}

void UPressureSettingRow::HandleSlider(float Value)
{
	UpdateValueText(Value);
	UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	if (bRefreshing || !Settings)
	{
		return;
	}
	if (const FFloatProperty* Prop = CastField<FFloatProperty>(FindSetting(Property)))
	{
		Prop->SetPropertyValue_InContainer(Settings, Value);
		if (OnChanged) { OnChanged(); }
	}
}

void UPressureSettingRow::HandleCheck(bool bIsChecked)
{
	UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	if (bRefreshing || !Settings)
	{
		return;
	}
	if (const FBoolProperty* Prop = CastField<FBoolProperty>(FindSetting(Property)))
	{
		Prop->SetPropertyValue_InContainer(Settings, bIsChecked);
		if (OnChanged) { OnChanged(); }
	}
}

void UPressureSettingRow::HandleCombo(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	if (bRefreshing || !Settings || SelectionType == ESelectInfo::Direct)
	{
		return; // Direct = set from code, not by the player
	}
	const int32 Index = Combo->GetSelectedIndex();
	if (Kind == EKind::CustomCombo)
	{
		if (CustomSetter) { CustomSetter(Index); }
	}
	else if (const FIntProperty* Prop = CastField<FIntProperty>(FindSetting(Property)))
	{
		Prop->SetPropertyValue_InContainer(Settings, Index);
	}
	if (OnChanged) { OnChanged(); }
}

FReply UPressureSettingRow::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (!KeySelector || !KeySelector->GetIsSelectingKey())
	{
		return Super::NativeOnMouseWheel(InGeometry, InMouseEvent);
	}
	FSlateApplication::Get().ClearKeyboardFocus(); // ends the "press a key" state
	HandleKey(FInputChord(InMouseEvent.GetWheelDelta() > 0.f ? EKeys::MouseScrollUp : EKeys::MouseScrollDown));
	Refresh();
	return FReply::Handled();
}

void UPressureSettingRow::HandleKey(FInputChord SelectedKey)
{
	UPressureGameUserSettings* Settings = UPressureGameUserSettings::Get();
	if (bRefreshing || !Settings || !SelectedKey.Key.IsValid() || SelectedKey.Key == EKeys::Escape)
	{
		Refresh();
		return;
	}

	// If another action already uses this key, give it our old key (swap) so nothing is left unbound.
	const FKey OldKey = Settings->GetKey(Property);
	for (const FName& Other : UPressureGameUserSettings::GetRebindableActions())
	{
		if (Other != Property && Settings->GetKey(Other) == SelectedKey.Key)
		{
			Settings->SetKey(Other, OldKey);
		}
	}
	Settings->SetKey(Property, SelectedKey.Key);
	if (OnChanged) { OnChanged(); }
}
