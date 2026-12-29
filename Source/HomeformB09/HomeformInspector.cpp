// The right-hand panel: the fields that suit the selected piece, or the room when nothing is selected.
#include "HomeformPanel.h"
#include "B09GameMode.h"
#include "HomeformPanelStyle.h"
#include "HomeformWorld.h"
#include "HomeDesignItem.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace
{
using D = FHomeformDocument;
bool IsOpening(const FString& Kind) { return Kind == TEXT("doorway") || Kind == TEXT("windowwall") || Kind == TEXT("slidingdoor"); }
}

TSharedRef<SWidget> SHomeformPanel::TextRow(const FString& Label, const FString& Name, const FString& Hint)
{
    return SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [ SNew(SBox).WidthOverride(92) [ SNew(STextBlock).Text(FText::FromString(Label)).Font(PanelFont()).ColorAndOpacity(PanelInk) ] ]
        + SHorizontalBox::Slot().FillWidth(1)
        [
            SNew(SEditableTextBox).Font(PanelFont()).HintText(FText::FromString(Hint))
            .Text_Lambda([this, Name]() { auto* Walker = Owner.Get(); return Walker ? FText::FromString(Walker->SelectedText(Name)) : FText::GetEmpty(); })
            .OnTextCommitted_Lambda([this, Name](const FText& Text, ETextCommit::Type Commit)
            {
                auto* Walker = Owner.Get();
                if (Walker && Commit != ETextCommit::OnCleared && Text.ToString() != Walker->SelectedText(Name)) Walker->SetSelectedText(Name, Text.ToString());
            })
        ];
}

TSharedRef<SWidget> SHomeformPanel::FlagRow(const FString& Label, const FString& Name, bool bDefault)
{
    return Button([Label, Name, bDefault](AB09Walker& Walker) { return Label + (Walker.SelectedFlag(Name, bDefault) ? TEXT("：是") : TEXT("：否")); },
        [Name, bDefault](AB09Walker& Walker) { Walker.SetSelectedFlag(Name, !Walker.SelectedFlag(Name, bDefault)); });
}

// Everything that decides which rows are shown; a change rebuilds the panel.
FString SHomeformPanel::InspectorState(const AB09Walker& Walker)
{
    if (!Walker.World || !Walker.World->Document.Root) return TEXT("-");
    const auto Item = Walker.SelectedItem();
    const auto Room = Walker.World->Document.Room();
    if (!Item)
    {
        const TArray<TSharedPtr<FJsonValue>>* Openings = nullptr;
        if (Room) Room->TryGetArrayField(TEXT("Openings"), Openings);
        return FString::Printf(TEXT("room|%d|%s|%s|%d"), Walker.World->HasShell(), *D::String(D::Child(Room, TEXT("FloorSurface")), TEXT("Material")),
            *D::String(D::Child(Room, TEXT("WallSurface")), TEXT("Material")), Openings ? Openings->Num() : 0);
    }
    const auto Properties = Walker.SelectedProperties();
    TArray<FHomeClearance> Gaps;
    Walker.Clearances(Gaps);
    int32 Sides = 0;
    for (const auto& Gap : Gaps) Sides |= 1 << Gap.Side;
    FString Parts = FString::Printf(TEXT("|%d|%d|%d|%s|"), Walker.SelectionIds().Num(),
        D::Boolean(Properties,TEXT("can_hang_clothes")), D::Boolean(Properties,TEXT("can_be_hung")), *D::String(Item,TEXT("HangParent")));
    if (const auto* Actor = Walker.World->FindActor(Walker.SelectedId()))
        for (const auto& Group : Actor->FinishLabels)
            Parts += TEXT("|") + Group.Key + TEXT("=") + Walker.SelectedText(TEXT("PartFinishes.") + Group.Key + TEXT(".Surface.Material"));
    return Parts + FString::Printf(TEXT("%s|%s|%s|%s|%d%d%d%d|%d"), *Walker.SelectedId(), *D::String(Item, TEXT("Kind")), *D::String(D::Child(Item, TEXT("Surface")), TEXT("Material")),
        *D::String(Properties, TEXT("type")), D::Boolean(Properties, TEXT("can_sit")), Walker.SelectedHasLight(), D::Child(Properties, TEXT("hanging")).IsValid(),
        Properties.IsValid(), Sides) + (Walker.CanOpen(Item) ? TEXT("|opens") + FString::Join(Walker.OpenDirections(Item), TEXT("+")) : FString());
}

void SHomeformPanel::RebuildInspector()
{
    auto* Walker = Owner.Get();
    if (!Inspector || !Walker || !Walker->World || !Walker->World->Document.Root) return;
    Inspector->ClearChildren();
    auto Row = [this](const TSharedRef<SWidget>& Widget, float Top = 2) { Inspector->AddSlot().AutoHeight().Padding(0, Top, 0, 2) [ Widget ]; };
    auto Head = [&](const FString& Title) { Row(Caption(Title), 10); };
    auto Pair = [this](const TSharedRef<SWidget>& Left, const TSharedRef<SWidget>& Right)
    {
        return SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 2, 0) [ Left ] + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 0, 0) [ Right ];
    };
    // 材質: the finish, then how large one repeat is and which way it runs.
    auto Finish = [&](const FString& Title, const FString& Path)
    {
        Row(Button(Title + TEXT("：") + Walker->SurfaceLabel(Path), [this,Title,Path](AB09Walker&){ OpenMaterials(Title,Path); }));
        if (Walker->SelectedText(Path + TEXT(".Material")).IsEmpty()) return;
        Row(Field(TEXT("紋理寬"), Path + TEXT(".Width"), TEXT("cm")));
        Row(Field(TEXT("紋理長／高"), Path + TEXT(".Height"), TEXT("cm")));
        Row(Field(TEXT("紋理方向"), Path + TEXT(".RotationDegrees"), TEXT("°")));
    };
    const auto Item = Walker->SelectedItem();
    if (!Item)
    {
        Row(Caption(TEXT("房間")), 0);
        const bool bShell = Walker->World->HasShell();
        if (bShell)
        {
            Row(Field(TEXT("房間寬"), TEXT("Room.Width"), TEXT("cm")));
            Row(Field(TEXT("房間深"), TEXT("Room.Depth"), TEXT("cm")));
        }
        Row(Field(TEXT("天花板高"), TEXT("Room.Height"), TEXT("cm")));
        if (bShell)
        {
            Row(TextRow(TEXT("地板顏色"), TEXT("Room.FloorColor"), TEXT("#RRGGBB")));
            Finish(TEXT("地板材質"), TEXT("Room.FloorSurface"));
            Row(TextRow(TEXT("牆面顏色"), TEXT("Room.WallColor"), TEXT("#RRGGBB")));
            Finish(TEXT("牆面材質"), TEXT("Room.WallSurface"));
            Row(TextRow(TEXT("天花板顏色"), TEXT("Room.CeilingColor"), TEXT("#RRGGBB")));
            Head(TEXT("房間牆面開口"));
            Row(Pair(Button(TEXT("後牆加門洞"), [](AB09Walker& Target) { Target.AddRoomOpening(TEXT("Back"), false); }), Button(TEXT("後牆加窗戶"), [](AB09Walker& Target) { Target.AddRoomOpening(TEXT("Back"), true); })));
            Row(Pair(Button(TEXT("左牆加門洞"), [](AB09Walker& Target) { Target.AddRoomOpening(TEXT("Left"), false); }), Button(TEXT("左牆加窗戶"), [](AB09Walker& Target) { Target.AddRoomOpening(TEXT("Left"), true); })));
            const TArray<TSharedPtr<FJsonValue>>* Openings = nullptr;
            if (Walker->World->Document.Room()->TryGetArrayField(TEXT("Openings"), Openings))
                for (int32 Index = 0; Index < Openings->Num(); ++Index)
                {
                    const auto Opening = (*Openings)[Index]->AsObject();
                    if (!Opening) continue;
                    const FString Title = FString::Printf(TEXT("%s%s %d"), D::String(Opening, TEXT("Wall"), TEXT("Back")) == TEXT("Back") ? TEXT("後牆") : TEXT("左牆"),
                        D::Boolean(Opening, TEXT("IsWindow")) ? TEXT("窗戶") : TEXT("門洞"), Index + 1);
                    const FString Path = FString::Printf(TEXT("Room.Openings.%d"), Index);
                    Row(Pair(SNew(STextBlock).Text(FText::FromString(Title)).Font(PanelFont()).ColorAndOpacity(PanelAccent), Button(TEXT("移除"), [Index](AB09Walker& Target) { Target.RemoveRoomOpening(Index); })), 6);
                    Row(Field(TEXT("中心位置"), Path + TEXT(".Center"), TEXT("cm")));
                    Row(Field(TEXT("開口寬"), Path + TEXT(".Width"), TEXT("cm")));
                    Row(Field(TEXT("開口高"), Path + TEXT(".Height"), TEXT("cm")));
                    if (D::Boolean(Opening, TEXT("IsWindow"))) Row(Field(TEXT("窗台高"), Path + TEXT(".SillHeight"), TEXT("cm")));
                }
        }
        Row(Note(TEXT("點選物件可編輯，Shift＋左鍵可多選後一起拖曳。")), 8);
        return;
    }

    const FString Kind = D::String(Item, TEXT("Kind"));
    const auto Properties = Walker->SelectedProperties();
    const bool bHanging = D::Child(Properties, TEXT("hanging")).IsValid();
    const int32 Count = Walker->SelectionIds().Num();
    if (Count > 1) Row(Note(FString::Printf(TEXT("已選 %d 件。移動、旋轉、複製、刪除套用整組。材質與其他屬性只改主選物件。"), Count)));
    Row(Caption(TEXT("選取的物件")), 0);
    Row(TextRow(TEXT("名稱"), TEXT("Name")));
    if (bHanging)
    {
        Row(Field(TEXT("燈罩直徑"), TEXT("ShadeDiameter"), TEXT("cm")));
        Row(Field(TEXT("吊線長度"), TEXT("Cord"), TEXT("cm")));
        Row(Field(TEXT("燈座高度"), TEXT("Mount"), TEXT("cm")));
    }
    else
    {
        Row(Field(TEXT("寬"), TEXT("Width"), TEXT("cm")));
        Row(Field(TEXT("深"), TEXT("Depth"), TEXT("cm")));
        if (Kind == TEXT("beam"))
        {
            Row(Field(TEXT("樑高"), TEXT("Height"), TEXT("cm")));
            Row(SNew(STextBlock).Font(PanelFont()).ColorAndOpacity(PanelMuted).Text_Lambda([this]()
            {
                const auto* W = Owner.Get();
                return W ? FText::FromString(FString::Printf(TEXT("貼齊天花板 · 樑下淨高 %.1f cm"), W->SelectedValue(TEXT("Y")))) : FText::GetEmpty();
            }));
        }
        else
        {
            Row(Field(TEXT("高"), TEXT("Height"), TEXT("cm")));
            Row(Field(TEXT("離地"), TEXT("Y"), TEXT("cm")));
        }
    }
    Row(Field(Count > 1 ? TEXT("整組旋轉") : TEXT("旋轉"), TEXT("Rotation"), TEXT("°")));
    Row(Field(TEXT("位置 X"), TEXT("X"), TEXT("cm")));
    Row(Field(TEXT("位置 Z"), TEXT("Z"), TEXT("cm")));
    Row(Pair(Button(TEXT("↺ 15° (Q)"), [](AB09Walker& Target) { Target.RotateSelected(-15); }), Button(TEXT("↻ 15° (E)"), [](AB09Walker& Target) { Target.RotateSelected(15); })), 6);
    Row(SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 2, 0) [ Button(Count > 1 ? TEXT("整組複製") : TEXT("複製"), [](AB09Walker& Target) { Target.DuplicateSelected(); }) ]
        + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 2, 0) [ Button(Count > 1 ? TEXT("整組刪除") : TEXT("刪除"), [](AB09Walker& Target) { Target.DeleteSelected(); }) ]
        + SHorizontalBox::Slot().FillWidth(1).Padding(2, 0, 0, 0)
        [ Button([](AB09Walker& Target) { return D::Boolean(Target.SelectedItem(), TEXT("Locked")) ? FString(TEXT("解鎖")) : FString(TEXT("鎖定")); }, [](AB09Walker& Target) { Target.ToggleItemLock(); }) ]);

    if (Kind != TEXT("model") && Kind != TEXT("light") && Kind != TEXT("lightstrip"))
    {
        Head(TEXT("外觀"));
        Row(TextRow(TEXT("顏色"), TEXT("Color"), TEXT("#RRGGBB")));
        if (AHomeformWorld::HasSurface(Item)) Finish(TEXT("材質"), TEXT("Surface"));
    }
    const auto* Furniture = Walker->World->FindActor(Walker->SelectedId());
    if (Furniture && !Furniture->FinishLabels.IsEmpty())
    {
        Head(TEXT("分部位材質"));
        for (const auto& Group : Furniture->FinishLabels)
            Finish(Group.Value, TEXT("PartFinishes.") + Group.Key + TEXT(".Surface"));
    }
    if (Kind == TEXT("person"))
    {
        Head(TEXT("人物"));
        Row(Button(TEXT("進入人物視角"), [](AB09Walker& Target) { Target.EnterWalk(Target.SelectedId()); }));
        Row(Button([](AB09Walker& Target) { return FString(Target.SelectedSeated() ? TEXT("站起來") : TEXT("坐到最近的座位")); }, [](AB09Walker& Target) { Target.ToggleSelectedSeat(); }));
        Row(Note(TEXT("把人物移到椅子、沙發或床旁邊（1 公尺內）再坐下。")));
    }
    if (Kind == TEXT("floorzone"))
    {
        Row(TextRow(TEXT("平面圖備註"), TEXT("PlanLabel"), TEXT("例如 客廳")));
        Row(FlagRow(TEXT("室外（不加天花板）"), TEXT("IsOutdoor")));
    }
    if (IsOpening(Kind))
    {
        Head(TEXT("牆面開口"));
        Row(Field(TEXT("開口寬"), TEXT("OpeningWidth"), TEXT("cm")));
        Row(Field(TEXT("開口高"), TEXT("OpeningHeight"), TEXT("cm")));
        if (Kind == TEXT("windowwall"))
        {
            Row(Field(TEXT("窗台高"), TEXT("SillHeight"), TEXT("cm")));
            Row(Field(TEXT("下方固定玻璃"), TEXT("FixedGlassHeight"), TEXT("cm")));
        }
        if (Kind == TEXT("slidingdoor"))
        {
            Row(Field(TEXT("開啟程度"), TEXT("SlideAmount"), TEXT("%")));
            Row(Pair(Button(TEXT("關上"), [](AB09Walker& Target) { Target.SetSelectedValue(TEXT("SlideAmount"), 0); }), Button(TEXT("全開"), [](AB09Walker& Target) { Target.SetSelectedValue(TEXT("SlideAmount"), 100); })));
        }
    }
    if (Walker->CanOpen(Item))
    {
        Head(TEXT("開關"));
        const TArray<FString> Directions = Walker->OpenDirections(Item);
        if (Directions.Num() == 2)
        {
            // Both ways side by side, so that it can go straight from one to the other.
            auto Way = [&](const FString& Direction)
            {
                const auto* Shape = Walker->World->OpenShape(Walker->World->ResolveModel(Item), Direction);
                const FString Label = D::String(Shape->Properties, TEXT("open_label"), TEXT("打開"));
                return Button([Label, Direction](AB09Walker& Target)
                {
                    const bool bNow = Target.SelectedFlag(TEXT("Open")) && Target.SelectedText(TEXT("OpenDirection")) == Direction;
                    return bNow ? TEXT("✓ ") + Label : Label;
                }, [Direction](AB09Walker& Target) { Target.OpenTowards(Target.SelectedId(), Direction); });
            };
            Row(Pair(Way(Directions[0]), Way(Directions[1])));
            Row(Button([](AB09Walker& Target) { return Target.SelectedFlag(TEXT("Open")) ? TEXT("關上 (F)") : TEXT("✓ 已關上"); },
                [](AB09Walker& Target) { if (Target.SelectedFlag(TEXT("Open"))) Target.ToggleOpen(Target.SelectedId()); }));
            Row(Note(TEXT("左右以物件正面看為準。漫遊時看著左側或右側按 F，就往那一側開。")));
        }
        else
        {
            Row(Button([](AB09Walker& Target) { return Target.OpenLabel(Target.SelectedItem()) + TEXT(" (F)"); }, [](AB09Walker& Target) { Target.ToggleOpen(Target.SelectedId()); }));
            Row(Note(TEXT("漫遊時看著它按 F 也可以開關。狀態會跟著專案儲存。")));
        }
    }
    if (D::String(Item, TEXT("ModelId")) == TEXT("homeform-lounge/ivory-wave-curtain-275"))
    {
        Head(TEXT("窗簾發亮"));
        Row(FlagRow(TEXT("啟用窗簾發亮"), TEXT("CurtainGlow")));
        Row(Field(TEXT("背光亮度"), TEXT("CurtainLumens"), TEXT("lm")));
        Row(Field(TEXT("背光色溫"), TEXT("CurtainKelvin"), TEXT("K")));
        Row(Field(TEXT("上緣洗光"), TEXT("CurtainWash"), TEXT("%")));
        Row(Field(TEXT("紗布透光程度"), TEXT("CurtainTransmission"), TEXT("%")));
        Row(Caption(TEXT("洗光依鄰近下照燈槽的亮度調整")));
        Row(Caption(TEXT("無燈槽時，100% 為 50 lm")));
    }
    if (Walker->SelectedHasLight() || Kind == TEXT("light") || Kind == TEXT("lightstrip"))
    {
        Head(TEXT("燈具"));
        Row(Button([](AB09Walker& Target) { return Target.World && Target.World->LightSwitchOn(Target.SelectedItem()) ? FString(TEXT("關燈 (F)")) : FString(TEXT("開燈 (F)")); }, [](AB09Walker& Target) { Target.ToggleSelectedLight(); }));
        Row(TextRow(TEXT("開關名稱"), TEXT("LightSwitchName"), D::String(Item, TEXT("Name"))));
        const bool bUpChannel = AHomeDesignItem::IsB03Uplight(Item);
        if (Kind == TEXT("lightstrip") || bUpChannel)
        {
            if (!bUpChannel) Row(Field(TEXT("燈珠密度"), TEXT("StripLedsPerMeter"), TEXT("顆/m")));
            Row(Field(TEXT("每公尺流明"), TEXT("StripLumensPerMeter"), TEXT("lm/m")));
            Row(Field(TEXT("調光"), TEXT("StripDimmer"), TEXT("%")));
            Row(SNew(STextBlock).Font(PanelFont(10)).ColorAndOpacity(PanelMuted).AutoWrapText(true).Text_Lambda([this]()
            {
                auto* Target = Owner.Get();
                if (!Target || !Target->SelectedItem()) return FText::GetEmpty();
                const double Metres = Target->SelectedValue(TEXT("Width")) / 100;
                if (AHomeDesignItem::IsB03Uplight(Target->SelectedItem()))
                    return FText::FromString(FString::Printf(TEXT("上照總光通量 %.0f lm"), Metres * Target->SelectedValue(TEXT("StripLumensPerMeter")) * Target->SelectedValue(TEXT("StripDimmer")) / 100));
                return FText::FromString(FString::Printf(TEXT("共 %d 顆燈珠 · 總光通量 %.0f lm"), FMath::Max(1, FMath::RoundToInt32(Metres * Target->SelectedValue(TEXT("StripLedsPerMeter")))),
                    Metres * Target->SelectedValue(TEXT("StripLumensPerMeter")) * Target->SelectedValue(TEXT("StripDimmer")) / 100));
            }));
        }
        else Row(Field(TEXT("亮度"), TEXT("Brightness"), TEXT("lm")));
        Row(Field(TEXT("色溫"), TEXT("ColorTemperatureKelvin"), TEXT("K")));
        // A model's range belongs to its furniture properties; plain lights keep their own.
        Row(Field(TEXT("照射範圍"), Kind == TEXT("model") ? TEXT("Properties.light.range_m") : TEXT("LightRange"), TEXT("cm")));
        Row(Button([](AB09Walker& Target) { return Target.LightsOnly() ? FString(TEXT("牆面遮光：開（僅燈光照明時固定）")) : Target.SelectedFlag(TEXT("CastShadows"), true) ? FString(TEXT("牆面遮光：開")) : FString(TEXT("牆面遮光：關")); },
            [](AB09Walker& Target) { if (!Target.LightsOnly()) Target.SetSelectedFlag(TEXT("CastShadows"), !Target.SelectedFlag(TEXT("CastShadows"), true)); }));
    }
    if (Kind == TEXT("model") && Properties)
    {
        Head(TEXT("家具屬性"));
        Row(Button([](AB09Walker& Target) { return TEXT("類型：") + AB09Walker::FurnitureTypeName(Target.SelectedText(TEXT("Properties.type"))); }, [](AB09Walker& Target) { Target.CycleFurnitureType(); }));
        if (D::String(Properties, TEXT("type")) != TEXT("rug")) Row(FlagRow(TEXT("可以坐"), TEXT("Properties.can_sit")));
        if (D::Boolean(Properties, TEXT("can_sit")))
        {
            Row(Field(TEXT("座面高"), TEXT("SeatHeight"), TEXT("cm")));
            Row(Field(TEXT("座面寬"), TEXT("SeatWidth"), TEXT("cm")));
            Row(Field(TEXT("椅背傾角"), TEXT("Properties.seat_tilt_degrees"), TEXT("°")));
        }
        if (D::Child(Properties, TEXT("light"))) Row(FlagRow(TEXT("作為燈具發光"), TEXT("EmitsLight"), true));
        Row(FlagRow(TEXT("可放在桌面／檯面上"), TEXT("Properties.rests_on_surfaces")));
        Row(FlagRow(TEXT("可掛衣服"), TEXT("Properties.can_hang_clothes")));
        if (D::Boolean(Properties,TEXT("can_hang_clothes")))
        {
            Row(Field(TEXT("可掛長度"), TEXT("Properties.rail_length_ratio"), TEXT("cm")));
            Row(Field(TEXT("桿頂距底部"), TEXT("Properties.rail_height_ratio"), TEXT("cm")));
            Row(Field(TEXT("桿心距背面"), TEXT("Properties.rail_depth_ratio"), TEXT("cm")));
            Row(Field(TEXT("預設掛角"), TEXT("Properties.rail_angle_degrees"), TEXT("°")));
        }
        Row(FlagRow(TEXT("可被懸掛"), TEXT("Properties.can_be_hung")));
        if (D::Boolean(Properties,TEXT("can_be_hung")))
        {
            Row(Field(TEXT("掛鉤 X"), TEXT("Properties.hook_x_ratio"), TEXT("cm")));
            Row(Field(TEXT("掛鉤高度"), TEXT("Properties.hook_y_ratio"), TEXT("cm")));
            Row(Field(TEXT("掛鉤 Z"), TEXT("Properties.hook_z_ratio"), TEXT("cm")));
            if (Item->HasField(TEXT("HangParent")))
            {
                Row(Note(TEXT("已掛載。拖離衣桿或直接修改位置可解除掛載。")));
                Row(Button(TEXT("解除掛載"), [](AB09Walker& Target){ Target.UnhangSelected(); }));
            }
        }
    }
    TArray<FHomeClearance> Gaps;
    Walker->Clearances(Gaps);
    if (!Gaps.IsEmpty())
    {
        Head(TEXT("距牆淨距"));
        static const TCHAR* Sides[] = { TEXT("左側 −X"), TEXT("右側 +X"), TEXT("上側 −Z"), TEXT("下側 +Z") };
        for (const auto& Gap : Gaps) Row(Field(Sides[Gap.Side], FString::Printf(TEXT("Clear%d"), Gap.Side), TEXT("cm")));
        Row(Note(TEXT("從物件外緣量到牆面，已計入牆厚。輸入 0 可貼齊，負值代表重疊。")));
    }
}
