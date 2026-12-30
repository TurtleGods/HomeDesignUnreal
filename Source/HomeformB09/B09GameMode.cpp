#include "B09GameMode.h"
#include "HomeformAuth.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/LightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Light.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "HomeDesignItem.h"
#include "HomeformWorld.h"
#include "HomeformPanel.h"
#include "Camera/CameraActor.h"
#include "Components/DirectionalLightComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/DirectionalLight.h"
#include "Framework/Commands/InputChord.h"
#include "HAL/FileManager.h"

AB09Walker::AB09Walker()
{
    PrimaryActorTick.bCanEverTick = true;
    GetCapsuleComponent()->InitCapsuleSize(22.f, 88.f);
    GetCharacterMovement()->MaxWalkSpeed = 180.f;
    GetCharacterMovement()->MaxStepHeight = 20.f;
    auto* Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(GetCapsuleComponent());
    Camera->SetRelativeLocation(FVector(0, 0, 72));
    Camera->bUsePawnControlRotation = true;
    Camera->FieldOfView = 80.f;
    // Stands in for the daylight and ambient light of an editing session: it travels with
    // the eyes, casts no shadow and barely falls off, so every room is evenly readable.
    WalkFill = CreateDefaultSubobject<UPointLightComponent>(TEXT("WalkFill"));
    WalkFill->SetupAttachment(Camera);
    WalkFill->bUseInverseSquaredFalloff = false;
    WalkFill->LightFalloffExponent = .35f;
    WalkFill->AttenuationRadius = 3000.f;
    WalkFill->CastShadows = false;
    WalkFill->Intensity = 0.f;
    // The level is graded for warm lamps (4500 K reads as white), so the fill matches it.
    WalkFill->bUseTemperature = true;
    WalkFill->Temperature = 4500.f;
}

void AB09Walker::BeginPlay()
{
    Super::BeginPlay();
    FHomeformUpdates::AcknowledgeStartup();
    Auth = MakeShared<FHomeformAuth>();
    LoginScreen = Auth->Screen();
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformLoginSmoke")))
    {
        SetLoginVisible(true);
        Auth->ShowPrompt();
        return;
    }
#endif
    Auth->WorkOffline();
}

bool AB09Walker::IsOffline() const
{
    return Auth && Auth->bOffline;
}

void AB09Walker::AccountAction()
{
    if (!Auth || !Auth->Ready) return;
    if (!IsOffline()) { RequestProject(TEXT("logout")); return; }
    Auth->Ready = false;
    Auth->Start();
}

void AB09Walker::SetLoginVisible(bool bVisible)
{
    if (GEngine && GEngine->GameViewport && LoginScreen)
    {
        if (bVisible) GEngine->GameViewport->AddViewportWidgetContent(LoginScreen.ToSharedRef(), 1000);
        else GEngine->GameViewport->RemoveViewportWidgetContent(LoginScreen.ToSharedRef());
    }
    if (auto* PC = Cast<APlayerController>(Controller))
    {
        if (bVisible)
        {
            DisableInput(PC);
            PC->SetInputMode(FInputModeUIOnly());
            PC->bShowMouseCursor = true;
        }
        else
        {
            EnableInput(PC);
            PC->SetInputMode(FInputModeGameAndUI());
            // Signing in from an open design returns to its view as it was: the engine's own mode hides the pointer
            // while a button is held, and nothing could be dragged.
            if (World) SetView(View);
        }
    }
}

void AB09Walker::StartWorkspace()
{
    if (auto* PC = Cast<APlayerController>(GetController()))
    {
        PC->SetInputMode(FInputModeGameOnly());
        PC->bShowMouseCursor = false;
    }
    ApplyLighting();
    // Engine progress notes ("Preparing shaders") would otherwise print over the catalogue.
    GAreScreenMessagesEnabled = false;
    bSmoke = FParse::Param(FCommandLine::Get(), TEXT("B09Smoke"));
    if (bSmoke && Controller) Controller->SetControlRotation(FRotator(5, -125, 0));
    bModelSmoke = FParse::Param(FCommandLine::Get(), TEXT("HomeformModelSmoke"));
    bDesignSmoke = FParse::Param(FCommandLine::Get(), TEXT("HomeformDesignSmoke"));
    bPackagedSmoke = FParse::Param(FCommandLine::Get(), TEXT("HomeformPackagedSmoke"));
    World = GetWorld()->SpawnActor<AHomeformWorld>();
    if (bPackagedSmoke)
    {
        World->PackRootOverride = FHomeformUpdates::UserRoot() / TEXT(".homeform-check/model-packs");
        IFileManager::Get().DeleteDirectory(*World->PackRootOverride, false, true);
    }
    if (bDesignSmoke && FParse::Param(FCommandLine::Get(), TEXT("HomeformPlanLightSmoke")))
    {
        World->PackRootOverride = FPaths::ProjectSavedDir() / TEXT("Tests/PlanTint/model-packs");
    }
    else if (bDesignSmoke && FParse::Param(FCommandLine::Get(), TEXT("HomeformScenerySmoke")))
    {
        World->PackRootOverride = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Tests/ScenerySmoke/model-packs"));
    }
    else if (bDesignSmoke && !FParse::Param(FCommandLine::Get(), TEXT("HomeformCurtainSmoke")) && !FParse::Param(FCommandLine::Get(), TEXT("HomeformUplightSmoke"))
        && !FParse::Param(FCommandLine::Get(), TEXT("HomeformFurnishSmoke")) && !FParse::Param(FCommandLine::Get(), TEXT("HomeformViewSmoke"))
        && !FParse::Param(FCommandLine::Get(), TEXT("HomeformAgentLive")))
    {
        // The check installs and removes packs in a scratch folder, never in the user's own.
        World->PackRootOverride = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Tests/model-packs"));
        IFileManager::Get().DeleteDirectory(*World->PackRootOverride, false, true);
    }
    FString Error;
    // Automated runs always start from the shipped project, never from a user's save.
    const bool bWorldReady = World->Initialize(!bSmoke && !bModelSmoke && !bDesignSmoke && !bPackagedSmoke, Error);
    if (bWorldReady)
    {
        Notice = FHomeformUpdates::TakeLastResult();
        UE_LOG(LogTemp, Display, TEXT("HOMEFORM_WORLD_READY items=%d baked=%d/%d runtime=%d"), World->Document.Items().Num(), World->BakedBound(), World->BakedTotal(), World->RuntimeActors());
    }
    else
    {
        Notice = Error;
        UE_LOG(LogTemp, Error, TEXT("HOMEFORM_WORLD_FAILED %s"), *Error);
    }
    if (bDesignSmoke) World->SavePath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Tests/design-smoke.homeform.json"));
    if (GEngine && GEngine->GameViewport)
    {
        Panel = SNew(SHomeformPanel, this);
        GEngine->GameViewport->AddViewportWidgetContent(Panel.ToSharedRef(), 10);
        // Closing the window with unsaved work asks first.
        if (!bSmoke && !bModelSmoke && !bDesignSmoke)
            GEngine->GameViewport->OnWindowCloseRequested().BindWeakLambda(this, [this]()
            {
                if (bCloudBusy) { Notice = TEXT("雲端操作尚未完成，請稍後再關閉。"); return false; }
                if (bQuitConfirmed || !World || !World->Document.Root || !World->Document.IsDirty()) return true;
                PendingProject = TEXT("quit");
                return false;
            });
    }
    if (bModelSmoke) StartModelSmoke();
}

void AB09Walker::EndPlay(const EEndPlayReason::Type Reason)
{
    if (LoginScreen && GEngine && GEngine->GameViewport)
        GEngine->GameViewport->RemoveViewportWidgetContent(LoginScreen.ToSharedRef());
    LoginScreen.Reset();
    Maker.Stop();
    Auth.Reset();
    if (bPhoto) TogglePhoto();
    if (Panel.IsValid() && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Panel.ToSharedRef());
    Panel.Reset();
    Super::EndPlay(Reason);
}

void AB09Walker::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!Auth) return;
    Auth->Tick();
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformLoginSmoke")))
    {
        SmokeElapsed += DeltaSeconds;
        if (SmokeElapsed > 2 && !SmokeStep)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots/homeform-login.png"), true, false);
            ++SmokeStep;
        }
        if (SmokeElapsed > 4) FPlatformMisc::RequestExitWithStatus(false, World || Auth->Ready ? 1 : 0);
        return;
    }
#endif
    if (!Auth->Ready)
    {
        if (Panel && Panel->GetVisibility() != EVisibility::Collapsed)
        {
            Panel->SetVisibility(EVisibility::Collapsed);
            SetLoginVisible(true);
        }
        return;
    }
    if (!World || (Panel && Panel->GetVisibility() == EVisibility::Collapsed))
    {
        SetLoginVisible(false);
        if (!World) StartWorkspace();
        else Panel->SetVisibility(EVisibility::Visible);
    }
    TickStart();
    TickMake();
    if (!Auth->Warning.IsEmpty())
    {
        Notice = Auth->Warning;
        Auth->Warning.Reset();
    }
    if (bDesign) TickDesign(DeltaSeconds); else TickWalk();
    if (bPhoto || !PendingPhoto.IsEmpty()) TickPhoto();
    if (bDesignSmoke) TickDesignSmoke(DeltaSeconds);
    if (bPackagedSmoke) TickPackagedSmoke(DeltaSeconds);
    if (bModelSmoke) TickModelSmoke(DeltaSeconds);
    if (!bSmoke) return;
    if (bSmokeAdvance)
    {
        bSmokeAdvance = false;
        switch (SmokeStep)
        {
        case 1: ToggleGI(); break;
        case 2: ToggleGI(); ToggleCove(); break;
        case 3: ToggleDay(); break;
        case 4: ToggleDay(); ToggleCove(); Kelvin = 6500; ApplyLighting(); break;
        default: break;
        }
    }
    SmokeElapsed += DeltaSeconds;
    if (SmokeElapsed < (SmokeStep == 0 ? 30.f : 12.f)) return;
    SmokeElapsed = 0;
    const TCHAR* Names[] = { TEXT("01-cove-3000K"), TEXT("02-GI-disabled"), TEXT("03-all-off"), TEXT("04-daylight"), TEXT("05-cove-6500K") };
    if (SmokeStep < 5)
    {
        ensureAlwaysMsgf(GetActorLocation().Z > 80 && GetActorLocation().Z < 100, TEXT("B09 walker's collision must keep it standing on the CAD floor."));
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots") / (FString(Names[SmokeStep]) + TEXT(".png")), false, false);
        UE_LOG(LogTemp, Display, TEXT("B09_SMOKE_CAPTURE %s location=%s"), Names[SmokeStep], *GetActorLocation().ToString());
    }
    if (SmokeStep++ < 5)
    {
        bSmokeAdvance = true;
    }
    else
    {
        UE_LOG(LogTemp, Display, TEXT("B09_SMOKE_COMPLETE"));
        if (auto* PC = Cast<APlayerController>(Controller)) PC->ConsoleCommand(TEXT("quit"));
    }
}

void AB09Walker::StartModelSmoke()
{
    FHomeformCatalog Catalog;
    FString Error;
    if (!Catalog.Load(FPaths::ProjectContentDir() / TEXT("Homeform/Data/catalog.json"), Error))
    {
        UE_LOG(LogTemp, Error, TEXT("HOMEFORM_MODEL_SMOKE_FAILED: %s"), *Error);
        FPlatformMisc::RequestExitWithStatus(false, 1); return;
    }
    const TCHAR* Keys[] = { TEXT("homeform-sofa/soft-sofa-charcoal-230"), TEXT("homeform-lounge/corduroy-swivel-chair-orange-63"),
                            TEXT("homeform-lounge/round-table-oak-black-105"), TEXT("homeform-lounge/floor-lamp-blue-182") };
    const FVector Locations[] = { FVector(-160, 210, 0), FVector(-310, 330, 0), FVector(-160, 330, 0), FVector(-310, 210, 0) };
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const auto* Entry = Catalog.Find(Keys[Index]);
        if (!Entry) { UE_LOG(LogTemp, Error, TEXT("HOMEFORM_MODEL_SMOKE_FAILED: missing %s"), Keys[Index]); FPlatformMisc::RequestExitWithStatus(false, 1); return; }
        auto Data = MakeShared<FJsonObject>();
        Data->SetStringField(TEXT("Id"), FString::FromInt(Index));
        Data->SetStringField(TEXT("Kind"), TEXT("model"));
        Data->SetStringField(TEXT("ModelId"), Entry->Id);
        Data->SetStringField(TEXT("Name"), Entry->Name);
        Data->SetObjectField(TEXT("Properties"), FHomeformDocument::Clone(Entry->Properties));
        Data->SetNumberField(TEXT("Width"), Entry->Size.X / 100); Data->SetNumberField(TEXT("Depth"), Entry->Size.Y / 100); Data->SetNumberField(TEXT("Height"), Entry->Size.Z / 100);
        Data->SetNumberField(TEXT("X"), Locations[Index].X / 100); Data->SetNumberField(TEXT("Z"), Locations[Index].Y / 100);
        Data->SetNumberField(TEXT("Rotation"), Index == 1 ? PI / 2 : 0);
        auto* Item = GetWorld()->SpawnActor<AHomeDesignItem>();
        Item->BuildModel(Data, Entry);
        ModelFurniture.Add(Item);
        if (Item->bMissingModel) { UE_LOG(LogTemp, Error, TEXT("HOMEFORM_MODEL_SMOKE_FAILED: unresolved mesh")); FPlatformMisc::RequestExitWithStatus(false, 1); return; }
    }
    if (Controller) Controller->SetControlRotation(FRotator(-12, -110, 0));
    UE_LOG(LogTemp, Display, TEXT("HOMEFORM_MODEL_SMOKE_STARTED catalog=%d actors=%d"), Catalog.Entries.Num(), ModelFurniture.Num());
}

void AB09Walker::TickModelSmoke(float DeltaSeconds)
{
    if (ModelFurniture.Num() != 4) return;
    if (bModelAdvance)
    {
        bModelAdvance = false;
        if (ModelStep == 1)
        {
            auto* Chair = ModelFurniture[1].Get();
            Chair->Data->SetNumberField(TEXT("X"), -2.4);
            Chair->Data->SetNumberField(TEXT("Z"), 3.6);
            Chair->ApplyTransform();
            ensureAlwaysMsgf(Chair->GetActorLocation().Equals(FVector(-240, 360, 0), .01), TEXT("Moved furniture must match project coordinates"));
            FHitResult Collision;
            FCollisionQueryParams Query; Query.bTraceComplex = true; Query.AddIgnoredActor(this);
            const bool bHitChair = GetWorld()->LineTraceSingleByChannel(Collision, FVector(-240, 360, 200), FVector(-240, 360, -10), ECC_Visibility, Query);
            ensureAlwaysMsgf(bHitChair && Collision.GetActor() == Chair, TEXT("Furniture collision must follow its new position"));
            ModelFurniture[3]->ApplyLightState(false);
        }
        else if (ModelStep == 2)
        {
            auto* Sofa = ModelFurniture[0].Get();
            ensureAlwaysMsgf(Sofa->CanSit(), TEXT("Original sofa must retain its seat metadata"));
            const FVector Seat = Sofa->SeatPosition();
            GetCharacterMovement()->SetMovementMode(MOVE_None);
            GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            SetActorLocation(Seat + FVector(0, 0, 70 - 72));
            if (Controller) Controller->SetControlRotation(Sofa->Facing().Rotation());
        }
        else if (ModelStep == 3)
        {
            ResetView(); GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        }
    }
    ModelElapsed += DeltaSeconds;
    if (ModelElapsed < (ModelStep == 0 ? 20.f : 10.f)) return;
    ModelElapsed = 0;
    if (ModelStep < 3)
    {
        const TCHAR* Names[] = { TEXT("models-original"), TEXT("models-moved"), TEXT("models-seated") };
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots") / (FString(Names[ModelStep]) + TEXT(".png")), false, false);
        UE_LOG(LogTemp, Display, TEXT("HOMEFORM_MODEL_CAPTURE %s"), Names[ModelStep]);
        ++ModelStep; bModelAdvance = true;
    }
    else
    {
        ensureAlwaysMsgf(GetActorLocation().Z > 80 && GetActorLocation().Z < 100, TEXT("Standing must restore walking collision"));
        UE_LOG(LogTemp, Display, TEXT("HOMEFORM_MODEL_SMOKE_COMPLETE"));
        bModelSmoke = false;
        if (auto* PC = Cast<APlayerController>(Controller)) PC->ConsoleCommand(TEXT("quit"));
    }
}

void AB09Walker::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindAxis("Forward", this, &AB09Walker::Forward);
    Input->BindAxis("Right", this, &AB09Walker::Right);
    Input->BindAxis("Turn", this, &AB09Walker::Turn);
    Input->BindAxis("Look", this, &AB09Walker::Look);
    Input->BindKey(EKeys::L, IE_Pressed, this, &AB09Walker::ToggleCove);
    Input->BindKey(EKeys::O, IE_Pressed, this, &AB09Walker::ToggleDirect);
    Input->BindKey(EKeys::N, IE_Pressed, this, &AB09Walker::ToggleDay);
    Input->BindKey(EKeys::G, IE_Pressed, this, &AB09Walker::ToggleGI);
    Input->BindKey(EKeys::Equals, IE_Pressed, this, &AB09Walker::Brighter);
    Input->BindKey(EKeys::Add, IE_Pressed, this, &AB09Walker::Brighter);
    Input->BindKey(EKeys::Hyphen, IE_Pressed, this, &AB09Walker::Darker);
    Input->BindKey(EKeys::Subtract, IE_Pressed, this, &AB09Walker::Darker);
    Input->BindKey(EKeys::T, IE_Pressed, this, &AB09Walker::Temperature);
    Input->BindKey(EKeys::R, IE_Pressed, this, &AB09Walker::ResetView);
    Input->BindKey(EKeys::Tab, IE_Pressed, this, &AB09Walker::TogglePlan);
    Input->BindKey(EKeys::C, IE_Pressed, this, &AB09Walker::TogglePhoto);
    Input->BindKey(EKeys::H, IE_Pressed, this, &AB09Walker::TogglePhotoUI);
    Input->BindKey(EKeys::SpaceBar, IE_Pressed, this, &AB09Walker::ShootPhoto);
    Input->BindKey(EKeys::P, IE_Pressed, this, &AB09Walker::ToggleWalk);
    Input->BindKey(EKeys::Home, IE_Pressed, this, &AB09Walker::ResetRoomView);
    Input->BindKey(EKeys::X, IE_Pressed, this, &AB09Walker::SitKey);
    Input->BindKey(EKeys::MiddleMouseButton, IE_Pressed, this, &AB09Walker::PanPressed);
    Input->BindKey(EKeys::MiddleMouseButton, IE_Released, this, &AB09Walker::PanReleased);
    Input->BindKey(EKeys::E, IE_Pressed, this, &AB09Walker::Interact);
    Input->BindKey(EKeys::Q, IE_Pressed, this, &AB09Walker::RotateLeft);
    Input->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AB09Walker::PrimaryPressed);
    Input->BindKey(EKeys::LeftMouseButton, IE_Released, this, &AB09Walker::PrimaryReleased);
    Input->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AB09Walker::OrbitPressed);
    Input->BindKey(EKeys::RightMouseButton, IE_Released, this, &AB09Walker::OrbitReleased);
    Input->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &AB09Walker::ZoomIn);
    Input->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &AB09Walker::ZoomOut);
    Input->BindKey(EKeys::Delete, IE_Pressed, this, &AB09Walker::DeleteSelected);
    Input->BindKey(EKeys::Escape, IE_Pressed, this, &AB09Walker::Cancel);
    Input->BindKey(EKeys::I, IE_Pressed, this, &AB09Walker::ToggleAi);
    Input->BindKey(EKeys::K, IE_Pressed, this, &AB09Walker::ToggleItemLock);
    Input->BindKey(EKeys::U, IE_Pressed, this, &AB09Walker::ToggleStructureLock);
    Input->BindKey(EKeys::F, IE_Pressed, this, &AB09Walker::UseKey);
    Input->BindKey(EKeys::M, IE_Pressed, this, &AB09Walker::ToggleMasterLights);
    Input->BindKey(EKeys::B, IE_Pressed, this, &AB09Walker::ToggleLightsOnly);
    Input->BindKey(FInputChord(EKeys::Z, false, true, false, false), IE_Pressed, this, &AB09Walker::UndoEdit);
    Input->BindKey(FInputChord(EKeys::Y, false, true, false, false), IE_Pressed, this, &AB09Walker::RedoEdit);
    Input->BindKey(FInputChord(EKeys::S, false, true, false, false), IE_Pressed, this, &AB09Walker::SaveProject);
    Input->BindKey(FInputChord(EKeys::S, true, true, false, false), IE_Pressed, this, &AB09Walker::SaveProject);
    Input->BindKey(FInputChord(EKeys::O, false, true, false, false), IE_Pressed, this, &AB09Walker::OpenKey);
    Input->BindKey(FInputChord(EKeys::D, false, true, false, false), IE_Pressed, this, &AB09Walker::DuplicateSelected);
}

void AB09Walker::Forward(float V)
{
    PanForward = (bDesign || bFreeWalk) ? V : 0;
    if (V != 0 && !bDesign) { WalkPath.Reset(); Notice.Reset(); }
    if (!bDesign && !bFreeWalk && !bSeated) AddMovementInput(FRotationMatrix(FRotator(0, GetControlRotation().Yaw, 0)).GetUnitAxis(EAxis::X), V);
}
void AB09Walker::Right(float V)
{
    PanRight = (bDesign || bFreeWalk) ? V : 0;
    if (V != 0 && !bDesign) { WalkPath.Reset(); Notice.Reset(); }
    if (!bDesign && !bFreeWalk && !bSeated) AddMovementInput(FRotationMatrix(FRotator(0, GetControlRotation().Yaw, 0)).GetUnitAxis(EAxis::Y), V);
}
// A placed person looks around by dragging with the right button instead (see TickWalk).
void AB09Walker::Turn(float V) { if (!bDesign && !bFreeWalk && WalkPersonId.IsEmpty()) AddControllerYawInput(V); }
void AB09Walker::Look(float V) { if (!bDesign && !bFreeWalk && WalkPersonId.IsEmpty()) AddControllerPitchInput(V); }
void AB09Walker::ToggleCove() { bCove = !bCove; ApplyLighting(); }
void AB09Walker::ToggleDirect() { bDirect = !bDirect; ApplyLighting(); }
void AB09Walker::ToggleDay() { bDay = !bDay; ApplyLighting(); }
void AB09Walker::ToggleGI() { if (!bPhoto) SetHighQuality(!bHighQuality, !bSmoke); }
void AB09Walker::Brighter() { Dimmer = FMath::Min(2.f, Dimmer + .1f); ApplyLighting(); }
void AB09Walker::Darker() { Dimmer = FMath::Max(0.f, Dimmer - .1f); ApplyLighting(); }
void AB09Walker::Temperature() { Kelvin = Kelvin < 3500 ? 4000 : Kelvin < 5000 ? 6500 : 3000; ApplyLighting(); }
void AB09Walker::ResetView()
{
    if (bFreeWalk) { ResetFreeWalk(); return; }
    if (bDesign || !WalkPersonId.IsEmpty()) return;
    if (bSeated) Stand();
    SetActorLocation(FVector(-100, 390, 90), false, nullptr, ETeleportType::TeleportPhysics);
    GetCharacterMovement()->StopMovementImmediately();
    if (Controller) Controller->SetControlRotation(FRotator(0, -125, 0));
}

void AB09Walker::ApplyLighting()
{
    // Preserve the chosen time of day while the drawing uses its own lighting.
    const bool bPlan = View == EHomeView::Plan;
    const bool bSun = !bPlan && bDay;
    const bool bRoomPower = !bPlan && (!World || World->MasterLights());
    const bool bFill = !LightsOnly();
    // Orbit fill is an editing aid, independent of the project's master switch.
    const bool bOrbitFill = View == EHomeView::Orbit && bFill;
    const bool bCoveVisible = bRoomPower && bCove;
    if (auto* Camera = FindComponentByClass<UCameraComponent>())
    {
        Camera->PostProcessSettings.bOverride_AutoExposureBias = true;
        Camera->PostProcessSettings.AutoExposureBias = (bDay ? -6.f : -1.f) + (bPhoto ? Exposure * .5f : 0.f);
        Camera->PostProcessBlendWeight = 1.f;
    }
    if (DesignCamera)
    {
        auto& Settings = DesignCamera->GetCameraComponent()->PostProcessSettings;
        Settings.bOverride_AutoExposureBias = true;
        // Seen from above the cove strips are in plain view, so the cut-away is exposed a stop lower.
        Settings.AutoExposureBias = DesignExposureBias();
        Settings.bOverride_DynamicGlobalIlluminationMethod = bPlan;
        Settings.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
        Settings.bOverride_ReflectionMethod = bPlan;
        Settings.ReflectionMethod = EReflectionMethod::None;
        // The level grades towards warm lamps; the drawing views show colours as they are.
        Settings.bOverride_WhiteTemp = true;
        Settings.WhiteTemp = 6500.f;
        DesignCamera->GetCameraComponent()->PostProcessBlendWeight = 1.f;
    }
    // A soft working light for the cut-away view only; it never lights the walk-through.
    const bool bStandardOrbit = View == EHomeView::Orbit && !bHighQuality;
    const float WorkIntensity = bDay ? 160.f : 12.f;
    if (DesignFill) DesignFill->GetLightComponent()->SetIntensity(bOrbitFill && !bStandardOrbit ? WorkIntensity : 0.f);
    if (DesignCamera)
    {
        // 3 * sin(28 degrees) * 0.70 keeps floor illumination close to the original.
        const float Intensity = bPlan ? 12.f * .70f : (bStandardOrbit && bOrbitFill ? WorkIntensity * .70f : 0.f);
        TInlineComponentArray<UDirectionalLightComponent*> Fills(DesignCamera);
        for (auto* Fill : Fills) Fill->SetIntensity(Intensity);
    }
    if (WalkFill) WalkFill->SetIntensity(bDesign || !bRoomPower || !bFill ? 0.f : (bDay ? 130.f : 4.f));
    // Outside the windows an ordinary walk shows the same pale surroundings as the drawing.
    if (World) World->SetWorkspace(bDesign || !LightsOnly(), WorkspaceGlow(), bDesign, bPlan, bSun);
    if (Preview) Preview->SetGlow(WorkspaceGlow());
    for (TActorIterator<ALight> It(GetWorld()); It; ++It)
    {
        auto* Light = It->GetLightComponent();
        if (It->ActorHasTag(TEXT("Cove")))
        {
            Light->SetIntensity(bCoveVisible ? 1200.f * Dimmer : 0.f);
            Light->SetUseTemperature(true);
            Light->SetTemperature(Kelvin);
        }
        else if (It->ActorHasTag(TEXT("Direct"))) Light->SetIntensity(bRoomPower && bDirect ? 1800.f : 0.f);
        else if (It->ActorHasTag(TEXT("Day")))
        {
            if (!Light->CastTranslucentShadows)
            {
                Light->CastTranslucentShadows = true;
                Light->MarkRenderStateDirty();
            }
            // Soft daylight preview for the fixed-exposure interior and open-roof orbit.
            Light->SetIntensity(bSun ? 6250.f : 0.f);
        }
    }
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (auto* Sky = It->FindComponentByClass<USkyLightComponent>()) Sky->SetIntensity(bSun ? 1.f : 0.f);
        if (!It->ActorHasTag(TEXT("LED"))) continue;
        auto* LEDMesh = It->FindComponentByClass<UStaticMeshComponent>();
        if (!LEDMesh) continue;
        auto* Material = Cast<UMaterialInstanceDynamic>(LEDMesh->GetMaterial(0));
        if (!Material) Material = LEDMesh->CreateAndSetMaterialInstanceDynamic(0);
        if (Material)
        {
            Material->SetScalarParameterValue(TEXT("Glow"), bCoveVisible ? 2.f * Dimmer : 0.f);
            Material->SetVectorParameterValue(TEXT("Tint"), FLinearColor::MakeFromColorTemperature(Kelvin));
        }
    }
}

void AB09HUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* Pawn = Cast<AB09Walker>(GetOwningPawn());
    if (!Pawn || !Canvas || !Pawn->World) return;
    if (Pawn->bDesign)
    {
        TArray<FVector> Corners;
        for (const FString& Id : Pawn->SelectionIds())
        {
            if (!Pawn->World->Corners(Id, Corners)) continue;
            const int32 Edges[12][2] = { {0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7} };
            for (const auto& Edge : Edges)
            {
                const FVector A = Project(Corners[Edge[0]]), B = Project(Corners[Edge[1]]);
                if (A.Z > 0 && B.Z > 0) DrawLine(A.X, A.Y, B.X, B.Y, FLinearColor(1.f, .72f, .2f), 2.f);
            }
        }
        return;
    }
    // The English lighting-study panel remains only for the original lighting check.
    if (!Pawn->LegacyHud()) return;
    DrawRect(FLinearColor(0.025f, .035f, .045f, .88f), 20, 20, 520, 142);
    DrawText(TEXT("HOMEFORM / B09F14  |  LUMEN LIGHT STUDY"), FLinearColor(.94f, .85f, .66f), 36, 32, nullptr, 1.2f);
    DrawText(FString::Printf(TEXT("[L] Cove %s   [O] Direct %s   [N] Daylight %s"), Pawn->bCove ? TEXT("ON") : TEXT("OFF"), Pawn->bDirect ? TEXT("ON") : TEXT("OFF"), Pawn->bDay ? TEXT("ON") : TEXT("OFF")), FLinearColor::White, 36, 62);
    DrawText(FString::Printf(TEXT("[G] GI %s   [+/-] Dimmer %.0f%%   [T] %.0f K"), Pawn->bGI ? TEXT("ON") : TEXT("OFF"), Pawn->Dimmer * 100, Pawn->Kelvin), FLinearColor::White, 36, 86);
    DrawText(TEXT("WASD move / Mouse look / R reset / Esc release (editor)"), FLinearColor(.7f, .76f, .8f), 36, 114);
    DrawText(TEXT("For indirect-only study: Day OFF / Direct OFF."), FLinearColor(.7f, .76f, .8f), 36, 136);
}

AB09GameMode::AB09GameMode()
{
    DefaultPawnClass = AB09Walker::StaticClass();
    HUDClass = AB09HUD::StaticClass();
}
