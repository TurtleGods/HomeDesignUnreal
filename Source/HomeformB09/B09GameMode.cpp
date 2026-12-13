#include "B09GameMode.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/LightComponent.h"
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
}

void AB09Walker::BeginPlay()
{
    Super::BeginPlay();
    if (auto* PC = Cast<APlayerController>(GetController()))
    {
        PC->SetInputMode(FInputModeGameOnly());
        PC->bShowMouseCursor = false;
    }
    ApplyLighting();
    bSmoke = FParse::Param(FCommandLine::Get(), TEXT("B09Smoke"));
    if (bSmoke && Controller) Controller->SetControlRotation(FRotator(5, -125, 0));
    bModelSmoke = FParse::Param(FCommandLine::Get(), TEXT("HomeformModelSmoke"));
    if (bModelSmoke) StartModelSmoke();
}

void AB09Walker::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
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
    const TCHAR* Keys[] = { TEXT("homeform-lounge/soft-sofa-charcoal-230"), TEXT("homeform-lounge/corduroy-swivel-chair-orange-63"),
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
}

void AB09Walker::Forward(float V) { AddMovementInput(FRotationMatrix(FRotator(0, GetControlRotation().Yaw, 0)).GetUnitAxis(EAxis::X), V); }
void AB09Walker::Right(float V) { AddMovementInput(FRotationMatrix(FRotator(0, GetControlRotation().Yaw, 0)).GetUnitAxis(EAxis::Y), V); }
void AB09Walker::Turn(float V) { AddControllerYawInput(V); }
void AB09Walker::Look(float V) { AddControllerPitchInput(V); }
void AB09Walker::ToggleCove() { bCove = !bCove; ApplyLighting(); }
void AB09Walker::ToggleDirect() { bDirect = !bDirect; ApplyLighting(); }
void AB09Walker::ToggleDay() { bDay = !bDay; ApplyLighting(); }
void AB09Walker::ToggleGI()
{
    bGI = !bGI;
    if (auto* PC = Cast<APlayerController>(GetController()))
        PC->ConsoleCommand(bGI ? TEXT("r.DynamicGlobalIlluminationMethod 1") : TEXT("r.DynamicGlobalIlluminationMethod 0"), false);
}
void AB09Walker::Brighter() { Dimmer = FMath::Min(2.f, Dimmer + .1f); ApplyLighting(); }
void AB09Walker::Darker() { Dimmer = FMath::Max(0.f, Dimmer - .1f); ApplyLighting(); }
void AB09Walker::Temperature() { Kelvin = Kelvin < 3500 ? 4000 : Kelvin < 5000 ? 6500 : 3000; ApplyLighting(); }
void AB09Walker::ResetView()
{
    SetActorLocation(FVector(-100, 390, 90), false, nullptr, ETeleportType::TeleportPhysics);
    GetCharacterMovement()->StopMovementImmediately();
    if (Controller) Controller->SetControlRotation(FRotator(0, -125, 0));
}

void AB09Walker::ApplyLighting()
{
    if (auto* Camera = FindComponentByClass<UCameraComponent>())
    {
        Camera->PostProcessSettings.bOverride_AutoExposureBias = true;
        Camera->PostProcessSettings.AutoExposureBias = bDay ? -6.f : -1.f;
        Camera->PostProcessBlendWeight = 1.f;
    }
    for (TActorIterator<ALight> It(GetWorld()); It; ++It)
    {
        auto* Light = It->GetLightComponent();
        if (It->ActorHasTag(TEXT("Cove")))
        {
            Light->SetIntensity(bCove ? 1200.f * Dimmer : 0.f);
            Light->SetUseTemperature(true);
            Light->SetTemperature(Kelvin);
        }
        else if (It->ActorHasTag(TEXT("Direct"))) Light->SetIntensity(bDirect ? 1800.f : 0.f);
        else if (It->ActorHasTag(TEXT("Day"))) Light->SetIntensity(bDay ? 25000.f : 0.f);
    }
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (auto* Sky = It->FindComponentByClass<USkyLightComponent>()) Sky->SetIntensity(bDay ? 1.f : 0.f);
        if (!It->ActorHasTag(TEXT("LED"))) continue;
        auto* LEDMesh = It->FindComponentByClass<UStaticMeshComponent>();
        if (!LEDMesh) continue;
        auto* Material = Cast<UMaterialInstanceDynamic>(LEDMesh->GetMaterial(0));
        if (!Material) Material = LEDMesh->CreateAndSetMaterialInstanceDynamic(0);
        if (Material)
        {
            Material->SetScalarParameterValue(TEXT("Glow"), bCove ? 2.f * Dimmer : 0.f);
            Material->SetVectorParameterValue(TEXT("Tint"), FLinearColor::MakeFromColorTemperature(Kelvin));
        }
    }
}

void AB09HUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* Pawn = Cast<AB09Walker>(GetOwningPawn());
    if (!Pawn || !Canvas) return;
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
