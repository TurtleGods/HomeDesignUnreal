#include "HomeformHanging.h"

namespace HomeHanging
{
using D = FHomeformDocument;
static FItem Props(const FItem& Item) { return D::Child(Item, TEXT("Properties")); }
bool CanHang(const FItem& Item) { return D::Boolean(Props(Item), TEXT("can_be_hung")); }
bool IsRail(const FItem& Item) { return D::Boolean(Props(Item), TEXT("can_hang_clothes")) && !CanHang(Item); }

double Dimension(const FItem& Item, const FString& Key)
{
    if (Key == TEXT("rail_length_ratio") || Key == TEXT("hook_x_ratio")) return D::Number(Item, TEXT("Width"));
    if (Key == TEXT("rail_depth_ratio") || Key == TEXT("hook_z_ratio")) return D::Number(Item, TEXT("Depth"));
    if (Key == TEXT("rail_height_ratio") || Key == TEXT("hook_y_ratio")) return D::Number(Item, TEXT("Height"));
    return 0;
}

void Detach(const FItem& Item)
{
    Item->RemoveField(TEXT("HangParent"));
    Item->RemoveField(TEXT("HangRotation"));
    Item->RemoveField(TEXT("HangOffset"));
}

// Document X/Z form the floor plane. Model +Z faces Unreal +Y (see the GLB loader in HomeformPacks).
// Offset is a fraction of the usable straight span, measured from its centre.
FVector Contact(const FItem& Rail, double Offset)
{
    const auto P = Props(Rail);
    const FVector Local(D::Number(Rail,TEXT("Width")) * D::Number(P,TEXT("rail_length_ratio"),1) * Offset,
        D::Number(Rail,TEXT("Depth")) * (D::Number(P,TEXT("rail_depth_ratio"),.5) - .5),
        D::Number(Rail,TEXT("Height")) * D::Number(P,TEXT("rail_height_ratio"),1));
    const FVector Base(D::Number(Rail,TEXT("X")),D::Number(Rail,TEXT("Z")),D::Number(Rail,TEXT("Y")));
    return (Base + Local.RotateAngleAxisRad(-D::Number(Rail,TEXT("Rotation")), FVector::UpVector)) * 100;
}

bool Apply(const FItem& Item, const FItem& Rail)
{
    if (!IsRail(Rail) || !CanHang(Item) || Rail == Item) return false;
    const auto P = Props(Item);
    const double Offset = FMath::Clamp(D::Number(Item,TEXT("HangOffset")), -.5, .5);
    const double Rotation = FMath::UnwindRadians(D::Number(Rail,TEXT("Rotation")) + D::Number(Item,TEXT("HangRotation")));
    const FVector Hook(D::Number(Item,TEXT("Width")) * D::Number(P,TEXT("hook_x_ratio")),
        D::Number(Item,TEXT("Depth")) * D::Number(P,TEXT("hook_z_ratio")),
        D::Number(Item,TEXT("Height")) * D::Number(P,TEXT("hook_y_ratio"),1));
    const FVector Base = Contact(Rail, Offset) / 100 - Hook.RotateAngleAxisRad(-Rotation, FVector::UpVector);
    Item->SetNumberField(TEXT("HangOffset"), Offset);
    Item->SetNumberField(TEXT("Rotation"), Rotation);
    Item->SetNumberField(TEXT("X"), Base.X);
    Item->SetNumberField(TEXT("Z"), Base.Y);
    Item->SetNumberField(TEXT("Y"), Base.Z);
    return true;
}
}

void FHomeformDocument::RefreshHanging()
{
    TMap<FString,TSharedPtr<FJsonObject>> Rails;
    for (const auto& V : Items())
    {
        const auto Item = V->AsObject();
        if (HomeHanging::IsRail(Item)) Rails.Add(String(Item,TEXT("Id")), Item);
    }
    for (const auto& V : Items())
    {
        const auto Item = V->AsObject();
        if (!Item || !Item->HasField(TEXT("HangParent"))) continue;
        if (!HomeHanging::Apply(Item, Rails.FindRef(String(Item,TEXT("HangParent")))))
            HomeHanging::Detach(Item);
    }
}

bool FHomeformDocument::HasHangers(const FString& RailId, bool bLockedOnly) const
{
    if (RailId.IsEmpty()) return false;
    for (const auto& V : Items())
        if (String(V->AsObject(),TEXT("HangParent")) == RailId && (!bLockedOnly || IsLocked(V->AsObject()))) return true;
    return false;
}

bool FHomeformDocument::HasUnselectedHangers(const TArray<FString>& Ids) const
{
    for (const auto& V : Items())
    {
        const auto Item = V->AsObject();
        if (Ids.Contains(String(Item,TEXT("HangParent"))) && !Ids.Contains(String(Item,TEXT("Id")))) return true;
    }
    return false;
}

bool FHomeformDocument::RemoveGroup(const TArray<FString>& Ids, bool bRemoveChildren)
{
    TArray<TSharedPtr<FJsonObject>> Members;
    if (!CollectEditable(Ids,Members)) return false;
    BeginChange();
    auto Values = Items();
    Values.RemoveAll([&](const auto& V)
    {
        const auto Item = V->AsObject();
        if (Ids.Contains(String(Item,TEXT("Id")))) return true;
        if (!Ids.Contains(String(Item,TEXT("HangParent")))) return false;
        if (bRemoveChildren) return true;
        HomeHanging::Detach(Item);
        return false;
    });
    Root->SetArrayField(TEXT("Items"),Values);
    ExtraSelection.Reset();
    if (!Find(SelectedId)) SelectedId.Reset();
    return CommitChange();
}
