// Furnishing the design that is open: what the assistant is told about it, and how its answer is carried out.
// The assistant sees the rooms, walls, openings, what already stands there and the catalogue; it answers with catalogue
// pieces in the design's own coordinates, colours, and the kinds of furniture the catalogue lacks.
// It decides nothing here: a piece it names is placed only if the catalogue has it and there is room for it.
#include "B09GameMode.h"
#include "HomeformDocument.h"
#include "HomeformWorld.h"
#include "Serialization/JsonSerializer.h"

namespace
{
using D = FHomeformDocument;

TSharedPtr<FJsonObject> FurnishJson(const FString& Text)
{
    TSharedPtr<FJsonObject> Json;
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json);
    return Json;
}

// Centimetres on the plan: x to the right, y towards the front.
struct FPlot { double X0 = 0, Y0 = 0, X1 = 0, Y1 = 0; };

FPlot PlotOf(double X, double Y, double Width, double Depth, double Radians)
{
    const double C = FMath::Abs(FMath::Cos(Radians)), S = FMath::Abs(FMath::Sin(Radians));
    const double HalfX = (C * Width + S * Depth) / 2, HalfY = (S * Width + C * Depth) / 2;
    return { X - HalfX, Y - HalfY, X + HalfX, Y + HalfY };
}
FPlot PlotOf(const TSharedPtr<FJsonObject>& Item)
{
    return PlotOf(D::Number(Item, TEXT("X")) * 100, D::Number(Item, TEXT("Z")) * 100, D::Number(Item, TEXT("Width"), 1) * 100,
        D::Number(Item, TEXT("Depth"), 1) * 100, D::Number(Item, TEXT("Rotation")));
}
bool PlotsOverlap(const FPlot& A, const FPlot& B, double Slack) { return A.X0 < B.X1 - Slack && B.X0 < A.X1 - Slack && A.Y0 < B.Y1 - Slack && B.Y0 < A.Y1 - Slack; }
bool PlotHolds(const FPlot& Room, double X, double Y) { return X >= Room.X0 && X <= Room.X1 && Y >= Room.Y0 && Y <= Room.Y1; }

bool IsOpeningKind(const FString& Kind) { return Kind == TEXT("doorway") || Kind == TEXT("windowwall") || Kind == TEXT("slidingdoor"); }
bool IsWallKind(const FString& Kind) { return Kind == TEXT("wall") || Kind == TEXT("column"); }
bool IsShellKind(const FString& Kind)
{ return IsWallKind(Kind) || IsOpeningKind(Kind) || Kind == TEXT("floorzone") || Kind == TEXT("beam") || Kind == TEXT("ceilingpanel"); }

// Things that share a floor area with furniture without being in its way.
bool SharesFloor(const TSharedPtr<FJsonObject>& Item)
{
    const FString Kind = D::String(Item, TEXT("Kind"));
    if (Kind == TEXT("light") || Kind == TEXT("lightstrip") || Kind == TEXT("person")) return true;
    const auto Properties = D::Child(Item, TEXT("Properties"));
    const FString Type = D::String(Properties, TEXT("type"));
    return Type == TEXT("rug") || D::Number(Item, TEXT("Y")) > 1.2
        || (Properties && (Properties->HasField(TEXT("hanging")) || Properties->HasField(TEXT("ceiling_offset_m")) || Properties->HasField(TEXT("rests_on_surfaces"))));
}

struct FFurnishRoom { FString Id, Name, ItemId; FPlot Plot; bool bOutdoor = false; };

TArray<FFurnishRoom> RoomsOf(const AHomeformWorld& World)
{
    TArray<FFurnishRoom> Rooms;
    if (World.HasShell())
    {
        const auto Room = World.Document.Room();
        Rooms.Add({ TEXT("room"), TEXT("房間"), FString(),
            PlotOf(D::Number(Room, TEXT("CenterX")) * 100, D::Number(Room, TEXT("CenterZ")) * 100, D::Number(Room, TEXT("Width"), 5.8) * 100, D::Number(Room, TEXT("Depth"), 4.4) * 100, 0) });
    }
    for (const auto& Value : World.Document.Items())
    {
        const auto Item = Value->AsObject();
        if (D::String(Item, TEXT("Kind")) != TEXT("floorzone")) continue;
        const FString Label = D::String(Item, TEXT("PlanLabel")).TrimStartAndEnd();
        Rooms.Add({ D::String(Item, TEXT("Id")).Left(6), Label.IsEmpty() ? D::String(Item, TEXT("Name")) : Label, D::String(Item, TEXT("Id")), PlotOf(Item), D::Boolean(Item, TEXT("IsOutdoor")) });
    }
    return Rooms;
}

bool IsColour(const FString& Text)
{
    if (Text.Len() != 7 || Text[0] != TEXT('#')) return false;
    for (int32 Index = 1; Index < 7; ++Index) if (!FChar::IsHexDigit(Text[Index])) return false;
    return true;
}

// Legacy plans saved in earlier conversations.
struct FRoomLighting
{
    int32 Kelvin, Percent;
    explicit FRoomLighting(const TSharedPtr<FJsonObject>& Json)
        : Kelvin(D::Number(Json, TEXT("kelvin"))), Percent(D::Number(Json, TEXT("brightnessPercent")))
    {
        if (Kelvin < 2000 || Kelvin > 6500) Kelvin = 0;
        if (Percent < 20 || Percent > 200) Percent = 0;
    }
    bool Active() const { return Kelvin || Percent; }
    static bool Supports(const TSharedPtr<FJsonObject>& Item)
    {
        const FString Kind = D::String(Item, TEXT("Kind"));
        return Kind == TEXT("light") || Kind == TEXT("lightstrip") || D::Boolean(Item, TEXT("EmitsLight"));
    }
    void Apply(const TSharedPtr<FJsonObject>& Item) const
    {
        Item->SetBoolField(TEXT("LightEnabled"), true);
        if (Kelvin) Item->SetNumberField(TEXT("ColorTemperatureKelvin"), Kelvin);
        if (Percent && Percent != 100)
        {
            const bool Strip = D::String(Item, TEXT("Kind")) == TEXT("lightstrip");
            const TCHAR* Field = Strip ? TEXT("StripLumensPerMeter") : TEXT("Brightness");
            const double Default = Strip ? D::Number(Item, TEXT("Brightness"), .85) * 800 / 2.4 : 1.;
            Item->SetNumberField(Field, FMath::Clamp(D::Number(Item, Field, Default) * Percent / 100., 0., Strip ? 5000. : 12.5));
        }
    }
};
}

bool AB09Walker::IsFurnish(const FString& Spec)
{
    const auto Json = FurnishJson(Spec);
    return Json && Json->HasTypedField<EJson::Array>(TEXT("missing")) && (Json->HasTypedField<EJson::Array>(TEXT("actions")) || (Json->HasTypedField<EJson::Array>(TEXT("items")) && Json->HasTypedField<EJson::String>(TEXT("room"))));
}

FString AB09Walker::DescribeFurnish(const FString& Spec) const
{
    const auto Json = FurnishJson(Spec);
    if (!Json || !World) return {};
    if (Json->HasField(TEXT("actions"))) return DescribeActions(Json);
    FString RoomName = D::String(Json, TEXT("room"));
    for (const auto& Room : RoomsOf(*World)) if (Room.Id == RoomName) RoomName = Room.Name;
    TArray<FString> Order;
    TMap<FString, int32> Count;
    TArray<FString> Unavailable;
    for (const auto& Value : Json->GetArrayField(TEXT("items")))
    {
        const auto* Entry = World->FindModel(D::String(Value->AsObject(), TEXT("model")));
        if (!Entry || AHomeformWorld::IsVariant(*Entry)) { Unavailable.AddUnique(D::String(Value->AsObject(), TEXT("model"))); continue; }
        if (!Count.Contains(Entry->Name)) Order.Add(Entry->Name);
        ++Count.FindOrAdd(Entry->Name);
    }
    TArray<FString> Parts;
    for (const FString& Name : Order) Parts.Add(Count[Name] > 1 ? FString::Printf(TEXT("%s ×%d"), *Name, Count[Name]) : Name);
    FString Text = FString::Printf(TEXT("「%s」的擺設提案\n"), *RoomName);
    Text += Parts.IsEmpty() ? FString(TEXT("沒有可以擺放的家具。")) : TEXT("家具：") + FString::Join(Parts, TEXT("、"));
    if (!Unavailable.IsEmpty()) Text += TEXT("\n無法使用的模型 ID（已略過）：") + FString::Join(Unavailable, TEXT("、"));
    TArray<FString> Colours;
    const struct { const TCHAR* Field; const TCHAR* Label; } Shades[] = { { TEXT("wallColour"), TEXT("牆面") }, { TEXT("floorColour"), TEXT("地板") }, { TEXT("ceilingColour"), TEXT("天花板") } };
    for (const auto& Shade : Shades)
        if (IsColour(D::String(Json, Shade.Field))) Colours.Add(FString(Shade.Label) + TEXT(" ") + D::String(Json, Shade.Field).ToLower());
    if (!Colours.IsEmpty()) Text += TEXT("\n顏色：") + FString::Join(Colours, TEXT("、"));
    const FRoomLighting Lighting(Json);
    if (Lighting.Active()) Text += TEXT("\n開啟房內現有及新增燈具");
    if (Lighting.Kelvin) Text += FString::Printf(TEXT("，色溫 %d K"), Lighting.Kelvin);
    if (Lighting.Percent) Text += FString::Printf(TEXT("，亮度為原來的 %d%%"), Lighting.Percent);
    const auto& Missing = Json->GetArrayField(TEXT("missing"));
    if (!Missing.IsEmpty())
    {
        Text += TEXT("\n\n建議自行補齊的模型（寬 × 深 × 高）：");
        for (const auto& Value : Missing)
        {
            const auto Need = Value->AsObject();
            Text += FString::Printf(TEXT("\n・%s（約 %.0f × %.0f × %.0f 公分）：%s"), *D::String(Need, TEXT("name")), D::Number(Need, TEXT("widthCm")), D::Number(Need, TEXT("depthCm")), D::Number(Need, TEXT("heightCm")), *D::String(Need, TEXT("reason")));
        }
        Text += TEXT("\n這些模型不會自動建立。補齊後可再請 AI 規劃。");
    }
    const FString Note = D::String(Json, TEXT("note")).TrimStartAndEnd();
    if (!Note.IsEmpty()) Text += TEXT("\n\n") + Note;
    return Text;
}

// One undo step. Returns what was done, for the user to read.
FString AB09Walker::ApplyFurnish(const FString& Spec)
{
    const auto Json = FurnishJson(Spec);
    if (!Json || !World || !World->Document.Root || !IsFurnish(Spec)) return TEXT("這份提案無法套用。");
    if (Json->HasField(TEXT("actions"))) return ApplyActions(Json);
    const auto Rooms = RoomsOf(*World);
    const FString RoomId = D::String(Json, TEXT("room"));
    const FFurnishRoom* Target = Rooms.FindByPredicate([&RoomId](const FFurnishRoom& Room) { return Room.Id == RoomId; });
    if (!Target) return TEXT("找不到提案指定的房間，設計稿可能已經改過。請重新描述一次。");

    // What new pieces must keep clear of.
    struct FObstacle { FPlot Plot; double Bottom, Top; };
    TArray<FObstacle> Taken;
    TArray<FPlot> Solid;
    TArray<FString> Skipped;
    for (const auto& Value : World->Document.Items())
    {
        const auto Item = Value->AsObject();
        const FString Kind = D::String(Item, TEXT("Kind"));
        if (IsWallKind(Kind) || IsOpeningKind(Kind)) Solid.Add(PlotOf(Item));
        else if (!IsShellKind(Kind) && !SharesFloor(Item))
        {
            const double Bottom = D::Number(Item, TEXT("Y"));
            Taken.Add({PlotOf(Item), Bottom, Bottom + D::Number(Item, TEXT("Height"))});
        }
    }
    const double Ceiling = World->RoomHeight();
    int32 Placed = 0, Painted = 0, Frozen = 0;
    TArray<FString> Unavailable;
    const FRoomLighting Lighting(Json);
    int32 Lit = 0;
    World->Document.BeginHold();
    if (Lighting.Active())
    {
        TArray<FString> Lights;
        for (const auto& Value : World->Document.Items())
        {
            const auto Item = Value->AsObject();
            if (FRoomLighting::Supports(Item) && PlotHolds(Target->Plot, D::Number(Item, TEXT("X")) * 100, D::Number(Item, TEXT("Z")) * 100))
                Lights.Add(D::String(Item, TEXT("Id")));
        }
        for (const FString& Id : Lights)
            if (World->Document.Edit(Id, [&](const TSharedPtr<FJsonObject>& Item){ Lighting.Apply(Item); })) ++Lit;
    }
    for (const auto& Value : Json->GetArrayField(TEXT("items")))
    {
        const auto Wanted = Value->AsObject();
        const auto* Entry = World->FindModel(D::String(Wanted, TEXT("model")));
        if (!Entry || AHomeformWorld::IsVariant(*Entry)) { Unavailable.AddUnique(D::String(Wanted, TEXT("model"))); continue; }
        const auto Item = World->NewModelItem(*Entry);
        const int32 Degrees = ((FMath::RoundToInt32(D::Number(Wanted, TEXT("rotation")) / 90) % 4) + 4) % 4 * 90;
        const bool bSideways = Degrees % 180 != 0;
        const double Across = (bSideways ? Entry->Size.Y : Entry->Size.X), Along = (bSideways ? Entry->Size.X : Entry->Size.Y);
        double X = D::Number(Wanted, TEXT("xCm")), Y = D::Number(Wanted, TEXT("yCm"));
        const auto* Area = Target;
        if (Across > Area->Plot.X1 - Area->Plot.X0 || Along > Area->Plot.Y1 - Area->Plot.Y0 || Entry->Size.Z > Ceiling * 100)
        { Skipped.Add(Entry->Name + TEXT("（超出房間尺寸）")); continue; }
        auto Inside = [](double At, double From, double To, double Size) { return Size >= To - From ? (From + To) / 2 : FMath::Clamp(At, From + Size / 2, To - Size / 2); };
        X = Inside(X, Area->Plot.X0, Area->Plot.X1, Across); Y = Inside(Y, Area->Plot.Y0, Area->Plot.Y1, Along);
        Item->SetNumberField(TEXT("X"), X / 100); Item->SetNumberField(TEXT("Z"), Y / 100);
        Item->SetNumberField(TEXT("Rotation"), FMath::DegreesToRadians(double(Degrees)));
        // The height a piece is placed at by hand: on the floor, just above it for a rug, or under the ceiling.
        const auto Properties = D::Child(Item, TEXT("Properties"));
        const double Height = D::Number(Item, TEXT("Height"), 1);
        double Up = FMath::Clamp(D::Number(Properties, TEXT("default_elevation_m")), 0., FMath::Max(0., Ceiling - Height));
        if (D::String(Properties, TEXT("type")) == TEXT("rug")) Up = .01;
        else if (Properties && Properties->HasTypedField<EJson::Object>(TEXT("hanging"))) Up = FMath::Max(0.0, Ceiling - Height);
        else if (Properties && Properties->HasTypedField<EJson::Number>(TEXT("ceiling_offset_m"))) Up = FMath::Max(0.0, Ceiling - D::Number(Properties, TEXT("ceiling_offset_m")) - Height);
        if (D::Boolean(Properties, TEXT("rests_on_surfaces")))
        {
            double Support = 0;
            for (const auto& Existing : World->Document.Items())
            {
                const auto Base = Existing->AsObject();
                const auto Props = D::Child(Base, TEXT("Properties"));
                const FString Type = D::String(Props, TEXT("type"));
                if (Type != TEXT("sofa") && Type != TEXT("table") && Type != TEXT("cabinet") && Type != TEXT("tvstand") && Type != TEXT("shelf")) continue;
                if (!PlotHolds(PlotOf(Base), X, Y)) continue;
                const double Level = D::Number(Base, TEXT("Y")) + D::Number(Base, TEXT("Height")) * D::Number(Props, TEXT("seat_height_ratio"), 1);
                if (Level + Height <= Ceiling) Support = FMath::Max(Support, Level);
            }
            if (Support <= 0) { Skipped.Add(Entry->Name + TEXT("（下方沒有合適的支撐面）")); continue; }
            Up = Support;
        }
        Item->SetNumberField(TEXT("Y"), Up);
        const FPlot Plot = PlotOf(X, Y, Across, Along, 0);
        const bool bShares = SharesFloor(Item);
        if (Solid.ContainsByPredicate([&](const FPlot& Other) { return PlotsOverlap(Plot, Other, 1); }))
        { Skipped.Add(Entry->Name + TEXT("（碰到牆柱或門窗）")); continue; }
        if (!bShares && Taken.ContainsByPredicate([&](const FObstacle& Other)
            { return Up < Other.Top - .005 && Up + Height > Other.Bottom + .005 && PlotsOverlap(Plot, Other.Plot, 1); }))
        { Skipped.Add(Entry->Name + TEXT("（與其他家具重疊）")); continue; }
        const bool Tune = Lighting.Active() && FRoomLighting::Supports(Item);
        if (Tune) Lighting.Apply(Item);
        if (World->Document.Add(Item).IsEmpty()) { Skipped.Add(Entry->Name + TEXT("（無法新增）")); continue; }
        if (!bShares) Taken.Add({Plot, Up, Up + Height});
        if (Tune) ++Lit;
        ++Placed;
    }
    // Paint. A plain room keeps its colours in the room record; a drawn plan has a floor area and walls of its own.
    const FString Wall = D::String(Json, TEXT("wallColour")).ToLower(), Floor = D::String(Json, TEXT("floorColour")).ToLower(), Top = D::String(Json, TEXT("ceilingColour")).ToLower();
    auto Paint = [](const TSharedPtr<FJsonObject>& Holder, const TCHAR* Field, const FString& Colour, const TCHAR* Style)
    {
        Holder->SetStringField(Field, Colour);
        if (const auto Finish = D::Child(Holder, Style)) Finish->SetStringField(TEXT("Material"), FString());
    };
    if (Target->ItemId.IsEmpty())
    {
        if (IsColour(Wall) || IsColour(Floor) || IsColour(Top))
            World->Document.Edit(FString(), [&](const TSharedPtr<FJsonObject>& Root)
            {
                const auto Room = D::Child(Root, TEXT("Room"));
                if (!Room) return;
                if (IsColour(Wall)) { Paint(Room, TEXT("WallColor"), Wall, TEXT("WallSurface")); ++Painted; }
                if (IsColour(Floor)) { Paint(Room, TEXT("FloorColor"), Floor, TEXT("FloorSurface")); ++Painted; }
                if (IsColour(Top)) { Room->SetStringField(TEXT("CeilingColor"), Top); ++Painted; }
            });
    }
    else
    {
        TArray<TPair<FString, FString>> Jobs;
        if (IsColour(Floor)) Jobs.Emplace(Target->ItemId, Floor);
        // Walls that run along the room's edge. A wall has one colour, so its other face changes too.
        FPlot Edge = Target->Plot;
        Edge.X0 -= 30; Edge.Y0 -= 30; Edge.X1 += 30; Edge.Y1 += 30;
        if (IsColour(Wall))
            for (const auto& Value : World->Document.Items())
            {
                const auto Item = Value->AsObject();
                const FString Kind = D::String(Item, TEXT("Kind"));
                if ((Kind == TEXT("wall") || IsOpeningKind(Kind)) && PlotsOverlap(PlotOf(Item), Edge, 0)) Jobs.Emplace(D::String(Item, TEXT("Id")), Wall);
            }
        // The freeze guards the plan's shape. Paint asked for by name is not a change of shape, so it goes through and the freeze is put back.
        const bool bFrozen = !Jobs.IsEmpty() && World->Document.StructuresLocked();
        if (bFrozen) World->Document.SetStructuresLocked(false);
        for (const auto& Job : Jobs)
        {
            const bool bDone = World->Document.Edit(Job.Key, [&](const TSharedPtr<FJsonObject>& Item) { Paint(Item, TEXT("Color"), Job.Value, TEXT("Surface")); });
            if (bDone) ++Painted; else ++Frozen;
        }
        if (bFrozen) World->Document.SetStructuresLocked(true);
    }
    World->Document.EndHold();
    World->Document.SelectedId.Reset();
    Changed();

    FString Text = FString::Printf(TEXT("已在「%s」放了 %d 件家具"), *Target->Name, Placed);
    if (Lighting.Active()) Text += FString::Printf(TEXT("，已調整 %d 盞燈"), Lit);
    if (Target->ItemId.Len() && IsColour(Top)) Text += TEXT("（此平面圖不支援整間天花板上色）");
    if (IsColour(Wall) && Target->ItemId.Len()) Text += TEXT("（共用牆兩面會一起上色）");
    if (Painted) Text += TEXT("，並換了顏色");
    Text += TEXT("。按復原可以一次取消。");
    if (!Skipped.IsEmpty()) Text += TEXT("\n因空間或擺放限制略過：") + FString::Join(Skipped, TEXT("、"));
    if (!Unavailable.IsEmpty()) Text += TEXT("\n無法使用的模型 ID（已略過）：") + FString::Join(Unavailable, TEXT("、"));
    if (Frozen) Text += TEXT("\n有些牆面或地板個別鎖定了，顏色沒有全部套用。");
    return Text;
}
