#include "HomeformWorld.h"
#include "HomeDesignItem.h"

// Subtract an axis-aligned intersection in wall-local cm. Keep at most
// two slabs per axis, shrinking the remaining core after each pair.
bool AHomeformWorld::CutWall(TArray<FHomeformBox>& Parts, const FBox& Cutter)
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

void AHomeformWorld::SyncWallJoints()
{
    using D = FHomeformDocument;
    TSet<FString> Seen;
    TArray<FBox> Dirty;
    for (const auto& Value : Document.Items())
    {
        const auto Item = Value->AsObject();
        const FString Kind = D::String(Item, TEXT("Kind"));
        if (Kind != TEXT("column") && Kind != TEXT("beam") && Kind != TEXT("wall") && Kind != TEXT("windowwall") && Kind != TEXT("doorway") && Kind != TEXT("slidingdoor")) continue;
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

    // Keep columns intact. Opening-bearing walls reserve their void before beams and plain walls.
    auto Priority = [](const FString& Kind)
    {
        if (Kind == TEXT("column")) return 3;
        if (Kind == TEXT("beam")) return 1;
        return Kind == TEXT("wall") ? 0 : 2;
    };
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
            const int32 Rank = Priority(Wall.Kind), OtherRank = Priority(PriorityWall.Kind);
            if (OtherRank != Rank ? OtherRank < Rank : !(Other.Key < Pair.Key)) continue;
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
