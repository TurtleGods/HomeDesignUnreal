#include "HomeformPanel.h"
#include "B09GameMode.h"
#include "HomeformWorld.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
FSlateFontInfo PanelFont(int32 Size = 11) { return FCoreStyle::GetDefaultFontStyle("Regular", Size); }
const FLinearColor PanelInk(.93f, .93f, .9f);
const FLinearColor PanelMuted(.66f, .7f, .74f);
const FLinearColor PanelBack(.025f, .035f, .045f, .92f);
const FLinearColor PanelAccent(.94f, .85f, .66f);

TSharedRef<SWidget> Caption(const FString& Text)
{ return SNew(STextBlock).Text(FText::FromString(Text)).Font(PanelFont(13)).ColorAndOpacity(PanelAccent); }
TSharedRef<SWidget> Note(const FString& Text)
{ return SNew(STextBlock).Text(FText::FromString(Text)).Font(PanelFont(10)).ColorAndOpacity(PanelMuted).AutoWrapText(true); }

struct FPiece { const TCHAR* Kind; const TCHAR* Name; };

// The same sections the original application sorts its catalogue into.
FString CatalogSection(const FHomeformCatalogEntry& Entry)
{
    const FString Type = FHomeformDocument::String(Entry.Properties, TEXT("type"), TEXT("object"));
    const bool bLight = Entry.Properties && Entry.Properties->HasTypedField<EJson::Object>(TEXT("light"));
    if (Type == TEXT("lamp") || (bLight && Type == TEXT("object"))) return TEXT("燈光");
    if (Type == TEXT("cabinet") || FHomeformDocument::String(Entry.Properties, TEXT("category")) == TEXT("kitchen")) return TEXT("廚房");
    return TEXT("家具");
}
FString FurnitureSection(const FString& Type)
{
    if (Type == TEXT("chair")) return TEXT("椅子");
    if (Type == TEXT("sofa")) return TEXT("沙發");
    if (Type == TEXT("bed")) return TEXT("床");
    if (Type == TEXT("table")) return TEXT("桌子");
    if (Type == TEXT("shelf")) return TEXT("架子");
    if (Type == TEXT("storage") || Type == TEXT("tvstand")) return TEXT("收納櫃");
    if (Type == TEXT("rug")) return TEXT("地毯");
    return TEXT("其他配件");
}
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

TSharedRef<SWidget> SHomeformPanel::Field(const FString& Label, const FString& Name, const FString& Unit)
{
    return SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
        [ SNew(STextBlock).Text(FText::FromString(Label)).Font(PanelFont()).ColorAndOpacity(PanelInk) ]
        + SHorizontalBox::Slot().AutoWidth()
        [
            SNew(SBox).WidthOverride(96)
            [
                SNew(SEditableTextBox).Font(PanelFont())
                .Text_Lambda([this, Name]()
                {
                    auto* Walker = Owner.Get();
                    return Walker && Walker->SelectedItem() ? FText::FromString(FString::Printf(TEXT("%.1f"), Walker->SelectedValue(Name))) : FText::GetEmpty();
                })
                .OnTextCommitted_Lambda([this, Name](const FText& Text, ETextCommit::Type Commit)
                {
                    auto* Walker = Owner.Get();
                    const FString Typed = Text.ToString().TrimStartAndEnd();
                    if (!Walker || Commit == ETextCommit::OnCleared || !Typed.IsNumeric()) return;
                    const double Value = FCString::Atod(*Typed);
                    if (!FMath::IsNearlyEqual(Value, Walker->SelectedValue(Name), .05)) Walker->SetSelectedValue(Name, Value);
                })
            ]
        ]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)
        [ SNew(SBox).WidthOverride(26) [ SNew(STextBlock).Text(FText::FromString(Unit)).Font(PanelFont(10)).ColorAndOpacity(PanelMuted) ] ];
}

void SHomeformPanel::Filter(const FText& Text)
{
    Query = Text.ToString().TrimStartAndEnd();
    bStale = true;
}

void SHomeformPanel::Tick(const FGeometry& Geometry, const double Time, const float DeltaTime)
{
    SCompoundWidget::Tick(Geometry, Time, DeltaTime);
    const auto* Walker = Owner.Get();
    if (!Walker || !Walker->World) return;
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
    const auto Matches = [this](const FString& Name) { return Query.IsEmpty() || Name.Contains(Query); };
    auto PieceTile = [this](const FPiece& Piece)
    {
        const FString Kind = Piece.Kind, Name = Piece.Name;
        return Tile(Name, TEXT("加入") + Name, [Kind, Name](AB09Walker& Target) { Target.PlaceBuiltin(Kind, Name); });
    };
    auto ModelTile = [this](const FHomeformCatalogEntry& Entry)
    {
        const FString Id = Entry.Id;
        return Tile(Entry.Name, FString::Printf(TEXT("%s\n寬 %.0f × 深 %.0f × 高 %.0f cm"), *Entry.Name, Entry.Size.X, Entry.Size.Y, Entry.Size.Z),
            [Id](AB09Walker& Target) { Target.PlaceModel(Id); });
    };
    auto AddTiles = [this](const TArray<TSharedRef<SWidget>>& Tiles)
    {
        const TSharedRef<SWrapBox> Wrap = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4, 4));
        for (const auto& Widget : Tiles) Wrap->AddSlot() [ Widget ];
        Catalog->AddSlot().AutoHeight().Padding(0, 2, 0, 6) [ Wrap ];
    };
    auto Heading = [this](const FString& Title) { Catalog->AddSlot().AutoHeight().Padding(0, 8, 0, 2) [ Caption(Title) ]; };
    // A collapsible sub-section; returns whether its tiles should be shown.
    auto Section = [this](const FString& Title, int32 Count)
    {
        const bool* Chosen = Opened.Find(Title);
        const bool bOpen = !Query.IsEmpty() || (Chosen ? *Chosen : Count <= 6);
        Catalog->AddSlot().AutoHeight().Padding(0, 2)
        [
            SNew(SButton).IsFocusable(false).HAlign(HAlign_Left)
            .OnClicked_Lambda([this, Title, bOpen]() { Opened.Add(Title, !bOpen); bStale = true; return FReply::Handled(); })
            [ SNew(STextBlock).Font(PanelFont()).Text(FText::FromString(FString::Printf(TEXT("%s  %s · %d"), bOpen ? TEXT("－") : TEXT("＋"), *Title, Count))) ]
        ];
        return bOpen;
    };
    auto Simple = [&](const FString& Title, std::initializer_list<FPiece> Pieces)
    {
        TArray<TSharedRef<SWidget>> Tiles;
        for (const FPiece& Piece : Pieces) if (Matches(Piece.Name)) Tiles.Add(PieceTile(Piece));
        for (const auto& Entry : World.Installed) if (CatalogSection(Entry) == Title && Matches(Entry.Name)) Tiles.Add(ModelTile(Entry));
        if (Tiles.IsEmpty()) return;
        Heading(Title);
        AddTiles(Tiles);
    };

    Simple(TEXT("結構"), { { TEXT("floorzone"), TEXT("地板區域") }, { TEXT("ceilingpanel"), TEXT("天花板") }, { TEXT("wall"), TEXT("牆") }, { TEXT("doorway"), TEXT("門") }, { TEXT("windowwall"), TEXT("窗") } });

    bool bFurnitureHeading = false;
    const FPiece Furniture[] = { { TEXT("chair"), TEXT("椅子") }, { TEXT("sofa"), TEXT("沙發") }, { TEXT("bed"), TEXT("床") }, { TEXT("table"), TEXT("桌子") }, { TEXT("shelf"), TEXT("架子") } };
    for (const TCHAR* Title : { TEXT("椅子"), TEXT("沙發"), TEXT("床"), TEXT("桌子"), TEXT("架子"), TEXT("收納櫃"), TEXT("地毯"), TEXT("其他配件") })
    {
        TArray<TSharedRef<SWidget>> Tiles;
        for (const FPiece& Piece : Furniture) if (FurnitureSection(Piece.Kind) == Title && Matches(Piece.Name)) Tiles.Add(PieceTile(Piece));
        for (const auto& Entry : World.Installed)
            if (CatalogSection(Entry) == TEXT("家具") && FurnitureSection(FHomeformDocument::String(Entry.Properties, TEXT("type"), TEXT("object"))) == Title && Matches(Entry.Name))
                Tiles.Add(ModelTile(Entry));
        if (Tiles.IsEmpty()) continue;
        if (!bFurnitureHeading) { Heading(TEXT("家具")); bFurnitureHeading = true; }
        if (Section(Title, Tiles.Num())) AddTiles(Tiles);
    }

    Simple(TEXT("廚房"), { { TEXT("cabinet"), TEXT("廚櫃") }, { TEXT("sink"), TEXT("水槽") }, { TEXT("cooktop"), TEXT("爐台") }, { TEXT("fridge"), TEXT("冰箱") } });
    Simple(TEXT("燈光"), { { TEXT("light"), TEXT("吸頂燈") }, { TEXT("lightstrip"), TEXT("燈條") } });
    Simple(TEXT("人物"), { { TEXT("person"), TEXT("人物 170 cm") } });

    // ---- Packs ----
    Heading(TEXT("已安裝的物件套件"));
    const TArray<FHomeformPack> Installed = World.Packs.Latest();
    if (Installed.IsEmpty()) Catalog->AddSlot().AutoHeight().Padding(0, 2) [ Note(TEXT("還沒有安裝套件。安裝後，套件裡的家具會出現在上面的分類中。")) ];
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
    Catalog->AddSlot().AutoHeight().Padding(0, 8, 0, 2) [ Button(TEXT("從檔案安裝套件…"), [](AB09Walker& Target) { Target.BrowsePack(); }) ];
    Catalog->AddSlot().AutoHeight().Padding(0, 2, 0, 8) [ Note(TEXT("可選擇套件 ZIP，或套件資料夾裡的 catalog.json。\n安裝位置：") + World.Packs.Root) ];
}

void SHomeformPanel::Construct(const FArguments& Arguments, AB09Walker* InOwner)
{
    Owner = InOwner;
    const auto DesignOnly = [this]() { auto* Walker = Owner.Get(); return Walker && Walker->bDesign ? EVisibility::Visible : EVisibility::Collapsed; };
    const auto WalkOnly = [this]() { auto* Walker = Owner.Get(); return Walker && !Walker->bDesign && !Walker->WalkPersonId.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; };
    const auto PackOnly = [this]() { auto* Walker = Owner.Get(); return Walker && Walker->bPendingPack ? EVisibility::Visible : EVisibility::Collapsed; };
    const auto HasSelection = [this]() { auto* Walker = Owner.Get(); return Walker && Walker->SelectedItem().IsValid(); };
    const auto LightOnly = [this]() { auto* Walker = Owner.Get(); return Walker && Walker->SelectedHasLight() ? EVisibility::Visible : EVisibility::Collapsed; };
    const FSlateBrush* Back = FCoreStyle::Get().GetBrush("GenericWhiteBox");
    auto ViewTab = [this](const FString& Label, EHomeView Which, TFunction<void(AB09Walker&)> Action)
    { return Button([Label, Which](AB09Walker& Walker) { return (Walker.View == Which ? TEXT("● ") : TEXT("")) + Label; }, Action); };

    ChildSlot
    [
        SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
        + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Fill).Padding(12, 12, 12, 56)
        [
            SNew(SBox).WidthOverride(312).Visibility_Lambda(DesignOnly)
            [
                SNew(SBorder).BorderImage(Back).BorderBackgroundColor(PanelBack).Padding(10)
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 2, 0) [ ViewTab(TEXT("平面圖"), EHomeView::Plan, [](AB09Walker& Walker) { Walker.ShowPlan(); }) ]
                        + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 2, 0) [ ViewTab(TEXT("3D"), EHomeView::Orbit, [](AB09Walker& Walker) { Walker.ShowOrbit(); }) ]
                        + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 0, 0) [ ViewTab(TEXT("人物視角"), EHomeView::Walk, [](AB09Walker& Walker) { Walker.ToggleWalk(); }) ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0) [ Caption(TEXT("物件目錄")) ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 6)
                    [ SNew(SEditableTextBox).Font(PanelFont()).HintText(FText::FromString(TEXT("搜尋名稱，例如 沙發、燈"))).OnTextChanged(this, &SHomeformPanel::Filter) ]
                    + SVerticalBox::Slot().FillHeight(1)
                    [ SNew(SScrollBox) + SScrollBox::Slot() [ SAssignNew(Catalog, SVerticalBox) ] ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
                    [ Note(TEXT("點選物件後移動滑鼠，左鍵放下，右鍵取消。")) ]
                ]
            ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(12)
        [
            SNew(SBox).WidthOverride(200).Visibility_Lambda(WalkOnly)
            [
                SNew(SBorder).BorderImage(Back).BorderBackgroundColor(PanelBack).Padding(8)
                [ Button(TEXT("回到平面圖 (Esc)"), [](AB09Walker& Walker) { Walker.ToggleWalk(); }) ]
            ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(12)
        [
            SNew(SBox).WidthOverride(290).Visibility_Lambda(DesignOnly)
            [
                SNew(SBorder).BorderImage(Back).BorderBackgroundColor(PanelBack).Padding(10)
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight() [ Caption(TEXT("選取的物件")) ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 6)
                    [
                        SNew(STextBlock).Font(PanelFont()).ColorAndOpacity(PanelInk).AutoWrapText(true)
                        .Text_Lambda([this]()
                        {
                            auto* Walker = Owner.Get();
                            const auto Item = Walker ? Walker->SelectedItem() : nullptr;
                            return FText::FromString(Item ? FHomeformDocument::String(Item, TEXT("Name"), TEXT("未命名")) : FString(TEXT("尚未選取。點選場景中的物件。")));
                        })
                    ]
                    + SVerticalBox::Slot().AutoHeight()
                    [
                        SNew(SVerticalBox).IsEnabled_Lambda(HasSelection)
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 2) [ Field(TEXT("寬"), TEXT("Width"), TEXT("cm")) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 2) [ Field(TEXT("深"), TEXT("Depth"), TEXT("cm")) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 2) [ Field(TEXT("高"), TEXT("Height"), TEXT("cm")) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 2) [ Field(TEXT("離地"), TEXT("Y"), TEXT("cm")) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 2) [ Field(TEXT("旋轉"), TEXT("Rotation"), TEXT("°")) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 2)
                        [
                            SNew(SHorizontalBox)
                            + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 2, 0) [ Button(TEXT("↺ 15° (Q)"), [](AB09Walker& Walker) { Walker.RotateSelected(-15); }) ]
                            + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 0, 0) [ Button(TEXT("↻ 15° (E)"), [](AB09Walker& Walker) { Walker.RotateSelected(15); }) ]
                        ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 2)
                        [
                            SNew(SHorizontalBox)
                            + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 2, 0) [ Button(TEXT("複製"), [](AB09Walker& Walker) { Walker.DuplicateSelected(); }) ]
                            + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 2, 0) [ Button(TEXT("刪除"), [](AB09Walker& Walker) { Walker.DeleteSelected(); }) ]
                            + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 0, 0)
                            [
                                Button([](AB09Walker& Walker) { return FHomeformDocument::Boolean(Walker.SelectedItem(), TEXT("Locked")) ? FString(TEXT("解鎖")) : FString(TEXT("鎖定")); },
                                    [](AB09Walker& Walker) { Walker.ToggleItemLock(); })
                            ]
                        ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
                        [
                            SNew(SVerticalBox).Visibility_Lambda(LightOnly)
                            + SVerticalBox::Slot().AutoHeight() [ Caption(TEXT("燈具")) ]
                            + SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
                            [
                                Button([](AB09Walker& Walker) { return FHomeformDocument::Boolean(Walker.SelectedItem(), TEXT("LightEnabled"), true) ? FString(TEXT("關燈 (F)")) : FString(TEXT("開燈 (F)")); },
                                    [](AB09Walker& Walker) { Walker.ToggleSelectedLight(); })
                            ]
                            + SVerticalBox::Slot().AutoHeight().Padding(0, 2) [ Field(TEXT("亮度"), TEXT("Brightness"), TEXT("lm")) ]
                            + SVerticalBox::Slot().AutoHeight().Padding(0, 2) [ Field(TEXT("色溫"), TEXT("ColorTemperatureKelvin"), TEXT("K")) ]
                        ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0) [ Caption(TEXT("專案")) ]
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
                        Button([](AB09Walker& Walker) { return Walker.bHighQuality ? FString(TEXT("畫質：高畫質｜改為標準 (G)")) : FString(TEXT("畫質：標準｜改為高畫質 (G)")); },
                            [](AB09Walker& Walker) { Walker.SetHighQuality(!Walker.bHighQuality); })
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 2) [ Button(TEXT("回到房間 (Home)"), [](AB09Walker& Walker) { Walker.ResetRoomView(); }) ]
                ]
            ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SBox).WidthOverride(460).Visibility_Lambda(PackOnly)
            [
                SNew(SBorder).BorderImage(Back).BorderBackgroundColor(FLinearColor(.025f, .035f, .045f, .98f)).Padding(18)
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight() [ Caption(TEXT("安裝物件套件")) ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 10)
                    [
                        SNew(STextBlock).Font(PanelFont()).ColorAndOpacity(PanelInk).AutoWrapText(true)
                        .Text_Lambda([this]()
                        {
                            auto* Walker = Owner.Get();
                            if (!Walker || !Walker->World) return FText::GetEmpty();
                            const FHomeformPack& Pack = Walker->PendingPack;
                            return FText::FromString(FString::Printf(TEXT("%s\n版本：%s\n物件數量：%d\n安裝位置：%s"), *Pack.Name, *Pack.Version, Pack.Models.Num(),
                                *(Walker->World->Packs.Root / Pack.Id / Pack.Version)));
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
