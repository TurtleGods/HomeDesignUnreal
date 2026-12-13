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
}

void AB09Walker::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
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
