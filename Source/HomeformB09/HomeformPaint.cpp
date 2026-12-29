// Paint: a colour card and a free colour, for walls, floors, ceilings and the plain building pieces.
// Paint has no pattern, so a colour is all it needs; nothing is installed for it.
#include "HomeformPanel.h"
#include "HomeformWorld.h"
#include "HomeformPanelStyle.h"
#include "B09GameMode.h"
#include "Widgets/Colors/SColorWheel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"

namespace
{
struct FPaint { const TCHAR* Group; const TCHAR* Name; const TCHAR* Hex; };

// Our own names and values, chosen for interiors. Not a paint maker's card.
const FPaint Paints[] =
{
    { TEXT("白與米"), TEXT("純白"), TEXT("#f7f6f2") }, { TEXT("白與米"), TEXT("雪白"), TEXT("#f2f1ec") }, { TEXT("白與米"), TEXT("暖白"), TEXT("#f1ece2") },
    { TEXT("白與米"), TEXT("象牙白"), TEXT("#efe7d6") }, { TEXT("白與米"), TEXT("牛奶白"), TEXT("#ebe4d8") }, { TEXT("白與米"), TEXT("珍珠白"), TEXT("#e8e4dc") },
    { TEXT("白與米"), TEXT("米白"), TEXT("#e6dfd1") }, { TEXT("白與米"), TEXT("亞麻"), TEXT("#e0d6c4") }, { TEXT("白與米"), TEXT("燕麥"), TEXT("#d9cdb8") },
    { TEXT("白與米"), TEXT("奶茶"), TEXT("#d3c3ab") }, { TEXT("白與米"), TEXT("杏仁"), TEXT("#d8c6ad") }, { TEXT("白與米"), TEXT("香草"), TEXT("#eadfb8") },
    { TEXT("白與米"), TEXT("蛋殼"), TEXT("#e9e1cd") }, { TEXT("白與米"), TEXT("沙色"), TEXT("#cdbfa6") },

    { TEXT("灰"), TEXT("霧白灰"), TEXT("#e4e3df") }, { TEXT("灰"), TEXT("淺灰"), TEXT("#d6d5d1") }, { TEXT("灰"), TEXT("暖灰"), TEXT("#d7d1c8") },
    { TEXT("灰"), TEXT("銀灰"), TEXT("#c4c6c7") }, { TEXT("灰"), TEXT("鴿灰"), TEXT("#b8b7b2") }, { TEXT("灰"), TEXT("灰褐"), TEXT("#b5aca0") },
    { TEXT("灰"), TEXT("水泥灰"), TEXT("#a5a39e") }, { TEXT("灰"), TEXT("石灰"), TEXT("#989a99") }, { TEXT("灰"), TEXT("中灰"), TEXT("#8a8b8b") },
    { TEXT("灰"), TEXT("藍灰"), TEXT("#8c959b") }, { TEXT("灰"), TEXT("鐵灰"), TEXT("#6c7073") }, { TEXT("灰"), TEXT("板岩灰"), TEXT("#5b6166") },
    { TEXT("灰"), TEXT("炭灰"), TEXT("#45484b") }, { TEXT("灰"), TEXT("石墨"), TEXT("#34373a") },

    { TEXT("大地"), TEXT("淺駝"), TEXT("#cdb898") }, { TEXT("大地"), TEXT("卡其"), TEXT("#bfa883") }, { TEXT("大地"), TEXT("駝色"), TEXT("#b3966f") },
    { TEXT("大地"), TEXT("焦糖"), TEXT("#a97c50") }, { TEXT("大地"), TEXT("陶土"), TEXT("#b87355") }, { TEXT("大地"), TEXT("赤陶"), TEXT("#a85f45") },
    { TEXT("大地"), TEXT("磚紅"), TEXT("#96503c") }, { TEXT("大地"), TEXT("肉桂"), TEXT("#8f6548") }, { TEXT("大地"), TEXT("可可"), TEXT("#7a5a45") },
    { TEXT("大地"), TEXT("胡桃"), TEXT("#654a38") }, { TEXT("大地"), TEXT("咖啡"), TEXT("#55402f") }, { TEXT("大地"), TEXT("深褐"), TEXT("#42332a") },
    { TEXT("大地"), TEXT("灰棕"), TEXT("#8c7d6c") }, { TEXT("大地"), TEXT("蘑菇"), TEXT("#a89a89") },

    { TEXT("綠"), TEXT("薄荷白"), TEXT("#dfe8dc") }, { TEXT("綠"), TEXT("淺鼠尾草"), TEXT("#c9d3c0") }, { TEXT("綠"), TEXT("鼠尾草"), TEXT("#a9b89f") },
    { TEXT("綠"), TEXT("灰綠"), TEXT("#9fac9f") }, { TEXT("綠"), TEXT("青瓷"), TEXT("#b4c8bc") }, { TEXT("綠"), TEXT("抹茶"), TEXT("#a3ad78") },
    { TEXT("綠"), TEXT("橄欖"), TEXT("#7f8558") }, { TEXT("綠"), TEXT("苔綠"), TEXT("#6f7a55") }, { TEXT("綠"), TEXT("尤加利"), TEXT("#7f998a") },
    { TEXT("綠"), TEXT("松綠"), TEXT("#55705f") }, { TEXT("綠"), TEXT("森林綠"), TEXT("#3f5a48") }, { TEXT("綠"), TEXT("墨綠"), TEXT("#2f4438") },
    { TEXT("綠"), TEXT("湖水綠"), TEXT("#8fbcb0") }, { TEXT("綠"), TEXT("孔雀綠"), TEXT("#2f6b66") },

    { TEXT("藍"), TEXT("晨霧藍"), TEXT("#dde6ea") }, { TEXT("藍"), TEXT("淺天藍"), TEXT("#c5d6e0") }, { TEXT("藍"), TEXT("粉藍"), TEXT("#aec5d6") },
    { TEXT("藍"), TEXT("霧灰藍"), TEXT("#8fa3ad") }, { TEXT("藍"), TEXT("煙藍"), TEXT("#7c93a6") }, { TEXT("藍"), TEXT("牛仔藍"), TEXT("#5f7f9c") },
    { TEXT("藍"), TEXT("海洋藍"), TEXT("#3f6c8f") }, { TEXT("藍"), TEXT("普魯士藍"), TEXT("#2c4a66") }, { TEXT("藍"), TEXT("海軍藍"), TEXT("#243a54") },
    { TEXT("藍"), TEXT("午夜藍"), TEXT("#1e2c3f") }, { TEXT("藍"), TEXT("青藍"), TEXT("#5f9aa8") }, { TEXT("藍"), TEXT("石青"), TEXT("#4a7f8c") },
    { TEXT("藍"), TEXT("薰衣草"), TEXT("#b9b6d3") }, { TEXT("藍"), TEXT("灰紫"), TEXT("#8f8aa3") },

    { TEXT("粉與紅"), TEXT("貝殼粉"), TEXT("#f0dfd8") }, { TEXT("粉與紅"), TEXT("裸粉"), TEXT("#e6cdc2") }, { TEXT("粉與紅"), TEXT("蜜桃"), TEXT("#efc9b3") },
    { TEXT("粉與紅"), TEXT("櫻花粉"), TEXT("#ebc7cc") }, { TEXT("粉與紅"), TEXT("乾燥玫瑰"), TEXT("#c99a98") }, { TEXT("粉與紅"), TEXT("藕粉"), TEXT("#c5a3a3") },
    { TEXT("粉與紅"), TEXT("珊瑚"), TEXT("#e0876f") }, { TEXT("粉與紅"), TEXT("豆沙"), TEXT("#a96f6c") }, { TEXT("粉與紅"), TEXT("莓紅"), TEXT("#9c4553") },
    { TEXT("粉與紅"), TEXT("酒紅"), TEXT("#6f2c38") }, { TEXT("粉與紅"), TEXT("正紅"), TEXT("#b3382f") }, { TEXT("粉與紅"), TEXT("梅紫"), TEXT("#6c4560") },
    { TEXT("粉與紅"), TEXT("芋紫"), TEXT("#a48aa6") }, { TEXT("粉與紅"), TEXT("茄紫"), TEXT("#4b3550") },

    { TEXT("黃與橙"), TEXT("奶油黃"), TEXT("#f4e8c1") }, { TEXT("黃與橙"), TEXT("淺鵝黃"), TEXT("#f1dc9c") }, { TEXT("黃與橙"), TEXT("檸檬黃"), TEXT("#eed56a") },
    { TEXT("黃與橙"), TEXT("芥末黃"), TEXT("#c9a53f") }, { TEXT("黃與橙"), TEXT("薑黃"), TEXT("#c78f2c") }, { TEXT("黃與橙"), TEXT("蜂蜜"), TEXT("#dcae5c") },
    { TEXT("黃與橙"), TEXT("杏色"), TEXT("#f0c79a") }, { TEXT("黃與橙"), TEXT("南瓜"), TEXT("#d98743") }, { TEXT("黃與橙"), TEXT("柿橙"), TEXT("#d06a34") },
    { TEXT("黃與橙"), TEXT("銅橙"), TEXT("#b05f30") }, { TEXT("黃與橙"), TEXT("金棕"), TEXT("#a47a3a") }, { TEXT("黃與橙"), TEXT("麥色"), TEXT("#dcc594") },

    { TEXT("深色"), TEXT("純黑"), TEXT("#17181a") }, { TEXT("深色"), TEXT("墨黑"), TEXT("#222426") }, { TEXT("深色"), TEXT("暖黑"), TEXT("#2a2623") },
    { TEXT("深色"), TEXT("黑咖啡"), TEXT("#30261f") }, { TEXT("深色"), TEXT("深橄欖"), TEXT("#3a3d2b") }, { TEXT("深色"), TEXT("深藍黑"), TEXT("#1a222c") },
};

bool IsPaintHex(const FString& Text)
{
    if (Text.Len() != 7 || Text[0] != TEXT('#')) return false;
    for (int32 Index = 1; Index < 7; ++Index) if (!FChar::IsHexDigit(Text[Index])) return false;
    return true;
}
FLinearColor PaintShown(const FString& Hex) { return IsPaintHex(Hex) ? FLinearColor(FColor::FromHex(Hex)) : FLinearColor::Gray; }
FString PaintHexOf(const FLinearColor& Hsv) { return TEXT("#") + Hsv.HSVToLinearRGB().ToFColorSRGB().ToHex().Left(6).ToLower(); }

class SPaintCard final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SPaintCard) {}
        SLATE_EVENT(FSimpleDelegate, OnClose)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args, AB09Walker* Walker, const FString& Title, const FString& Target)
    {
        Owner = Walker; Field = Target; Selection = Walker->SelectedId();
        Close = Args._OnClose;
        Hsv = PaintShown(Current()).LinearRGBToHSV();
        const auto Swatch = [this](const FString& Hex, const FString& Tip, float Side)
        {
            return SNew(SBorder).Padding(2).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                .BorderBackgroundColor_Lambda([this, Hex]() { return Current() == Hex ? FSlateColor(PanelAccent) : FSlateColor(FLinearColor(.14f, .15f, .16f)); })
                [
                    SNew(SBox).WidthOverride(Side).HeightOverride(Side)
                    [
                        SNew(SButton).ButtonStyle(&PanelChip()).ButtonColorAndOpacity(PaintShown(Hex)).ContentPadding(0).IsFocusable(false)
                        .ToolTipText(FText::FromString(Tip + TEXT("  ") + Hex))
                        .OnClicked_Lambda([this, Hex]() { Apply(Hex); return FReply::Handled(); })
                    ]
                ];
        };
        auto List = SNew(SScrollBox);
        const TCHAR* Group = nullptr;
        TSharedPtr<SWrapBox> Wrap;
        for (const FPaint& Paint : Paints)
        {
            if (!Group || FCString::Strcmp(Group, Paint.Group) != 0)
            {
                Group = Paint.Group;
                List->AddSlot().Padding(0, 10, 0, 4)[SNew(STextBlock).Font(PanelFont(10)).ColorAndOpacity(PanelMuted).Text(FText::FromString(Group))];
                List->AddSlot()[SAssignNew(Wrap, SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4, 4))];
            }
            Wrap->AddSlot()[Swatch(Paint.Hex, Paint.Name, 40)];
        }
        // Any other colour: hue and strength on the wheel, light and dark on the bar. It is applied when the mouse lets go.
        List->AddSlot().Padding(0, 14, 0, 4)[Caption(TEXT("自訂顏色"))];
        List->AddSlot()
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth()
            [
                SNew(SBox).WidthOverride(170).HeightOverride(170)
                [
                    SNew(SColorWheel).SelectedColor_Lambda([this]() { return Hsv; })
                    .OnValueChanged_Lambda([this](FLinearColor Value) { Hsv.R = Value.R; Hsv.G = Value.G; if (Hsv.B < .05f) Hsv.B = .8f; })
                    .OnMouseCaptureEnd_Lambda([this]() { Apply(PaintHexOf(Hsv)); })
                ]
            ]
            + SHorizontalBox::Slot().FillWidth(1).Padding(14, 0, 0, 0).VAlign(VAlign_Center)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()
                [
                    SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                    .BorderBackgroundColor_Lambda([this]() { return FSlateColor(Hsv.HSVToLinearRGB()); })
                    [SNew(SBox).HeightOverride(46)]
                ]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 2)[Note(TEXT("明暗"))]
                + SVerticalBox::Slot().AutoHeight()
                [
                    SNew(SSlider).Value_Lambda([this]() { return Hsv.B; })
                    .OnValueChanged_Lambda([this](float Value) { Hsv.B = Value; })
                    .OnMouseCaptureEnd_Lambda([this]() { Apply(PaintHexOf(Hsv)); })
                ]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 2)[Note(TEXT("色碼"))]
                + SVerticalBox::Slot().AutoHeight()
                [
                    SNew(SEditableTextBox).Font(PanelFont()).HintText(FText::FromString(TEXT("#RRGGBB")))
                    .Text_Lambda([this]() { return FText::FromString(Current()); })
                    .OnTextCommitted_Lambda([this](const FText& Text, ETextCommit::Type Commit)
                    {
                        FString Hex = Text.ToString().TrimStartAndEnd().ToLower();
                        if (!Hex.StartsWith(TEXT("#"))) Hex = TEXT("#") + Hex;
                        if (Commit != ETextCommit::OnCleared && Hex != Current()) Apply(Hex);
                    })
                ]
            ]
        ];
        List->AddSlot().Padding(0, 12, 0, 0)[Note(TEXT("選了顏色，原本的貼圖材質會換成漆面。螢幕上的顏色與實際油漆會有差距，施工前請以實體色卡為準。"))];

        ChildSlot
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Caption(Title)]
                + SHorizontalBox::Slot().AutoWidth()
                [
                    SNew(SButton).Text(FText::FromString(TEXT("×"))).OnClicked_Lambda([this]() { Close.ExecuteIfBound(); return FReply::Handled(); })
                ]
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth()
                [
                    SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                    .BorderBackgroundColor_Lambda([this]() { return FSlateColor(PaintShown(Current())); })
                    [SNew(SBox).WidthOverride(46).HeightOverride(30)]
                ]
                + SHorizontalBox::Slot().FillWidth(1).Padding(10, 0, 0, 0).VAlign(VAlign_Center)
                [
                    SNew(STextBlock).Font(PanelFont(12)).ColorAndOpacity(PanelInk)
                    .Text_Lambda([this]() { return FText::FromString(SHomeformPanel::PaintLabel(Current())); })
                ]
                // The wheel sits under the card, out of sight until scrolled to.
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [
                    SNew(SButton).Text(FText::FromString(TEXT("自訂顏色"))).OnClicked_Lambda([this]() { Scroll->ScrollToEnd(); return FReply::Handled(); })
                ]
            ]
            + SVerticalBox::Slot().FillHeight(1)[List]
        ];
        Scroll = List;
    }
    TSharedPtr<SScrollBox> Scroll;
    void Apply(const FString& Hex)
    {
        auto* Walker = Owner.Get();
        if (!Walker || !Walker->bDesign || Walker->SelectedId() != Selection) return;
        if (Walker->ChoosePaint(Field, Hex)) Hsv = PaintShown(Hex).LinearRGBToHSV();
    }
    FString Current() const { const auto* Walker = Owner.Get(); return Walker ? Walker->SelectedText(Field).ToLower() : FString(); }
private:
    TWeakObjectPtr<AB09Walker> Owner;
    FSimpleDelegate Close;
    FString Field, Selection;
    FLinearColor Hsv;
};
}

// The card's name for a colour, or 自訂 for one that is not on it.
FString SHomeformPanel::PaintLabel(const FString& Hex)
{
    for (const FPaint& Paint : Paints) if (Hex.Equals(Paint.Hex, ESearchCase::IgnoreCase)) return FString(Paint.Name) + TEXT("  ") + Hex.ToLower();
    return TEXT("自訂  ") + Hex.ToLower();
}

TSharedRef<SWidget> SHomeformPanel::PaintRow(const FString& Label, const FString& Name)
{
    const auto Now = [this, Name]() { const auto* Walker = Owner.Get(); return Walker ? Walker->SelectedText(Name) : FString(); };
    return SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [SNew(SBox).WidthOverride(92)[SNew(STextBlock).Text(FText::FromString(Label)).Font(PanelFont()).ColorAndOpacity(PanelInk)]]
        + SHorizontalBox::Slot().FillWidth(1)
        [
            SNew(SButton).ContentPadding(FMargin(6, 4)).ToolTipText(FText::FromString(TEXT("從色卡挑選，或自訂顏色")))
            .OnClicked_Lambda([this, Label, Name]() { OpenPaint(Label, Name); return FReply::Handled(); })
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [
                    SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                    .BorderBackgroundColor_Lambda([Now]() { return FSlateColor(PaintShown(Now())); })
                    [SNew(SBox).WidthOverride(22).HeightOverride(16)]
                ]
                + SHorizontalBox::Slot().FillWidth(1).Padding(8, 0, 0, 0).VAlign(VAlign_Center)
                [
                    SNew(STextBlock).Font(PanelFont(10)).ColorAndOpacity(PanelInk).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                    .Text_Lambda([Now]() { return FText::FromString(PaintLabel(Now())); })
                ]
            ]
        ];
}

void SHomeformPanel::OpenPaint(const FString& Title, const FString& Name)
{
    auto* W = Owner.Get();
    if (!W || !W->World || !MaterialHost) return;
    // It shares the place of the material library and the assistant, so only one shows at a time.
    W->bAiMenu = false;
    MaterialSelection = W->SelectedId();
    MaterialTarget = Name;
    MaterialRevision = W->World->CatalogRevision;
    MaterialProject = W->World->Document.Root;
    MaterialHost->SetContent(SNew(SPaintCard, W, Title, Name).OnClose(this, &SHomeformPanel::CloseMaterials));
}

bool SHomeformPanel::TestPaint(int32 Step)
{
    auto* W = Owner.Get();
    if (!W || !MaterialHost) return false;
    if (Step == 0) { OpenPaint(TEXT("牆面顏色"), TEXT("Room.WallColor")); return MaterialTarget == TEXT("Room.WallColor") && PaintLabel(TEXT("#8FA3AD")).StartsWith(TEXT("霧灰藍")); }
    if (MaterialTarget.IsEmpty()) return false;
    auto Paint = StaticCastSharedRef<SPaintCard>(MaterialHost->GetChildren()->GetChildAt(0));
    if (Step == 1) { Paint->Apply(TEXT("#8fa3ad")); return W->SelectedText(TEXT("Room.WallColor")) == TEXT("#8fa3ad") && !MaterialTarget.IsEmpty(); }
    if (Step == 2) { Paint->Scroll->ScrollToEnd(); Paint->Apply(TEXT("#12345")); return W->SelectedText(TEXT("Room.WallColor")) == TEXT("#8fa3ad"); }
    Paint->Apply(TEXT("#C99A98"));
    return W->SelectedText(TEXT("Room.WallColor")) == TEXT("#c99a98") && PaintLabel(Paint->Current()).StartsWith(TEXT("乾燥玫瑰"));
}
