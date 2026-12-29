// The inspector's view of the selected item and of the room on AB09Walker.
// A field is a path: "Width", "Surface.Width", "Properties.seat_tilt_degrees",
// or "Room.FloorSurface.Width" for the room itself. Lengths are shown in centimetres.
#include "B09GameMode.h"
#include "Dom/JsonObject.h"
#include "HomeDesignItem.h"
#include "HomeformWorld.h"
#include "HomeformHanging.h"

namespace
{
using D = FHomeformDocument;

bool IsLength(const FString& Leaf)
{
    static const TCHAR* Names[] = { TEXT("Width"), TEXT("Depth"), TEXT("Height"), TEXT("X"), TEXT("Y"), TEXT("Z"), TEXT("OpeningWidth"), TEXT("OpeningHeight"),
        TEXT("SillHeight"), TEXT("FixedGlassHeight"), TEXT("LightRange"), TEXT("range_m"), TEXT("CenterX"), TEXT("CenterZ"), TEXT("Center") };
    for (const TCHAR* Name : Names) if (Leaf == Name) return true;
    return false;
}
// Shown value = stored value x Factor.
double Factor(const FString& Leaf)
{
    if (Leaf == TEXT("Rotation")) return 180 / UE_DOUBLE_PI;
    if (Leaf == TEXT("Brightness")) return 800;
    if (Leaf == TEXT("StripDimmer") || Leaf == TEXT("SlideAmount")) return 100;
    return IsLength(Leaf) ? 100 : 1;
}
double DefaultOf(const FString& Leaf)
{
    if (Leaf == TEXT("CurtainLumens")) return 400;
    if (Leaf == TEXT("CurtainKelvin")) return 3200;
    if (Leaf == TEXT("CurtainWash")) return 10;
    if (Leaf == TEXT("CurtainTransmission")) return 19;
    if (Leaf == TEXT("ColorTemperatureKelvin")) return 3000;
    if (Leaf == TEXT("StripLedsPerMeter")) return 60;
    if (Leaf == TEXT("StripLumensPerMeter")) return 800;
    if (Leaf == TEXT("StripDimmer")) return 1;
    if (Leaf == TEXT("LightRange")) return 5;
    if (Leaf == TEXT("OpeningWidth")) return .9;
    if (Leaf == TEXT("OpeningHeight")) return 2.1;
    if (Leaf == TEXT("seat_height_ratio")) return .57;
    if (Leaf == TEXT("seat_width_ratio")) return .76;
    return 0;
}
// Walks Path below Base and leaves the last name in Leaf.
TSharedPtr<FJsonObject> Walk(TSharedPtr<FJsonObject> Base, const FString& Path, FString& Leaf, bool bCreate)
{
    TArray<FString> Names;
    Path.ParseIntoArray(Names, TEXT("."));
    if (Names.IsEmpty()) return nullptr;
    Leaf = Names.Pop();
    for (int32 Index = 0; Index < Names.Num(); ++Index)
    {
        const TArray<TSharedPtr<FJsonValue>>* Values;
        // A number after a list name picks that entry: "Room.Openings.0.Width".
        if (Base && Index + 1 < Names.Num() && Names[Index + 1].IsNumeric() && Base->TryGetArrayField(Names[Index], Values))
        {
            const int32 Entry = FCString::Atoi(*Names[++Index]);
            Base = Values->IsValidIndex(Entry) && (*Values)[Entry] ? (*Values)[Entry]->AsObject() : nullptr;
        }
        else Base = D::Child(Base, Names[Index], bCreate);
        if (!Base) return nullptr;
    }
    return Base;
}
FVector2D Turn(const FVector2D& Point, double Angle)
{
    const double S = FMath::Sin(Angle), C = FMath::Cos(Angle);
    return FVector2D(Point.X * C - Point.Y * S, Point.X * S + Point.Y * C);
}
struct FFootprint { FVector2D Centre; double Width, Depth, Rotation; FString Name; };
void CornersOf(const FFootprint& Shape, FVector2D Out[4])
{
    const FVector2D Signs[4] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
    for (int32 Index = 0; Index < 4; ++Index) Out[Index] = Shape.Centre + Turn(Signs[Index] * FVector2D(Shape.Width, Shape.Depth) / 2, -Shape.Rotation);
}
// How far A can slide along Direction before it first touches B; negative when they already overlap.
bool ContactDistance(const FVector2D A[4], const FVector2D B[4], double RotationA, double RotationB, const FVector2D& Direction, double& Distance)
{
    double Enter = -TNumericLimits<double>::Max(), Exit = TNumericLimits<double>::Max();
    for (const double Rotation : { RotationA, RotationB })
        for (const FVector2D& Local : { FVector2D(1, 0), FVector2D(0, 1) })
        {
            const FVector2D Axis = Turn(Local, -Rotation);
            double AMin = TNumericLimits<double>::Max(), AMax = -AMin, BMin = AMin, BMax = -AMin;
            for (int32 Index = 0; Index < 4; ++Index)
            {
                const double PA = FVector2D::DotProduct(A[Index], Axis), PB = FVector2D::DotProduct(B[Index], Axis);
                AMin = FMath::Min(AMin, PA); AMax = FMath::Max(AMax, PA); BMin = FMath::Min(BMin, PB); BMax = FMath::Max(BMax, PB);
            }
            const double Speed = FVector2D::DotProduct(Direction, Axis);
            if (FMath::Abs(Speed) < .00001)
            {
                if (AMax < BMin - .00001 || BMax < AMin - .00001) return false;
                continue;
            }
            const double First = (BMin - AMax) / Speed, Last = (BMax - AMin) / Speed;
            Enter = FMath::Max(Enter, FMath::Min(First, Last)); Exit = FMath::Min(Exit, FMath::Max(First, Last));
            if (Enter > Exit + .00001) return false;
        }
    Distance = FMath::Abs(Enter) < .00001 ? 0 : Enter;
    return FMath::IsFinite(Distance) && FMath::Abs(Distance) < 1e6 && Exit >= -.00001 && (Enter + Exit) / 2 >= -.00001;
}
FVector2D ContactPoint(const FVector2D A[4], const FVector2D B[4])
{
    double Best = TNumericLimits<double>::Max();
    FVector2D Contact = FVector2D::ZeroVector;
    auto Visit = [&](const FVector2D* Points, const FVector2D* Edges)
    {
        for (int32 P = 0; P < 4; ++P) for (int32 E = 0; E < 4; ++E)
        {
            const FVector2D Start = Edges[E], Segment = Edges[(E + 1) % 4] - Start;
            const FVector2D Nearest = Start + Segment * FMath::Clamp(FVector2D::DotProduct(Points[P] - Start, Segment) / FMath::Max(Segment.SizeSquared(), 1e-9), 0.0, 1.0);
            const double Error = FVector2D::DistSquared(Points[P], Nearest);
            if (Error < Best) { Best = Error; Contact = (Points[P] + Nearest) / 2; }
        }
    };
    Visit(A, B); Visit(B, A);
    return Contact;
}
bool IsWallKind(const FString& Kind) { return Kind == TEXT("wall") || Kind == TEXT("doorway") || Kind == TEXT("windowwall") || Kind == TEXT("slidingdoor"); }
}

TSharedPtr<FJsonObject> AB09Walker::SelectedProperties() const
{
    const auto Item = SelectedItem();
    if (!Item || !World) return nullptr;
    if (const auto Own = D::Child(Item, TEXT("Properties"))) return Own;
    const auto* Entry = World->ResolveModel(Item);
    return Entry ? Entry->Properties : nullptr;
}

// Resolves a field for reading. Model properties fall back to the catalogue's.
TSharedPtr<FJsonObject> AB09Walker::FieldOwner(const FString& Path, FString& Leaf) const
{
    if (!World || !World->Document.Root) return nullptr;
    if (Path.StartsWith(TEXT("Room."))) return Walk(World->Document.Root, Path, Leaf, false);
    if (Path.StartsWith(TEXT("Properties."))) return Walk(SelectedProperties(), Path.RightChop(11), Leaf, false);
    return Walk(SelectedItem(), Path, Leaf, false);
}

bool AB09Walker::EditField(const FString& Path, TFunctionRef<void(FJsonObject&, const FString&)> Change)
{
    if (!World || !World->Document.Root) return false;
    const bool bRoom = Path.StartsWith(TEXT("Room."));
    if (!bRoom && !SelectedItem()) return false;
    const TSharedPtr<FJsonObject> Catalogue = Path.StartsWith(TEXT("Properties.")) ? SelectedProperties() : nullptr;
    const bool bChanged = World->Document.Edit(bRoom ? FString() : SelectedId(), [&](const TSharedPtr<FJsonObject>& Target)
    {
        // A model edits its own copy of the catalogue's properties.
        if (Catalogue && !Target->HasTypedField<EJson::Object>(TEXT("Properties"))) Target->SetObjectField(TEXT("Properties"), D::Clone(Catalogue));
        FString Leaf;
        if (const auto Holder = Walk(Target, Path, Leaf, true)) Change(*Holder, Leaf);
    });
    if (bChanged) { Changed(); Notice = TEXT("已更新。"); } else if (!bRoom && World->Document.IsLocked(SelectedItem())) Notice = World->Document.Status;
    return bChanged;
}

double AB09Walker::ShadeHeight() const
{
    const auto Item = SelectedItem();
    const auto Hanging = D::Child(SelectedProperties(), TEXT("hanging"));
    if (!Item || !Hanging) return 0;
    return D::Number(Hanging, TEXT("shade_height_m")) * D::Number(Item, TEXT("Width"), 1) / FMath::Max(.01, D::Number(Hanging, TEXT("shade_diameter_m"), 1));
}

double AB09Walker::SelectedValue(const FString& Field) const
{
    const auto Item = SelectedItem();
    if (Item)
    {
        const double Width = D::Number(Item, TEXT("Width"), 1), Height = D::Number(Item, TEXT("Height"), 1), Y = D::Number(Item, TEXT("Y"));
        if (Field == TEXT("StripLumensPerMeter") && AHomeDesignItem::IsB03Uplight(Item)) return AHomeDesignItem::UplightDensity(Item);
        if (Field == TEXT("Cord")) return (Height - ShadeHeight()) * 100;
        if (Field == TEXT("ShadeDiameter")) return Width * 100;
        if (Field == TEXT("Mount")) return (Y + Height) * 100;
        if (Field == TEXT("SeatHeight")) return D::Number(SelectedProperties(), TEXT("seat_height_ratio"), .57) * Height * 100;
        if (Field == TEXT("SeatWidth")) return D::Number(SelectedProperties(), TEXT("seat_width_ratio"), .76) * Width * 100;
        if (Field.StartsWith(TEXT("Clear")))
        {
            TArray<FHomeClearance> Gaps;
            Clearances(Gaps);
            const int32 Side = FCString::Atoi(*Field.RightChop(5));
            for (const auto& Gap : Gaps) if (Gap.Side == Side) return Gap.Distance;
            return 0;
        }
    }
    FString Leaf;
    const auto Holder = FieldOwner(Field, Leaf);
    const double Size = HomeHanging::Dimension(Item,Leaf);
    if (Size > 0) return D::Number(Holder,Leaf) * Size * 100;
    return Holder ? D::Number(Holder, Leaf, DefaultOf(Leaf)) * Factor(Leaf) : 0;
}

void AB09Walker::SetSelectedValue(const FString& Field, double Value)
{
    if (!World || !FMath::IsFinite(Value)) return;
    if (Field == TEXT("Rotation") && !World->Document.ExtraSelection.IsEmpty())
    {
        // The numeric field displays the primary angle. Apply its delta, not its absolute value.
        RotateSelected(static_cast<float>(FMath::Fmod(Value - SelectedValue(Field),360.0)));
        return;
    }
    if (Field == TEXT("Room.Height")) { SetRoomValue(TEXT("Height"), Value); return; }
    const auto Item = SelectedItem();
    if (Item && (Field == TEXT("Cord") || Field == TEXT("ShadeDiameter") || Field == TEXT("Mount")))
    {
        // The ceiling mount stays where it is; the lamp grows or shrinks downward.
        const auto Hanging = D::Child(SelectedProperties(), TEXT("hanging"));
        if (!Hanging) return;
        const double Ratio = D::Number(Hanging, TEXT("shade_height_m")) / FMath::Max(.01, D::Number(Hanging, TEXT("shade_diameter_m"), 1));
        EditField(TEXT("Height"), [&](FJsonObject& Lamp, const FString&)
        {
            const double Mount = Lamp.GetNumberField(TEXT("Y")) + Lamp.GetNumberField(TEXT("Height"));
            if (Field == TEXT("Mount")) { Lamp.SetNumberField(TEXT("Y"), FMath::Clamp(Value / 100, .5, 8.0) - Lamp.GetNumberField(TEXT("Height"))); return; }
            double Diameter = Lamp.GetNumberField(TEXT("Width")), Cord = Lamp.GetNumberField(TEXT("Height")) - Ratio * Diameter;
            if (Field == TEXT("Cord")) Cord = FMath::Clamp(Value / 100, .06, 6.0); else Diameter = FMath::Clamp(Value / 100, .1, 2.0);
            Lamp.SetNumberField(TEXT("Width"), Diameter); Lamp.SetNumberField(TEXT("Depth"), Diameter);
            Lamp.SetNumberField(TEXT("Height"), FMath::Max(.06, Cord) + Ratio * Diameter);
            Lamp.SetNumberField(TEXT("Y"), Mount - Lamp.GetNumberField(TEXT("Height")));
        });
        return;
    }
    if (Item && Field == TEXT("SeatHeight"))
    { SetSelectedValue(TEXT("Properties.seat_height_ratio"), Value / 100 / FMath::Max(.01, D::Number(Item, TEXT("Height"), 1))); return; }
    if (Item && Field == TEXT("SeatWidth"))
    { SetSelectedValue(TEXT("Properties.seat_width_ratio"), Value / 100 / FMath::Max(.01, D::Number(Item, TEXT("Width"), 1))); return; }
    if (Item && Field.StartsWith(TEXT("Clear")))
    {
        TArray<FHomeClearance> Gaps;
        Clearances(Gaps);
        const int32 Side = FCString::Atoi(*Field.RightChop(5));
        for (const auto& Gap : Gaps)
        {
            if (Gap.Side != Side) continue;
            const FVector2D Position = FVector2D(D::Number(Item, TEXT("X")), D::Number(Item, TEXT("Z"))) + Gap.Direction * (Gap.Distance - Value) / 100;
            if (FMath::Abs(Position.X) > 30 || FMath::Abs(Position.Y) > 30) { Notice = TEXT("距離超出可編輯範圍。"); return; }
            EditField(TEXT("X"), [&](FJsonObject& Moved, const FString&) { Moved.SetNumberField(TEXT("X"), Position.X); Moved.SetNumberField(TEXT("Z"), Position.Y); });
        }
        return;
    }
    FString Leaf;
    const bool bSurface = Field.Contains(TEXT("Surface."));
    const bool bRoom = Field.StartsWith(TEXT("Room."));
    EditField(Field, [&](FJsonObject& Holder, const FString& Name)
    {
        double Stored = Value / Factor(Name);
        const double Size = HomeHanging::Dimension(Item,Name);
        if (Size > 0)
        {
            const bool bCentered = Name == TEXT("hook_x_ratio") || Name == TEXT("hook_z_ratio");
            Stored = FMath::Clamp(Value / (Size*100), bCentered ? -.5 : 0., bCentered ? .5 : 1.);
        }
        else if (Name == TEXT("rail_angle_degrees")) Stored = FMath::UnwindDegrees(Value);
        else if (Name == TEXT("Rotation")) Stored = FMath::UnwindRadians(Stored);
        else if (bSurface && (Name == TEXT("Width") || Name == TEXT("Height"))) Stored = FMath::Clamp(Stored, .05, 20.0);
        else if (Field.Contains(TEXT("Openings."))) Stored = Name == TEXT("Center") ? FMath::Clamp(Stored, -20.0, 20.0) : FMath::Clamp(Stored, Name == TEXT("SillHeight") ? .1 : .3, 8.0);
        else if (bRoom && (Name == TEXT("Width") || Name == TEXT("Depth"))) Stored = FMath::Clamp(Stored, 1.0, 40.0);
        else if (Name == TEXT("Width") || Name == TEXT("Depth") || Name == TEXT("Height")) Stored = FMath::Clamp(Stored, .005, 100.0);
        else if (Name == TEXT("X") || Name == TEXT("Z")) Stored = FMath::Clamp(Stored, -100.0, 100.0);
        else if (Name == TEXT("Y")) Stored = FMath::Clamp(Stored, -5.0, 20.0);
        else if (Name == TEXT("CurtainLumens")) Stored = FMath::Clamp(Stored, 0.0, 2000.0);
        else if (Name == TEXT("CurtainKelvin")) Stored = FMath::Clamp(Stored, 2000.0, 6500.0);
        else if (Name == TEXT("CurtainWash") || Name == TEXT("CurtainTransmission")) Stored = FMath::Clamp(Stored, 0.0, 100.0);
        else if (Name == TEXT("Brightness")) Stored = FMath::Clamp(Stored, 0.0, 10.0);
        else if (Name == TEXT("ColorTemperatureKelvin")) Stored = FMath::Clamp(Stored, 1800.0, 6500.0);
        else if (Name == TEXT("LightRange") || Name == TEXT("range_m")) Stored = FMath::Clamp(Stored, .5, 20.0);
        else if (Name == TEXT("StripLedsPerMeter")) Stored = FMath::Clamp(FMath::RoundToDouble(Stored), 1.0, 240.0);
        else if (Name == TEXT("StripLumensPerMeter")) Stored = FMath::Clamp(Stored, 50.0, 5000.0);
        else if (Name == TEXT("StripDimmer")) Stored = FMath::Clamp(Stored, 0.0, 1.0);
        else if (Name == TEXT("SlideAmount")) Stored = FMath::Clamp(Stored, -1.0, 1.0);
        else if (Name == TEXT("OpeningWidth")) Stored = FMath::Clamp(Stored, .3, FMath::Max(.3, D::Number(Item, TEXT("Width"), 1) - .02));
        else if (Name == TEXT("OpeningHeight")) Stored = FMath::Clamp(Stored, .3, FMath::Max(.3, D::Number(Item, TEXT("Height"), 1)));
        else if (Name == TEXT("SillHeight") || Name == TEXT("FixedGlassHeight")) Stored = FMath::Clamp(Stored, 0.0, FMath::Max(0.0, D::Number(Item, TEXT("Height"), 1) - .3));
        else if (Name == TEXT("seat_height_ratio") || Name == TEXT("seat_width_ratio")) Stored = FMath::Clamp(Stored, .01, 1.0);
        else if (Name == TEXT("seat_tilt_degrees")) Stored = FMath::Clamp(Stored, -25.0, 25.0);
        else if (Name == TEXT("RotationDegrees")) Stored = FMath::Fmod(Stored, 360.0);
        Holder.SetNumberField(Name, Stored);
    });
}

FString AB09Walker::SelectedText(const FString& Field) const
{
    FString Leaf;
    const auto Holder = FieldOwner(Field, Leaf);
    return Holder ? D::String(Holder, Leaf) : FString();
}

void AB09Walker::SetSelectedText(const FString& Field, const FString& Value)
{
    FString Clean = Value.TrimStartAndEnd().Left(120);
    if (Field.EndsWith(TEXT("Color")))
    {
        if (!Clean.StartsWith(TEXT("#"))) Clean = TEXT("#") + Clean;
        bool bHex = Clean.Len() == 7;
        for (int32 Index = 1; bHex && Index < 7; ++Index) bHex = FChar::IsHexDigit(Clean[Index]);
        if (!bHex) { Notice = TEXT("顏色請輸入 #RRGGBB，例如 #d7d1c8。"); return; }
        Clean = Clean.ToLower();
    }
    else if (Field == TEXT("Name") && Clean.IsEmpty()) return;
    if (Field == TEXT("PlanLabel")) Clean = Value.TrimStartAndEnd().Left(60);
    EditField(Field, [&](FJsonObject& Holder, const FString& Name) { Holder.SetStringField(Name, Clean); });
}

bool AB09Walker::SelectedFlag(const FString& Field, bool bDefault) const
{
    FString Leaf;
    const auto Holder = FieldOwner(Field, Leaf);
    return Holder ? D::Boolean(Holder, Leaf, bDefault) : bDefault;
}

void AB09Walker::SetSelectedFlag(const FString& Field, bool bValue)
{
    if (Field == TEXT("LightEnabled")) { if (World && World->LightSwitchOn(SelectedItem()) != bValue) ToggleSelectedLight(); return; }
    EditField(Field, [&](FJsonObject& Holder, const FString& Name)
    {
        Holder.SetBoolField(Name, bValue);
        if (bValue && Name == TEXT("can_hang_clothes"))
        {
            Holder.SetBoolField(TEXT("can_be_hung"),false);
            if (!Holder.HasField(TEXT("rail_length_ratio"))) Holder.SetNumberField(TEXT("rail_length_ratio"),1);
            if (!Holder.HasField(TEXT("rail_height_ratio"))) Holder.SetNumberField(TEXT("rail_height_ratio"),1);
            if (!Holder.HasField(TEXT("rail_depth_ratio"))) Holder.SetNumberField(TEXT("rail_depth_ratio"),.5);
        }
        if (bValue && Name == TEXT("can_be_hung"))
        {
            Holder.SetBoolField(TEXT("can_hang_clothes"),false);
            if (!Holder.HasField(TEXT("hook_y_ratio"))) Holder.SetNumberField(TEXT("hook_y_ratio"),1);
        }
        // A rug is walked over, never sat on.
        if (Name == TEXT("can_sit") && bValue && Holder.GetStringField(TEXT("type")) == TEXT("rug")) Holder.SetBoolField(Name, false);
    });
}

FString AB09Walker::SurfaceLabel(const FString& Holder) const
{
    const FString Key = SelectedText(Holder + TEXT(".Material"));
    if (!Key.IsEmpty())
    {
        const auto* Found = World ? World->FindSurface(Key) : nullptr;
        return Found ? Found->Name : FString(TEXT("材質包未安裝（保留設定）"));
    }
    if (!Holder.StartsWith(TEXT("PartFinishes.")))
        return TEXT("純色（不使用貼圖）");

    FString Part = Holder.RightChop(13);
    Part.RemoveFromEnd(TEXT(".Surface"));
    FString Original;
    if (World && Part.StartsWith(TEXT("mat_")))
    {
        if (const auto* Entry = World->ResolveModel(SelectedItem()))
        {
            if (!Entry->OriginalMaterials.IsSet())
                Entry->OriginalMaterials = FHomeformGlb::MaterialNames(Entry->GlbPath);
            const auto& Names = Entry->OriginalMaterials.GetValue();
            const int32 Index = FCString::Atoi(*Part.RightChop(4));
            if (Names.IsValidIndex(Index)) Original = Names[Index];
        }
    }
    else if (const auto* Actor = World ? World->FindActor(SelectedId()) : nullptr)
        Original = Actor->OriginalFinishes.FindRef(Part);
    if (Original.IsEmpty()) Original = TEXT("未命名材質");
    return Original + TEXT("（原始）");
}

// 純色, then every installed finish in turn. Choosing one starts at its natural repeat size.
void AB09Walker::CycleSurface(const FString& Holder)
{
    if (!World) return;
    const FString Key = SelectedText(Holder + TEXT(".Material"));
    const int32 Current = World->Surfaces.IndexOfByPredicate([&Key](const FHomeformSurface& S) { return S.Key == Key; });
    const FHomeformSurface* Next = Key.IsEmpty() ? (World->Surfaces.IsEmpty() ? nullptr : &World->Surfaces[0])
        : World->Surfaces.IsValidIndex(Current + 1) && Current != INDEX_NONE ? &World->Surfaces[Current + 1] : nullptr;
    ChooseSurface(Holder, Next ? Next->Key : FString());
}

void AB09Walker::ChooseSurface(const FString& Holder, const FString& Key)
{
    if (!World) return;
    const auto* Next = World->FindSurface(Key);
    if (!Key.IsEmpty() && !Next) return;
    EditField(Holder + TEXT(".Material"), [&](FJsonObject& Style, const FString& Name)
    {
        Style.SetStringField(Name, Next ? Next->Key : FString());
        if (Next) { Style.SetNumberField(TEXT("Width"), Next->DefaultSize); Style.SetNumberField(TEXT("Height"), Next->DefaultHeight); }
        if (!Style.HasField(TEXT("RotationDegrees"))) Style.SetNumberField(TEXT("RotationDegrees"), 0);
    });
    Notice = TEXT("材質：") + SurfaceLabel(Holder);
}

bool AB09Walker::ChoosePaint(const FString& Field, const FString& Hex)
{
    FString Clean = Hex.TrimStartAndEnd().ToLower();
    if (!Clean.StartsWith(TEXT("#"))) Clean = TEXT("#") + Clean;
    bool bHex = Clean.Len() == 7;
    for (int32 Index = 1; bHex && Index < 7; ++Index) bHex = FChar::IsHexDigit(Clean[Index]);
    if (!bHex) { Notice = TEXT("顏色請輸入 #RRGGBB，例如 #d7d1c8。"); return false; }
    // A patterned finish hides the colour under it, so painting takes it off, in the same step.
    const TCHAR* Style = Field == TEXT("Room.WallColor") ? TEXT("WallSurface") : Field == TEXT("Room.FloorColor") ? TEXT("FloorSurface") : Field == TEXT("Color") ? TEXT("Surface") : nullptr;
    const bool bChanged = EditField(Field, [&](FJsonObject& Holder, const FString& Name)
    {
        Holder.SetStringField(Name, Clean);
        const TSharedPtr<FJsonObject>* Finish = nullptr;
        if (Style && Holder.TryGetObjectField(Style, Finish)) (*Finish)->SetStringField(TEXT("Material"), FString());
    });
    if (bChanged) Notice = TEXT("顏色：") + Clean;
    return bChanged || SelectedText(Field) == Clean;
}

void AB09Walker::CycleFurnitureType()
{
    static const TCHAR* Types[] = { TEXT("object"), TEXT("sofa"), TEXT("chair"), TEXT("bed"), TEXT("table"), TEXT("cabinet"), TEXT("rug"), TEXT("lamp"), TEXT("tvstand"), TEXT("storage"), TEXT("shelf") };
    const FString Current = SelectedText(TEXT("Properties.type"));
    int32 Index = 0;
    for (int32 I = 0; I < UE_ARRAY_COUNT(Types); ++I) if (Current == Types[I]) Index = (I + 1) % UE_ARRAY_COUNT(Types);
    EditField(TEXT("Properties.type"), [&](FJsonObject& Holder, const FString& Name)
    {
        Holder.SetStringField(Name, Types[Index]);
        if (FString(Types[Index]) == TEXT("rug")) Holder.SetBoolField(TEXT("can_sit"), false);
    });
}

FString AB09Walker::FurnitureTypeName(const FString& Type)
{
    if (Type == TEXT("sofa")) return TEXT("沙發");
    if (Type == TEXT("chair")) return TEXT("椅子");
    if (Type == TEXT("bed")) return TEXT("床");
    if (Type == TEXT("table")) return TEXT("桌子");
    if (Type == TEXT("cabinet")) return TEXT("櫃體");
    if (Type == TEXT("rug")) return TEXT("地毯");
    if (Type == TEXT("lamp")) return TEXT("燈具");
    if (Type == TEXT("tvstand")) return TEXT("電視櫃");
    if (Type == TEXT("storage")) return TEXT("收納櫃");
    if (Type == TEXT("shelf")) return TEXT("架子");
    return TEXT("一般物件");
}

// Distance from the selected piece's outer edge to the first wall face on each side of the plan,
// in centimetres; wall thickness is included and a negative value means overlap.
void AB09Walker::Clearances(TArray<FHomeClearance>& Out) const
{
    Out.Reset();
    const auto Item = IsPlacing() ? Pending : SelectedItem();
    if (!Item || !World || !World->Document.Root) return;
    const FString Kind = D::String(Item, TEXT("Kind"));
    if (Kind == TEXT("floorzone") || Kind == TEXT("person") || Kind == TEXT("light") || Kind == TEXT("lightstrip")) return;
    if (!IsPlacing() && D::Child(SelectedProperties(), TEXT("hanging"))) return;
    auto Shape = [](const TSharedPtr<FJsonObject>& Object)
    { return FFootprint{ FVector2D(D::Number(Object, TEXT("X")), D::Number(Object, TEXT("Z"))), D::Number(Object, TEXT("Width"), 1), D::Number(Object, TEXT("Depth"), 1), D::Number(Object, TEXT("Rotation")), D::String(Object, TEXT("Name")) }; };
    const FFootprint Self = Shape(Item);
    TArray<FFootprint> Walls;
    if (World->HasShell())
    {
        const auto R = World->Document.Room();
        const double W = D::Number(R, TEXT("Width"), 5.8), Depth = D::Number(R, TEXT("Depth"), 4.4), CX = D::Number(R, TEXT("CenterX")), CZ = D::Number(R, TEXT("CenterZ"));
        Walls.Add({ FVector2D(CX, CZ - Depth / 2), W, .08, 0, TEXT("房間後牆") });
        Walls.Add({ FVector2D(CX - W / 2, CZ), .08, Depth, 0, TEXT("房間左牆") });
    }
    const FString SelfId = D::String(Item, TEXT("Id"));
    for (const auto& Value : World->Document.Items())
    {
        const auto Other = Value->AsObject();
        if (IsWallKind(D::String(Other, TEXT("Kind"))) && D::String(Other, TEXT("Id")) != SelfId) Walls.Add(Shape(Other));
    }
    FVector2D Mine[4];
    CornersOf(Self, Mine);
    const FVector2D Directions[4] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
    const double Level = (D::Number(Item, TEXT("Y")) + (Kind == TEXT("ceilingpanel") ? 0 : D::Number(Item, TEXT("Height"), 1) / 2)) * 100;
    for (int32 Side = 0; Side < 4; ++Side)
    {
        bool bFound = false;
        FHomeClearance Best;
        for (const FFootprint& Wall : Walls)
        {
            FVector2D Theirs[4], Moved[4];
            CornersOf(Wall, Theirs);
            double Distance = 0;
            if (!ContactDistance(Mine, Theirs, Self.Rotation, Wall.Rotation, Directions[Side], Distance) || (bFound && Distance * 100 >= Best.Distance)) continue;
            for (int32 Index = 0; Index < 4; ++Index) Moved[Index] = Mine[Index] + Directions[Side] * Distance;
            const FVector2D Contact = ContactPoint(Moved, Theirs), From = Contact - Directions[Side] * Distance;
            Best.Side = Side; Best.Distance = Distance * 100; Best.Direction = Directions[Side]; Best.Wall = Wall.Name;
            Best.From = FVector(From.X * 100, From.Y * 100, Level); Best.To = FVector(Contact.X * 100, Contact.Y * 100, Level);
            bFound = true;
        }
        if (bFound) Out.Add(Best);
    }
}
