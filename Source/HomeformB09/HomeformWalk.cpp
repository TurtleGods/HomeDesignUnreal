// Walking on AB09Walker as a person placed in the plan: stepping into their
// view, click-to-walk path finding, sitting, and stepping back out.
#include "B09GameMode.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HomeDesignItem.h"
#include "HomeformWorld.h"

bool AB09Walker::FloorUnder(const FVector2D& Point, double Near, double& OutZ) const
{
    FHitResult Hit;
    FCollisionQueryParams Query; Query.bTraceComplex = true; Query.AddIgnoredActor(this);
    if (!GetWorld()->LineTraceSingleByChannel(Hit, FVector(Point.X, Point.Y, Near + 60), FVector(Point.X, Point.Y, Near - 40), ECC_Visibility, Query)
        || FMath::Abs(Hit.ImpactPoint.Z - Near) > 25) return false;
    OutZ = Hit.ImpactPoint.Z;
    return true;
}

bool AB09Walker::CanStandAt(const FVector2D& Point, double Near, double* OutZ) const
{
    double Floor = 0;
    if (!FloorUnder(Point, Near, Floor)) return false;
    // Slightly slimmer than the body and clear of the floor, so door frames and rugs do not count.
    FCollisionQueryParams Query; Query.AddIgnoredActor(this);
    if (GetWorld()->OverlapBlockingTestByChannel(FVector(Point.X, Point.Y, Floor + 92), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(20.f, 78.f), Query)) return false;
    if (OutZ) *OutZ = Floor;
    return true;
}

// A* over a 15 cm grid centred on the start, then the corners that are not needed are dropped.
bool AB09Walker::FindPath(const FVector& From, const FVector& To, TArray<FVector>& Out) const
{
    const double Cell = 15, Near = From.Z;
    const FVector2D Start(From.X, From.Y);
    auto Centre = [&](const FIntPoint& C) { return Start + FVector2D(C.X, C.Y) * Cell; };
    TMap<FIntPoint, bool> Known;
    auto Free = [&](const FIntPoint& C)
    {
        if (const bool* Found = Known.Find(C)) return *Found;
        const bool bFree = C == FIntPoint::ZeroValue || CanStandAt(Centre(C), Near);
        Known.Add(C, bFree);
        return bFree;
    };
    FIntPoint Goal(FMath::RoundToInt32((To.X - From.X) / Cell), FMath::RoundToInt32((To.Y - From.Y) / Cell));
    if (!Free(Goal))
    {
        // A click on the edge of furniture or a wall means the nearest spot beside it.
        bool bFound = false;
        for (int32 Ring = 1; Ring <= 5 && !bFound; ++Ring)
            for (int32 X = -Ring; X <= Ring && !bFound; ++X)
                for (int32 Y = -Ring; Y <= Ring && !bFound; ++Y)
                    if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) == Ring && Free(Goal + FIntPoint(X, Y))) { Goal += FIntPoint(X, Y); bFound = true; }
        if (!bFound) return false;
    }
    struct FNode { double Score; FIntPoint Cell; };
    auto Closer = [](const FNode& A, const FNode& B) { return A.Score < B.Score; };
    auto Estimate = [&Goal](const FIntPoint& C)
    {
        const int32 X = FMath::Abs(C.X - Goal.X), Y = FMath::Abs(C.Y - Goal.Y);
        return FMath::Max(X, Y) + .41421356 * FMath::Min(X, Y);
    };
    TArray<FNode> Open;
    TMap<FIntPoint, double> Cost;
    TMap<FIntPoint, FIntPoint> Parent;
    Open.HeapPush(FNode{ Estimate(FIntPoint::ZeroValue), FIntPoint::ZeroValue }, Closer);
    Cost.Add(FIntPoint::ZeroValue, 0);
    bool bReached = false;
    for (int32 Expanded = 0; !Open.IsEmpty() && Expanded < 12000; ++Expanded)
    {
        FNode Node;
        Open.HeapPop(Node, Closer);
        if (Node.Cell == Goal) { bReached = true; break; }
        const double Here = Cost[Node.Cell];
        if (Node.Score > Here + Estimate(Node.Cell) + 1e-6) continue;
        for (int32 X = -1; X <= 1; ++X)
            for (int32 Y = -1; Y <= 1; ++Y)
            {
                if (X == 0 && Y == 0) continue;
                const FIntPoint Next = Node.Cell + FIntPoint(X, Y);
                if (FMath::Abs(Next.X) > 500 || FMath::Abs(Next.Y) > 500 || !Free(Next)) continue;
                // No squeezing diagonally past a corner.
                if (X != 0 && Y != 0 && (!Free(Node.Cell + FIntPoint(X, 0)) || !Free(Node.Cell + FIntPoint(0, Y)))) continue;
                const double Total = Here + (X != 0 && Y != 0 ? 1.41421356 : 1.0);
                const double* Old = Cost.Find(Next);
                if (Old && *Old <= Total) continue;
                Cost.Add(Next, Total); Parent.Add(Next, Node.Cell);
                Open.HeapPush(FNode{ Total + Estimate(Next), Next }, Closer);
            }
    }
    if (!bReached) return false;
    TArray<FVector2D> Points;
    for (FIntPoint C = Goal; C != FIntPoint::ZeroValue; C = Parent[C]) Points.Insert(Centre(C), 0);
    auto Clear = [&](const FVector2D& A, const FVector2D& B)
    {
        const int32 Steps = FMath::CeilToInt32(FVector2D::Distance(A, B) / 8);
        for (int32 Step = 1; Step < Steps; ++Step) if (!CanStandAt(FMath::Lerp(A, B, static_cast<double>(Step) / Steps), Near)) return false;
        return true;
    };
    Out.Reset();
    FVector2D Anchor = Start;
    for (int32 Index = 0; Index < Points.Num(); ++Index)
    {
        if (Index + 1 < Points.Num() && Clear(Anchor, Points[Index + 1])) continue;
        Out.Add(FVector(Points[Index], Near));
        Anchor = Points[Index];
    }
    return true;
}

bool AB09Walker::WalkTo(const FVector& Target)
{
    if (View != EHomeView::Walk || bSeated) return false;
    const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.4);
    TArray<FVector> Path;
    if (!FindPath(Feet, Target, Path)) { Notice = TEXT("那裡走不過去。"); return false; }
    WalkPath = MoveTemp(Path);
    PathStall = 0; PathRemaining = TNumericLimits<double>::Max();
    Notice.Reset();
    return true;
}

void AB09Walker::ToggleWalk()
{
    if (!World || !World->Document.Root) return;
    if (View == EHomeView::Walk) { SetView(LastDesignView); return; }
    FString Id;
    if (FHomeformDocument::String(SelectedItem(), TEXT("Kind")) == TEXT("person")) Id = SelectedId();
    else
        for (const auto& Value : World->Document.Items())
            if (FHomeformDocument::String(Value->AsObject(), TEXT("Kind")) == TEXT("person")) { Id = FHomeformDocument::String(Value->AsObject(), TEXT("Id")); break; }
    if (!Id.IsEmpty()) { EnterWalk(Id); return; }
    // No one to be yet: set a person down first, then step into their view.
    PlaceBuiltin(TEXT("person"), TEXT("人物 170 cm"));
    bWalkAfterPlace = IsPlacing();
}

bool AB09Walker::EnterWalk(const FString& PersonId)
{
    const auto Item = World ? World->Document.Find(PersonId) : nullptr;
    if (!Item || FHomeformDocument::String(Item, TEXT("Kind")) != TEXT("person") || View == EHomeView::Walk) return false;
    // Someone seated gets up to walk, and is seated again as the walk begins.
    const FString SeatId = World->SeatOf(Item) ? FHomeformDocument::String(Item, TEXT("SeatId")) : FString();
    if (!SeatId.IsEmpty()) StandPerson(PersonId);
    const FVector Position = AHomeDesignItem::PositionOf(Item);
    double Floor = 0;
    // The person's own body must not count as an obstacle.
    World->SetWalker(PersonId);
    if (!CanStandAt(FVector2D(Position), Position.Z, &Floor))
    {
        World->SetWalker(TEXT(""));
        Notice = TEXT("人物站的位置被擋住了，請先把人物拖到空的地板上。");
        return false;
    }
    if (bSeated) Stand();
    GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    SetActorLocation(FVector(Position.X, Position.Y, Floor + GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.4), false, nullptr, ETeleportType::TeleportPhysics);
    GetCharacterMovement()->StopMovementImmediately();
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    // Rotation zero faces the plan's -Z, which is Unreal's -Y.
    if (Controller) Controller->SetControlRotation(FRotator(0, -90 - FMath::RadiansToDegrees(FHomeformDocument::Number(Item, TEXT("Rotation"))), 0));
    WalkPersonId = PersonId;
    // Keep the collision capsule fixed. At 170 cm the eyes are 88 + 72 cm above its base.
    FindComponentByClass<UCameraComponent>()->SetRelativeLocation(FVector(0, 0, 160 * WalkScale() - GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
    WalkPath.Reset();
    SetView(EHomeView::Walk);
    Notice.Reset();
    if (!SeatId.IsEmpty()) Sit(World->FindActor(SeatId));
    return true;
}

void AB09Walker::LeaveWalk()
{
    // Leaving the walk while seated leaves the person on that seat.
    const FString SeatId = bSeated && SitTarget.IsValid() && SitTarget->Data ? FHomeformDocument::String(SitTarget->Data, TEXT("Id")) : FString();
    if (bSeated) Stand();
    WalkPath.Reset();
    GetCharacterMovement()->StopMovementImmediately();
    if (WalkPersonId.IsEmpty() || !World) return;
    // The person stays where the walk ended.
    const FString Id = WalkPersonId;
    WalkPersonId.Reset();
    FindComponentByClass<UCameraComponent>()->SetRelativeLocation(FVector(0, 0, 72));
    World->SetWalker(TEXT(""));
    const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.4);
    auto& Document = World->Document;
    Document.BeginChange();
    Document.SetPosition(Id, FVector(FMath::RoundToDouble(Feet.X), FMath::RoundToDouble(Feet.Y), FMath::RoundToDouble(Feet.Z)));
    Document.SetNumber(Id, TEXT("Rotation"), FMath::UnwindRadians(FMath::DegreesToRadians(-(GetControlRotation().Yaw + 90))));
    Document.CommitChange();
    Changed();
    if (!SeatId.IsEmpty()) SitPerson(Id, SeatId);
}

void AB09Walker::TickWalk()
{
    auto* PC = Cast<APlayerController>(GetController());
    if (!World || !PC) return;
    const float DeltaSeconds = GetWorld()->GetDeltaSeconds();
    float X = 0, Y = 0;
    const bool bHaveMouse = PC->GetMousePosition(X, Y);
    const FVector2D Mouse(X, Y);
    const FVector2D Delta = bHaveMouse && bHadMouse ? Mouse - LastMouse : FVector2D::ZeroVector;
    if (bHaveMouse) LastMouse = Mouse;
    bHadMouse = bHaveMouse;
    FRotator Rotation = PC->GetControlRotation();
    if (!WalkPersonId.IsEmpty() && bOrbit)
    {
        Rotation.Yaw += Delta.X * .34f;
        Rotation.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Rotation.Pitch) - Delta.Y * .34f, -69.f, 69.f);
        PC->SetControlRotation(Rotation);
    }
    if (!WalkPath.IsEmpty() && !bSeated)
    {
        const FVector Here = GetActorLocation();
        const FVector2D Step(WalkPath[0].X - Here.X, WalkPath[0].Y - Here.Y);
        double Remaining = Step.Size();
        for (int32 Index = 1; Index < WalkPath.Num(); ++Index) Remaining += FVector::Dist2D(WalkPath[Index - 1], WalkPath[Index]);
        if (Step.Size() < 14) WalkPath.RemoveAt(0);
        else
        {
            AddMovementInput(FVector(Step.GetSafeNormal(), 0));
            if (!bOrbit)
            {
                // Turn to face the way the person walks.
                Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw, FMath::RadiansToDegrees(FMath::Atan2(Step.Y, Step.X)), 200.f * DeltaSeconds);
                PC->SetControlRotation(Rotation);
            }
            if (Remaining < PathRemaining - 1) { PathRemaining = Remaining; PathStall = 0; }
            else if ((PathStall += DeltaSeconds) > 1.5f) WalkPath.Reset();
        }
    }
    if (bSeated) return;
    SitTarget = nullptr;
    FVector Eye; FRotator ViewRotation;
    PC->GetPlayerViewPoint(Eye, ViewRotation);
    FHitResult Hit;
    FCollisionQueryParams Query; Query.bTraceComplex = true; Query.AddIgnoredActor(this);
    if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + ViewRotation.Vector() * 260, ECC_Visibility, Query)) return;
    auto* Item = Cast<AHomeDesignItem>(Hit.GetActor());
    if (Item && Item->Data && Item->CanSit()) SitTarget = Item;
}

void AB09Walker::Interact() { if (bDesign) RotateRight(); else SitOrStand(); }
void AB09Walker::SitKey() { if (!bDesign) SitOrStand(); }

void AB09Walker::SitOrStand()
{
    if (bDesign) return;
    if (bSeated) { Stand(); return; }
    AHomeDesignItem* Seat = SitTarget.Get();
    double Nearest = 170;
    if (!Seat)
        for (TActorIterator<AHomeDesignItem> It(GetWorld()); It; ++It)
        {
            if (!It->Data || It->bPreview || It->IsHidden() || !It->CanSit()) continue;
            const double Distance = FVector::Dist2D(It->SeatPosition(), GetActorLocation());
            if (Distance < Nearest) { Nearest = Distance; Seat = *It; }
        }
    if (!Seat || !Sit(Seat)) Notice = TEXT("附近沒有可以坐的家具。走近椅子、沙發或床再按 X。");
}

bool AB09Walker::Sit(AHomeDesignItem* Item)
{
    if (bSeated || bDesign || !Item || !Item->Data || !Item->CanSit()) return false;
    StandFallback = GetActorLocation();
    SitTarget = Item;
    WalkPath.Reset();
    GetCharacterMovement()->StopMovementImmediately();
    GetCharacterMovement()->SetMovementMode(MOVE_None);
    GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    const double CameraZ = FindComponentByClass<UCameraComponent>()->GetRelativeLocation().Z;
    SetActorLocation(SeatedEyes(Item) - FVector(0, 0, CameraZ), false, nullptr, ETeleportType::TeleportPhysics);
    if (Controller) Controller->SetControlRotation(Item->Facing().Rotation());
    bSeated = true;
    Notice.Reset();
    return true;
}

bool AB09Walker::Stand()
{
    if (!bSeated) return false;
    const float Radius = GetCapsuleComponent()->GetUnscaledCapsuleRadius(), HalfHeight = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
    FCollisionQueryParams Query; Query.AddIgnoredActor(this);
    FVector Target = StandFallback;
    if (const auto* Item = SitTarget.Get())
    {
        const FVector Centre = Item->GetActorLocation(), Front = Item->Facing(), Size = AHomeDesignItem::SizeOf(Item->Data);
        TArray<FVector> Candidates;
        Candidates.Add(Centre + Front * (Size.Y / 2 + Radius + 18));
        const double Ring = FMath::Max(Size.X, Size.Y) / 2 + Radius + 23;
        for (int32 Step = 0; Step < 8; ++Step) Candidates.Add(Centre + FRotator(0, 45 * Step, 0).RotateVector(Front) * Ring);
        Candidates.Add(StandFallback);
        for (const FVector& Candidate : Candidates)
        {
            // Needs floor at the furniture's own level and room for the whole body.
            FHitResult Floor;
            Query.bTraceComplex = true;
            if (!GetWorld()->LineTraceSingleByChannel(Floor, FVector(Candidate.X, Candidate.Y, Centre.Z + 120), FVector(Candidate.X, Candidate.Y, Centre.Z - 60), ECC_Visibility, Query)
                || FMath::Abs(Floor.ImpactPoint.Z - Centre.Z) > 25) continue;
            const FVector Standing(Candidate.X, Candidate.Y, Floor.ImpactPoint.Z + HalfHeight + 2.4);
            Query.bTraceComplex = false;
            if (GetWorld()->OverlapBlockingTestByChannel(Standing, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, HalfHeight), Query)) continue;
            Target = Standing;
            break;
        }
    }
    GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    SetActorLocation(Target, false, nullptr, ETeleportType::TeleportPhysics);
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    bSeated = false;
    SitTarget = nullptr;
    return true;
}
