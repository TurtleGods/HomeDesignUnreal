// People sitting on furniture: where the hips rest on a seat, keeping a seated
// person on their seat when it moves, and the sit and stand commands.
// Lengths here are metres in plan space (X across, Z down the plan, Y up), as the project file stores them.
#include "B09GameMode.h"
#include "HomeformWorld.h"
#include "HomeDesignItem.h"

namespace
{
using D = FHomeformDocument;
// The seated figure: underside of the thighs above the soles, and the back of the hips behind its origin, at 1.70 m.
constexpr double SeatUnderside = .406, HipsBack = .104, SitReach = 1.0;

struct FSeat
{
    double Top = .47, Back = 0, Front = 0, Tilt = 0, HalfWidth = 0;
    bool bSingle = false;
    // Where the hips rest along the seat's depth; deep seats are sat on far enough forward for the shins to hang in front.
    double HipLine(double Scale) const { return FMath::Max(Back, Front - .47 * Scale * FMath::Cos(Tilt)); }
    double HipHeight(double Scale) const { return Top + (HipLine(Scale) - Front) * FMath::Tan(Tilt); }
};

FSeat Measure(const TSharedPtr<FJsonObject>& Item, const TSharedPtr<FJsonObject>& Properties, double Scale)
{
    FSeat Seat;
    const FString Kind = D::String(Item, TEXT("Kind"));
    const double W = D::Number(Item, TEXT("Width"), 1), Depth = D::Number(Item, TEXT("Depth"), 1), H = D::Number(Item, TEXT("Height"), 1);
    if (Kind == TEXT("model"))
    {
        Seat.Top = H * D::Number(Properties, TEXT("seat_height_ratio"), .57);
        Seat.Back = Depth * D::Number(Properties, TEXT("seat_back_ratio"), -.2);
        Seat.Front = FMath::Min(Depth / 2, Seat.Back + Depth * D::Number(Properties, TEXT("seat_depth_ratio"), 1));
        double Slope = FMath::Tan(FMath::DegreesToRadians(D::Number(Properties, TEXT("seat_tilt_degrees"))));
        const double Reference = D::Number(Properties, TEXT("seat_reference_height_depth_ratio"));
        if (Reference > 0) Slope *= H / Depth / Reference;
        Seat.Tilt = FMath::Atan(Slope);
        Seat.HalfWidth = FMath::Max(0.0, W * D::Number(Properties, TEXT("seat_width_ratio"), .76) / 2 - .16 * Scale);
        Seat.bSingle = D::String(Properties, TEXT("type")) == TEXT("chair");
    }
    else
    {
        Seat.Top = Kind == TEXT("chair") ? H * .55 + .035 : Kind == TEXT("sofa") ? H * .59 : .47;
        Seat.Back = Kind == TEXT("chair") ? -Depth / 2 + .08 : Kind == TEXT("sofa") ? -Depth * .275 : Depth / 2 - .45;
        Seat.Front = Kind == TEXT("sofa") ? Depth * .46 : Depth / 2;
        Seat.HalfWidth = FMath::Max(0.0, W / 2 - .32);
        Seat.bSingle = Kind == TEXT("chair");
    }
    return Seat;
}

// A point in a piece's own frame, turned to the plan.
FVector2D Turned(double X, double Z, double Rotation)
{ return FVector2D(X * FMath::Cos(Rotation) + Z * FMath::Sin(Rotation), -X * FMath::Sin(Rotation) + Z * FMath::Cos(Rotation)); }
}

TSharedPtr<FJsonObject> AHomeformWorld::PropertiesOf(const TSharedPtr<FJsonObject>& Item) const
{
    if (const auto Own = D::Child(Item, TEXT("Properties"))) return Own;
    const auto* Entry = Item ? ResolveModel(Item) : nullptr;
    return Entry ? Entry->Properties : nullptr;
}

bool AHomeformWorld::CanSitOn(const TSharedPtr<FJsonObject>& Item) const
{
    const FString Kind = D::String(Item, TEXT("Kind"));
    return Kind == TEXT("chair") || Kind == TEXT("sofa") || Kind == TEXT("bed") || (Kind == TEXT("model") && D::Boolean(PropertiesOf(Item), TEXT("can_sit")));
}

TSharedPtr<FJsonObject> AHomeformWorld::SeatOf(const TSharedPtr<FJsonObject>& Person) const
{
    const FString Id = D::String(Person, TEXT("SeatId"));
    const auto Seat = Id.IsEmpty() ? nullptr : Document.Find(Id);
    return Seat && CanSitOn(Seat) ? Seat : nullptr;
}

void AHomeformWorld::SyncSeated()
{
    TMap<FString, TPair<FString, FVector2D>> Now;
    for (const auto& Value : Document.Items())
    {
        const auto Person = Value->AsObject();
        if (D::String(Person, TEXT("Kind")) != TEXT("person") || D::String(Person, TEXT("SeatId")).IsEmpty()) continue;
        const auto Seat = SeatOf(Person);
        if (!Seat) { Person->SetStringField(TEXT("SeatId"), TEXT("")); continue; }
        const FString Id = D::String(Person, TEXT("Id"));
        const double Scale = D::Number(Person, TEXT("Height"), 1.7) / 1.70, Rotation = D::Number(Seat, TEXT("Rotation"));
        const FSeat Shape = Measure(Seat, PropertiesOf(Seat), Scale);
        const double Side = Shape.bSingle ? 0 : FMath::Clamp(D::Number(Person, TEXT("SeatOffset")), -Shape.HalfWidth, Shape.HalfWidth);
        const FVector2D Spot = FVector2D(D::Number(Seat, TEXT("X")), D::Number(Seat, TEXT("Z"))) + Turned(Side, Shape.HipLine(Scale) + HipsBack * Scale, Rotation);
        const FString SeatState = D::ToString(Seat);
        const FVector2D Here(D::Number(Person, TEXT("X")), D::Number(Person, TEXT("Z")));
        // Dragged off a seat that has not itself moved, the person is standing again.
        if (const auto* Before = SeatStamp.Find(Id))
            if (Before->Key == SeatState && FVector2D::Distance(Here, Before->Value) > .005)
            {
                Person->SetStringField(TEXT("SeatId"), TEXT(""));
                Person->SetNumberField(TEXT("Y"), D::Number(Seat, TEXT("Y")));
                continue;
            }
        Person->SetNumberField(TEXT("X"), Spot.X); Person->SetNumberField(TEXT("Z"), Spot.Y);
        Person->SetNumberField(TEXT("Y"), D::Number(Seat, TEXT("Y")));
        Person->SetNumberField(TEXT("Rotation"), Rotation);
        Now.Add(Id, TPair<FString, FVector2D>(SeatState, Spot));
    }
    SeatStamp = MoveTemp(Now);
}

bool AHomeformWorld::SeatedPose(const TSharedPtr<FJsonObject>& Person, FTransform& Out) const
{
    const auto Seat = SeatOf(Person);
    if (!Seat) return false;
    const double Scale = D::Number(Person, TEXT("Height"), 1.7) / 1.70;
    const FSeat Shape = Measure(Seat, PropertiesOf(Seat), Scale);
    // Lean back with the seat, about the point where the hips touch it.
    FQuat Lean(FVector::XAxisVector, Shape.Tilt);
    if (Lean.RotateVector(FVector::UpVector).Y > 0) Lean = Lean.Inverse();
    const FVector Contact(0, -HipsBack * Scale * 100, SeatUnderside * Scale * 100);
    const FVector Origin = FVector(0, -HipsBack * Scale * 100, Shape.HipHeight(Scale) * 100) - Lean.RotateVector(Contact);
    // The prepared mesh is centred on its bounds, 23.155 cm ahead of the figure's own origin.
    Out = FTransform(Lean, Origin + Lean.RotateVector(FVector(0, 23.155 * Scale, 0)), FVector(Scale));
    return true;
}

double AB09Walker::WalkScale() const
{
    if (!World || WalkPersonId.IsEmpty()) return 1.0;
    return D::Number(World->Document.Find(WalkPersonId), TEXT("Height"), 1.70) / 1.70;
}

FVector AB09Walker::SeatedEyes(const AHomeDesignItem* Seat) const
{
    const double Scale = WalkScale();
    const FSeat Shape = Measure(Seat->Data, World->PropertiesOf(Seat->Data), Scale);
    const double Eyes = .70 * Scale;
    const double Forward = Shape.HipLine(Scale) + HipsBack * Scale - Eyes * FMath::Sin(Shape.Tilt);
    const double Height = Shape.HipHeight(Scale) + Eyes * FMath::Cos(Shape.Tilt);
    const auto Person = World->Document.Find(WalkPersonId);
    const double Side = !Shape.bSingle && Person && World->SeatOf(Person) == Seat->Data
        ? FMath::Clamp(D::Number(Person, TEXT("SeatOffset")), -Shape.HalfWidth, Shape.HalfWidth) : 0.;
    return Seat->GetActorTransform().TransformPosition(FVector(Side * 100, Forward * 100, Height * 100));
}

bool AB09Walker::SelectedSeated() const { return World && World->SeatOf(SelectedItem()).IsValid(); }

bool AB09Walker::SitPerson(const FString& PersonId, const FString& OnSeat)
{
    const auto Person = World ? World->Document.Find(PersonId) : nullptr;
    if (!Person || D::String(Person, TEXT("Kind")) != TEXT("person")) return false;
    const FVector2D Here(D::Number(Person, TEXT("X")), D::Number(Person, TEXT("Z")));
    TSharedPtr<FJsonObject> Seat;
    double Nearest = SitReach;
    for (const auto& Value : World->Document.Items())
    {
        const auto Item = Value->AsObject();
        if (!World->CanSitOn(Item) || (!OnSeat.IsEmpty() && D::String(Item, TEXT("Id")) != OnSeat)) continue;
        // Distance to the edge of the seat, not its middle: a long sofa is near along its whole length.
        const FVector2D Local = Turned(Here.X - D::Number(Item, TEXT("X")), Here.Y - D::Number(Item, TEXT("Z")), -D::Number(Item, TEXT("Rotation")));
        const FVector2D Half(D::Number(Item, TEXT("Width"), 1) / 2, D::Number(Item, TEXT("Depth"), 1) / 2);
        const double Distance = FVector2D::Distance(Local, FVector2D(FMath::Clamp(Local.X, -Half.X, Half.X), FMath::Clamp(Local.Y, -Half.Y, Half.Y)));
        if (Distance <= Nearest || !OnSeat.IsEmpty()) { Nearest = Distance; Seat = Item; }
    }
    if (!Seat) { Notice = TEXT("附近沒有可以坐的椅子、沙發或床，請先把人物移到座位旁邊。"); return false; }
    const double Offset = !OnSeat.IsEmpty() ? 0. : Turned(Here.X - D::Number(Seat, TEXT("X")), Here.Y - D::Number(Seat, TEXT("Z")), -D::Number(Seat, TEXT("Rotation"))).X;
    const FString SeatId = D::String(Seat, TEXT("Id"));
    if (!World->Document.Edit(PersonId, [&](const TSharedPtr<FJsonObject>& Target) { Target->SetStringField(TEXT("SeatId"), SeatId); Target->SetNumberField(TEXT("SeatOffset"), Offset); })) return false;
    Changed();
    Notice = FString::Printf(TEXT("「%s」已坐在「%s」上。"), *D::String(Person, TEXT("Name")), *D::String(Seat, TEXT("Name")));
    return true;
}

bool AB09Walker::StandPerson(const FString& PersonId)
{
    const auto Person = World ? World->Document.Find(PersonId) : nullptr;
    const auto Seat = Person ? World->SeatOf(Person) : nullptr;
    if (!Seat) return false;
    // Step off in front of the seat, level with where the person sat.
    const double Half = D::Number(Seat, TEXT("Width"), 1) / 2;
    const FVector2D Front = Turned(FMath::Clamp(D::Number(Person, TEXT("SeatOffset")), -Half, Half), D::Number(Seat, TEXT("Depth"), 1) / 2 + .35, D::Number(Seat, TEXT("Rotation")));
    const double X = D::Number(Seat, TEXT("X")) + Front.X, Z = D::Number(Seat, TEXT("Z")) + Front.Y, Y = D::Number(Seat, TEXT("Y"));
    if (!World->Document.Edit(PersonId, [&](const TSharedPtr<FJsonObject>& Target)
    {
        Target->SetStringField(TEXT("SeatId"), TEXT(""));
        Target->SetNumberField(TEXT("X"), X); Target->SetNumberField(TEXT("Z"), Z); Target->SetNumberField(TEXT("Y"), Y);
    })) return false;
    Changed();
    Notice = FString::Printf(TEXT("「%s」已站起來。"), *D::String(Person, TEXT("Name")));
    return true;
}

void AB09Walker::ToggleSelectedSeat()
{
    if (SelectedSeated()) StandPerson(SelectedId()); else SitPerson(SelectedId());
}
