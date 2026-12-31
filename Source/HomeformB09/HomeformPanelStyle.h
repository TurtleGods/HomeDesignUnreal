#pragma once
// Colours, type and small text helpers shared by the panel's source files.
#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Text/STextBlock.h"

#include "Widgets/Layout/SBorder.h"

// Let child controls handle input first. Stop unhandled presses at the painted
// panel, leaving the viewport free to receive releases for drags begun outside.
class SHomeformPanelBorder final : public SBorder
{
public:
    FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
    FReply OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
    FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
};

inline FSlateFontInfo PanelFont(int32 Size = 11) { return FCoreStyle::GetDefaultFontStyle("Regular", Size); }
inline const FLinearColor PanelInk(.93f, .93f, .9f);
inline const FLinearColor PanelMuted(.66f, .7f, .74f);
inline const FLinearColor PanelBack(.025f, .035f, .045f, .92f);
inline const FLinearColor PanelAccent(.94f, .85f, .66f);

// A flat button that shows its colour as given. The standard one darkens it, which hides dark text on a chosen button.
inline const FLinearColor PanelChipOff(.05f, .056f, .064f);
inline const FButtonStyle& PanelChip()
{
    static const FButtonStyle Style = []()
    {
        const auto Face = [](float Light) { return FSlateRoundedBoxBrush(FLinearColor(Light, Light, Light), 4.f); };
        return FButtonStyle(FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button")).SetNormal(Face(1)).SetHovered(Face(1.3f)).SetPressed(Face(.75f)).SetDisabled(Face(.4f));
    }();
    return Style;
}

inline TSharedRef<SWidget> Caption(const FString& Text)
{ return SNew(STextBlock).Text(FText::FromString(Text)).Font(PanelFont(13)).ColorAndOpacity(PanelAccent); }
inline TSharedRef<SWidget> Note(const FString& Text)
{ return SNew(STextBlock).Text(FText::FromString(Text)).Font(PanelFont(10)).ColorAndOpacity(PanelMuted).AutoWrapText(true); }

