#pragma once
// Colours, type and small text helpers shared by the panel's source files.
#include "CoreMinimal.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Text/STextBlock.h"

inline FSlateFontInfo PanelFont(int32 Size = 11) { return FCoreStyle::GetDefaultFontStyle("Regular", Size); }
inline const FLinearColor PanelInk(.93f, .93f, .9f);
inline const FLinearColor PanelMuted(.66f, .7f, .74f);
inline const FLinearColor PanelBack(.025f, .035f, .045f, .92f);
inline const FLinearColor PanelAccent(.94f, .85f, .66f);

inline TSharedRef<SWidget> Caption(const FString& Text)
{ return SNew(STextBlock).Text(FText::FromString(Text)).Font(PanelFont(13)).ColorAndOpacity(PanelAccent); }
inline TSharedRef<SWidget> Note(const FString& Text)
{ return SNew(STextBlock).Text(FText::FromString(Text)).Font(PanelFont(10)).ColorAndOpacity(PanelMuted).AutoWrapText(true); }

