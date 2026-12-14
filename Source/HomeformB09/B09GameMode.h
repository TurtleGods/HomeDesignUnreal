#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Character.h"
#include "GameFramework/HUD.h"
#include "HomeformPacks.h"
#include "B09GameMode.generated.h"

class AHomeDesignItem;
class AHomeformWorld;
class ACameraActor;
class ADirectionalLight;
class FJsonObject;
class SWidget;

// Plan is the orthographic drawing seen from above, Orbit the perspective model,
// Walk the view from a person standing in the rooms.
enum class EHomeView : uint8 { Plan, Orbit, Walk };

UCLASS()
class HOMEFORMB09_API AB09Walker : public ACharacter
{
    GENERATED_BODY()
public:
    AB09Walker();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    bool bCove = true, bDirect = false, bDay = false, bGI = true;
    float Dimmer = 1.f, Kelvin = 3000.f;

    // Home design. Every edit goes through World->Document so locks and undo apply.
    UPROPERTY() TObjectPtr<AHomeformWorld> World;
    bool bDesign = false, bSeated = false;
    TWeakObjectPtr<AHomeDesignItem> SitTarget;
    FString SelectedId() const;
    TSharedPtr<FJsonObject> SelectedItem() const;
    FString StatusText() const;
    bool SelectedHasLight() const;
    double SelectedValue(const FString& Field) const;
    void SetSelectedValue(const FString& Field, double Value);
    void Select(const FString& Id);
    void ToggleDesign();

    // Views. bDesign is true in the plan and the 3D model, false while walking.
    EHomeView View = EHomeView::Walk;
    void SetView(EHomeView NewView);
    void ShowPlan() { SetView(EHomeView::Plan); }
    void ShowOrbit() { SetView(EHomeView::Orbit); }
    void TogglePlan() { SetView(View == EHomeView::Plan ? EHomeView::Orbit : EHomeView::Plan); }
    void ToggleWalk();
    void ResetRoomView();
    bool LegacyHud() const { return bSmoke; }

    // Placement: the new piece follows the pointer until a left click sets it down.
    void PlaceModel(const FString& ModelId);
    void PlaceBuiltin(const FString& Kind, const FString& Name);
    bool IsPlacing() const { return Pending.IsValid(); }
    bool ConfirmPlacementAt(const FVector& Location);
    void CancelPlacement();

    // Walking as a person placed in the plan.
    FString WalkPersonId;
    bool EnterWalk(const FString& PersonId);
    void SitOrStand();
    bool WalkTo(const FVector& Target);
    bool IsPathing() const { return !WalkPath.IsEmpty(); }

    // Model packs: a pack is checked and shown first, then installed on confirmation.
    bool bPendingPack = false;
    FHomeformPack PendingPack;
    FString PendingPackPath, RemovalCandidate;
    void BrowsePack();
    void InspectPack(const FString& Path);
    void InstallPendingPack();
    void CancelPendingPack();
    void RemovePack(const FString& Id);

    // Standard turns Lumen off for slower machines; High keeps bounced light and reflections.
    bool bHighQuality = true;
    void SetHighQuality(bool bHigh, bool bRemember = true);
    void RotateSelected(float Degrees);
    void DeleteSelected();
    void DuplicateSelected();
    void UndoEdit();
    void RedoEdit();
    void SaveProject();
    void ToggleItemLock();
    void ToggleStructureLock();
    void ToggleSelectedLight();
    void ToggleMasterLights();
    bool Sit(AHomeDesignItem* Item);
    bool Stand();
private:
    void Forward(float Value);
    void Right(float Value);
    void Turn(float Value);
    void Look(float Value);
    void ToggleCove();
    void ToggleDirect();
    void ToggleDay();
    void ToggleGI();
    void Brighter();
    void Darker();
    void Temperature();
    void ResetView();
    void ApplyLighting();
    bool bSmoke = false;
    bool bSmokeAdvance = false;
    int32 SmokeStep = 0;
    float SmokeElapsed = 0;
    bool bModelSmoke = false, bModelAdvance = false;
    int32 ModelStep = 0;
    float ModelElapsed = 0;
    UPROPERTY() TArray<TObjectPtr<AHomeDesignItem>> ModelFurniture;
    void StartModelSmoke();
    void TickModelSmoke(float DeltaSeconds);

    UPROPERTY() TObjectPtr<ACameraActor> DesignCamera;
    UPROPERTY() TObjectPtr<ADirectionalLight> DesignFill;
    TSharedPtr<SWidget> Panel;
    FString Notice;
    FVector Focus = FVector(-156, 300, 0);
    float OrbitYaw = -130, OrbitPitch = -33, OrbitDistance = 1400, PlanSize = 1300;
    float PanForward = 0, PanRight = 0;
    bool bOrbit = false, bPan = false, bDragging = false, bDragMoving = false, bHadMouse = false, bStarted = false;
    EHomeView LastDesignView = EHomeView::Plan;
    TSharedPtr<FJsonObject> Pending;
    UPROPERTY() TObjectPtr<AHomeDesignItem> Preview;
    bool bWalkAfterPlace = false, bPlacementValid = false;
    TArray<FVector> WalkPath;
    float PathStall = 0;
    double PathRemaining = 0;
    void BeginPlacement(const TSharedPtr<FJsonObject>& Item);
    bool UpdatePlacement(const FVector& Location);
    void LeaveWalk();
    void Cancel();
    void PanPressed();
    void PanReleased();
    void SitKey();
    void TickStart();
    bool ScreenOnPlane(const FVector2D& Screen, double Z, FVector& Out) const;
    bool CursorRay(FVector& Origin, FVector& Direction) const;
    bool FloorUnder(const FVector2D& Point, double Near, double& OutZ) const;
    bool CanStandAt(const FVector2D& Point, double Near, double* OutZ = nullptr) const;
    bool FindPath(const FVector& From, const FVector& To, TArray<FVector>& Out) const;
    float WorkspaceGlow() const;
    FVector2D LastMouse = FVector2D::ZeroVector, PressMouse = FVector2D::ZeroVector;
    FVector DragOffset = FVector::ZeroVector, StandFallback = FVector::ZeroVector;
    double DragPlaneZ = 0;
    void Changed();
    void UpdateDesignCamera();
    void TickDesign(float DeltaSeconds);
    void TickWalk();
    bool CursorOnPlane(double Z, FVector& Out) const;
    void PrimaryPressed();
    void PrimaryReleased();
    void OrbitPressed();
    void OrbitReleased();
    void ZoomIn();
    void ZoomOut();
    void RotateLeft();
    void RotateRight();
    void Interact();
    void ClearSelection();

    bool bDesignSmoke = false;
    int32 DesignStep = 0, DesignFailures = 0;
    float DesignElapsed = 0;
    FString SmokeSofa, SmokePerson;
    FVector SmokeGoal = FVector::ZeroVector;
    void Check(bool bCondition, const TCHAR* What);
    void TickDesignSmoke(float DeltaSeconds);
};

UCLASS()
class HOMEFORMB09_API AB09HUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};

UCLASS()
class HOMEFORMB09_API AB09GameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AB09GameMode();
};
