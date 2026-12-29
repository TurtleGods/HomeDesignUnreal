// Editing aids on AB09Walker: the object list by room, the light switch list,
// resize handles on floors and walls, and the marker for a lamp's true source.
#include "B09GameMode.h"
#include "Dom/JsonObject.h"
#include "GameFramework/PlayerController.h"
#include "HomeDesignItem.h"
#include "HomeformWorld.h"

namespace
{
using D = FHomeformDocument;
bool IsWallLike(const FString& Kind)
{ return Kind == TEXT("wall") || Kind == TEXT("beam") || Kind == TEXT("column") || Kind == TEXT("doorway") || Kind == TEXT("windowwall") || Kind == TEXT("slidingdoor"); }
bool Resizable(const FString& Kind)
{ return Kind == TEXT("floorzone") || Kind == TEXT("column") || Kind == TEXT("wall") || Kind == TEXT("beam") || Kind == TEXT("doorway") || Kind == TEXT("windowwall") || Kind == TEXT("slidingdoor"); }
}

// Each floor area is a room. A piece belongs to the floor it stands on unless its RoomId says otherwise.
void AB09Walker::ObjectGroups(TArray<FHomeRoomGroup>& Out) const
{
    Out.Reset();
    if (!World || !World->Document.Root) return;
    const bool bShell = World->HasShell();
    TArray<TSharedPtr<FJsonObject>> Floors;
    if (bShell) Out.Add({ TEXT("main"), TEXT("主要房間") });
    for (const auto& Value : World->Document.Items())
    {
        const auto Item = Value->AsObject();
        if (D::String(Item, TEXT("Kind")) != TEXT("floorzone")) continue;
        Floors.Add(Item);
        FString Name = D::String(Item, TEXT("PlanLabel")).Replace(TEXT("\n"), TEXT(" "));
        if (Name.TrimStartAndEnd().IsEmpty()) Name = D::String(Item, TEXT("Name")).Replace(TEXT("B9 "), TEXT("")).Replace(TEXT("地板"), TEXT(""));
        Out.Add({ D::String(Item, TEXT("Id")), Name });
    }
    Out.Add({ TEXT("unassigned"), TEXT("未分配／共用物件") });
    auto RoomOf = [&](const TSharedPtr<FJsonObject>& Item) -> FString
    {
        const FString Kind = D::String(Item, TEXT("Kind")), Saved = D::String(Item, TEXT("RoomId"));
        if (Kind == TEXT("floorzone")) return D::String(Item, TEXT("Id"));
        if (Saved == TEXT("unassigned")) return Saved;
        if (!Saved.IsEmpty() && ((Saved == TEXT("main") && bShell) || Floors.ContainsByPredicate([&Saved](const TSharedPtr<FJsonObject>& Floor) { return D::String(Floor, TEXT("Id")) == Saved; }))) return Saved;
        const double Tolerance = IsWallLike(Kind) ? .1 : .001, X = D::Number(Item, TEXT("X")), Z = D::Number(Item, TEXT("Z")), Y = D::Number(Item, TEXT("Y"));
        TSharedPtr<FJsonObject> Best;
        double BestLevel = 0, BestArea = 0;
        for (const auto& Floor : Floors)
        {
            const double Angle = D::Number(Floor, TEXT("Rotation")), DX = X - D::Number(Floor, TEXT("X")), DZ = Z - D::Number(Floor, TEXT("Z"));
            const double LX = DX * FMath::Cos(Angle) - DZ * FMath::Sin(Angle), LZ = DX * FMath::Sin(Angle) + DZ * FMath::Cos(Angle);
            const double W = D::Number(Floor, TEXT("Width"), 1), Depth = D::Number(Floor, TEXT("Depth"), 1);
            if (FMath::Abs(LX) > W / 2 + Tolerance || FMath::Abs(LZ) > Depth / 2 + Tolerance) continue;
            const double Level = FMath::Abs(Y - D::Number(Floor, TEXT("Y"))), Area = W * Depth;
            if (Best && (Level > BestLevel + 1e-6 || (FMath::IsNearlyEqual(Level, BestLevel, 1e-6) && Area >= BestArea))) continue;
            Best = Floor; BestLevel = Level; BestArea = Area;
        }
        return Best ? D::String(Best, TEXT("Id")) : FString(bShell ? TEXT("main") : TEXT("unassigned"));
    };
    for (const auto& Value : World->Document.Items())
    {
        const auto Item = Value->AsObject();
        const FString Room = RoomOf(Item);
        if (auto* Group = Out.FindByPredicate([&Room](const FHomeRoomGroup& Candidate) { return Candidate.Id == Room; })) Group->Items.Add(Item);
    }
}

void AB09Walker::SelectAndFocus(const FString& Id)
{
    if (!bDesign || !World) return;
    Select(Id);
    if (const auto Item = SelectedItem())
    {
        const FVector Position = AHomeDesignItem::PositionOf(Item);
        Focus = FVector(Position.X, Position.Y, 0);
        UpdateDesignCamera();
    }
}

// Every piece that carries a light source, lamps placed from packs included.
void AB09Walker::LightItems(TArray<TSharedPtr<FJsonObject>>& Out) const
{
    Out.Reset();
    if (!World || !World->Document.Root) return;
    for (const auto& Value : World->Document.Items())
    {
        const auto Item = Value->AsObject();
        const FString Kind = D::String(Item, TEXT("Kind"));
        const auto* Actor = World->FindActor(D::String(Item, TEXT("Id")));
        if (Kind == TEXT("light") || Kind == TEXT("lightstrip") || (Actor && Actor->HasLight())) Out.Add(Item);
    }
}

void AB09Walker::ToggleLight(const FString& Id)
{
    const auto Item = World ? World->Document.Find(Id) : nullptr;
    if (!Item) return;
    const bool bOn = !World->LightSwitchOn(Item);
    World->Document.BeginChange();
    Item->SetBoolField(TEXT("LightEnabled"), bOn);
    if (bOn && !World->MasterLights()) Item->SetBoolField(TEXT("ManualLightOn"), true);
    else Item->RemoveField(TEXT("ManualLightOn"));
    if (!World->Document.CommitChange()) return;
    World->ApplyLights();
    Notice = bOn ? TEXT("已開燈。") : TEXT("已關燈。");
}

bool AB09Walker::LightMarker(FVector2D& Screen, FString& Text) const
{
    if (!bDesign || IsPlacing() || !World) return false;
    const auto* Actor = World->FindActor(SelectedId());
    FVector Source;
    if (!Actor || !Actor->LightPosition(Source) || !ScreenOf(Source, Screen)) return false;
    Text = FString::Printf(TEXT("光源・離地 %.0f cm"), Source.Z);
    return true;
}

// ---- Resize handles ----

bool AB09Walker::ResizeTarget(FHomeResize& Out) const
{
    if (!bDesign || IsPlacing() || !World || !World->Document.Root) return false;
    Out = FHomeResize();
    if (const auto Item = SelectedItem())
    {
        const FString Kind = D::String(Item, TEXT("Kind"));
        if (World->Document.IsLocked(Item) || !Resizable(Kind)) return false;
        Out.Id = SelectedId();
        Out.bWall = Kind != TEXT("floorzone");
        Out.Size = AHomeDesignItem::SizeOf(Item);
        Out.Position = AHomeDesignItem::PositionOf(Item);
        Out.Centre = Out.Position + FVector(0, 0, Out.bWall ? Out.Size.Z / 2 : 2);
        Out.Yaw = -FMath::RadiansToDegrees(D::Number(Item, TEXT("Rotation")));
        return true;
    }
    // With nothing selected, the plain room's floor can be pulled wider or deeper in the plan.
    if (View != EHomeView::Plan || !World->HasShell() || World->Document.StructuresLocked()) return false;
    const auto Room = World->Document.Room();
    Out.Size = FVector(D::Number(Room, TEXT("Width"), 5.8), D::Number(Room, TEXT("Depth"), 4.4), .08) * 100;
    Out.Position = FVector(D::Number(Room, TEXT("CenterX")), D::Number(Room, TEXT("CenterZ")), 0) * 100;
    Out.Centre = Out.Position + FVector(0, 0, 2);
    return true;
}

FVector AB09Walker::ResizeAxis(const FHomeResize& Target, int32 Axis)
{
    if (Axis == 2) return FVector::UpVector;
    return FRotator(0, Target.Yaw, 0).RotateVector(Axis == 0 ? FVector::ForwardVector : FVector::RightVector);
}

void AB09Walker::ResizeHandles(TArray<FHomeHandle>& Out) const
{
    Out.Reset();
    FHomeResize Target;
    FVector2D Middle;
    if (!ResizeTarget(Target) || !ScreenOf(Target.Centre, Middle)) return;
    // Walls stretch along their length and, away from the plan, upward; floors along both sides.
    for (const int32 Axis : { 0, Target.bWall && View != EHomeView::Plan ? 2 : 1 })
        for (const int32 Sign : { -1, 1 })
        {
            if (Axis == 2 && Sign > 0 && D::String(SelectedItem(), TEXT("Kind")) == TEXT("beam")) continue;
            const FVector Direction = ResizeAxis(Target, Axis) * Sign;
            FVector2D Edge, Ahead;
            if (!ScreenOf(Target.Centre + Direction * Target.Size[Axis] / 2, Edge) || !ScreenOf(Target.Centre + Direction * 50, Ahead)) continue;
            FVector2D Along = Ahead - Middle;
            if (Along.SizeSquared() < 1) continue;
            Along.Normalize();
            Out.Add({ Edge + Along * 30, Edge, Along, Axis, Sign });
        }
}

// Where along Axis through Centre the pointer's ray passes closest.
bool AB09Walker::ResizeParameter(const FVector& Centre, const FVector& Axis, double& Out) const
{
    FVector Origin, Direction;
    if (!CursorRay(Origin, Direction)) return false;
    const FVector Delta = Origin - Centre;
    const double Parallel = FVector::DotProduct(Axis, Direction), Divisor = 1 - Parallel * Parallel;
    if (Divisor < .001) return false;
    Out = (FVector::DotProduct(Axis, Delta) - Parallel * FVector::DotProduct(Direction, Delta)) / Divisor;
    return true;
}

bool AB09Walker::BeginResize(const FVector2D& Mouse)
{
    TArray<FHomeHandle> Handles;
    ResizeHandles(Handles);
    const FHomeHandle* Picked = nullptr;
    for (const FHomeHandle& Handle : Handles)
        if (FVector2D::Distance(Handle.Screen, Mouse) <= 17 && (!Picked || FVector2D::DistSquared(Handle.Screen, Mouse) < FVector2D::DistSquared(Picked->Screen, Mouse))) Picked = &Handle;
    if (!Picked || !ResizeTarget(Resizing)) return false;
    Resizing.Axis = Picked->Axis; Resizing.Sign = Picked->Sign;
    if (!ResizeParameter(Resizing.Centre, ResizeAxis(Resizing, Resizing.Axis), Resizing.Start)) return false;
    bResizing = true;
    World->Document.BeginChange();
    return true;
}

void AB09Walker::TickResize()
{
    double Current = 0;
    const FVector Axis = ResizeAxis(Resizing, Resizing.Axis);
    if (!bResizing || !ResizeParameter(Resizing.Centre, Axis, Current)) return;
    const auto Item = Resizing.Id.IsEmpty() ? nullptr : World->Document.Find(Resizing.Id);
    double Minimum = Resizing.Axis == 1 && Resizing.bWall ? 4 : 10, Maximum = Resizing.Axis == 2 ? 800 : 2000;
    const FString Kind = D::String(Item, TEXT("Kind"));
    if (Kind == TEXT("beam") && Resizing.Axis == 2) Maximum = World->RoomHeight() * 100;
    if (Kind == TEXT("windowwall") || Kind == TEXT("doorway") || Kind == TEXT("slidingdoor"))
    {
        // An opening always keeps some wall around it.
        if (Resizing.Axis == 0) Minimum = FMath::Max(32.0, D::Number(Item, TEXT("OpeningWidth"), .9) * 100 + 2);
        if (Resizing.Axis == 2) Minimum = (D::Number(Item, TEXT("OpeningHeight"), 2.1) + (D::String(Item, TEXT("Kind")) == TEXT("windowwall") ? D::Number(Item, TEXT("SillHeight")) : 0)) * 100 + 15;
    }
    if (!Item) { Minimum = 100; Maximum = 3000; }
    const double Length = FMath::Clamp(FMath::RoundToDouble(Resizing.Size[Resizing.Axis] + (Current - Resizing.Start) * Resizing.Sign), Minimum, Maximum);
    const double Change = Length - Resizing.Size[Resizing.Axis];
    // The far side stays where it is.
    FVector Position = Resizing.Position + Axis * (Change * Resizing.Sign / 2);
    if (Resizing.Axis == 2) Position.Z = Resizing.Position.Z + (Resizing.Sign < 0 ? -Change : 0);
    if (Item)
    {
        Item->SetNumberField(Resizing.Axis == 0 ? TEXT("Width") : Resizing.Axis == 1 ? TEXT("Depth") : TEXT("Height"), Length / 100);
        Item->SetNumberField(TEXT("X"), Position.X / 100); Item->SetNumberField(TEXT("Z"), Position.Y / 100); Item->SetNumberField(TEXT("Y"), FMath::Max(0.0, Position.Z / 100));
        World->Document.AnchorBeam(Item);
        World->SyncItem(Resizing.Id);
    }
    else if (const auto Room = World->Document.Room())
    {
        Room->SetNumberField(Resizing.Axis == 0 ? TEXT("Width") : TEXT("Depth"), Length / 100);
        Room->SetNumberField(TEXT("CenterX"), Position.X / 100); Room->SetNumberField(TEXT("CenterZ"), Position.Y / 100);
        World->Sync();
    }
    Notice = FString::Printf(TEXT("調整尺寸：%.0f cm"), Length);
}

void AB09Walker::EndResize()
{
    if (!bResizing) return;
    bResizing = false;
    if (World->Document.CommitChange()) { Changed(); Notice += TEXT("。Ctrl+Z 可復原。"); }
}

// The piece under the pointer. Frozen structure is looked through, so furniture behind or on it can be picked;
// when nothing else is there the frozen piece itself is returned.
FString AB09Walker::PickAt(const FVector& Origin, const FVector& Direction) const
{
    FCollisionQueryParams Query; Query.bTraceComplex = true; Query.AddIgnoredActor(this);
    FString Frozen, Beam;
    for (int32 Pass = 0; Pass < 12; ++Pass)
    {
        FHitResult Hit;
        if (!GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Direction * 100000, ECC_Visibility, Query)) break;
        const FString Id = World->IdOf(Hit.GetActor());
        const auto Item = World->Document.Find(Id);
        if (Item && !World->Document.IsLocked(Item))
        {
            if (View == EHomeView::Plan && D::String(Item, TEXT("Kind")) == TEXT("beam") && Id != SelectedId())
            {
                if (Beam.IsEmpty()) Beam = Id;
            }
            else if (!Beam.IsEmpty() && D::IsStructure(Item)) return Beam;
            else return Id;
        }
        if (Item && Frozen.IsEmpty()) Frozen = Id;
        if (!Hit.GetActor()) break;
        Query.AddIgnoredActor(Hit.GetActor());
    }
    return Beam.IsEmpty() ? Frozen : Beam;
}
