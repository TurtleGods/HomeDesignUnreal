#include "HomeformPanel.h"
#include "Async/Async.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Widgets/Images/SImage.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"
#include "Misc/AutomationTest.h"
#include "B09GameMode.h"
#include "HomeformWorld.h"
#include "Engine/Texture2D.h"
#include "Slate/DeferredCleanupSlateBrush.h"
#include "GameFramework/PlayerController.h"
#include "HomeformPanelStyle.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
// Let child controls handle input first. Stop unhandled presses at the painted
// panel, leaving the viewport free to receive releases for drags begun outside.
class SHomeformPanelBorder final : public SBorder
{
public:
    FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
    FReply OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
    FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
};

struct FPiece { const TCHAR* Kind; const TCHAR* Name; };

struct FPlacementGroup
{
    FString Kind, Rooms;
};

// Known types own the category. Generic or unknown pack types fall back to name rules.
FPlacementGroup Classify(const FString& Name, const FString& Type)
{
    static const TMap<FString,FPlacementGroup> Types = {
        {TEXT("chair"),{TEXT("椅子"),TEXT("客廳 餐廳 主臥室 書房")}},
        {TEXT("table"),{TEXT("桌子"),TEXT("客廳 餐廳 主臥室 書房")}},
        {TEXT("sofa"),{TEXT("沙發"),TEXT("客廳 書房")}},
        {TEXT("bed"),{TEXT("床鋪"),TEXT("主臥室")}},
        {TEXT("rug"),{TEXT("地毯"),TEXT("客廳 主臥室")}},
        {TEXT("shelf"),{TEXT("層架"),TEXT("客廳 書房")}},
        {TEXT("lamp"),{TEXT("燈具"),TEXT("客廳 餐廳 主臥室")}},
        {TEXT("light"),{TEXT("燈具"),TEXT("客廳 餐廳 主臥室 書房 廚房 玄關")}},
        {TEXT("lightstrip"),{TEXT("燈具"),TEXT("客廳 餐廳 主臥室 書房 廚房 玄關")}},
        {TEXT("aquarium"),{TEXT("魚缸"),TEXT("客廳 書房")}},
        {TEXT("sink"),{TEXT("廚具"),TEXT("廚房")}},
        {TEXT("cooktop"),{TEXT("廚具"),TEXT("廚房")}},
        {TEXT("fridge"),{TEXT("家電"),TEXT("廚房 餐廳")}},
        {TEXT("tvstand"),{TEXT("櫃子"),TEXT("客廳")}},
        {TEXT("cabinet"),{TEXT("櫃子"),TEXT("廚房 餐廳")}},
        {TEXT("storage"),{TEXT("櫃子"),TEXT("客廳 書房 主臥室")}}
    };
    const FPlacementGroup* Typed = Types.Find(Type.TrimStartAndEnd().ToLower());

    struct FRule { const TCHAR* Match; const TCHAR* Kind; const TCHAR* Rooms; };
    static const FRule Rules[] = {
        {TEXT("化妝桌小物|床頭書"), TEXT("擺飾"), TEXT("主臥室")},
        {TEXT("床頭牆|床頭壁板|收納床"), TEXT("床鋪"), TEXT("主臥室")},
        {TEXT("衣櫃|床頭櫃"), TEXT("櫃子"), TEXT("主臥室")},
        {TEXT("化妝桌"), TEXT("桌子"), TEXT("主臥室")},
        {TEXT("南瓜圓凳"), TEXT("椅子"), TEXT("主臥室 客廳 玄關")},
        {TEXT("書桌|desk"), TEXT("桌子"), TEXT("書房 主臥室")},
        {TEXT("辦公椅"), TEXT("椅子"), TEXT("書房 主臥室")},
        {TEXT("茶几|邊几"), TEXT("桌子"), TEXT("客廳")},
        {TEXT("圓桌"), TEXT("桌子"), TEXT("餐廳 客廳")},
        {TEXT("餐桌"), TEXT("桌子"), TEXT("餐廳")},
        {TEXT("餐椅|板凳"), TEXT("椅子"), TEXT("餐廳 客廳")},
        {TEXT("休閒椅"), TEXT("椅子"), TEXT("客廳 書房 主臥室")},
        {TEXT("電視櫃"), TEXT("櫃子"), TEXT("客廳")},
        {TEXT("電視牆"), TEXT("牆面"), TEXT("客廳")},
        {TEXT("電視"), TEXT("家電"), TEXT("客廳 主臥室")},
        {TEXT("鞋櫃|門邊"), TEXT("櫃子"), TEXT("玄關")},
        {TEXT("屏風|地磚"), TEXT("隔間與地面"), TEXT("玄關")},
        {TEXT("中島櫃|餐邊|電器高櫃"), TEXT("櫃子"), TEXT("餐廳 廚房")},
        {TEXT("廚房|廚櫃"), TEXT("櫃子"), TEXT("廚房")},
        {TEXT("咖啡機|水壺|微波爐|烤箱|冰箱"), TEXT("家電"), TEXT("廚房 餐廳")},
        {TEXT("瓦斯爐|油煙機|水槽|爐台|冰箱"), TEXT("廚具"), TEXT("廚房")},
        {TEXT("冷氣|除濕機"), TEXT("家電"), TEXT("客廳 主臥室 書房 餐廳")},
        {TEXT("機器人|吸塵器"), TEXT("家電"), TEXT("客廳 餐廳 主臥室 書房 玄關")},
        {TEXT("燈"), TEXT("燈具"), TEXT("客廳 餐廳 主臥室 書房 廚房 玄關")},
        {TEXT("窗簾|調光簾"), TEXT("窗飾"), TEXT("客廳 主臥室 書房")},
        {TEXT("抱枕|腰枕"), TEXT("靠枕"), TEXT("客廳 主臥室")},
        {TEXT("魚缸"), TEXT("魚缸"), TEXT("客廳 餐廳 書房")},
        {TEXT("植栽|盆栽"), TEXT("植栽"), TEXT("客廳 餐廳 書房 陽台")},
        {TEXT("絨毛娃娃"), TEXT("擺飾"), TEXT("客廳 主臥室 書房")},
        {TEXT("托盤|花器|陶罐|木框畫"), TEXT("擺飾"), TEXT("客廳 餐廳 玄關 書房")},
        {TEXT("掛鐘|時鐘|月曆"), TEXT("擺飾"), TEXT("客廳 餐廳 書房 主臥室 廚房 玄關")},
        {TEXT("柯基"), TEXT("寵物"), TEXT("客廳 玄關")},
        // Before the shelf rule: a rail is found with shelving, what hangs on it with clothes.
        {TEXT("衣桿"), TEXT("層架"), TEXT("主臥室 玄關 陽台")},
        {TEXT("衣架"), TEXT("衣物"), TEXT("主臥室 玄關 陽台")},
        {TEXT("抽櫃|收納櫃|抽屜櫃"), TEXT("櫃子"), TEXT("客廳 餐廳 書房 主臥室 玄關")},
        {TEXT("壁掛收納|層板|層架|架子"), TEXT("層架"), TEXT("客廳 書房 廚房 陽台")},
        {TEXT("地毯"), TEXT("地毯"), TEXT("客廳 主臥室 玄關")},
        {TEXT("沙發"), TEXT("沙發"), TEXT("客廳 書房")}
    };
    for (const FRule& Rule : Rules)
    {
        // Within a known category, names only refine rooms (e.g. TV versus kitchen cabinets).
        if (Typed && Typed->Kind != Rule.Kind) continue;
        TArray<FString> Words;
        FString(Rule.Match).ParseIntoArray(Words,TEXT("|"));
        for (const FString& Word : Words) if (Name.Contains(Word)) return {Typed ? Typed->Kind : FString(Rule.Kind),Rule.Rooms};
    }
    if (Typed) return *Typed;
    return {TEXT("其他"),TEXT("")};
}
}

void SHomeformPanel::PumpPreviews()
{
    if (PreviewTask.IsValid())
    {
        if (!PreviewTask.IsReady()) return;
        auto Pixels = PreviewTask.Get();
        PreviewTask = {};
        if (Previews.Contains(LoadingPreview) && Pixels.Num()==256*256*4)
            Previews[LoadingPreview] = FSlateDynamicImageBrush::CreateWithImageData(FName(*LoadingPreview), FVector2D(256,256), Pixels);
    }
    if (PreviewQueue.IsEmpty()) return;
    LoadingPreview = PreviewQueue[0];
    PreviewQueue.RemoveAt(0);
    auto* Images = &FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
    PreviewTask = Async(EAsyncExecution::ThreadPool, [File=LoadingPreview, Images]() { return FHomeformGlb::Thumbnail(File,*Images); });
}

TSharedRef<SWidget> SHomeformPanel::Button(TFunction<FString(AB09Walker&)> Label, TFunction<void(AB09Walker&)> Action)
{
    // Not focusable, so the keyboard shortcuts keep working after a click.
    return SNew(SButton).IsFocusable(false).HAlign(HAlign_Center)
        .OnClicked_Lambda([this, Action]() { if (auto* Walker = Owner.Get()) Action(*Walker); return FReply::Handled(); })
        [
            SNew(STextBlock).Font(PanelFont())
            .Text_Lambda([this, Label]() { auto* Walker = Owner.Get(); return Walker ? FText::FromString(Label(*Walker)) : FText::GetEmpty(); })
        ];
}
TSharedRef<SWidget> SHomeformPanel::Button(const FString& Label, TFunction<void(AB09Walker&)> Action)
{ return Button([Label](AB09Walker&) { return Label; }, Action); }

TSharedRef<SWidget> SHomeformPanel::Tile(const FString& Label, const FString& Tip, TFunction<void(AB09Walker&)> Action)
{
    return SNew(SBox).WidthOverride(131).HeightOverride(48)
        [
            SNew(SButton).IsFocusable(false).HAlign(HAlign_Center).VAlign(VAlign_Center).ToolTipText(FText::FromString(Tip))
            .OnClicked_Lambda([this, Action]() { if (auto* Walker = Owner.Get()) Action(*Walker); return FReply::Handled(); })
            [ SNew(STextBlock).Text(FText::FromString(Label)).Font(PanelFont(10)).AutoWrapText(true).Justification(ETextJustify::Center) ]
        ];
}

// How far one press of an arrow moves a field, as in the original application.
static double ArrowStep(const FString& Name, const FString& Unit)
{
    if (Name == TEXT("Room.Width") || Name == TEXT("Room.Depth") || Name == TEXT("Room.Height")) return 10;
    if (Name.StartsWith(TEXT("Clear")) || Name.StartsWith(TEXT("Seat")) || Name.EndsWith(TEXT("seat_tilt_degrees"))
        || Name == TEXT("FixedGlassHeight") || Name == TEXT("StripDimmer") || Name == TEXT("StripLedsPerMeter")) return 1;
    if (Name.EndsWith(TEXT("LightRange")) || Name.EndsWith(TEXT("range_m"))) return 25;
    return Unit == TEXT("lm") ? 50 : Unit == TEXT("K") ? 100 : 5;
}

static double SteppedFieldValue(const FString& Typed, double Current, double Step)
{
    // The inspector rounds to one decimal. Preserve hidden precision unless the user edited the value.
    const double Parsed = Typed.IsNumeric() ? FCString::Atod(*Typed) : Current;
    const double Base = FMath::IsNearlyEqual(Parsed, Current, .05) ? Current : Parsed;
    return Base + Step;
}

TSharedRef<SWidget> SHomeformPanel::Field(const FString& Label, const FString& Name, const FString& Unit)
{
    const auto Display = [this, Name]()
    {
        auto* Walker = Owner.Get();
        return Walker ? FText::FromString(FString::Printf(TEXT("%.1f"), Walker->SelectedValue(Name))) : FText::GetEmpty();
    };
    const auto PendingText = MakeShared<FString>();
    TSharedPtr<SEditableTextBox> Input;
    SAssignNew(Input, SEditableTextBox).Font(PanelFont()).Text_Lambda(Display)
        .ToolTipText(FText::FromString(TEXT("按 ↑ 或 ↓ 調整數值")))
        .OnTextChanged_Lambda([PendingText](const FText& Text)
        {
            *PendingText = Text.ToString().TrimStartAndEnd();
        })
        .OnTextCommitted_Lambda([this, Name, PendingText](const FText& Text, ETextCommit::Type Commit)
        {
            PendingText->Reset();
            auto* Walker = Owner.Get();
            const FString Typed = Text.ToString().TrimStartAndEnd();
            if (!Walker || Commit == ETextCommit::OnCleared || !Typed.IsNumeric()) return;
            const double Value = FCString::Atod(*Typed);
            if (!FMath::IsNearlyEqual(Value, Walker->SelectedValue(Name), .05)) Walker->SetSelectedValue(Name, Value);
        });
    const auto Press = [this, Name, Step = ArrowStep(Name, Unit), Display, PendingText,
                        Weak = TWeakPtr<SEditableTextBox>(Input)](const FKey& Direction, const FKey& Source)
    {
        auto* Walker = Owner.Get();
        if (!Walker || !Walker->World || !Weak.IsValid()) return;
        EndFieldHold();
        Walker->World->Document.BeginHold();
        HeldField = Name;
        HeldKey = Source;
        HeldInput = Weak;
        HeldStep = Direction == EKeys::Up ? Step : -Step;
        RefreshHeld = [Weak, Display, PendingText]()
        {
            if (auto Box = Weak.Pin()) Box->SetText(TAttribute<FText>::CreateLambda(Display));
            PendingText->Reset();
        };
        StepHeld(.4, *PendingText);
    };
    Input->SetOnKeyDownHandler(FOnKeyDown::CreateLambda(
        [Press](const FGeometry&, const FKeyEvent& Event)
        {
            const FKey Key = Event.GetKey();
            if (Key != EKeys::Up && Key != EKeys::Down) return FReply::Unhandled();
            // The panel timer drives repeats for both devices.
            if (!Event.IsRepeat()) Press(Key, Key);
            return FReply::Handled();
        }));
    auto Arrow = [this, Press](const TCHAR* Glyph, FKey Direction)
    {
        return SNew(SButton).IsFocusable(false).ContentPadding(FMargin(4, 0)).HAlign(HAlign_Center).VAlign(VAlign_Center)
            .OnPressed_Lambda([Press, Direction]() { Press(Direction, EKeys::LeftMouseButton); })
            .OnReleased_Lambda([this]() { if (HeldKey == EKeys::LeftMouseButton) EndFieldHold(); })
            [ SNew(STextBlock).Text(FText::FromString(FString(Glyph))).Font(PanelFont(6)).ColorAndOpacity(PanelMuted) ];
    };
    return SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
        [ SNew(STextBlock).Text(FText::FromString(Label)).Font(PanelFont()).ColorAndOpacity(PanelInk) ]
        + SHorizontalBox::Slot().AutoWidth()
        [
            SNew(SBox).WidthOverride(96)
            [
                Input.ToSharedRef()
            ]
        ]
        + SHorizontalBox::Slot().AutoWidth().Padding(1, 0, 0, 0)
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().FillHeight(1) [ Arrow(TEXT("▲"), EKeys::Up) ]
            + SVerticalBox::Slot().FillHeight(1) [ Arrow(TEXT("▼"), EKeys::Down) ]
        ]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)
        [ SNew(SBox).WidthOverride(26) [ SNew(STextBlock).Text(FText::FromString(Unit)).Font(PanelFont(10)).ColorAndOpacity(PanelMuted) ] ];
}

void SHomeformPanel::EndFieldHold()
{
    if (HeldField.IsEmpty()) return;
    HeldField.Reset();
    HeldKey = EKeys::Invalid;
    HeldInput.Reset();
    RefreshHeld = nullptr;
    auto* Walker = Owner.Get();
    if (Walker && Walker->World) Walker->World->Document.EndHold();
}

FReply SHomeformPanel::OnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event)
{
    if (Event.GetKey() != HeldKey) return SCompoundWidget::OnKeyUp(Geometry, Event);
    EndFieldHold();
    return FReply::Handled();
}

void SHomeformPanel::StepHeld(double Wait, const FString& Typed)
{
    auto* Walker = Owner.Get();
    if (!Walker || !Walker->World) { EndFieldHold(); return; }
    const double Before = Walker->SelectedValue(HeldField);
    Walker->SetSelectedValue(HeldField, SteppedFieldValue(Typed, Before, HeldStep));
    if (RefreshHeld) RefreshHeld();
    HeldNext = FSlateApplication::Get().GetCurrentTime() + Wait;
    // At a limit or on a locked piece nothing moves, so there is nothing to repeat.
    if (FMath::IsNearlyEqual(Walker->SelectedValue(HeldField), Before, .001)) HeldStep = 0;
}

// Room notes are drawn under the panels, straight onto the plan.
int32 SHomeformPanel::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Elements,
    int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
    if (const auto* Walker = Owner.Get())
    {
        TArray<TPair<FVector2D, FString>> Labels;
        Walker->PlanLabels(Labels);
        const FSlateFontInfo Font = PanelFont(11);
        const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        const float Scale = FMath::Max(.01f, Geometry.Scale);
        const FSlateBrush* White = FCoreStyle::Get().GetBrush("GenericWhiteBox");
        auto Local = [Scale](const FVector2D& Screen) { return FVector2f(static_cast<float>(Screen.X) / Scale, static_cast<float>(Screen.Y) / Scale); };
        auto Line = [&](const FVector2f& From, const FVector2f& To, const FLinearColor& Colour, float Thickness)
        { FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), TArray<FVector2f>{ From, To }, ESlateDrawEffect::None, Colour, true, Thickness); };
        auto Badge = [&](const FVector2f& Centre, const FString& Text, const FLinearColor& Ink, const FLinearColor& Paper)
        {
            const FVector2f Size(Measure->Measure(Text, Font));
            const FVector2f Corner = Centre - Size / 2 - FVector2f(5, 3);
            FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(Size + FVector2f(10, 6), FSlateLayoutTransform(Corner)), White, ESlateDrawEffect::None, Paper);
            FSlateDrawElement::MakeText(Elements, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Corner + FVector2f(5, 3))), Text, Font, ESlateDrawEffect::None, Ink);
        };
        if (Walker->bDesign)
        {
            // Gaps to the walls around the selected or newly placed piece.
            TArray<FHomeClearance> Gaps;
            Walker->Clearances(Gaps);
            for (const FHomeClearance& Gap : Gaps)
            {
                FVector2D From, To;
                if (!Walker->ScreenOf(Gap.From, From) || !Walker->ScreenOf(Gap.To, To)) continue;
                const bool bOverlap = Gap.Distance < 0;
                const FLinearColor Ink = bOverlap ? FLinearColor(.75f, .12f, .08f) : FLinearColor(.1f, .32f, .5f);
                Line(Local(From), Local(To), Ink, 1.5f);
                Badge((Local(From) + Local(To)) / 2, bOverlap ? FString::Printf(TEXT("重疊 %.1f cm"), -Gap.Distance) : FString::Printf(TEXT("%.1f cm"), Gap.Distance), Ink, FLinearColor(1, 1, 1, .92f));
            }
            // Arrows that pull one edge of a floor or wall.
            TArray<FHomeHandle> Handles;
            Walker->ResizeHandles(Handles);
            for (const FHomeHandle& Handle : Handles)
            {
                const FVector2f Tip = Local(Handle.Screen), Along(Handle.Along), Across(-Along.Y, Along.X);
                const FLinearColor Ink(.86f, .45f, .08f);
                Line(Local(Handle.Edge), Tip, Ink, 2.f);
                Line(Tip, Tip - Along * 9 + Across * 6, Ink, 2.f);
                Line(Tip, Tip - Along * 9 - Across * 6, Ink, 2.f);
                FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(FVector2f(8, 8), FSlateLayoutTransform(Tip - FVector2f(4, 4))), White, ESlateDrawEffect::None, Ink);
            }
            FVector2D Source; FString Text;
            if (Walker->LightMarker(Source, Text))
            {
                const FVector2f Point = Local(Source);
                const FLinearColor Ink(.71f, .47f, .11f);
                Line(Point - FVector2f(6, 0), Point + FVector2f(6, 0), Ink, 1.5f);
                Line(Point - FVector2f(0, 6), Point + FVector2f(0, 6), Ink, 1.5f);
                Line(Point + FVector2f(5, -5), Point + FVector2f(28, -30), Ink, 1.5f);
                const FVector2f Size(Measure->Measure(Text, Font));
                Badge(Point + FVector2f(28 + Size.X / 2 + 5, -30), Text, Ink, FLinearColor(1, .97f, .86f));
            }
        }
        for (const auto& Label : Labels)
        {
            const FVector2f Size(Measure->Measure(Label.Value, Font));
            const FVector2f Position(static_cast<float>(Label.Key.X) / Scale - Size.X / 2, static_cast<float>(Label.Key.Y) / Scale - Size.Y / 2);
            FSlateDrawElement::MakeText(Elements, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position)), Label.Value, Font, ESlateDrawEffect::None, FLinearColor(.05f, .06f, .055f));
        }
    }
    return SCompoundWidget::OnPaint(Args, Geometry, Culling, Elements, Layer + 1, Style, bParentEnabled);
}

FString SHomeformPanel::ListState(const AB09Walker& Walker) const
{
    if (LeftTab == 3) return TEXT("env:") + FHomeformDocument::String(Walker.World->Document.Root, TEXT("Panorama"))
        + (Walker.LightsOnly() ? TEXT(":only") : TEXT(":normal"));
    FString State = FString::FromInt(LeftTab) + FString::Join(Walker.SelectionIds(),TEXT("|"));
    for (const auto& Value : Walker.World->Document.Items())
    {
        const auto Item = Value->AsObject();
        State += FHomeformDocument::String(Item, TEXT("Id")).Left(6) + FHomeformDocument::String(Item, TEXT("Name")) + FHomeformDocument::String(Item, TEXT("LightSwitchName"))
            + (Walker.World->LightSwitchOn(Item) ? TEXT("1") : TEXT("0")) + (Walker.World->Document.IsLocked(Item) ? TEXT("L") : TEXT("-"));
        if (LeftTab == 1) State += FString::Printf(TEXT("%.2f,%.2f"), FHomeformDocument::Number(Item, TEXT("X")), FHomeformDocument::Number(Item, TEXT("Z")));
    }
    return State + (Walker.World->MasterLights() ? TEXT("M") : TEXT("m")) + (Walker.LightsOnly() ? TEXT("O") : TEXT("o"));
}

// Every piece under the room it stands in. A click selects it and brings the view to it;
// frozen structure, which the pointer looks through, can always be picked here.
void SHomeformPanel::BuildObjects(AB09Walker& Walker)
{
    TArray<FHomeRoomGroup> Groups;
    Walker.ObjectGroups(Groups);
    const FString Selected = Walker.SelectedId();
    for (const FHomeRoomGroup& Group : Groups)
    {
        TArray<TSharedPtr<FJsonObject>> Shown;
        for (const auto& Item : Group.Items) if (Query.IsEmpty() || FHomeformDocument::String(Item, TEXT("Name")).Contains(Query)) Shown.Add(Item);
        if (Shown.IsEmpty()) continue;
        const FString Title = TEXT("房間：") + Group.Name;
        const bool* Chosen = Opened.Find(Title);
        const bool bHoldsSelection = Shown.ContainsByPredicate([&Selected](const TSharedPtr<FJsonObject>& Item) { return FHomeformDocument::String(Item, TEXT("Id")) == Selected; });
        const bool bOpen = !Query.IsEmpty() || (Chosen ? *Chosen : Shown.Num() <= 8 || bHoldsSelection);
        Catalog->AddSlot().AutoHeight().Padding(0, 4, 0, 2)
        [
            SNew(SButton).IsFocusable(false).HAlign(HAlign_Left)
            .OnClicked_Lambda([this, Title, bOpen]() { Opened.Add(Title, !bOpen); bStale = true; return FReply::Handled(); })
            [ SNew(STextBlock).Font(PanelFont()).ColorAndOpacity(PanelAccent).Text(FText::FromString(FString::Printf(TEXT("%s  %s · %d"), bOpen ? TEXT("－") : TEXT("＋"), *Group.Name, Shown.Num()))) ]
        ];
        if (!bOpen) continue;
        for (const auto& Item : Shown)
        {
            const FString Id = FHomeformDocument::String(Item, TEXT("Id"));
            const FString Label = FString(Id == Selected ? TEXT("● ") : Walker.World->Document.ExtraSelection.Contains(Id) ? TEXT("○ ") : TEXT("")) + FHomeformDocument::String(Item, TEXT("Name"), TEXT("未命名")) + (Walker.World->Document.IsLocked(Item) ? TEXT("（凍結）") : TEXT(""));
            Catalog->AddSlot().AutoHeight().Padding(10, 1, 0, 1)
            [
                SNew(SButton).IsFocusable(false).HAlign(HAlign_Left)
                .OnClicked_Lambda([this, Id]() { if (auto* Target = Owner.Get())
                {
                    if (FSlateApplication::Get().GetModifierKeys().IsShiftDown()) Target->ToggleSelection(Id);
                    else Target->SelectAndFocus(Id);
                } return FReply::Handled(); })
                [ SNew(STextBlock).Font(PanelFont(10)).Text(FText::FromString(Label)) ]
            ];
        }
    }
    Catalog->AddSlot().AutoHeight().Padding(0, 8, 0, 8) [ Note(TEXT("點名稱定位物件，Shift＋點選可加入或移出多選，再到場景拖曳一起移動。")) ];
}

// One switch per lamp, with the master switch and the walk lighting mode above them.
void SHomeformPanel::BuildLights(AB09Walker& Walker)
{
    Catalog->AddSlot().AutoHeight().Padding(0, 4, 0, 2)
    [ Button([](AB09Walker& Target) { return Target.World && Target.World->MasterLights() ? FString(TEXT("總開關：開 (M)")) : FString(TEXT("總開關：關 (M)")); }, [](AB09Walker& Target) { Target.ToggleMasterLights(); }) ];
    Catalog->AddSlot().AutoHeight().Padding(0, 2, 0, 6)
    [ Button([](AB09Walker& Target) { return Target.LightsOnly() ? FString(TEXT("僅燈光照明：開 (B)")) : FString(TEXT("僅燈光照明：關 (B)")); }, [](AB09Walker& Target) { Target.ToggleLightsOnly(); }) ];
    TArray<TSharedPtr<FJsonObject>> Lights;
    Walker.LightItems(Lights);
    if (Walker.World && !Walker.World->MasterLights())
        Catalog->AddSlot().AutoHeight().Padding(0, 2, 0, 6)
        [ Note(TEXT("可單獨開燈，按 M 將全部開啟。")) ];
    if (Lights.IsEmpty()) Catalog->AddSlot().AutoHeight().Padding(0, 2) [ Note(TEXT("還沒有燈具。從目錄的「燈光」加入吸頂燈、燈條或燈具模型。")) ];
    const FString Selected = Walker.SelectedId();
    for (const auto& Item : Lights)
    {
        const FString Id = FHomeformDocument::String(Item, TEXT("Id"));
        FString Name = FHomeformDocument::String(Item, TEXT("LightSwitchName"));
        if (Name.TrimStartAndEnd().IsEmpty()) Name = FHomeformDocument::String(Item, TEXT("Name"), TEXT("燈具"));
        if (!Query.IsEmpty() && !Name.Contains(Query)) continue;
        const bool bOn = Walker.World->LightSwitchOn(Item);
        Catalog->AddSlot().AutoHeight().Padding(0, 1)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1)
            [
                SNew(SButton).IsFocusable(false).HAlign(HAlign_Left)
                .OnClicked_Lambda([this, Id]() { if (auto* Target = Owner.Get()) Target->SelectAndFocus(Id); return FReply::Handled(); })
                [ SNew(STextBlock).Font(PanelFont(10)).Text(FText::FromString((Id == Selected ? TEXT("● ") : TEXT("")) + Name)) ]
            ]
            + SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
            [ SNew(SBox).WidthOverride(52) [ Button(bOn ? TEXT("開") : TEXT("關"), [Id](AB09Walker& Target) { Target.ToggleLight(Id); }) ] ]
        ];
    }
    Catalog->AddSlot().AutoHeight().Padding(0, 8, 0, 8) [ Note(TEXT("點名稱可選取燈具；在右側的「開關名稱」可以替開關改名。")) ];
}

void SHomeformPanel::Filter(const FText& Text)
{
    CatalogPage = 0;
    if (CatalogScroll) CatalogScroll->ScrollToStart();
    Query = Text.ToString().TrimStartAndEnd();
    bStale = true;
}

void SHomeformPanel::SendAi()
{
    auto* Walker = Owner.Get();
    if (!Walker || !AiInput || Walker->bAiBusy) return;
    Walker->AskAi(AiInput->GetText().ToString());
    if (Walker->AiDraft.IsEmpty()) AiInput->SetText(FText::GetEmpty());
}

void SHomeformPanel::Tick(const FGeometry& Geometry, const double Time, const float DeltaTime)
{
    SCompoundWidget::Tick(Geometry, Time, DeltaTime);
    const auto* Walker = Owner.Get();
    if (!Walker || !Walker->World) return;
    if (CloudList && CloudSeen != Walker->CloudRevision)
    {
        CloudSeen = Walker->CloudRevision;
        CloudList->ClearChildren();
        for (const auto& Row : Walker->CloudRows)
            CloudList->AddSlot().AutoHeight().Padding(0, 3)
                [ Button(Row.Value, [Id = Row.Key](AB09Walker& W) { W.OpenCloud(Id); }) ];
        if (!Walker->CloudCursor.IsEmpty())
            CloudList->AddSlot().AutoHeight().Padding(0, 3)
                [ Button(TEXT("載入更多"), [](AB09Walker& W) { W.ListCloud(true); }) ];
    }
    if (AiList && AiSeen != Walker->AiRevision) RefreshAi(*Owner.Get());
    if (MakeList && MakeSeen != Walker->Maker.Revision) RefreshMake(*Owner.Get());
    TickAi(*Owner.Get());
    if (AiDraftDue && FPlatformTime::Seconds() >= AiDraftDue)
    {
        AiDraftDue = 0;
        if (!Walker->AiChat.IsEmpty()) Owner->SaveChat();
    }
    if (!HeldField.IsEmpty())
    {
        const auto Input = HeldInput.Pin();
        const auto& Slate = FSlateApplication::Get();
        const bool bPressed = HeldKey == EKeys::LeftMouseButton
            ? Slate.GetPressedMouseButtons().Contains(HeldKey)
            : Input && (Input->HasKeyboardFocus() || Input->HasFocusedDescendants());
        if (!bPressed || !Slate.IsActive()) EndFieldHold();
        else if (HeldStep != 0 && Time >= HeldNext) StepHeld(.08);
    }
    PumpPreviews();
    if (!MaterialTarget.IsEmpty() && (!Walker->bDesign || Walker->SelectedId() != MaterialSelection
        || MaterialProject.Pin() != Walker->World->Document.Root || MaterialRevision != Walker->World->CatalogRevision))
        CloseMaterials();
    const FString Key = InspectorState(*Walker) + TEXT("|") + FString::FromInt(Walker->World->CatalogRevision);
    if (Key != InspectorKey) { InspectorKey = Key; RebuildInspector(); }
    if (LeftTab != 0)
    {
        const FString State = ListState(*Walker);
        if (State != ListKey) { ListKey = State; bStale = true; }
    }
    if (!bStale && SeenRevision == Walker->World->CatalogRevision) return;
    SeenRevision = Walker->World->CatalogRevision;
    bStale = false;
    Rebuild();
}

void SHomeformPanel::Rebuild()
{
    auto* Walker = Owner.Get();
    if (!Catalog || !Walker || !Walker->World) return;
    AHomeformWorld& World = *Walker->World;
    Catalog->ClearChildren();
    CatalogFilters->ClearChildren();
    PreviewQueue.Reset();
    Previews.Reset();
    if (LeftTab == 4) { BuildPacks(World); return; }
    if (LeftTab == 1) { BuildObjects(*Walker); return; }
    if (LeftTab == 2) { BuildLights(*Walker); return; }
    if (LeftTab == 3)
    {
        using D = FHomeformDocument;
        Catalog->AddSlot().AutoHeight()[ Caption(TEXT("窗外環景")) ];
        if (auto* Texture = World.PanoramaPreview())
        {
            FSlateBrush Preview;
            Preview.DrawAs = ESlateBrushDrawType::Image;
            Preview.SetResourceObject(Texture);
            Preview.SetImageSize(FVector2D(260, 100));
            Preview.SetUVRegion(FBox2f(FVector2f(.35f,.35f), FVector2f(.65f,.58f)));
            auto Brush = FDeferredCleanupSlateBrush::CreateBrush(Preview);
            Catalog->AddSlot().AutoHeight().Padding(0,4)[ SNew(SBox).HeightOverride(100)
                [ SNew(SImage).Image_Lambda([Brush](){ return Brush->GetSlateBrush(); }) ] ];
        }
        else if (!D::String(World.Document.Root,TEXT("Panorama")).IsEmpty())
            Catalog->AddSlot().AutoHeight()[ Note(TEXT("無法載入景觀，請確認套件或重新選取。")) ];
        Catalog->AddSlot().AutoHeight().Padding(0,4)[ Note(TEXT("選景會切到日間。3D 俯視只見地面，請在漫遊中朝窗外看。")) ];
        if (Walker->LightsOnly())
            Catalog->AddSlot().AutoHeight()[ Button(TEXT("窗景已隱藏｜恢復一般照明 (B)"), [](AB09Walker& T){ T.ToggleLightsOnly(); }) ];
        Catalog->AddSlot().AutoHeight()[ Button([](AB09Walker& T){ return FString(T.bDay ? TEXT("日間｜切換夜間 (N)") : TEXT("夜間｜切換日間 (N)")); },
            [](AB09Walker& T){ T.ToggleDay(); }) ];
        auto Choice = [this](FString Id, FString Label)
        {
            Catalog->AddSlot().AutoHeight().Padding(0,2)[ Button(
                [Id, Label](AB09Walker& Target)
                {
                    return D::String(Target.World->Document.Root,TEXT("Panorama")) == Id ? FString(TEXT("● ")) + Label : Label;
                },
                [Id](AB09Walker& Target)
                {
                    Target.SelectPanorama(Id);
                }) ];
        };
        Choice(TEXT(""), TEXT("原始背景"));
        for (const auto& Photo : World.Panoramas) Choice(Photo.Id, Photo.Name);
        auto Adjust = [this](FString Field, FString Label, double Initial, double Step, double Low, double High)
        {
            auto Change = [=](AB09Walker& Target, double Delta)
            {
                auto& Doc = Target.World->Document;
                double Value = Delta == 0 ? Initial : D::Number(Doc.Root,Field,Initial) + Delta;
                Doc.BeginChange();
                if (Field == TEXT("PanoramaYaw")) Value = FRotator::NormalizeAxis(Value);
                Doc.Root->SetNumberField(Field, FMath::Clamp(Value, Low, High));
                Doc.CommitChange();
                Target.World->ApplyPanorama();
            };
            Catalog->AddSlot().AutoHeight().Padding(0,4)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("−"), [=](AB09Walker& T){ Change(T,-Step); }) ]
                + SHorizontalBox::Slot().FillWidth(1)[ Button([=](AB09Walker& T){
                    return Label + TEXT(" ") + FString::SanitizeFloat(D::Number(T.World->Document.Root,Field,Initial),0);
                }, [=](AB09Walker& T){ Change(T,0); }) ]
                + SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("+"), [=](AB09Walker& T){ Change(T,Step); }) ]
            ];
        };
        if (!World.Panoramas.IsEmpty())
        {
            Adjust(TEXT("PanoramaYaw"), TEXT("旋轉 °"), 0, 15, -180, 180);
            Catalog->AddSlot().AutoHeight().Padding(0,2)[ Button(TEXT("將景觀正面對準目前視角"), [](AB09Walker& T)
            {
                auto* PC = Cast<APlayerController>(T.GetController());
                if (!PC) return;
                FVector Eye;
                FRotator Facing;
                PC->GetPlayerViewPoint(Eye, Facing);
                auto& Doc = T.World->Document;
                Doc.BeginChange();
                Doc.Root->SetNumberField(TEXT("PanoramaYaw"), FRotator::NormalizeAxis(-Facing.Yaw));
                Doc.CommitChange();
                T.World->ApplyPanorama();
            }) ];
            Catalog->AddSlot().AutoHeight().Padding(0,2)[ Button([](AB09Walker& T)
            {
                return FString(D::Boolean(T.World->Document.Root, TEXT("PanoramaFollowSun"), true)
                    ? TEXT("日光跟隨景觀：開") : TEXT("日光跟隨景觀：關"));
            }, [](AB09Walker& T)
            {
                auto& Doc = T.World->Document;
                Doc.SetRootBoolean(TEXT("PanoramaFollowSun"), !D::Boolean(Doc.Root, TEXT("PanoramaFollowSun"), true));
                T.World->ApplyPanorama();
            }) ];
            Adjust(TEXT("PanoramaBrightness"), TEXT("亮度 ×"), 1, .1, .1, 3);
            Catalog->AddSlot().AutoHeight()[ Note(TEXT("點中間數值可還原預設。")) ];
        }
        Catalog->AddSlot().AutoHeight().Padding(0,10)[ Button(TEXT("安裝環境套件 ZIP…"), [](AB09Walker& Target){ Target.BrowsePack(); }) ];
        return;
    }
    const auto Matches = [this](const FString& Name) { return Query.IsEmpty() || Name.Contains(Query); };
    auto PieceTile = [this](const FPiece& Piece)
    {
        const FString Kind = Piece.Kind, Name = Piece.Name;
        return Tile(Name, TEXT("加入") + Name, [Kind, Name](AB09Walker& Target) { Target.PlaceBuiltin(Kind, Name); });
    };
    auto AddTiles = [](SVerticalBox& Parent, const TArray<TSharedRef<SWidget>>& Tiles)
    {
        const TSharedRef<SWrapBox> Wrap = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4, 4));
        for (const auto& Widget : Tiles) Wrap->AddSlot() [ Widget ];
        Parent.AddSlot().AutoHeight().Padding(0, 2, 0, 6) [ Wrap ];
    };
    auto Heading = [this](const FString& Title) { Catalog->AddSlot().AutoHeight().Padding(0, 8, 0, 2) [ Caption(Title) ]; };
    auto FilterHeading = [this](const FString& Title) { CatalogFilters->AddSlot().AutoHeight().Padding(0, 8, 0, 2) [ Caption(Title) ]; };
    auto Choices = [&](const TArray<FString>& Options, bool bRooms)
    {
        TArray<TSharedRef<SWidget>> Buttons;
        for (const FString& Option : Options)
        {
            const bool Active = (bRooms ? RoomFilter : KindFilter) == Option;
            Buttons.Add(SNew(SButton).IsFocusable(false)
                .ButtonStyle(&PanelChip()).ButtonColorAndOpacity(Active ? PanelAccent : PanelChipOff)
                .OnClicked_Lambda([this,Option,bRooms]()
                {
                    if (bRooms) { RoomFilter=Option; KindFilter.Reset(); }
                    else KindFilter=Option;
                    CatalogPage=0; bStale=true; CatalogScroll->ScrollToStart();
                    return FReply::Handled();
                })
                [ SNew(STextBlock).Font(PanelFont(10)).ColorAndOpacity(Active ? PanelBack : PanelInk)
                    .Text(FText::FromString(Option.IsEmpty() ? TEXT("全部") : Option)) ]);
        }
        AddTiles(*CatalogFilters, Buttons);
    };
    FilterHeading(TEXT("區域"));
    Choices({TEXT(""),TEXT("客廳"),TEXT("餐廳"),TEXT("主臥室"),TEXT("書房"),TEXT("廚房"),TEXT("玄關"),TEXT("陽台")},true);
    // What the user built comes with its own filter, once there is something in it.
    const FString Mine = TEXT("我的家具");
    TArray<FString> Kinds = {TEXT("")};
    if (World.Installed.ContainsByPredicate([](const auto& Entry) { return FHomeformMaker::IsMine(Entry.Pack); })) Kinds.Add(Mine);
    bool bMine = false;
    TArray<const FHomeformCatalogEntry*> Results;
    TArray<TSharedRef<SWidget>> Basic;
    TArray<FString> Terms;
    Query.ParseIntoArrayWS(Terms);
    auto Accept = [&](const FString& Name,const FString& Type,const FString& Id,const TSharedPtr<FJsonObject>& Props=nullptr)
    {
        const auto Group=Classify(Name,Type);
        if (KindFilter==Mine) { if (!bMine) return false; }
        else if (!RoomFilter.IsEmpty() && !Group.Rooms.Contains(RoomFilter)) return false;
        Kinds.AddUnique(Group.Kind);
        if (!KindFilter.IsEmpty() && KindFilter!=Mine && KindFilter!=Group.Kind) return false;
        FString Search=Name+TEXT(" ")+Group.Kind+TEXT(" ")+Group.Rooms+TEXT(" ")+Id;
        TArray<FString> Tags;
        if (Props && Props->TryGetStringArrayField(TEXT("tags"),Tags)) Search+=TEXT(" ")+FString::Join(Tags,TEXT(" "));
        for (const auto& Term : Terms) if (!Search.Contains(Term)) return false;
        return true;
    };
    // An open shape is reached by opening its model, never placed on its own.
    for (const auto& Entry : World.Installed)
        if (bMine = FHomeformMaker::IsMine(Entry.Pack); !AHomeformWorld::IsVariant(Entry) && Accept(Entry.Name,FHomeformDocument::String(Entry.Properties,TEXT("type")),Entry.Id,Entry.Properties)) Results.Add(&Entry);
    const FPiece Furniture[] = {
        {TEXT("chair"),TEXT("椅子")},{TEXT("sofa"),TEXT("沙發")},{TEXT("bed"),TEXT("床")},{TEXT("table"),TEXT("桌子")},
        {TEXT("cabinet"),TEXT("廚櫃")},{TEXT("sink"),TEXT("水槽")},{TEXT("cooktop"),TEXT("爐台")},{TEXT("fridge"),TEXT("冰箱")},
        {TEXT("light"),TEXT("吸頂燈")},{TEXT("lightstrip"),TEXT("燈條")}
    };
    bMine = false;
    for (const auto& Piece : Furniture) if (Accept(Piece.Name,Piece.Kind,Piece.Kind)) Basic.Add(PieceTile(Piece));
    if (!Kinds.Contains(KindFilter)) { KindFilter.Reset(); bStale=true; }
    FilterHeading(TEXT("家具別"));
    Choices(Kinds,false);
    constexpr int32 PageSize=8;
    const int32 Pages=FMath::Max(1,FMath::DivideAndRoundUp(Results.Num(),PageSize));
    CatalogPage=FMath::Clamp(CatalogPage,0,Pages-1);
    auto Pager = [&]()
    {
        Catalog->AddSlot().AutoHeight().Padding(0,4)
        [ SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).IsEnabled(CatalogPage>0)
                [ Button(TEXT("上一頁"),[this](AB09Walker&){ --CatalogPage; bStale=true; CatalogScroll->ScrollToStart(); }) ] ]
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).HAlign(HAlign_Center)
                [ Note(FString::Printf(TEXT("%d 件   %d / %d"),Results.Num(),CatalogPage+1,Pages)) ]
            + SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).IsEnabled(CatalogPage+1<Pages)
                [ Button(TEXT("下一頁"),[this](AB09Walker&){ ++CatalogPage; bStale=true; CatalogScroll->ScrollToStart(); }) ] ] ];
    };
    if (Pages>1) Pager();
    TArray<TSharedRef<SWidget>> Cards;
    for (int32 I=CatalogPage*PageSize; I<FMath::Min(Results.Num(),(CatalogPage+1)*PageSize); ++I)
    {
        const auto& E=*Results[I];
        const FString File=E.GlbPath, Id=E.Id;
        Previews.Add(File);
        if (!PreviewTask.IsValid() || File!=LoadingPreview) PreviewQueue.AddUnique(File);
        const FString Size=FString::Printf(TEXT("%.0f × %.0f × %.0f cm"),E.Size.X,E.Size.Y,E.Size.Z);
        Cards.Add(SNew(SBox).WidthOverride(131).HeightOverride(180)
            [ SNew(SButton).IsFocusable(false).ContentPadding(4).ToolTipText(FText::FromString(E.Name+TEXT("\n寬 × 深 × 高  ")+Size))
                .OnClicked_Lambda([this,Id](){ if (auto* Target=Owner.Get()) Target->PlaceModel(Id); return FReply::Handled(); })
                [ SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                    [ SNew(SBox).WidthOverride(116).HeightOverride(116)
                        [ SNew(SImage).Image_Lambda([this,File]() -> const FSlateBrush*
                            { return Previews.FindRef(File).Get(); }) ] ]
                    + SVerticalBox::Slot().FillHeight(1).VAlign(VAlign_Center)
                        [ SNew(STextBlock).Font(PanelFont(10)).Text(FText::FromString(E.Name)).AutoWrapText(true)
                            .OverflowPolicy(ETextOverflowPolicy::Ellipsis).Justification(ETextJustify::Center) ]
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ Note(Size) ]
                ] ]);
    }
    if (!Cards.IsEmpty()) AddTiles(*Catalog, Cards);
    if (Pages>1) Pager();

    if (!Basic.IsEmpty()) { Heading(TEXT("基本元件")); AddTiles(*Catalog, Basic); }
    bool HasResults = !Cards.IsEmpty() || !Basic.IsEmpty();
    if (RoomFilter.IsEmpty() && KindFilter.IsEmpty())
    {
        TArray<TSharedRef<SWidget>> Tools;
        const FPiece Structure[] = {{TEXT("floorzone"),TEXT("地板區域")},{TEXT("ceilingpanel"),TEXT("天花板")},{TEXT("wall"),TEXT("牆")},{TEXT("column"),TEXT("柱子")},{TEXT("beam"),TEXT("橫樑")},{TEXT("doorway"),TEXT("門")},{TEXT("slidingdoor"),TEXT("拉門")},{TEXT("windowwall"),TEXT("窗")},{TEXT("person"),TEXT("人物 170 cm")}};
        for (const auto& Piece : Structure) if (Matches(Piece.Name)) Tools.Add(PieceTile(Piece));
        if (!Tools.IsEmpty()) { HasResults=true; Heading(TEXT("結構與人物")); AddTiles(*Catalog, Tools); }
    }

    if (!HasResults) Catalog->AddSlot().AutoHeight()[ Note(TEXT("沒有符合的家具，請更換篩選條件。")) ];
}

void SHomeformPanel::BuildPacks(AHomeformWorld& World)
{
    auto Heading = [this](const FString& Title) { Catalog->AddSlot().AutoHeight().Padding(0, 8, 0, 2) [ Caption(Title) ]; };
    Heading(TEXT("已安裝的物件套件"));
    const TArray<FHomeformPack> Installed = World.Packs.Latest();
    // The application ships with no furniture; this is where a new user finds it.
    if (Installed.IsEmpty())
    {
        Catalog->AddSlot().AutoHeight().Padding(0, 2) [ Note(TEXT("還沒有安裝套件。家具套件需要另外下載，安裝後會出現在目錄的分類中。")) ];
        Catalog->AddSlot().AutoHeight().Padding(0, 2) [ Button(TEXT("下載家具套件…"), [](AB09Walker& Target) { Target.OpenUpdates(); }) ];
    }
    for (const FHomeformPack& Pack : Installed)
    {
        const FString Id = Pack.Id;
        Catalog->AddSlot().AutoHeight().Padding(0, 2)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
            [
                SNew(STextBlock).Font(PanelFont(10)).ColorAndOpacity(PanelInk).AutoWrapText(true)
                .Text(FText::FromString(FString::Printf(TEXT("%s\n版本 %s · %d 個物件"), *Pack.Name, *Pack.Version, Pack.Models.Num())))
            ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)
            [
                Button([Id](AB09Walker& Target) { return Target.RemovalCandidate == Id ? FString(TEXT("確定移除")) : FString(TEXT("移除")); },
                    [Id](AB09Walker& Target) { Target.RemovePack(Id); })
            ]
        ];
    }
    bool bOffered = false;
    for (const FHomeformPack& Pack : World.BundledPacks())
    {
        const FHomeformPack* Have = Installed.FindByPredicate([&Pack](const FHomeformPack& Other) { return Other.Id == Pack.Id; });
        if (Have && FHomeformPackStore::CompareVersions(Have->Version, Pack.Version) >= 0) continue;
        if (!bOffered) { Heading(TEXT("可安裝的套件")); bOffered = true; }
        const FString Path = Pack.Directory;
        Catalog->AddSlot().AutoHeight().Padding(0, 2)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
            [
                SNew(STextBlock).Font(PanelFont(10)).ColorAndOpacity(PanelInk).AutoWrapText(true)
                .Text(FText::FromString(FString::Printf(TEXT("%s\n版本 %s · %d 個物件"), *Pack.Name, *Pack.Version, Pack.Models.Num())))
            ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)
            [ Button(Have ? TEXT("更新") : TEXT("安裝"), [Path](AB09Walker& Target) { Target.InspectPack(Path); }) ]
        ];
    }
    Catalog->AddSlot().AutoHeight().Padding(0, 8, 0, 2) [ Button(TEXT("安裝物件、材質或環境套件…"), [](AB09Walker& Target) { Target.BrowsePack(); }) ];
    Catalog->AddSlot().AutoHeight().Padding(0, 2, 0, 8) [ Note(TEXT("環境與材質包請選 ZIP。物件包可選 ZIP 或 catalog.json。\n安裝位置：") + World.Packs.Root) ];
}

namespace
{
FString UpdateLine(const AB09Walker& Walker, int32 Index)
{
    if (!Walker.Updates.IsValidIndex(Index)) return FString();
    const FHomeUpdate& Update = Walker.Updates[Index];
    return FString::Printf(TEXT("%s　%s %s（%.1f MB）"), Update.Kind == TEXT("app") ? TEXT("主程式") : Update.Kind == TEXT("materials") ? TEXT("材質包") : TEXT("物件套件"), *Update.Name, *Update.Version, Update.Size / 1048576.0);
}
}

void SHomeformPanel::Construct(const FArguments& Arguments, AB09Walker* InOwner)
{
    Owner = InOwner;
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformScenerySmoke"))) LeftTab = 3;
    const auto DesignOnly = [this]() { auto* Walker = Owner.Get(); return Walker && Walker->bDesign ? EVisibility::Visible : EVisibility::Collapsed; };
    const auto WalkOnly = [this]() { auto* Walker = Owner.Get(); return Walker && !Walker->bDesign && (Walker->bFreeWalk || !Walker->WalkPersonId.IsEmpty()) ? EVisibility::Visible : EVisibility::Collapsed; };
    const auto PackOnly = [this]() { auto* Walker = Owner.Get(); return Walker && Walker->bPendingPack ? EVisibility::Visible : EVisibility::Collapsed; };
    const auto HasSelection = [this]() { auto* Walker = Owner.Get(); return Walker && Walker->SelectedItem().IsValid(); };
    const auto LightOnly = [this]() { auto* Walker = Owner.Get(); return Walker && Walker->SelectedHasLight() ? EVisibility::Visible : EVisibility::Collapsed; };
    const FSlateBrush* Back = FCoreStyle::Get().GetBrush("GenericWhiteBox");
    // Reserve a row above the sidebars when they would overlap the view switcher.
    const auto SidebarInset = [this]()
    {
        const float Width = GetCachedGeometry().GetLocalSize().X;
        return FMargin(0, Width < 1064.f ? 52.f : 0.f, 0, 0);
    };
    auto ViewTab = [this](const FString& Label, EHomeView Which, TFunction<void(AB09Walker&)> Action)
    { return Button([Label, Which](AB09Walker& Walker) { return (Walker.View == Which ? TEXT("● ") : TEXT("")) + Label; }, Action); };

    auto StepButton = [this](int32 Index, int32 Direction)
    {
        return SNew(SButton).IsFocusable(false).ContentPadding(FMargin(0, 2)).HAlign(HAlign_Center)
            .OnClicked_Lambda([this, Index, Direction]()
            {
                if (auto* W = Owner.Get()) W->ChangePhotoSetting(Index, Direction);
                return FReply::Handled();
            })
            [ SNew(STextBlock).Font(PanelFont()).Text(FText::FromString(Direction > 0 ? TEXT("+") : TEXT("-"))) ];
    };
    auto PhotoControls = SNew(SVerticalBox);
    for (int32 Index = 0; Index < 7; ++Index)
    {
        PhotoControls->AddSlot().AutoHeight().Padding(0, Index == 5 ? 9 : 2, 0, 2)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth() [ SNew(SBox).WidthOverride(32) [ StepButton(Index, -1) ] ]
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
            [
                SNew(STextBlock).Font(PanelFont()).ColorAndOpacity(PanelInk).Justification(ETextJustify::Center)
                .Text_Lambda([this, Index]() { return Owner.IsValid() ? FText::FromString(Owner->PhotoSetting(Index)) : FText::GetEmpty(); })
            ]
            + SHorizontalBox::Slot().AutoWidth() [ SNew(SBox).WidthOverride(32) [ StepButton(Index, 1) ] ]
        ];
    }
    PhotoControls->AddSlot().AutoHeight().Padding(0, 4)
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1) [ Button([](AB09Walker& W) { return FString(W.HasPhotoBookmark() ? TEXT("覆寫機位") : TEXT("記錄機位")); }, [](AB09Walker& W) { W.PhotoBookmark(true); }) ]
        + SHorizontalBox::Slot().FillWidth(1).Padding(4,0,0,0) [ Button(TEXT("套用機位"), [](AB09Walker& W) { W.PhotoBookmark(false); }) ]
    ];
    PhotoControls->AddSlot().AutoHeight().Padding(0, 2) [ Button([](AB09Walker& W) { return FString(W.bLevelPhoto ? TEXT("垂直校正 · 開") : TEXT("垂直校正 · 關")); }, [](AB09Walker& W) { W.ChangePhotoSetting(7, 1); }) ];
    PhotoControls->AddSlot().AutoHeight().Padding(0, 2) [ Button(TEXT("重設鏡頭與色調"), [](AB09Walker& W) { W.ChangePhotoSetting(8, 1); }) ];
    PhotoControls->AddSlot().AutoHeight().Padding(0, 2) [ Button([](AB09Walker& W) { return FString(W.bPhotoLED ? TEXT("下照燈槽 · 逐顆 LED 60 顆/m") : TEXT("下照燈槽 · 分段照明")); }, [](AB09Walker& W) { W.TogglePhotoLED(); }) ];
    PhotoControls->AddSlot().AutoHeight().Padding(0, 10, 0, 2) [ Button(TEXT("輸出 PNG  ·  空白鍵"), [](AB09Walker& W) { W.ShootPhoto(); }) ];
    PhotoControls->AddSlot().AutoHeight().Padding(0, 2) [ Button(TEXT("開啟照片資料夾"), [](AB09Walker& W) { W.OpenPhotos(); }) ];
    // Every offered update gets a row; the list scrolls when it is long.
    const TSharedRef<SVerticalBox> UpdateRows = SNew(SVerticalBox);
    for (int32 Index = 0; Index < 40; ++Index)
        UpdateRows->AddSlot().AutoHeight().Padding(0, 3)
        [
            SNew(SHorizontalBox).Visibility_Lambda([this, Index]() { auto* Walker = Owner.Get(); return Walker && Walker->Updates.IsValidIndex(Index) ? EVisibility::Visible : EVisibility::Collapsed; })
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
            [ SNew(STextBlock).Font(PanelFont()).ColorAndOpacity(PanelInk).AutoWrapText(true).Text_Lambda([this, Index]() { auto* Walker = Owner.Get(); return Walker ? FText::FromString(UpdateLine(*Walker, Index)) : FText::GetEmpty(); }) ]
            + SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 12, 0)
            [ SNew(SBox).WidthOverride(120) [ Button([Index](AB09Walker& Walker) { return FString(Walker.Updates.IsValidIndex(Index) && Walker.Updates[Index].bInstalled ? TEXT("下載並更新") : TEXT("下載並安裝")); }, [Index](AB09Walker& Walker) { Walker.InstallUpdate(Index); }) ] ]
        ];
    ChildSlot
    [
        SNew(SOverlay).Visibility_Lambda([this]() { return Owner.IsValid() && Owner->bHidePhotoUI ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })
        + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Fill).Padding(12, 12, 12, 56)
        [
            SNew(SBox).WidthOverride(312).Padding_Lambda(SidebarInset).Visibility_Lambda(DesignOnly)
            [
                SNew(SHomeformPanelBorder).BorderImage(Back).BorderBackgroundColor(PanelBack).Padding(10)
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 2, 0) [ Button(TEXT("新增"), [this](AB09Walker&) { bNewMenu = !bNewMenu; }) ]
                        + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 2, 0) [ Button(TEXT("開啟"), [this](AB09Walker& Walker) { bNewMenu = false; Walker.RequestProject(TEXT("open")); }) ]
                        + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 2, 0) [ Button(TEXT("儲存"), [](AB09Walker& Walker) { Walker.SaveProject(); }) ]
                        + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 2, 0) [ Button(TEXT("另存"), [](AB09Walker& Walker) { Walker.SaveProjectAs(); }) ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight()
                        [ Button(TEXT("開啟雲端設計稿"), [this](AB09Walker& W) { bNewMenu = false; W.ListCloud(); }) ]


                        + SVerticalBox::Slot().AutoHeight()
                        [
                        SNew(SVerticalBox).Visibility_Lambda([this]() { return bNewMenu ? EVisibility::Visible : EVisibility::Collapsed; })
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 1) [ Button(TEXT("空白房間"), [this](AB09Walker& Walker) { bNewMenu = false; Walker.RequestProject(TEXT("new:empty")); }) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 1) [ Button(TEXT("B9 範例平面圖"), [this](AB09Walker& Walker) { bNewMenu = false; Walker.RequestProject(TEXT("new:b9")); }) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 1) [ Button(TEXT("B03F07 平面圖"), [this](AB09Walker& Walker) { bNewMenu = false; Walker.RequestProject(TEXT("new:b03f07")); }) ]
                        ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 2, 0) [ Button([this](AB09Walker&) { return FString(LeftTab == 0 ? TEXT("● 目錄") : TEXT("目錄")); }, [this](AB09Walker&) { LeftTab = 0; bStale = true; }) ]
                        + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 2, 0) [ Button([this](AB09Walker&) { return FString(LeftTab == 1 ? TEXT("● 物件") : TEXT("物件")); }, [this](AB09Walker&) { LeftTab = 1; bStale = true; }) ]
                        + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 0, 0) [ Button([this](AB09Walker&) { return FString(LeftTab == 2 ? TEXT("● 燈源") : TEXT("燈源")); }, [this](AB09Walker&) { LeftTab = 2; bStale = true; }) ]
                        + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 0, 0) [ Button([this](AB09Walker&) { return FString(LeftTab == 3 ? TEXT("● 環境") : TEXT("環境")); }, [this](AB09Walker&) { LeftTab = 3; bStale = true; }) ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 6)
                    [ SNew(SEditableTextBox).Visibility_Lambda([this]{ return LeftTab >= 3 ? EVisibility::Collapsed : EVisibility::Visible; }).Font(PanelFont()).HintText(FText::FromString(TEXT("搜尋名稱、區域或家具別，例如 客廳 桌子"))).OnTextChanged(this, &SHomeformPanel::Filter) ]
                    + SVerticalBox::Slot().AutoHeight() [ SAssignNew(CatalogFilters, SVerticalBox) ]
                    + SVerticalBox::Slot().FillHeight(1)
                    [ SAssignNew(CatalogScroll,SScrollBox) + SScrollBox::Slot() [ SAssignNew(Catalog, SVerticalBox) ] ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
                    [ SNew(SBox).Visibility_Lambda([this]{ return LeftTab == 4 ? EVisibility::Collapsed : EVisibility::Visible; })
                        [ Note(TEXT("點選物件後移動滑鼠，左鍵放下，右鍵取消。")) ] ]
                    + SVerticalBox::Slot().AutoHeight()
                    [ SNew(SBox).Visibility_Lambda([this]{ return LeftTab == 0 || LeftTab == 4 ? EVisibility::Visible : EVisibility::Collapsed; })
                        [ Button([this](AB09Walker&){ return FString(LeftTab == 4 ? TEXT("返回目錄") : TEXT("安裝與管理套件")); },
                            [this](AB09Walker&){ LeftTab = LeftTab == 4 ? 0 : 4; bStale = true; CatalogScroll->ScrollToStart(); }) ] ]
                ]
            ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(12)
        [
            SNew(SBox).WidthOverride(240).Padding_Lambda(SidebarInset).Visibility_Lambda(WalkOnly)
            [
                SNew(SBorder).BorderImage(Back).BorderBackgroundColor(PanelBack).Padding(8)
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()
                    [
                        SNew(SBox).Visibility_Lambda([this]() { return Owner.IsValid() && Owner->bFreeWalk ? EVisibility::Visible : EVisibility::Collapsed; })
                        [ Button([](AB09Walker& W) { return FString(W.bPhoto ? TEXT("返回漫遊 (Esc)") : TEXT("攝影模式 (C)")); }, [](AB09Walker& W) { W.TogglePhoto(); }) ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)
                    [
                        SNew(SBox).MaxDesiredHeight(390).Visibility_Lambda([this]() { return Owner.IsValid() && Owner->bPhoto ? EVisibility::Visible : EVisibility::Collapsed; })
                        [ SNew(SScrollBox) + SScrollBox::Slot() [ PhotoControls ] ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0,4)
                    [ Button([](AB09Walker& T){ return FString(T.bDay ? TEXT("日間｜切換夜間 (N)") : TEXT("夜間｜切換日間 (N)")); },
                        [](AB09Walker& T){ T.ToggleDay(); }) ]
                    + SVerticalBox::Slot().AutoHeight() [ Button(TEXT("返回編輯 (P)"), [](AB09Walker& Walker) { Walker.ToggleWalk(); }) ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
                    [
                        Button([](AB09Walker& Walker) { return Walker.LightsOnly() ? FString(TEXT("照明：僅燈光 (B)")) : FString(TEXT("照明：一般補光 (B)")); },
                            [](AB09Walker& Walker) { Walker.ToggleLightsOnly(); })
                    ]
                ]
            ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Fill).Padding(12, 12, 12, 56)
        [
            SNew(SBox).WidthOverride(300).Padding_Lambda(SidebarInset).Visibility_Lambda([this]() { auto* W = Owner.Get(); return W && W->bDesign && !(W->AiShown() && AiCoversInspector()) ? EVisibility::Visible : EVisibility::Collapsed; })
            [
                SNew(SHomeformPanelBorder).BorderImage(Back).BorderBackgroundColor(PanelBack).Padding(10)
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().FillHeight(1)
                    [ SNew(SScrollBox) + SScrollBox::Slot() [ SAssignNew(Inspector, SVerticalBox) ] ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0) [ Caption(TEXT("專案")) ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
                    [
                        SNew(SEditableTextBox).Font(PanelFont()).ToolTipText(FText::FromString(TEXT("專案名稱")))
                        .Text_Lambda([this]() { auto* Walker = Owner.Get(); return Walker && Walker->World ? FText::FromString(Walker->World->ProjectName()) : FText::GetEmpty(); })
                        .OnTextCommitted_Lambda([this](const FText& Text, ETextCommit::Type Commit) { if (auto* Walker = Owner.Get()) if (Commit != ETextCommit::OnCleared) Walker->SetProjectName(Text.ToString()); })
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 2, 0) [ Button(TEXT("復原"), [](AB09Walker& Walker) { Walker.UndoEdit(); }) ]
                        + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 2, 0) [ Button(TEXT("重做"), [](AB09Walker& Walker) { Walker.RedoEdit(); }) ]
                        + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 0, 0) [ Button(TEXT("儲存"), [](AB09Walker& Walker) { Walker.SaveProject(); }) ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 2)
                    [
                        Button([](AB09Walker& Walker) { return Walker.World && Walker.World->Document.StructuresLocked() ? FString(TEXT("結構已凍結｜解除 (U)")) : FString(TEXT("結構可編輯｜凍結 (U)")); },
                            [](AB09Walker& Walker) { Walker.ToggleStructureLock(); })
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 2)
                    [
                        Button([](AB09Walker& Walker) { return Walker.World && Walker.World->MasterLights() ? FString(TEXT("燈具總開關：開 (M)")) : FString(TEXT("燈具總開關：關 (M)")); },
                            [](AB09Walker& Walker) { Walker.ToggleMasterLights(); })
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 2)
                    [
                        Button([](AB09Walker& Walker) { return Walker.LightsOnly() ? FString(TEXT("3D 照明：僅燈光｜改為一般 (B)")) : FString(TEXT("3D 照明：一般補光｜改為僅燈光 (B)")); },
                            [](AB09Walker& Walker) { Walker.ToggleLightsOnly(); })
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 2)
                    [
                        Button([](AB09Walker& Walker) { return Walker.bHighQuality ? FString(TEXT("畫質：高畫質｜改為標準 (G)")) : FString(TEXT("畫質：標準｜改為高畫質 (G)")); },
                            [](AB09Walker& Walker) { Walker.SetHighQuality(!Walker.bHighQuality); })
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 2) [ Button(TEXT("回到房間 (Home)"), [](AB09Walker& Walker) { Walker.ResetRoomView(); }) ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 2) [ Button(TEXT("檢查更新"), [](AB09Walker& Walker) { Walker.OpenUpdates(); }) ]
                    // Online services are opt-in.
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 2) [ Button(TEXT("關閉程式"), [](AB09Walker& Walker) { Walker.RequestProject(TEXT("quit")); }) ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 2) [ Button([](AB09Walker& Walker) { return FString(Walker.IsOffline() ? TEXT("離線模式｜登入帳號") : TEXT("登出並離開")); },
                        [](AB09Walker& Walker) { Walker.AccountAction(); }) ]
                ]
            ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Fill).Padding(8, 62, 322, 36)
        [
            SNew(SBox).WidthOverride(398).Visibility_Lambda([this](){ return MaterialTarget.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
            [
                SNew(SHomeformPanelBorder).BorderImage(Back).BorderBackgroundColor(FLinearColor(.025f,.035f,.045f,.99f)).Padding(12)
                [ SAssignNew(MaterialHost,SBox) ]
            ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 12, 0, 0)
        [
            SNew(SBox).WidthOverride(400).HeightOverride(44)
            .Visibility_Lambda([this]()
            {
                const auto* W = Owner.Get();
                return W && (W->bDesign || W->bFreeWalk) ? EVisibility::Visible : EVisibility::Collapsed;
            })
            [
                SNew(SHomeformPanelBorder).BorderImage(Back).BorderBackgroundColor(PanelBack).Padding(6)
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 2, 0) [ ViewTab(TEXT("平面"), EHomeView::Plan, [](AB09Walker& Walker) { Walker.ShowPlan(); }) ]
                    + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 2, 0) [ ViewTab(TEXT("3D"), EHomeView::Orbit, [](AB09Walker& Walker) { Walker.ShowOrbit(); }) ]
                    + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 0, 0) [ ViewTab(TEXT("自由漫遊"), EHomeView::Walk, [](AB09Walker& Walker) { if (!Walker.bFreeWalk) Walker.ToggleWalk(); }) ]
                    + SHorizontalBox::Slot().FillWidth(1).Padding(6, 0, 0, 0)
                    [ Button([](AB09Walker& T){ return FString(T.bDay ? TEXT("日間 (N)") : TEXT("夜間 (N)")); },
                        [](AB09Walker& T){ T.ToggleDay(); }) ]
                ]
            ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom)
        [
            SNew(SBox).Visibility(EVisibility::SelfHitTestInvisible)
            .Padding_Lambda([this](){ return FMargin(12, 0, Owner.IsValid() && Owner->bDesign && !AiCoversInspector() ? 324 : 12, 128); })
            [ AiPanel() ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom)
        [
            SNew(SBox).Visibility(EVisibility::SelfHitTestInvisible)
            .Padding_Lambda([this](){ return FMargin(0, 0, Owner.IsValid() && Owner->bDesign ? 318 : 6, 50); })
            [ AiOrb() ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SBox).WidthOverride(460).Visibility_Lambda(PackOnly)
            [
                SNew(SHomeformPanelBorder).BorderImage(Back).BorderBackgroundColor(FLinearColor(.025f, .035f, .045f, .98f)).Padding(18)
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight() [ Caption(TEXT("安裝物件、材質或環境套件")) ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 10)
                    [
                        SNew(STextBlock).Font(PanelFont()).ColorAndOpacity(PanelInk).AutoWrapText(true)
                        .Text_Lambda([this]()
                        {
                            auto* Walker = Owner.Get();
                            if (!Walker || !Walker->World) return FText::GetEmpty();
                            const FHomeformPack& Pack = Walker->PendingPack;
                            return FText::FromString(Pack.Summary() + TEXT("\n安裝位置：") + Pack.Directory);
                        })
                    ]
                    + SVerticalBox::Slot().AutoHeight()
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 4, 0) [ Button(TEXT("安裝"), [](AB09Walker& Walker) { Walker.InstallPendingPack(); }) ]
                        + SHorizontalBox::Slot().FillWidth(1).Padding(4, 0, 0, 0) [ Button(TEXT("取消"), [](AB09Walker& Walker) { Walker.CancelPendingPack(); }) ]
                    ]
                ]
            ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SBox).WidthOverride(560).Visibility_Lambda([this]() { auto* Walker = Owner.Get(); return Walker && Walker->bUpdatesOpen ? EVisibility::Visible : EVisibility::Collapsed; })
            [
                SNew(SHomeformPanelBorder).BorderImage(Back).BorderBackgroundColor(FLinearColor(.025f, .035f, .045f, .98f)).Padding(18)
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight() [ Caption(TEXT("線上更新")) ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 6)
                    [ Note(FString::Printf(TEXT("目前版本 %s。更新來自 github.com/%s 的 Releases，每個下載都會驗證 SHA-256。"), *FHomeformUpdates::CurrentVersion(), FHomeformUpdates::Repository)) ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 6)
                    [
                        SNew(STextBlock).Font(PanelFont()).ColorAndOpacity(PanelAccent).AutoWrapText(true).Text_Lambda([this]()
                        {
                            auto* Walker = Owner.Get();
                            if (!Walker) return FText::GetEmpty();
                            return FText::FromString(Walker->UpdateProgress >= 0 ? FString::Printf(TEXT("%s %d%%"), *Walker->UpdateStatus, FMath::RoundToInt(Walker->UpdateProgress * 100)) : Walker->UpdateStatus);
                        })
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 3)
                    [ SNew(SBox).MaxDesiredHeight(380) [ SNew(SScrollBox) + SScrollBox::Slot() [ UpdateRows ] ] ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 4, 0) [ Button(TEXT("重新檢查"), [](AB09Walker& Walker) { Walker.CheckUpdates(); }) ]
                        + SHorizontalBox::Slot().FillWidth(1).Padding(4, 0, 4, 0) [ Button(TEXT("取消下載"), [](AB09Walker& Walker) { Walker.CancelUpdate(); }) ]
                        + SHorizontalBox::Slot().FillWidth(1).Padding(4, 0, 0, 0) [ Button(TEXT("關閉"), [](AB09Walker& Walker) { Walker.CloseUpdates(); }) ]
                    ]
                ]
            ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SBox).WidthOverride(510).Visibility_Lambda([this]() { auto* W = Owner.Get(); return W && W->bCloudMenu ? EVisibility::Visible : EVisibility::Collapsed; })
            [
                SNew(SHomeformPanelBorder).BorderImage(Back).BorderBackgroundColor(FLinearColor(.025f,.035f,.045f,.99f)).Padding(18)
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()
                    [ SNew(STextBlock).Font(PanelFont(16)).ColorAndOpacity(PanelInk).Text(FText::FromString(TEXT("雲端設計稿"))) ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0,10)
                    [ SNew(STextBlock).Font(PanelFont(11)).AutoWrapText(true).ColorAndOpacity(PanelInk)
                        .Text_Lambda([this]() { auto* W = Owner.Get(); return W ? FText::FromString(W->CloudMessage) : FText::GetEmpty(); }) ]
                    + SVerticalBox::Slot().AutoHeight()
                    [ SNew(SBox).MaxDesiredHeight(340) [ SNew(SScrollBox) + SScrollBox::Slot() [ SAssignNew(CloudList, SVerticalBox) ] ] ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0,12,0,0)
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(1).Padding(0,0,4,0) [ Button(TEXT("重新整理"), [](AB09Walker& W) { W.ListCloud(); }) ]
                        + SHorizontalBox::Slot().FillWidth(1).Padding(4,0,0,0) [ Button(TEXT("關閉"), [](AB09Walker& W) { if (!W.bCloudBusy) W.bCloudMenu = false; }) ]
                    ]
                ]
            ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SBox).WidthOverride(460).Visibility_Lambda([this]() { auto* Walker = Owner.Get(); return Walker && !Walker->PendingProject.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
            [
                SNew(SHomeformPanelBorder).BorderImage(Back).BorderBackgroundColor(FLinearColor(.025f, .035f, .045f, .98f)).Padding(18)
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight() [ Caption(TEXT("目前專案尚未儲存")) ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 10)
                    [ SNew(STextBlock).Font(PanelFont()).ColorAndOpacity(PanelInk).AutoWrapText(true).Text(FText::FromString(TEXT("要先儲存目前的修改嗎？不儲存的話，這些修改會遺失。"))) ]
                    + SVerticalBox::Slot().AutoHeight()
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 4, 0) [ Button(TEXT("儲存"), [](AB09Walker& Walker) { Walker.ConfirmProject(true); }) ]
                        + SHorizontalBox::Slot().FillWidth(1).Padding(4, 0, 4, 0) [ Button(TEXT("不儲存"), [](AB09Walker& Walker) { Walker.ConfirmProject(false); }) ]
                        + SHorizontalBox::Slot().FillWidth(1).Padding(4, 0, 0, 0) [ Button(TEXT("取消"), [](AB09Walker& Walker) { Walker.CancelProject(); }) ]
                    ]
                ]
            ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(12)
        [
            SNew(SBorder).BorderImage(Back).BorderBackgroundColor(PanelBack).Padding(FMargin(14, 7)).Visibility(EVisibility::HitTestInvisible)
            [
                SNew(STextBlock).Font(PanelFont(12)).ColorAndOpacity(PanelInk)
                .Text_Lambda([this]() { auto* Walker = Owner.Get(); return Walker ? FText::FromString(Walker->StatusText()) : FText::GetEmpty(); })
            ]
        ]
    ];
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHomeformInspectorTest, "Homeform.Panel.Inspector",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHomeformInspectorTest::RunTest(const FString&)
{
    double Value = 100;
    const auto Display = [&Value]() { return FText::FromString(FString::Printf(TEXT("%.1f"), Value)); };
    const auto Box = SNew(SEditableTextBox).Text_Lambda(Display);
    const double Expected[] = {105, 110, 105, 100, 105};
    int32 Index = 0;
    for (const FKey& Key : {EKeys::Up, EKeys::Up, EKeys::Down, EKeys::Down, EKeys::Up})
    {
        Value = SteppedFieldValue(FString(), Value, (Key == EKeys::Up ? 1 : -1) * ArrowStep(TEXT("Width"), TEXT("cm")));
        Box->SetText(TAttribute<FText>::CreateLambda(Display));
        TestEqual(TEXT("Direction changes immediately"), Value, Expected[Index]);
        TestEqual(TEXT("Displayed value matches this key"), FCString::Atod(*Box->GetText().ToString()), Expected[Index++]);
    }
    TestEqual(TEXT("Up from typed value"), SteppedFieldValue(TEXT("42"), 38, ArrowStep(TEXT("SeatHeight"), TEXT("cm"))), 43.);
    TestEqual(TEXT("Down preserves precision"), SteppedFieldValue(TEXT("290.0"), 290.04, -ArrowStep(TEXT("Room.Width"), TEXT("cm"))), 280.04);
    TestEqual(TEXT("Incomplete input"), SteppedFieldValue(TEXT(""), 3000, -ArrowStep(TEXT("Temperature"), TEXT("K"))), 2900.);
    const auto Names = FHomeformGlb::MaterialNames(FPaths::ProjectDir() / TEXT("SourceAssets/model-packs/sofa/models/olive-weave-sofa-230.glb"));
    TestEqual(TEXT("Material count"), Names.Num(), 3);
    if (Names.Num() == 3)
    {
        TestEqual(TEXT("Seat"), Names[0], FString(TEXT("橄欖綠細織布・座墊")));
        TestEqual(TEXT("Back"), Names[1], FString(TEXT("橄欖綠細織布・靠背")));
        TestEqual(TEXT("Arm"), Names[2], FString(TEXT("橄欖綠細織布・扶手")));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHomeformPanelInputTest, "Homeform.Panel.InputBoundary",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHomeformPanelInputTest::RunTest(const FString& Parameters)
{
    const auto Border = SNew(SHomeformPanelBorder);
    const FGeometry Geometry;
    const TSet<FKey> Buttons;
    for (const FKey& Key : {EKeys::LeftMouseButton, EKeys::RightMouseButton, EKeys::MiddleMouseButton})
    {
        const FPointerEvent Press(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Buttons, Key, 0.f, FModifierKeysState());
        TestTrue(TEXT("Panel consumes presses"), Border->OnMouseButtonDown(Geometry, Press).IsEventHandled());
        TestTrue(TEXT("Panel consumes double clicks"), Border->OnMouseButtonDoubleClick(Geometry, Press).IsEventHandled());
        TestFalse(TEXT("Viewport can finish an existing drag"), Border->OnMouseButtonUp(Geometry, Press).IsEventHandled());
    }
    const FPointerEvent Wheel(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Buttons, EKeys::Invalid, 1.f, FModifierKeysState());
    TestTrue(TEXT("Scroll boundary prevents zoom"), Border->OnMouseWheel(Geometry, Wheel).IsEventHandled());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHomeformClassificationTest, "Homeform.Catalog.Classification",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHomeformClassificationTest::RunTest(const FString& Parameters)
{
    for (const TCHAR* Name : {TEXT("寬扶手沙發 240 cm · 橄欖綠燈芯絨"), TEXT("無扶手單人沙發 70 cm · 橄欖綠燈芯絨")})
    {
        const auto Group = Classify(Name, TEXT("sofa"));
        TestEqual(Name, Group.Kind, FString(TEXT("沙發")));
        TestTrue(TEXT("Sofa remains visible in living room"), Group.Rooms.Contains(TEXT("客廳")));
    }
    TestEqual(TEXT("Explicit type wins even without a matching noun"),
        Classify(TEXT("燈芯絨"), TEXT(" SOFA ")).Kind, FString(TEXT("沙發")));
    TestEqual(TEXT("Lamp beside sofa"), Classify(TEXT("沙發旁照明"), TEXT("lamp")).Kind, FString(TEXT("燈具")));
    TestEqual(TEXT("Cabinet room"), Classify(TEXT("電視櫃"), TEXT("cabinet")).Rooms, FString(TEXT("客廳")));
    for (const TCHAR* Type : {TEXT(""), TEXT("object"), TEXT("legacy")})
        TestEqual(TEXT("Name fallback"), Classify(TEXT("落地燈"), Type).Kind, FString(TEXT("燈具")));
    TestEqual(TEXT("No match"), Classify(TEXT("未分類"), TEXT("object")).Kind, FString(TEXT("其他")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHomeformCatalogTest, "Homeform.Catalog.Previews",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHomeformCatalogTest::RunTest(const FString& Parameters)
{
    auto& Images = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
    FHomeformPackStore Store;
    Store.Root = FPaths::ProjectSavedDir() / TEXT("model-packs");
    TArray<FHomeformPack> Packs;
    if (FParse::Param(FCommandLine::Get(),TEXT("IncludeInstalledModels"))) Packs = Store.Latest();
    const FString Root = FPaths::ProjectDir() / TEXT("SourceAssets/model-packs");
    TArray<FString> Folders;
    IFileManager::Get().FindFiles(Folders, *(Root / TEXT("*")), false,true);
    for (const FString& Folder : Folders)
    {
        FHomeformPack Pack;
        FString Error;
        if (!Store.Install(Root / Folder,Pack,Error,true)) { AddError(Error); continue; }
        Pack.Directory = Root / Folder;
        Packs.Add(Pack);
    }
    int32 Count=0;
    for (const auto& Pack : Packs)
        for (const auto& Model : Pack.Models)
        {
            const auto Group=Classify(Model.Name,FHomeformDocument::String(Model.Properties,TEXT("type")));
            TestFalse(Model.Id,Group.Rooms.IsEmpty());
            auto Pixels=FHomeformGlb::Thumbnail(Pack.Directory / Model.File,Images);
            TestTrue(Model.Id,Pixels.Num()==256*256*4 && Pixels.ContainsByPredicate([](uint8 V){return V<230;}));
            ++Count;
        }
    AddInfo(FString::Printf(TEXT("Checked %d catalogue previews"),Count));
    return Count>0;
}
#endif
