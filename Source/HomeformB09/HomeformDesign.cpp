// Home design on AB09Walker: selection, editing, the plan and 3D views, and
// setting new pieces down with the pointer. Walking is in HomeformWalk.cpp.
#include "B09GameMode.h"
#include "Components/PointLightComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SViewport.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericWindow.h"
#include "HomeDesignItem.h"
#include "HomeformWorld.h"
#include "HomeformHanging.h"
#include "Misc/MessageDialog.h"
#include "Misc/ConfigCacheIni.h"
#include "Widgets/SWindow.h"
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <commdlg.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
float ViewportAspect()
{
    FVector2D Size(16, 9);
    if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Size);
    return Size.Y > 1 ? static_cast<float>(Size.X / Size.Y) : 16.f / 9.f;
}
}

FString AB09Walker::SelectedId() const { return World ? World->Document.SelectedId : FString(); }
TSharedPtr<FJsonObject> AB09Walker::SelectedItem() const { return World ? World->Document.Find(World->Document.SelectedId) : nullptr; }
bool AB09Walker::SelectedHasLight() const
{
    const auto* Actor = World ? World->FindActor(SelectedId()) : nullptr;
    return Actor && Actor->HasLight();
}
FString AB09Walker::StatusText() const
{
    if (!World || !World->Document.Root) return Notice;
    if (IsPlacing() && Pending->HasField(TEXT("HangParent")))
        return TEXT("已對準掛衣桿，左右移動定位，左鍵掛上，右鍵取消。");
    if (IsPlacing() && HomeHanging::CanHang(Pending))
        return TEXT("移到掛衣桿附近可吸附，左鍵放置，右鍵取消。");
    if (IsPlacing())
        return FString::Printf(TEXT("正在放置「%s」：移動滑鼠預覽，左鍵放下，右鍵／Esc 取消。%s"), *FHomeformDocument::String(Pending, TEXT("Name")),
            bPlacementValid ? TEXT("") : TEXT("（這裡放不下）"));
    if (!Notice.IsEmpty()) return Notice;
    if (View == EHomeView::Plan) return TEXT("左鍵拖曳物件 · 中鍵平移 · 滾輪縮放 · Home 回到房間 · Tab 切換 3D");
    if (View == EHomeView::Orbit) return TEXT("左鍵拖曳物件 · 中鍵平移 · 右鍵環繞 · 滾輪縮放 · Home 回到房間 · Tab 切換平面圖");
    if (bPhoto) return FString::Printf(TEXT("攝影 · 高度 %.0f cm · H 隱藏面板 · 空白鍵拍照 · Esc 返回漫遊"), FreeHeight);
    // Looking at something that opens comes before the general hints.
    if (OpenTarget.IsValid() && OpenTarget->Data && CanOpen(OpenTarget->Data))
    {
        FString Label = OpenLabel(OpenTarget->Data, OpenAim);
        const bool bChoice = !OpenAim.IsEmpty() && !FHomeformDocument::Boolean(OpenTarget->Data, TEXT("Open"));
        // The pack names directions as seen from the front; from behind they are the other way round.
        if (bChoice && bOpenFromBehind)
            Label = Label.Contains(TEXT("左")) ? Label.Replace(TEXT("左"), TEXT("右")) : Label.Replace(TEXT("右"), TEXT("左"));
        return FString::Printf(TEXT("按 F %s「%s」%s"), *Label, *FHomeformDocument::String(OpenTarget->Data, TEXT("Name")), bChoice ? TEXT(" · 看向另一側可換方向") : TEXT(""));
    }
    if (bFreeWalk) return FString::Printf(TEXT("自由漫遊 · 高度 %.0f cm · WASD 移動 · 右鍵拖曳轉向 · 滾輪升降 · C 攝影 · Home 重設 · Esc 返回"), FreeHeight);
    if (WalkPersonId.IsEmpty()) return bSeated ? TEXT("按 X 起身") : TEXT("WASD 走動 · 滑鼠 視角 · X 坐下／起身");
    if (bSeated) return TEXT("X 起身 · 右鍵拖曳轉動視角 · Esc 結束");
    return TEXT("WASD／方向鍵行走 · X 坐下／起身 · 點地板移動 · 右鍵拖曳轉動視角 · B 補光 · Esc 結束");
}
void AB09Walker::Changed() { if (World && !bApplyingActions) World->Sync(); }

void AB09Walker::Select(const FString& Id)
{
    if (!World) return;
    World->Document.SelectedId = Id;
    World->Document.ExtraSelection.Reset();
    const auto Item = SelectedItem();
    if (!Item) { World->Document.SelectedId.Reset(); Notice.Reset(); return; }
    Notice = FHomeformDocument::String(Item, TEXT("Name")) + (World->Document.IsLocked(Item) ? TEXT("（已凍結，無法移動）") : TEXT(""));
}
void AB09Walker::ClearSelection() { if (bDesign) Select(TEXT("")); }

// ---- Views ----

float AB09Walker::WorkspaceGlow() const
{
    // The design camera's exposure is fixed, so the workspace colour is scaled to cancel it.
    return 1.1f * FMath::Pow(2.f, bDesign ? -DesignExposureBias() : (bDay ? 6.f : 1.f));
}

void AB09Walker::TickStart()
{
    if (bStarted) return;
    bStarted = true;
    if (!World || !World->Document.Root || bSmoke || bModelSmoke) return;
    bool bHigh = true;
    if (!bDesignSmoke && GConfig->GetBool(TEXT("Homeform"), TEXT("HighQuality"), bHigh, GGameUserSettingsIni) && !bHigh) SetHighQuality(false, false);
    if (!FHomeformDocument::String(World->Document.Root, TEXT("Panorama")).IsEmpty()) bDay = true;
    // Like the original, a project opens on its plan.
    ResetRoomView();
    SetView(EHomeView::Plan);
    Notice.Reset();
}

void AB09Walker::SetView(EHomeView NewView)
{
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC || !World || !World->Document.Root) return;
    if (bDragging) PrimaryReleased();
    bOrbit = bPan = bHadMouse = false; PanForward = PanRight = 0;
    if (NewView == EHomeView::Walk) CancelPlacement();
    if (View == EHomeView::Walk && NewView != EHomeView::Walk) LeaveWalk();
    View = NewView;
    bDesign = View != EHomeView::Walk;
    World->SetCeilingsVisible(!bDesign);
    if (bDesign)
    {
        LastDesignView = View;
        if (!DesignCamera)
        {
            DesignCamera = GetWorld()->SpawnActor<ACameraActor>();
            DesignCamera->GetCameraComponent()->bConstrainAspectRatio = false;
            // Width and field of view are given across the screen, whatever the window's shape.
            DesignCamera->GetCameraComponent()->bOverrideAspectRatioAxisConstraint = true;
            DesignCamera->GetCameraComponent()->SetAspectRatioAxisConstraint(AspectRatio_MaintainXFOV);
        }
        if (!DesignFill)
        {
            DesignFill = GetWorld()->SpawnActor<ADirectionalLight>(FVector(0, 0, 900), FRotator(-80, 30, 0));
            DesignFill->GetLightComponent()->SetMobility(EComponentMobility::Movable);
            DesignFill->GetLightComponent()->SetCastShadows(false);
            DesignFill->GetLightComponent()->SetIntensity(0);
            // Plan and standard orbit use three fixed white lights to cover
            // all vertical normals without rotating the highlights with the view.
            for (double Yaw : { 0., 120., 240. })
            {
                auto* Fill = NewObject<UDirectionalLightComponent>(DesignCamera);
                Fill->SetMobility(EComponentMobility::Movable);
                Fill->SetupAttachment(DesignCamera->GetRootComponent());
                Fill->SetAbsolute(false, true, false);
                Fill->SetWorldRotation(FRotator(-28., Yaw, 0.));
                Fill->SetCastShadows(false);
                Fill->SetSpecularScale(0.f);
                Fill->SetIntensity(0.f);
                Fill->RegisterComponent();
            }
        }
        auto* Camera = DesignCamera->GetCameraComponent();
        Camera->SetProjectionMode(View == EHomeView::Plan ? ECameraProjectionMode::Orthographic : ECameraProjectionMode::Perspective);
        // 42 degrees top to bottom, as in the original's 3D view.
        Camera->SetFieldOfView(FMath::RadiansToDegrees(2 * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(21.f)) * ViewportAspect())));
        GetCharacterMovement()->StopMovementImmediately();
        UpdateDesignCamera();
        PC->SetViewTarget(DesignCamera);
    }
    else PC->SetViewTarget(this);
    // As a placed person the pointer stays free: click the floor to walk, hold the right button to look.
    const bool bPointer = bDesign || bFreeWalk || !WalkPersonId.IsEmpty();
    PC->bShowMouseCursor = bPointer;
    if (bPointer)
    {
        FInputModeGameAndUI Mode;
        Mode.SetHideCursorDuringCapture(false);
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        // The keyboard goes back to the view, or the next Tab would step through the panel's fields instead of switching again.
        if (auto* Client = GetWorld()->GetGameViewport()) Mode.SetWidgetToFocus(Client->GetGameViewportWidget());
        PC->SetInputMode(Mode);
    }
    else PC->SetInputMode(FInputModeGameOnly());
    ApplyLighting();
}

void AB09Walker::ToggleDesign() { if (bDesign) ToggleWalk(); else SetView(LastDesignView); }

void AB09Walker::ResetRoomView()
{
    if (bFreeWalk) { ResetFreeWalk(); return; }
    FBox2D Bounds(ForceInit);
    if (!World || !World->FloorBounds(Bounds)) Bounds = FBox2D(FVector2D(-300, -300), FVector2D(300, 300));
    const FVector2D Size = Bounds.GetSize();
    Focus = FVector(Bounds.GetCenter(), 0);
    PlanSize = FMath::Clamp(static_cast<float>(FMath::Max(Size.Y, Size.X / ViewportAspect())) * 1.12f + 100.f, 200.f, 4000.f);
    OrbitDistance = FMath::Clamp(static_cast<float>(FMath::Max(Size.X, Size.Y)) * 1.9f, 200.f, 3000.f);
    OrbitYaw = -130; OrbitPitch = -33;
    UpdateDesignCamera();
}

void AB09Walker::UpdateDesignCamera()
{
    if (!DesignCamera) return;
    if (View == EHomeView::Plan)
    {
        // Straight down with the plan's -Z (Unreal -Y) at the top of the screen.
        DesignCamera->GetCameraComponent()->SetOrthoWidth(PlanSize * ViewportAspect());
        DesignCamera->SetActorLocationAndRotation(Focus + FVector(0, 0, 3000), FRotator(-90, -90, 0));
        return;
    }
    const FRotator Rotation(OrbitPitch, OrbitYaw, 0);
    const FVector Target = Focus + FVector(0, 0, World ? World->RoomHeight() * 30 : 100);
    DesignCamera->SetActorLocationAndRotation(Target - Rotation.Vector() * OrbitDistance, Rotation);
}

bool AB09Walker::ScreenOnPlane(const FVector2D& Screen, double Z, FVector& Out) const
{
    const auto* PC = Cast<APlayerController>(GetController());
    FVector Origin, Direction;
    if (!PC || !PC->DeprojectScreenPositionToWorld(Screen.X, Screen.Y, Origin, Direction) || FMath::Abs(Direction.Z) < 1e-3) return false;
    const double Distance = (Z - Origin.Z) / Direction.Z;
    // An orthographic ray may start on either side of the plane.
    if (Distance <= 0 && View != EHomeView::Plan) return false;
    Out = Origin + Direction * Distance;
    return true;
}

bool AB09Walker::CursorOnPlane(double Z, FVector& Out) const
{
    const auto* PC = Cast<APlayerController>(GetController());
    float X = 0, Y = 0;
    return PC && PC->GetMousePosition(X, Y) && ScreenOnPlane(FVector2D(X, Y), Z, Out);
}

bool AB09Walker::CursorRay(FVector& Origin, FVector& Direction) const
{
    const auto* PC = Cast<APlayerController>(GetController());
    if (!PC) return false;
    if (View != EHomeView::Plan) return PC->DeprojectMousePositionToWorld(Origin, Direction);
    FVector Point;
    if (!CursorOnPlane(0, Point)) return false;
    Origin = FVector(Point.X, Point.Y, 5000); Direction = FVector(0, 0, -1);
    return true;
}

void AB09Walker::TickDesign(float DeltaSeconds)
{
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC || !World) return;
    float X = 0, Y = 0;
    const bool bHaveMouse = PC->GetMousePosition(X, Y);
    const FVector2D Mouse(X, Y), Previous = LastMouse;
    const FVector2D Delta = bHaveMouse && bHadMouse ? Mouse - LastMouse : FVector2D::ZeroVector;
    if (bHaveMouse) LastMouse = Mouse;
    bHadMouse = bHaveMouse;
    if (bOrbit && View == EHomeView::Orbit)
    {
        OrbitYaw += Delta.X * .5f;
        OrbitPitch = FMath::Clamp(OrbitPitch - Delta.Y * .5f, -80.f, -7.f);
    }
    if (bPan && !Delta.IsZero())
    {
        // The point of the floor under the pointer stays under the pointer.
        FVector Before, After;
        if (ScreenOnPlane(Previous, 0, Before) && ScreenOnPlane(Mouse, 0, After)) Focus += FVector(Before.X - After.X, Before.Y - After.Y, 0);
    }
    const bool bControl = PC->IsInputKeyDown(EKeys::LeftControl) || PC->IsInputKeyDown(EKeys::RightControl);
    if (!bControl && (PanForward != 0 || PanRight != 0))
    {
        const FRotationMatrix Heading(FRotator(0, View == EHomeView::Plan ? -90.f : OrbitYaw, 0));
        Focus += (Heading.GetUnitAxis(EAxis::X) * PanForward + Heading.GetUnitAxis(EAxis::Y) * PanRight) * (View == EHomeView::Plan ? PlanSize : OrbitDistance) * .9f * DeltaSeconds;
    }
    UpdateDesignCamera();
    FVector Point;
    if (IsPlacing() && bHaveMouse && CursorOnPlane(0, Point)) UpdatePlacement(Point, true);
    if (bResizing && bHaveMouse) TickResize();
    if (bDragging && bHaveMouse)
    {
        if (!bDragMoving && (Mouse - PressMouse).Size() > 4) bDragMoving = true;
        if (bDragMoving && CursorOnPlane(DragPlaneZ, Point))
        {
            Point += DragOffset;
            Point = FVector(FMath::RoundToDouble(Point.X), FMath::RoundToDouble(Point.Y), DragPlaneZ);
            const auto Moving = SelectedItem();
            if (DragStarts.Num()==1 && !HomeHanging::CanHang(Moving) && RestsOnFurniture(Moving))
            {
                if (!CursorOnPlane(0, Point)) return;
                if (!FurniturePoint(Moving, Point, true))
                    Point = FVector(FMath::RoundToDouble(Point.X), FMath::RoundToDouble(Point.Y), 0);
            }
            MoveSelection(Point, Mouse);
        }
    }
}

void AB09Walker::PrimaryPressed()
{
    auto* PC = Cast<APlayerController>(GetController());
    float X = 0, Y = 0;
    FVector Origin, Direction;
    if (!World || !PC || !PC->GetMousePosition(X, Y)) return;
    FHitResult Hit;
    FCollisionQueryParams Query; Query.bTraceComplex = true; Query.AddIgnoredActor(this);
    if (View == EHomeView::Walk)
    {
        if (WalkPersonId.IsEmpty() || bSeated || !CursorRay(Origin, Direction)) return;
        if (GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Direction * 5000, ECC_Visibility, Query) && Hit.ImpactNormal.Z > .7) WalkTo(Hit.ImpactPoint);
        else Notice = TEXT("點地板就能走過去。");
        return;
    }
    if (IsPlacing())
    {
        FVector Point;
        if (CursorOnPlane(0, Point)) ConfirmPlacementAt(Point, true);
        return;
    }
    const bool bExtend = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
    auto& Doc = World->Document;
    if (!bExtend && Doc.ExtraSelection.IsEmpty() && BeginResize(FVector2D(X, Y))) return;
    if (!CursorRay(Origin, Direction)) return;
    const FString HitId = PickAt(Origin, Direction);
    if (bExtend) { ToggleSelection(HitId); return; }
    if (Doc.ExtraSelection.Remove(HitId))
    {
        Doc.ExtraSelection.Add(Doc.SelectedId);
        Doc.SelectedId = HitId;
    }
    else if (HitId != SelectedId() || Doc.ExtraSelection.IsEmpty()) Select(HitId);
    const auto Item = SelectedItem();
    FVector Point;
    if (!Item || World->Document.IsLocked(Item)) return;
    DragStarts.Reset();
    for (const FString& Id : SelectionIds())
    {
        const auto Member = Doc.Find(Id);
        if (!Member || Doc.IsLocked(Member) || (HomeHanging::IsRail(Member) && Doc.HasHangers(Id,true)))
        {
            Notice = TEXT("選取項目或掛載衣物已鎖定，請先解鎖。");
            return;
        }
        DragStarts.Add(Id,AHomeDesignItem::PositionOf(Member));
    }
    HookDragOffset = FVector2D::ZeroVector;
    if (const auto Rail = Doc.Find(FHomeformDocument::String(Item,TEXT("HangParent"))))
    {
        FVector2D Hook;
        if (PC->ProjectWorldLocationToScreen(HomeHanging::Contact(Rail,FHomeformDocument::Number(Item,TEXT("HangOffset"))),Hook))
            HookDragOffset = Hook-FVector2D(X,Y);
    }
    DragPlaneZ = AHomeDesignItem::PositionOf(Item).Z;
    if (!CursorOnPlane(DragPlaneZ, Point)) return;
    DragOffset = AHomeDesignItem::PositionOf(Item) - Point;
    PressMouse = FVector2D(X, Y);
    bDragging = true; bDragMoving = false;
    World->Document.BeginChange();
}
void AB09Walker::PrimaryReleased()
{
    if (bResizing) { EndResize(); return; }
    if (!bDragging || !World) return;
    bDragging = false;
    DragStarts.Reset();
    if (World->Document.CommitChange()) { Changed(); Notice = TEXT("已移動。Ctrl+Z 可復原。"); }
}
void AB09Walker::OrbitPressed()
{
    if (IsPlacing()) { CancelPlacement(); return; }
    bOrbit = true; bHadMouse = false;
}
void AB09Walker::OrbitReleased() { bOrbit = false; }
void AB09Walker::PanPressed() { bPan = bDesign; }
void AB09Walker::PanReleased() { bPan = false; }
void AB09Walker::ZoomIn()
{
    if (bFreeWalk) AdjustFreeHeight(5);
    else if (View == EHomeView::Plan) PlanSize = FMath::Max(200.f, PlanSize * .9f);
    else if (View == EHomeView::Orbit) OrbitDistance = FMath::Max(200.f, OrbitDistance * .9f);
}
void AB09Walker::ZoomOut()
{
    if (bFreeWalk) AdjustFreeHeight(-5);
    else if (View == EHomeView::Plan) PlanSize = FMath::Min(4000.f, PlanSize * 1.1f);
    else if (View == EHomeView::Orbit) OrbitDistance = FMath::Min(3000.f, OrbitDistance * 1.1f);
}
void AB09Walker::RotateLeft() { RotateSelected(-15); }
void AB09Walker::RotateRight() { RotateSelected(15); }
void AB09Walker::Cancel()
{
    if (bPhoto) { TogglePhoto(); return; }
    if (bDragging) PrimaryReleased();
    if (IsPlacing()) CancelPlacement();
    else if (bPendingPack) CancelPendingPack();
    else if (bAiMenu) bAiMenu = false;
    else if (View == EHomeView::Walk && (bFreeWalk || !WalkPersonId.IsEmpty())) SetView(LastDesignView);
    else ClearSelection();
}

void AB09Walker::RotateSelected(float Degrees)
{
    if (IsPlacing())
    {
        Pending->SetNumberField(TEXT("Rotation"), FMath::UnwindRadians(FHomeformDocument::Number(Pending, TEXT("Rotation")) + FMath::DegreesToRadians(Degrees)));
        if (Pending->HasField(TEXT("HangParent")))
        {
            Pending->SetNumberField(TEXT("HangRotation"), FHomeformDocument::Number(Pending,TEXT("HangRotation")) + FMath::DegreesToRadians(Degrees));
            HomeHanging::Apply(Pending,World->Document.Find(FHomeformDocument::String(Pending,TEXT("HangParent"))));
        }
        if (Preview) Preview->ApplyTransform();
        return;
    }
    const auto Item = SelectedItem();
    if (!bDesign || !Item) return;
    const double Rotation = FMath::UnwindRadians(FHomeformDocument::Number(Item, TEXT("Rotation")) + FMath::DegreesToRadians(Degrees));
    if (bDragging) PrimaryReleased();
    auto& Doc = World->Document;
    if (!Doc.ExtraSelection.IsEmpty())
    {
        const double Delta = FMath::UnwindRadians(FMath::DegreesToRadians(double(Degrees)));
        if (FMath::IsNearlyZero(Delta)) return;
        if (Doc.RotateGroup(SelectionIds(), Delta)) { Changed(); Notice = TEXT("已整組旋轉。"); }
        else Notice = Doc.Status;
        return;
    }
    if (Doc.SetNumber(SelectedId(), TEXT("Rotation"), Rotation)) Changed(); else Notice = Doc.Status;
}
void AB09Walker::DeleteSelected()
{
    if (IsPlacing()) { CancelPlacement(); return; }
    if (!bDesign || !SelectedItem()) return;
    if (bDragging) PrimaryReleased();
    auto& Doc = World->Document;
    const auto Ids = SelectionIds();
    bool bRemoveChildren = false;
    if (Doc.HasUnselectedHangers(Ids))
    {
        const auto Choice = FMessageDialog::Open(EAppMsgType::YesNoCancel,
            FText::FromString(TEXT("是否一併刪除衣桿上未選取的衣物？選「否」只刪除已選物件，其他衣物留在原位。")));
        if (Choice != EAppReturnType::Yes && Choice != EAppReturnType::No) return;
        bRemoveChildren = Choice == EAppReturnType::Yes;
    }
    if (Doc.RemoveGroup(Ids,bRemoveChildren)) { Changed(); Notice = TEXT("已刪除，Ctrl+Z 可復原。"); }
    else Notice = Doc.Status;
}
void AB09Walker::DuplicateSelected()
{
    if (!bDesign || !SelectedItem()) return;
    if (bDragging) PrimaryReleased();
    if (!World->Document.DuplicateGroup(SelectionIds())) { Notice = World->Document.Status; return; }
    Changed();
    Notice = TEXT("已複製，拖曳可移動副本。");
}
void AB09Walker::UndoEdit()
{
    if (IsPlacing()) { CancelPlacement(); return; }
    if (!bDesign || !World) return;
    bDragging = false;
    if (World->Document.Undo()) { Changed(); ApplyLighting(); Notice = World->Document.Status; } else Notice = TEXT("沒有可復原的步驟。");
}
void AB09Walker::RedoEdit()
{
    if (!bDesign || !World) return;
    if (World->Document.Redo()) { Changed(); ApplyLighting(); Notice = World->Document.Status; } else Notice = TEXT("沒有可重做的步驟。");
}
void AB09Walker::SaveProject()
{
    if ((!bDesign && !bPhoto) || !World || !World->Document.Root) return;
    // Ctrl+Shift+S always asks for a name.
    const auto* PC = Cast<APlayerController>(Controller);
    if (PC && (PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift))) SaveProjectAs(); else SaveProjectNow();
}
void AB09Walker::OpenKey() { RequestProject(TEXT("open")); }
void AB09Walker::ToggleItemLock()
{
    const auto Item = SelectedItem();
    if (!bDesign || !Item) return;
    const bool bLock = !FHomeformDocument::Boolean(Item, TEXT("Locked"));
    World->Document.SetItemLocked(SelectedId(), bLock);
    Notice = bLock ? TEXT("已鎖定此物件。") : TEXT("已解除此物件的鎖定。");
}
void AB09Walker::ToggleStructureLock()
{
    if (!bDesign || !World || !World->Document.Root) return;
    World->Document.SetStructuresLocked(!World->Document.StructuresLocked());
    Notice = World->Document.Status;
}
void AB09Walker::ToggleSelectedLight()
{
    if (SelectedHasLight()) ToggleLight(SelectedId());
}
bool AB09Walker::CanOpen(const TSharedPtr<FJsonObject>& Item) const
{ return World && Item && FHomeformDocument::String(Item, TEXT("Kind")) == TEXT("model") && World->OpenShape(Item); }
TArray<FString> AB09Walker::OpenDirections(const TSharedPtr<FJsonObject>& Item) const
{
    TArray<FString> Directions;
    if (CanOpen(Item))
        for (const auto* Shape : World->OpenShapes(World->ResolveModel(Item))) Directions.Add(FHomeformDocument::String(Shape->Properties, TEXT("open_direction")));
    if (Directions.Num() < 2) Directions.Reset();
    return Directions;
}
FString AB09Walker::OpenLabel(const TSharedPtr<FJsonObject>& Item, const FString& Direction) const
{
    const bool bOpen = FHomeformDocument::Boolean(Item, TEXT("Open"));
    const auto* Shape = !CanOpen(Item) ? nullptr : bOpen || Direction.IsEmpty() ? World->OpenShape(Item) : World->OpenShape(World->ResolveModel(Item), Direction);
    if (!Shape) return FString();
    return bOpen ? FHomeformDocument::String(Shape->Properties, TEXT("close_label"), TEXT("關上"))
        : FHomeformDocument::String(Shape->Properties, TEXT("open_label"), TEXT("打開"));
}
bool AB09Walker::ToggleOpen(const FString& Id, const FString& Direction)
{
    const auto Item = World ? World->Document.Find(Id) : nullptr;
    if (!CanOpen(Item)) return false;
    const FString Done = OpenLabel(Item, Direction);
    const bool bOpen = !FHomeformDocument::Boolean(Item, TEXT("Open"));
    if (!World->Document.SetOpen(Id, bOpen, Direction.IsEmpty() ? FHomeformDocument::String(Item, TEXT("OpenDirection")) : Direction)) { Notice = World->Document.Status; return false; }
    Changed();
    Notice = TEXT("已") + Done + TEXT("。");
    return true;
}
bool AB09Walker::OpenTowards(const FString& Id, const FString& Direction)
{
    const auto Item = World ? World->Document.Find(Id) : nullptr;
    if (!OpenDirections(Item).Contains(Direction)) return false;
    const FString Label = FHomeformDocument::String(World->OpenShape(World->ResolveModel(Item), Direction)->Properties, TEXT("open_label"), TEXT("打開"));
    if (!World->Document.SetOpen(Id, true, Direction)) { Notice = World->Document.Status; return false; }
    Changed();
    Notice = TEXT("已") + Label + TEXT("。");
    return true;
}
// F: in a walk, use what is being looked at; while arranging, the selected piece, or else its light.
void AB09Walker::UseKey()
{
    if (!World) return;
    if (!bDesign) { if (OpenTarget.IsValid() && OpenTarget->Data) ToggleOpen(OpenTarget->Id(), OpenAim); return; }
    if (CanOpen(SelectedItem())) ToggleOpen(SelectedId()); else ToggleSelectedLight();
}
bool AB09Walker::LightsOnly() const { return World && World->LightsOnly(); }
float AB09Walker::WalkFillIntensity() const { return WalkFill ? WalkFill->Intensity : 0.f; }
void AB09Walker::SelectPanorama(const FString& Id)
{
    if (!World) return;
    World->Document.SetRootString(TEXT("Panorama"), Id);
    if (!Id.IsEmpty()) bDay = true;
    World->ApplyPanorama(true);
    ApplyLighting();
    if (!Id.IsEmpty() && LightsOnly()) Notice = TEXT("僅燈光模式會隱藏窗景。按 B 恢復一般照明。");
}

void AB09Walker::ToggleLightsOnly()
{
    if (!World || !World->Document.Root) return;
    const bool bOnly = !World->LightsOnly();
    if (World->Document.SetRootBoolean(TEXT("LightsOnly"), bOnly))
        Notice = bOnly ? TEXT("僅燈光照明：只有開著的燈具會照亮房間。") : TEXT("一般照明：加入環境補光，方便佈置。");
    ApplyLighting();
}
void AB09Walker::ToggleMasterLights()
{
    if (!World || !World->Document.Root) return;
    const bool bOn = !World->MasterLights();
    TArray<TSharedPtr<FJsonObject>> Lamps;
    LightItems(Lamps);
    auto& Document = World->Document;
    Document.BeginChange();
    Document.Root->SetBoolField(TEXT("RoomLightsEnabled"), bOn);
    for (const auto& Lamp : Lamps)
    {
        Lamp->SetBoolField(TEXT("LightEnabled"), bOn);
        Lamp->RemoveField(TEXT("ManualLightOn"));
    }
    if (!Document.CommitChange()) return;
    World->ApplyLights();
    ApplyLighting();
    Notice = bOn ? TEXT("已開啟所有燈具。") : TEXT("已關閉燈具與漫遊補光，3D 編輯補光與日光維持原設定。");
}

void AB09Walker::SetHighQuality(bool bHigh, bool bRemember)
{
    bHighQuality = bGI = bHigh;
    if (World) World->SetUplightBounce(!bHigh);
    if (auto* PC = Cast<APlayerController>(GetController()))
    {
        PC->ConsoleCommand(bHigh ? TEXT("r.DynamicGlobalIlluminationMethod 1") : TEXT("r.DynamicGlobalIlluminationMethod 0"), false);
        // Without Lumen, reflections fall back to the screen-space method.
        PC->ConsoleCommand(bHigh ? TEXT("r.ReflectionMethod 1") : TEXT("r.ReflectionMethod 2"), false);
    }
    if (View == EHomeView::Orbit) ApplyLighting();
    if (!bRemember) return;
    GConfig->SetBool(TEXT("Homeform"), TEXT("HighQuality"), bHigh, GGameUserSettingsIni);
    GConfig->Flush(false, GGameUserSettingsIni);
    Notice = bHigh ? TEXT("畫質：高畫質（完整計算反射光與反射）。") : TEXT("畫質：標準（關閉反射光計算，較省效能）。");
}

// ---- Placement ----

void AB09Walker::BeginPlacement(const TSharedPtr<FJsonObject>& Item)
{
    if (!World || !World->Document.Root || !Item) return;
    CancelPlacement();
    if (!bDesign) SetView(LastDesignView);
    if (!bDesign) return;
    Select(TEXT(""));
    Pending = Item;
    Preview = GetWorld()->SpawnActor<AHomeDesignItem>();
    Preview->bPreview = true;
    World->BuildVisual(Preview, Pending);
    Preview->SetGlow(WorkspaceGlow());
    UpdatePlacement(Focus);
}

void AB09Walker::PlaceModel(const FString& ModelId)
{
    if (const auto* Entry = World ? World->FindModel(ModelId) : nullptr) BeginPlacement(World->NewModelItem(*Entry));
}
void AB09Walker::PlaceBuiltin(const FString& Kind, const FString& Name) { if (World) BeginPlacement(World->NewBuiltinItem(Kind, Name)); }

bool AB09Walker::RestsOnFurniture(const TSharedPtr<FJsonObject>& Item) const
{
    using D = FHomeformDocument;
    if (!Item || D::String(Item, TEXT("Kind")) != TEXT("model")) return false;
    const auto Props = D::Child(Item, TEXT("Properties"));
    if (Props && Props->HasField(TEXT("rests_on_surfaces")))
        return D::Boolean(Props, TEXT("rests_on_surfaces"));
    // Existing projects hold a copy of the old pack properties.
    if (const auto* Entry = World->FindModel(D::String(Item, TEXT("ModelId"))))
        if (D::Boolean(Entry->Properties, TEXT("rests_on_surfaces"))) return true;
    const FString Name = D::String(Item, TEXT("Name"));
    return Name.Contains(TEXT("絨毛娃娃")) || Name.Contains(TEXT("托盤")) ||
           Name.Contains(TEXT("花器")) || Name.Contains(TEXT("陶罐"));
}

bool AB09Walker::FurniturePoint(const TSharedPtr<FJsonObject>& Item, FVector& Point, bool bFromCursor) const
{
    using D = FHomeformDocument;
    const double Ceiling = World->RoomHeight() * 100;
    FVector Origin(Point.X, Point.Y, Ceiling - 1), Direction = FVector::DownVector;
    // Use the actual sight line so an open shelf can be targeted below its top.
    if (bFromCursor && View != EHomeView::Plan && !CursorRay(Origin, Direction)) return false;
    FCollisionQueryParams Query;
    Query.bTraceComplex = true;
    Query.AddIgnoredActor(this);
    if (Preview) Query.AddIgnoredActor(Preview.Get());
    if (Item != Pending)
        if (auto* Self = World->FindActor(D::String(Item, TEXT("Id")))) Query.AddIgnoredActor(Self);
    for (int32 Pass = 0; Pass < 12; ++Pass)
    {
        FHitResult Hit;
        if (!GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Direction * 100000, ECC_Visibility, Query)) return false;
        const auto Under = World->Document.Find(World->IdOf(Hit.GetActor()));
        FString Type = D::String(Under, TEXT("Kind"));
        if (Type == TEXT("model")) Type = D::String(D::Child(Under, TEXT("Properties")), TEXT("type"));
        if (Type == TEXT("beam") || Type == TEXT("ceiling") || Type == TEXT("roof"))
        {
            if (!Hit.GetActor()) return false;
            Query.AddIgnoredActor(Hit.GetActor());
            continue;
        }
        if (Hit.ImpactNormal.Z < .85 || Hit.ImpactPoint.Z + D::Number(Item, TEXT("Height")) * 100 > Ceiling + .1) return false;
        for (const TCHAR* Surface : { TEXT("table"), TEXT("cabinet"), TEXT("tvstand"), TEXT("storage"), TEXT("shelf"), TEXT("sink"), TEXT("cooktop") })
            if (Type == Surface) { Point = Hit.ImpactPoint; return true; }
        return false;
    }
    return false;
}

bool AB09Walker::UpdatePlacement(const FVector& Location, bool bFromCursor)
{
    if (!IsPlacing()) return false;
    using D = FHomeformDocument;
    const FString Kind = D::String(Pending, TEXT("Kind"));
    const FVector2D Point(FMath::RoundToDouble(Location.X), FMath::RoundToDouble(Location.Y));
    Pending->SetNumberField(TEXT("X"), Point.X / 100); Pending->SetNumberField(TEXT("Z"), Point.Y / 100);
    bPlacementValid = true;
    // Structure, ceilings and ceiling lights keep the height they are created at.
    if (Kind == TEXT("model"))
    {
        const TSharedPtr<FJsonObject>* Found = nullptr;
        const TSharedPtr<FJsonObject> Properties = Pending->TryGetObjectField(TEXT("Properties"), Found) ? *Found : nullptr;
        const double Height = D::Number(Pending, TEXT("Height"), 1), Ceiling = World->RoomHeight();
        double Y = FMath::Clamp(D::Number(Properties, TEXT("default_elevation_m")), 0., FMath::Max(0., Ceiling - Height));
        if (D::String(Properties, TEXT("type")) == TEXT("rug")) Y = .01;
        else if (Properties && Properties->HasTypedField<EJson::Object>(TEXT("hanging"))) Y = FMath::Max(0.0, Ceiling - Height);
        else if (Properties && Properties->HasTypedField<EJson::Number>(TEXT("ceiling_offset_m"))) Y = FMath::Max(0.0, Ceiling - D::Number(Properties, TEXT("ceiling_offset_m")) - Height);
        else if (RestsOnFurniture(Pending))
        {
            FVector Support(Point.X, Point.Y, 0);
            if (FurniturePoint(Pending, Support, bFromCursor))
            {
                Pending->SetNumberField(TEXT("X"), Support.X / 100);
                Pending->SetNumberField(TEXT("Z"), Support.Y / 100);
                Y = Support.Z / 100;
            }
        }
        Pending->SetNumberField(TEXT("Y"), Y);
        if (HomeHanging::CanHang(Pending))
        {
            const bool bWasHung = Pending->HasField(TEXT("HangParent"));
            const auto* PC = Cast<APlayerController>(GetController());
            float X=0, Z=0;
            if (!bFromCursor || !PC || !PC->GetMousePosition(X,Z) || !SnapHanger(Pending,FVector2D(X,Z)))
            {
                HomeHanging::Detach(Pending);
                if (bWasHung) Pending->SetNumberField(TEXT("Rotation"),0);
            }
        }
    }
    else if (Kind == TEXT("person"))
    {
        double Floor = 0;
        bPlacementValid = CanStandAt(Point, 0, &Floor);
        Pending->SetNumberField(TEXT("Y"), bPlacementValid ? Floor / 100 : 0);
    }
    if (Preview) { Preview->Data = Pending; Preview->ApplyTransform(); }
    return bPlacementValid;
}

bool AB09Walker::ConfirmPlacementAt(const FVector& Location, bool bFromCursor)
{
    if (!IsPlacing()) return false;
    if (!UpdatePlacement(Location, bFromCursor)) { Notice = TEXT("人物需要放在沒有被擋住的地板上。"); return false; }
    const FString Name = FHomeformDocument::String(Pending, TEXT("Name"));
    // New lamps start lit without restoring power to other fixtures.
    const FString Kind = FHomeformDocument::String(Pending, TEXT("Kind"));
    if (!World->MasterLights() && (Kind == TEXT("light") || Kind == TEXT("lightstrip") || FHomeformDocument::Boolean(Pending, TEXT("EmitsLight"))))
        Pending->SetBoolField(TEXT("ManualLightOn"), true);
    const FString Id = World->AddItem(Pending);
    CancelPlacement();
    if (Id.IsEmpty()) { Notice = World->Document.Status; return false; }
    Select(Id);
    Notice = TEXT("已放置：") + Name + TEXT("。拖曳可移動，Q／E 旋轉。");
    return true;
}

void AB09Walker::CancelPlacement()
{
    if (Preview) Preview->Destroy();
    Preview = nullptr;
    Pending.Reset();
}

// ---- Model packs ----

void AB09Walker::InspectPack(const FString& Path)
{
    if (!World) return;
    FString Error;
    RemovalCandidate.Reset();
    bPendingPack = World->Packs.Install(Path, PendingPack, Error, true);
    PendingPackPath = Path;
    Notice = bPendingPack ? FString() : Error;
}
void AB09Walker::InstallPendingPack()
{
    if (!World || !bPendingPack) return;
    bPendingPack = false;
    FHomeformPack Pack; FString Error;
    if (!World->Packs.Install(PendingPackPath, Pack, Error)) { Notice = Error; return; }
    World->RefreshPacks();
    Changed();
    Notice = TEXT("已安裝 ") + Pack.Summary();
}
void AB09Walker::CancelPendingPack() { bPendingPack = false; }
void AB09Walker::RemovePack(const FString& Id)
{
    if (!World) return;
    if (RemovalCandidate != Id)
    {
        // The first press only asks; the same button then confirms.
        RemovalCandidate = Id;
        const int32 Used = World->CountUsing(Id);
        Notice = Used > 0 ? FString::Printf(TEXT("專案中有 %d 個物件使用這個套件；移除後，沒有內建模型的會顯示為灰色方塊。再按一次確定移除。"), Used)
                          : FString(TEXT("再按一次確定移除這個套件。之後可以重新安裝。"));
        return;
    }
    RemovalCandidate.Reset();
    FString Error;
    if (!World->Packs.Remove(Id, Error)) { Notice = Error; return; }
    CancelPlacement();
    World->RefreshPacks();
    Changed();
    Notice = TEXT("已移除套件。");
}
void AB09Walker::BrowsePack()
{
#if PLATFORM_WINDOWS
    TCHAR File[1024] = TEXT("");
    OPENFILENAMEW Dialog;
    FMemory::Memzero(Dialog);
    Dialog.lStructSize = sizeof(Dialog);
    if (GEngine && GEngine->GameViewport && GEngine->GameViewport->GetWindow().IsValid() && GEngine->GameViewport->GetWindow()->GetNativeWindow().IsValid())
        Dialog.hwndOwner = static_cast<HWND>(GEngine->GameViewport->GetWindow()->GetNativeWindow()->GetOSWindowHandle());
    Dialog.lpstrFilter = TEXT("Homeform 物件、材質或環境套件 (*.zip, catalog.json)\0*.zip;catalog.json\0所有檔案 (*.*)\0*.*\0");
    Dialog.lpstrFile = File;
    Dialog.nMaxFile = UE_ARRAY_COUNT(File);
    Dialog.lpstrTitle = TEXT("選擇物件、材質或環境套件");
    Dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (GetOpenFileNameW(&Dialog)) InspectPack(FString(File).Replace(TEXT("\\"), TEXT("/")));
#elif PLATFORM_MAC
    const FString Chosen = FHomeformUpdates::MacChooseFile(false, TEXT("選擇物件、材質或環境套件（ZIP 或 catalog.json）"), FString());
    if (!Chosen.IsEmpty()) InspectPack(Chosen);
#else
    Notice = TEXT("這個平台尚未提供檔案選擇視窗。");
#endif
}
