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
FString PlotSpan(const FPlot& P) { return FString::Printf(TEXT("x %.0f..%.0f, y %.0f..%.0f"), P.X0, P.X1, P.Y0, P.Y1); }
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

const TCHAR* FurnishInstructions =
    TEXT("You furnish and colour one room of a home design that is already drawn. Reply in the language of the request.\n")
    TEXT("You are given the design: its rooms, walls, openings and what already stands in it, then the catalogue of furniture that can be placed.\n")
    TEXT("Coordinates are whole centimetres on the plan: x grows to the right and y grows towards the front (down the page). A range a..b is the space a thing covers.\n")
    TEXT("Choose the room the request names; when it names none, the main living room. Put its id in room.\n")
    TEXT("Place furniture only from the catalogue, by its exact id, at the centre of the piece. Sizes are width x depth x height at rotation 0, where\n")
    TEXT("width runs along x and the front of the piece faces larger y. rotation 90 faces larger x, 180 faces smaller y, 270 faces smaller x; at 90 or 270\n")
    TEXT("width and depth swap. Keep every piece wholly inside the room's range, clear of walls, of pieces already there and of each other; rugs may lie\n")
    TEXT("under furniture and ceiling lamps may hang over it. Leave 80 cm clear in front of every door and along the walking routes between openings.\n")
    TEXT("Put sofas, cabinets, shelves and TV stands with their back against a wall, the front facing into the room; a TV stand faces the sofa; a low table\n")
    TEXT("goes in front of the sofa with 35 to 45 cm between them; chairs go round their table, facing it.\n")
    TEXT("For a photo, inventory the visible groups first. Preserve the focal wall, sight lines, negative space, palette and materials. Do not add unrelated accent chairs, rugs or cabinets merely to fill space.\n")
    TEXT("A TV wall needs an actual wall TV above a console, aligned opposite the sofa. Include visible shelving, lighting, cushions and dining furniture when shown and space permits. A console alone is not a TV. Prioritise focal pieces before accessories.\n")
    TEXT("Use the listed bottom heights. Put surface objects on a support already listed earlier in items, cushions on the sofa seat. Keep wall-mounted pieces against solid wall. Stay within the selected room, even on open plans.\n")
    TEXT("In note explicitly identify visible features omitted for space or approximated with other models. Include missing custom finishes and built-ins in missing even when a partial substitute exists. If nothing is missing say so.\n")
    TEXT("wallColour, floorColour and ceilingColour are #rrggbb paint colours that suit the style, or an empty string to leave one as it is.\n")
    TEXT("In missing, list every kind of furniture the style needs that the catalogue has nothing close to, with the size it should be and why;\n")
    TEXT("leave it empty when the catalogue is enough. Never invent an id. Explain the arrangement briefly in note.\n")
    TEXT("If the request is not about furnishing or colouring this design, return no items and say so in note.");

const TCHAR* FurnishSchema = TEXT(R"json({
  "type": "object", "additionalProperties": false,
  "required": ["room", "items", "wallColour", "floorColour", "ceilingColour", "missing", "note"],
  "properties": {
    "room": { "type": "string" },
    "items": {
      "type": "array", "maxItems": 40,
      "items": {
        "type": "object", "additionalProperties": false,
        "required": ["model", "xCm", "yCm", "rotation"],
        "properties": {
          "model": { "type": "string" },
          "xCm": { "type": "integer" },
          "yCm": { "type": "integer" },
          "rotation": { "type": "integer", "enum": [0, 90, 180, 270] }
        }
      }
    },
    "wallColour": { "type": "string" },
    "floorColour": { "type": "string" },
    "ceilingColour": { "type": "string" },
    "missing": {
      "type": "array", "maxItems": 12,
      "items": {
        "type": "object", "additionalProperties": false,
        "required": ["name", "widthCm", "depthCm", "heightCm", "reason"],
        "properties": {
          "name": { "type": "string" },
          "widthCm": { "type": "integer" },
          "depthCm": { "type": "integer" },
          "heightCm": { "type": "integer" },
          "reason": { "type": "string" }
        }
      }
    },
    "note": { "type": "string" }
  }
})json");

// Furniture first; small objects are many and matter least, so only some of them are listed.
int32 TypeRank(const FString& Type)
{
    static const TCHAR* Order[] = { TEXT("sofa"), TEXT("chair"), TEXT("table"), TEXT("tvstand"), TEXT("cabinet"), TEXT("storage"), TEXT("shelf"), TEXT("bed"), TEXT("rug"), TEXT("lamp") };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Order); ++Index) if (Type == Order[Index]) return Index;
    return UE_ARRAY_COUNT(Order);
}
}

FString AB09Walker::DesignBrief() const
{
    if (!World || !World->Document.Root) return {};
    const auto Rooms = RoomsOf(*World);
    FString Text = FString::Printf(TEXT("DESIGN \"%s\", ceiling %.0f cm high.\n\nROOMS (id | name | range)\n"), *World->ProjectName(), World->RoomHeight() * 100);
    for (const auto& Room : Rooms) Text += FString::Printf(TEXT("%s | %s%s | %s\n"), *Room.Id, *Room.Name, Room.bOutdoor ? TEXT(" (outdoor)") : TEXT(""), *PlotSpan(Room.Plot));
    FString Walls, Openings, Standing;
    for (const auto& Value : World->Document.Items())
    {
        const auto Item = Value->AsObject();
        const FString Kind = D::String(Item, TEXT("Kind"));
        if (IsWallKind(Kind)) Walls += PlotSpan(PlotOf(Item)) + TEXT("\n");
        else if (IsOpeningKind(Kind)) Openings += FString::Printf(TEXT("%s | %s\n"), Kind == TEXT("windowwall") ? TEXT("window") : Kind == TEXT("slidingdoor") ? TEXT("sliding door") : TEXT("door"), *PlotSpan(PlotOf(Item)));
        else if (!IsShellKind(Kind) && Kind != TEXT("person"))
            Standing += FString::Printf(TEXT("%s | %s | %s\n"), *D::String(Item, TEXT("Name")), *D::String(D::Child(Item, TEXT("Properties")), TEXT("type"), Kind), *PlotSpan(PlotOf(Item)));
    }
    if (World->HasShell()) Walls += TEXT("The room named \"room\" has a wall on every side of its range.\n");
    Text += TEXT("\nWALLS AND COLUMNS (range)\n") + Walls + TEXT("\nOPENINGS (kind | range)\n") + (Openings.IsEmpty() ? FString(TEXT("none drawn\n")) : Openings)
        + TEXT("\nALREADY THERE (name | kind | range)\n") + (Standing.IsEmpty() ? FString(TEXT("nothing\n")) : Standing);

    TArray<const FHomeformCatalogEntry*> Entries;
    for (const auto& Entry : World->Installed) if (!AHomeformWorld::IsVariant(Entry)) Entries.Add(&Entry);
    Entries.StableSort([](const FHomeformCatalogEntry& A, const FHomeformCatalogEntry& B)
    { return TypeRank(D::String(A.Properties, TEXT("type"), TEXT("object"))) < TypeRank(D::String(B.Properties, TEXT("type"), TEXT("object"))); });
    Text += TEXT("\nCATALOGUE (id | name | kind | width x depth x height cm)\n");
    int32 Small = 0, Listed = 0;
    for (const auto* Entry : Entries)
    {
        const FString Type = D::String(Entry->Properties, TEXT("type"), TEXT("object"));
        if (TypeRank(Type) >= 10 && !Entry->Id.Contains(TEXT("reference-")) && ++Small > 120) continue;
        if (++Listed > 600) break;
        Text += FString::Printf(TEXT("%s | %s | %s | %.0f x %.0f x %.0f | bottom %.0f cm%s\n"), *Entry->Id, *Entry->Name, *Type, Entry->Size.X, Entry->Size.Y, Entry->Size.Z,
            D::Number(Entry->Properties, TEXT("default_elevation_m")) * 100, D::Boolean(Entry->Properties, TEXT("rests_on_surfaces")) ? TEXT(" (needs support)") : TEXT(""));
    }
    if (!Listed) Text += TEXT("empty: nothing can be placed, so list what is needed in missing.\n");
    return Text;
}

FString AB09Walker::FurnishBody(const FString& Prompt, const FString& Brief, const FString& Previous, const TArray<FString>& Images)
{
    FString Text = Brief + TEXT("\n");
    if (!Previous.IsEmpty()) Text += TEXT("YOUR LAST PROPOSAL, not yet placed (change it as asked and return it whole)\n") + Previous + TEXT("\n\n");
    Text += TEXT("REQUEST\n") + Prompt;
    return LocalRequest(FurnishInstructions, FurnishSchema, TEXT("furnishing"), Text, Images, TEXT("medium"), TEXT("high"), 8000);
}

bool AB09Walker::IsFurnish(const FString& Spec)
{
    const auto Json = FurnishJson(Spec);
    return Json && Json->HasTypedField<EJson::Array>(TEXT("missing")) && Json->HasTypedField<EJson::Array>(TEXT("items")) && Json->HasTypedField<EJson::String>(TEXT("room"));
}

FString AB09Walker::DescribeFurnish(const FString& Spec) const
{
    const auto Json = FurnishJson(Spec);
    if (!Json || !World) return {};
    FString RoomName = D::String(Json, TEXT("room"));
    for (const auto& Room : RoomsOf(*World)) if (Room.Id == RoomName) RoomName = Room.Name;
    TArray<FString> Order;
    TMap<FString, int32> Count;
    int32 Unknown = 0;
    for (const auto& Value : Json->GetArrayField(TEXT("items")))
    {
        const auto* Entry = World->FindModel(D::String(Value->AsObject(), TEXT("model")));
        if (!Entry) { ++Unknown; continue; }
        if (!Count.Contains(Entry->Name)) Order.Add(Entry->Name);
        ++Count.FindOrAdd(Entry->Name);
    }
    TArray<FString> Parts;
    for (const FString& Name : Order) Parts.Add(Count[Name] > 1 ? FString::Printf(TEXT("%s ×%d"), *Name, Count[Name]) : Name);
    FString Text = FString::Printf(TEXT("「%s」的擺設提案\n"), *RoomName);
    Text += Parts.IsEmpty() ? FString(TEXT("沒有可以擺放的家具。")) : TEXT("家具：") + FString::Join(Parts, TEXT("、"));
    if (Unknown) Text += FString::Printf(TEXT("\n（有 %d 件 AI 指定的家具不在目錄裡，已略過。）"), Unknown);
    TArray<FString> Colours;
    const struct { const TCHAR* Field; const TCHAR* Label; } Shades[] = { { TEXT("wallColour"), TEXT("牆面") }, { TEXT("floorColour"), TEXT("地板") }, { TEXT("ceilingColour"), TEXT("天花板") } };
    for (const auto& Shade : Shades)
        if (IsColour(D::String(Json, Shade.Field))) Colours.Add(FString(Shade.Label) + TEXT(" ") + D::String(Json, Shade.Field).ToLower());
    if (!Colours.IsEmpty()) Text += TEXT("\n顏色：") + FString::Join(Colours, TEXT("、"));
    const auto& Missing = Json->GetArrayField(TEXT("missing"));
    if (!Missing.IsEmpty())
    {
        Text += TEXT("\n\n目錄裡缺少的家具：");
        for (const auto& Value : Missing)
        {
            const auto Need = Value->AsObject();
            Text += FString::Printf(TEXT("\n・%s（約 %.0f × %.0f × %.0f 公分）：%s"), *D::String(Need, TEXT("name")), D::Number(Need, TEXT("widthCm")), D::Number(Need, TEXT("depthCm")), D::Number(Need, TEXT("heightCm")), *D::String(Need, TEXT("reason")));
        }
        Text += TEXT("\n可以到「建立家具」用照片做出來，再請我重新擺設。");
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
    int32 Placed = 0, Unknown = 0, Painted = 0, Frozen = 0;
    World->Document.BeginHold();
    for (const auto& Value : Json->GetArrayField(TEXT("items")))
    {
        const auto Wanted = Value->AsObject();
        const auto* Entry = World->FindModel(D::String(Wanted, TEXT("model")));
        if (!Entry || AHomeformWorld::IsVariant(*Entry)) { ++Unknown; continue; }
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
        if (World->Document.Add(Item).IsEmpty()) { Skipped.Add(Entry->Name + TEXT("（無法新增）")); continue; }
        if (!bShares) Taken.Add({Plot, Up, Up + Height});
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
    if (Painted) Text += TEXT("，並換了顏色");
    Text += TEXT("。按復原可以一次取消。");
    if (!Skipped.IsEmpty()) Text += TEXT("\n未放置：") + FString::Join(Skipped, TEXT("、"));
    if (Unknown) Text += FString::Printf(TEXT("\n有 %d 件不在目錄裡，沒有放。"), Unknown);
    if (Frozen) Text += TEXT("\n有些牆面或地板個別鎖定了，顏色沒有全部套用。");
    return Text;
}
