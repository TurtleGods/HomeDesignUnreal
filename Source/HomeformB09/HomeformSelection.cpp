#include "B09GameMode.h"
#include "HomeformWorld.h"
#include "HomeDesignItem.h"
#include "HomeformHanging.h"
#include "GameFramework/PlayerController.h"

TArray<FString> AB09Walker::SelectionIds() const
{
    TArray<FString> Ids;
    if (SelectedItem())
    {
        Ids.Add(SelectedId());
        Ids.Append(World->Document.ExtraSelection);
    }
    return Ids;
}

void AB09Walker::ToggleSelection(const FString& Id)
{
    if (!World || Id.IsEmpty() || bDragging || IsPlacing()) return;
    auto& Doc = World->Document;
    const auto Item = Doc.Find(Id);
    if (!Item) return;
    if (Id == Doc.SelectedId)
    {
        if (Doc.ExtraSelection.IsEmpty()) { Select(TEXT("")); return; }
        Doc.SelectedId = Doc.ExtraSelection.Pop();
    }
    else if (!Doc.ExtraSelection.Remove(Id))
    {
        if (Doc.IsLocked(Item)) { Notice = TEXT("請先解鎖物件再加入多選。"); return; }
        if (SelectedItem() && !Doc.IsLocked(SelectedItem())) Doc.ExtraSelection.Add(Doc.SelectedId);
        Doc.SelectedId = Id;
    }
    Notice = FString::Printf(TEXT("已選取 %d 件，可拖曳、Q／E 旋轉、Ctrl+D 複製、Delete 刪除。"), Doc.ExtraSelection.Num()+1);
}

void AB09Walker::UnhangSelected()
{
    if (SelectedItem() && World->Document.Edit(SelectedId(), [](const auto& Item){ HomeHanging::Detach(Item); }))
    {
        Changed();
        Notice = TEXT("已解除掛載，物件留在原位。");
    }
}

// Project the usable rail span, then undo perspective foreshortening when
// converting the nearest pixel back to a position along the world segment.
bool AB09Walker::SnapHanger(const TSharedPtr<FJsonObject>& Item, const FVector2D& Screen)
{
    using D = FHomeformDocument;
    const auto* PC = Cast<APlayerController>(GetController());
    if (!PC || !HomeHanging::CanHang(Item)) return false;
    double Best = 24 * 24, Offset = 0;
    TSharedPtr<FJsonObject> BestRail;
    for (const auto& V : World->Document.Items())
    {
        const auto Rail = V->AsObject();
        if (Rail == Item || !HomeHanging::IsRail(Rail)) continue;
        const FVector A = HomeHanging::Contact(Rail,-.5), B = HomeHanging::Contact(Rail,.5);
        FVector2D Start, End;
        if (!PC->ProjectWorldLocationToScreen(A,Start) || !PC->ProjectWorldLocationToScreen(B,End)) continue;
        const FVector2D Span = End-Start;
        double T = Span.SizeSquared() < 1 ? .5 : FMath::Clamp(FVector2D::DotProduct(Screen-Start,Span)/Span.SizeSquared(),0.,1.);
        const double Error = FVector2D::DistSquared(Screen,Start+Span*T);
        if (Error >= Best) continue;
        if (View != EHomeView::Plan)
        {
            FVector Eye;
            FRotator Look;
            PC->GetPlayerViewPoint(Eye,Look);
            const double DA = FVector::DotProduct(A-Eye,Look.Vector()), DB = FVector::DotProduct(B-Eye,Look.Vector());
            if (DA <= 0 || DB <= 0) continue;
            T = T*DA / ((1-T)*DB + T*DA);
        }
        BestRail = Rail;
        Offset = T-.5;
        Best = Error;
    }
    if (!BestRail) return false;
    const FString Id = D::String(BestRail,TEXT("Id"));
    if (D::String(Item,TEXT("HangParent")) != Id)
    {
        const double Angle = D::Number(D::Child(BestRail,TEXT("Properties")),TEXT("rail_angle_degrees"));
        Item->SetNumberField(TEXT("HangRotation"),FMath::DegreesToRadians(Angle));
        Item->SetStringField(TEXT("HangParent"),Id);
    }
    Item->SetNumberField(TEXT("HangOffset"),Offset);
    return HomeHanging::Apply(Item,BestRail);
}

void AB09Walker::MoveSelection(const FVector& Point, const FVector2D& Mouse)
{
    using D = FHomeformDocument;
    auto& Doc = World->Document;
    const auto Primary = SelectedItem();
    if (!Primary || !DragStarts.Contains(SelectedId())) return;
    auto Update = [&](const FString& Id)
    {
        auto* Actor = World->FindActor(Id);
        if (Actor && !World->UsesBaked(Id)) Actor->ApplyTransform(); else World->SyncItem(Id);
    };
    if (DragStarts.Num() == 1 && HomeHanging::CanHang(Primary))
    {
        if (SnapHanger(Primary,Mouse+HookDragOffset))
        {
            Update(SelectedId());
            Notice = TEXT("沿桿移動中，拖離可解除掛載。");
            return;
        }
        if (Primary->HasField(TEXT("HangParent")))
        {
            HomeHanging::Detach(Primary);
            Notice = TEXT("已解除掛載，可拖到其他衣桿。");
        }
    }
    const FVector Delta = Point - DragStarts.FindChecked(SelectedId());
    for (const auto& Pair : DragStarts)
    {
        const auto Item = Doc.Find(Pair.Key);
        const FVector Target = Pair.Value + Delta;
        if (!Item || Doc.IsLocked(Item) || Target.ContainsNaN() || Target.GetAbsMax()>1000000) return;
    }
    for (const auto& Pair : DragStarts)
    {
        const auto Item = Doc.Find(Pair.Key);
        if (Item->HasField(TEXT("HangParent")))
        {
            if (DragStarts.Contains(D::String(Item,TEXT("HangParent")))) continue;
            HomeHanging::Detach(Item);
        }
        Doc.SetPosition(Pair.Key,Pair.Value+Delta);
        Update(Pair.Key);
    }
    for (const auto& V : Doc.Items())
    {
        const auto Child = V->AsObject();
        const FString Parent = D::String(Child,TEXT("HangParent"));
        if (DragStarts.Contains(Parent) && HomeHanging::Apply(Child,Doc.Find(Parent)))
            Update(D::String(Child,TEXT("Id")));
    }
}
