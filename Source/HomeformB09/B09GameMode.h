#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Character.h"
#include "GameFramework/HUD.h"
#include "HomeformPacks.h"
#include "HomeformMaker.h"
#include "HomeformUpdates.h"
#include "B09GameMode.generated.h"

class AHomeDesignItem;
class AHomeformWorld;
class ACameraActor;
class ADirectionalLight;
class UPointLightComponent;
class FJsonObject;
namespace RoomReview { class FAgent; class FRemote; }
class SWidget;

// Plan is the orthographic drawing seen from above, Orbit the perspective model,
// Walk the view from a person standing in the rooms.
enum class EHomeView : uint8 { Plan, Orbit, Walk };

// Pieces listed under the room they stand in.
struct FHomeRoomGroup
{
    FString Id, Name;
    TArray<TSharedPtr<FJsonObject>> Items;
};
// An arrow at the edge of the selected floor or wall; dragging it moves that edge only.
struct FHomeHandle
{
    FVector2D Screen, Edge, Along;
    int32 Axis = 0, Sign = 1;
};
// What is being resized: a piece (Id) or, with an empty Id, the plain room's floor. Axis 0 width, 1 depth, 2 height.
struct FHomeResize
{
    FString Id;
    FVector Centre = FVector::ZeroVector, Size = FVector::ZeroVector, Position = FVector::ZeroVector;
    double Yaw = 0, Start = 0;
    bool bWall = false;
    int32 Axis = 0, Sign = 1;
};

// The gap from the selected piece to the nearest wall on one side of the plan, in centimetres.
struct FHomeClearance
{
    int32 Side = 0;
    double Distance = 0;
    FVector2D Direction = FVector2D::ZeroVector;
    FVector From = FVector::ZeroVector, To = FVector::ZeroVector;
    FString Wall;
};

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
    // Opening and closing: a fridge door, a curtain. OpenTarget is what the walker is looking at.
    TWeakObjectPtr<AHomeDesignItem> OpenTarget;
    // Of something that opens to either side, the way that lies on the side being looked at, and whether it is seen from behind.
    FString OpenAim;
    bool bOpenFromBehind = false;
    bool CanOpen(const TSharedPtr<FJsonObject>& Item) const;
    // What using it would do now, e.g. 打開冰箱門 or 關上冰箱門.
    FString OpenLabel(const TSharedPtr<FJsonObject>& Item, const FString& Direction = FString()) const;
    // The directions it can open to; empty unless there is a choice.
    TArray<FString> OpenDirections(const TSharedPtr<FJsonObject>& Item) const;
    // Closes what is open; opens what is closed, the given way or else the way it was opened last.
    bool ToggleOpen(const FString& Id, const FString& Direction = FString());
    bool OpenTowards(const FString& Id, const FString& Direction);
    void UseKey();
    FString SelectedId() const;
    TArray<FString> SelectionIds() const;
    void ToggleSelection(const FString& Id);
    void UnhangSelected();
    TSharedPtr<FJsonObject> SelectedItem() const;
    FString StatusText() const;
    bool SelectedHasLight() const;
    double SelectedValue(const FString& Field) const;
    void SetSelectedValue(const FString& Field, double Value);
    // Fields are paths such as "Surface.Width" or "Room.FloorColor"; see HomeformEdit.cpp.
    FString SelectedText(const FString& Field) const;
    void SetSelectedText(const FString& Field, const FString& Value);
    bool SelectedFlag(const FString& Field, bool bDefault = false) const;
    void SetSelectedFlag(const FString& Field, bool bValue);
    TSharedPtr<FJsonObject> SelectedProperties() const;
    // Online updates from the project's GitHub releases.
    TArray<FHomeUpdate> Updates;
    bool bUpdatesOpen = false, bUpdateBusy = false;
    FString UpdateStatus;
    float UpdateProgress = -1;
    int32 UpdateSerial = 0;
    void OpenUpdates();
    void CloseUpdates();
    void CheckUpdates();
    void InstallUpdate(int32 Index);
    void CancelUpdate();
    void FailUpdate(const FString& Why);
    void ApplyUpdate(const FHomeUpdate& Update, const FString& File);
    // A person in the plan sits on the nearest seat within reach (or the named one) and stands up again in front of it.
    bool SitPerson(const FString& PersonId, const FString& OnSeat = FString());
    bool StandPerson(const FString& PersonId);
    bool SelectedSeated() const;
    void ToggleSelectedSeat();
    FString SurfaceLabel(const FString& Owner) const;
    void CycleSurface(const FString& Owner);
    void ChooseSurface(const FString& Holder, const FString& Key);
    // Paint: the colour, and no patterned finish over it. False for a colour that is not #RRGGBB.
    bool ChoosePaint(const FString& Field, const FString& Hex);
    void CycleFurnitureType();
    static FString FurnitureTypeName(const FString& Type);
    void Clearances(TArray<FHomeClearance>& Out) const;
    void ObjectGroups(TArray<FHomeRoomGroup>& Out) const;
    void SelectAndFocus(const FString& Id);
    void LightItems(TArray<TSharedPtr<FJsonObject>>& Out) const;
    void ToggleLight(const FString& Id);
    bool LightMarker(FVector2D& Screen, FString& Text) const;
    void ResizeHandles(TArray<FHomeHandle>& Out) const;
    bool BeginResize(const FVector2D& Mouse);
    void EndResize();
    bool bResizing = false;
    void Select(const FString& Id);
    void ToggleDesign();

    // Views. bDesign is true in the plan and the 3D model, false while walking.
    EHomeView View = EHomeView::Walk;
    void SetView(EHomeView NewView);
    void ShowPlan() { SetView(EHomeView::Plan); }
    void ShowOrbit() { SetView(EHomeView::Orbit); }
    void TogglePlan() { SetView(View == EHomeView::Plan ? EHomeView::Orbit : EHomeView::Plan); }
    void ToggleWalk();
    void ToggleDay();
    void SelectPanorama(const FString& Id);
    bool bFreeWalk = false;
    double FreeHeight = 160;
    void AdjustFreeHeight(double Delta);
    void ResetFreeWalk();
    bool bPhoto = false, bHidePhotoUI = false, bLevelPhoto = false;
    int32 Lens = 0, Exposure = 0, WhiteK = 0, FocusCm = 0, PhotoSize = 0, PhotoSlot = 1;
    bool bPhotoLED = false;
    int32 PriorShadowProjection = 1;
    void RestorePhotoEmitters();
    void TogglePhotoLED();
    void TogglePhoto();
    void TogglePhotoUI();
    void ShootPhoto();
    void PhotoBookmark(bool bSave);
    bool HasPhotoBookmark() const;
    FString PhotoSetting(int32 Index) const;
    void ChangePhotoSetting(int32 Index, int32 Direction);
    void OpenPhotos();
private:
    void ApplyPhoto();
    void TickPhoto();
    bool bPriorQuality = true;
    FString PendingPhoto, PriorFilename;
    double PhotoDeadline = 0;
    int32 Warmup = 0;
    bool bHaveFreeView = false;
    FVector FreePosition = FVector::ZeroVector;
    FRotator FreeRotation = FRotator::ZeroRotator;
public:
    void ResetRoomView();
    bool LegacyHud() const { return bSmoke; }

    // Placement: the new piece follows the pointer until a left click sets it down.
    void PlaceModel(const FString& ModelId);
    void PlaceBuiltin(const FString& Kind, const FString& Name);
    bool IsPlacing() const { return Pending.IsValid(); }
    bool ConfirmPlacementAt(const FVector& Location, bool bFromCursor = false);
    void CancelPlacement();

    // Walking as a person placed in the plan.
    double WalkScale() const;
    FVector SeatedEyes(const AHomeDesignItem* Seat) const;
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
    // Projects. Action is new:empty, new:b9, new:b03f07, open, quit or a file to load;
    // with unsaved work it waits in PendingProject until the user answers.
    FString PendingProject;
    bool bCloudBusy = false, bCloudMenu = false;
    int32 CloudRevision = 0;
    TArray<TPair<FString,FString>> CloudRows;
    FString CloudCursor, CloudMessage;
    bool IsOffline() const;
    void AccountAction();
    void ListCloud(bool bMore = false);
    void OpenCloud(FString Id);
    // The design assistant: what was said (the user's lines are true), and the room last proposed, as the server sent it.
    struct FAiLine { bool User; FString Text; TArray<FString> Images; TArray<TSharedPtr<class FJsonValue>> Needs{}; };
    TArray<FAiLine> AiLines;
    FString AiOwner, AiFolder, AiChat, AiTitle, AiDraft;
    TArray<FString> AiAttachments;
    TArray<TPair<FString,FString>> AiThreads;
    bool SaveChat();
    void SelectChat(FString Id);
    void DeleteChat();
    void ResetChats();
    void AddAiImage(const TArray64<uint8>& Bytes);
    void AttachFiles(const TArray<FString>& Names);
    void PickImages();
    bool PasteImages();
    FString AiRoom, AiStatus, AiQuota;
    // Development builds can ask the provider directly, with the key on this computer; see HomeformAiLocal.cpp.
    bool AiLocal() const;
    static FString LocalRoomBody(const FString& Prompt, const FString& Previous, const TArray<FString>& Images);
    static int32 LocalRoomReply(int32 Http, const FString& Body, FString& Out, double& Cost);
    void AskLocalRoom(const FString& Body, TFunction<void(int32, FString)> Reply);
    static FString LocalRequest(const FString& Instructions, const FString& Schema, const FString& Name, const FString& Text,
        const TArray<FString>& Images, const FString& Thought, const FString& Detail, int32 MostOutput);
    bool bApplyingActions = false;
    FString AiSceneStamp() const;
    FString DescribeActions(const TSharedPtr<FJsonObject>& Plan) const;
    FString ApplyActions(const TSharedPtr<FJsonObject>& Plan, bool bTrial=false);
    FString DesignBrief() const;
    static FString FurnishBody(const FString& Prompt, const FString& Brief, const FString& Previous, const TArray<FString>& Images);
    static bool IsFurnish(const FString& Spec);
    FString DescribeFurnish(const FString& Spec) const;
    FString ApplyFurnish(const FString& Spec);
    double AiLocalSpent = 0;
    // Unread: an answer arrived while the conversation was closed.
    bool bAiMenu = false, bAiBusy = false, bAiUnread = false;
    // Photo mode puts the conversation away without closing it.
    bool AiShown() const { return bAiMenu && !bPhoto; }
    void ToggleAi();
    int32 AiRevision = 0;
    void OpenAi();
    void AskAi(const FString& Prompt);
    void BuildAiRoom();
    int32 DesignSerial = 0;
    bool bAgentRunning = false;
    // What one design may spend, and where it stops to ask. Kept between sessions.
    double AiBudgetUsd = .50;
    bool bAiConfirmBrief = false, bAiConfirmZones = false;
    // Set while a running design waits for the user: "brief" or "zone".
    FString AiPause;
    void ContinueDesignAgent(const FString& Note);
    bool DesignWaitsHere() const;
    void LoadAgentOptions();
    void SaveAgentOptions() const;
    TFunction<void()> CancelAgentRequest;
    // The design in progress. Held here so it lives while it waits for the user, released when it ends or is stopped.
    TSharedPtr<RoomReview::FAgent> DesignAgent;
    void StopDesignAgent(bool bKeep=false);
    // The same design run by the server, which a released build uses; see HomeformDesignClient.cpp.
    TSharedPtr<RoomReview::FRemote> RemoteDesign;
    bool AiDesigns() const;
    // Any request to the assistant's routes. bBusy holds the conversation until the answer is in.
    void AiSend(FString Verb, FString Route, TArray<uint8> Body, FString Type, float Seconds, TFunction<void(int32, FString)> Reply, bool bRetry = false, bool bBusy = false);
    void StartRemoteDesign(const FString& Prompt,const FString& Previous,const TArray<FString>& Photos,TFunction<void()> Single);
    void StopRemoteDesign(bool bKeep);
    bool RemoteWaitsHere() const;
    void ContinueRemoteDesign(const FString& Note);
    void SaveAgentCopy();
    void StartDesignAgent(const FString& Prompt,const FString& Previous,const TArray<FString>& Photos);
    void IndexFurniture();
    TArray<FString> RenderProposal(const TSharedPtr<FJsonObject>& Plan, FString& Report,TSharedPtr<FJsonObject>* Result=nullptr);
    void AcceptDesign(const FString& Stamp, int32 Code, FString Data, bool bReview);
    // The other half of the assistant's window builds furniture from photos and sizes.
    FHomeformMaker Maker;
    bool bAiMake = false;
    FString MakeStatus;
    void ShowMake(bool bShow);
    bool MakeFurniture(const FString& Feedback);
    void PlaceMade();
    void DeleteMade();
    void RemoveMakePhoto(const FString& File);
    void TickMake();
    void RequestProject(const FString& Action);
    void ConfirmProject(bool bSave);
    void CancelProject() { PendingProject.Reset(); }
    bool SaveProjectAs(bool bUpload = true);
    double RoomValue(const FString& Field) const;
    void SetRoomValue(const FString& Field, double Centimetres);
    void SetProjectName(const FString& Name);
    void AddRoomOpening(const FString& Wall, bool bWindow);
    void RemoveRoomOpening(int32 Index);
    bool ScreenOf(const FVector& Point, FVector2D& Out) const;
    void PlanLabels(TArray<TPair<FVector2D, FString>>& Out) const;
    void ToggleItemLock();
    void ToggleStructureLock();
    void ToggleSelectedLight();
    void ToggleMasterLights();
    // Lights only: nothing but the placed lamps lights the walk. Otherwise a soft fill keeps rooms readable.
    bool LightsOnly() const;
    void ToggleLightsOnly();
    float WalkFillIntensity() const;
    bool Sit(AHomeDesignItem* Item);
    bool Stand();
private:
    void Forward(float Value);
    void Right(float Value);
    void Turn(float Value);
    void Look(float Value);
    void ToggleCove();
    void ToggleDirect();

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
    UPROPERTY() TObjectPtr<UPointLightComponent> WalkFill;
    TSharedPtr<SWidget> Panel;
    TSharedPtr<class FHomeformAuth> Auth;
    TSharedPtr<SWidget> LoginScreen;
    void StartWorkspace();
    void SetLoginVisible(bool bVisible);
    FString Notice;
    FVector Focus = FVector(-156, 300, 0);
    float OrbitYaw = -130, OrbitPitch = -33, OrbitDistance = 1400, PlanSize = 1300;
    float PanForward = 0, PanRight = 0;
    bool bOrbit = false, bPan = false, bDragging = false, bDragMoving = false, bHadMouse = false, bStarted = false;
    EHomeView LastDesignView = EHomeView::Plan;
    TSharedPtr<FJsonObject> Pending;
    UPROPERTY() TObjectPtr<AHomeDesignItem> Preview;
    bool bPlacementValid = false;
    TArray<FVector> WalkPath;
    float PathStall = 0;
    double PathRemaining = 0;
    void BeginPlacement(const TSharedPtr<FJsonObject>& Item);
    bool UpdatePlacement(const FVector& Location, bool bFromCursor = false);
    void LeaveWalk();
    TSharedPtr<FJsonObject> FieldOwner(const FString& Path, FString& Leaf) const;
    bool EditField(const FString& Path, TFunctionRef<void(FJsonObject&, const FString&)> Change);
    double ShadeHeight() const;
    FHomeResize Resizing;
    bool ResizeTarget(FHomeResize& Out) const;
    static FVector ResizeAxis(const FHomeResize& Target, int32 Axis);
    bool ResizeParameter(const FVector& Centre, const FVector& Axis, double& Out) const;
    void TickResize();
    FString PickAt(const FVector& Origin, const FVector& Direction) const;
    bool bQuitConfirmed = false;
    void RunProject(const FString& Action);
    void ProjectOpened();
    FString AfterCloud;
    void UploadCloud(bool bNew);
    void CloudDone(bool bSuccess, const FString& Message);
    using FCloudReply = TFunction<void(int32, FString, FString)>;
    void CloudRequest(FString Route, FString Body, FString Generation, FCloudReply Reply, bool bRetry = false);
    // GET without a body, POST with one. Reply gets the status (0 when nothing came back) and the body.
    void AiRequest(FString Route, FString Body, TFunction<void(int32, FString)> Reply, bool bRetry = false);
    bool SaveProjectNow(bool bUpload = true);
    void OpenKey();
    void Cancel();
    void PanPressed();
    void PanReleased();
    void SitKey();
    void TickStart();
    bool ScreenOnPlane(const FVector2D& Screen, double Z, FVector& Out) const;
    bool RestsOnFurniture(const TSharedPtr<FJsonObject>& Item) const;
    bool FurniturePoint(const TSharedPtr<FJsonObject>& Item, FVector& Point, bool bFromCursor) const;
    bool CursorRay(FVector& Origin, FVector& Direction) const;
    bool FloorUnder(const FVector2D& Point, double Near, double& OutZ) const;
    bool CanStandAt(const FVector2D& Point, double Near, double* OutZ = nullptr) const;
    void RequestUpdatePage(int32 Page);
    void ListUpdates();
    void DownloadUpdate(const FHomeUpdate& Update, const FString& Expected);
    TSharedPtr<class IHttpRequest, ESPMode::ThreadSafe> UpdateRequest;
    TArray<TSharedPtr<FJsonValue>> UpdatePages;
    // -HomeformPackagedSmoke: a short self-check for the packaged application.
    bool bPackagedSmoke = false;
    int32 PackagedStep = 0;
    float PackagedClock = 0;
    void TickPackagedSmoke(float DeltaSeconds);
    bool FindPath(const FVector& From, const FVector& To, TArray<FVector>& Out) const;
    float DesignExposureBias() const { return View == EHomeView::Plan ? -2.f : (bDay ? -7.f : -2.f); }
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
    TMap<FString, FVector> DragStarts;
    FVector2D HookDragOffset = FVector2D::ZeroVector;
    bool SnapHanger(const TSharedPtr<FJsonObject>& Item, const FVector2D& Screen);
    void MoveSelection(const FVector& Point, const FVector2D& Mouse);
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
    int32 SmokeBaked = 0, SmokeRuntime = 0;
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
