#include "HomeformWorld.h"
#include "HomeDesignItem.h"

namespace
{
// Subtract an axis-aligned intersection in wall-local cm. Keep at most
// two slabs per axis, shrinking the remaining core after each pair.
bool CutWall(TArray<FHomeformBox>& Parts, const FBox& Cutter)
{
    bool bCut = false;
    for (int32 I = Parts.Num() - 1; I >= 0; --I)
    {
        const FHomeformBox Part = Parts[I];
        if (Part.Material != TEXT("Wall")) continue;
        FBox Core(Part.Local - Part.Size * .5, Part.Local + Part.Size * .5);
        const FVector Lo = Core.Min.ComponentMax(Cutter.Min), Hi = Core.Max.ComponentMin(Cutter.Max);
        if ((Hi - Lo).GetMin() <= .001) continue;
        Parts.RemoveAt(I);
        bCut = true;
        auto Emit = [&](const FBox& Slab)
        {
            if (Slab.GetSize().GetMin() > .001)
                Parts.Add(FHomeformBox{Slab.GetCenter(), Slab.GetSize(), Part.Material});
        };
        for (int32 Axis = 0; Axis < 3; ++Axis)
        {
            FBox Left = Core, Right = Core;
            Left.Max[Axis] = Lo[Axis];
            Right.Min[Axis] = Hi[Axis];
            Emit(Left);
            Emit(Right);
            Core.Min[Axis] = Lo[Axis];
            Core.Max[Axis] = Hi[Axis];
        }
    }
    return bCut;
}
}

void AHomeformWorld::SyncWallJoints()
{
    using D = FHomeformDocument;
    TSet<FString> Seen;
    TArray<FBox> Dirty;
    for (const auto& Value : Document.Items())
    {
        const auto Item = Value->AsObject();
        const FString Kind = D::String(Item, TEXT("Kind"));
        if (Kind != TEXT("wall") && Kind != TEXT("windowwall") && Kind != TEXT("doorway") && Kind != TEXT("slidingdoor")) continue;
        const FString Id = D::String(Item, TEXT("Id"));
        Seen.Add(Id);
        const FVector Pos = AHomeDesignItem::PositionOf(Item), Size = AHomeDesignItem::SizeOf(Item);
        const double Angle = -D::Number(Item, TEXT("Rotation"));
        const FVector Opening(D::Number(Item, TEXT("OpeningWidth"), .9), D::Number(Item, TEXT("OpeningHeight"), 2.3), D::Number(Item, TEXT("SillHeight")));
        FWallState& State = Walls.FindOrAdd(Id);
        if (State.Kind == Kind && State.Pos == Pos && State.Size == Size && State.Angle == Angle && State.Opening == Opening) continue;
        if (!State.Kind.IsEmpty()) Dirty.Add(State.Bounds);
        State.Kind = Kind;
        State.Pos = Pos;
        State.Size = Size;
        State.Angle = Angle;
        State.Opening = Opening;
        State.Frame = FTransform(FQuat(FVector::UpVector, Angle), Pos);
        State.Local = FBox(FVector(-Size.X/2, -Size.Y/2, 0), FVector(Size.X/2, Size.Y/2, Size.Z));
        State.Bounds = State.Local.TransformBy(State.Frame);
        Dirty.Add(State.Bounds);
    }
    for (auto It = Walls.CreateIterator(); It; ++It)
        if (!Seen.Contains(It.Key())) { Dirty.Add(It.Value().Bounds); It.RemoveCurrent(); }
    if (Dirty.IsEmpty()) return;

    // Opening-bearing walls own their entire envelope, including the void.
    // Break ties by ID so ordering cannot change after undo or reload.
    Walls.KeySort([](const FString& A, const FString& B) { return A < B; });
    for (auto& Pair : Walls)
    {
        FWallState& Wall = Pair.Value;
        if (!Dirty.ContainsByPredicate([&](const FBox& Region) { return Region.Intersect(Wall.Bounds); })) continue;
        Wall.Parts.Reset();
        Wall.Revision = 0;
        for (const auto& Other : Walls)
        {
            const FWallState& PriorityWall = Other.Value;
            const bool bPlain = Wall.Kind == TEXT("wall"), bOtherPlain = PriorityWall.Kind == TEXT("wall");
            if (bPlain != bOtherPlain ? bOtherPlain : !(Other.Key < Pair.Key)) continue;
            if (!PriorityWall.Bounds.Intersect(Wall.Bounds)) continue;
            // Only rectangular cuts are exact with the existing cube components.
            if (FMath::Abs(FMath::Sin(2 * (PriorityWall.Angle - Wall.Angle))) > .00001) continue;
            if (Wall.Parts.IsEmpty()) BoxesOf(Document.Find(Pair.Key), RoomHeight(), Wall.Parts);
            if (CutWall(Wall.Parts, PriorityWall.Local.TransformBy(PriorityWall.Frame.GetRelativeTransform(Wall.Frame))))
            {
                Wall.Revision = ++JointRevision;
                if (Wall.Parts.IsEmpty()) break;
            }
        }
    }
}
