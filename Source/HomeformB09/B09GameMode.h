#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Character.h"
#include "GameFramework/HUD.h"
#include "B09GameMode.generated.h"

class AHomeDesignItem;

UCLASS()
class HOMEFORMB09_API AB09Walker : public ACharacter
{
    GENERATED_BODY()
public:
    AB09Walker();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    bool bCove = true, bDirect = false, bDay = false, bGI = true;
    float Dimmer = 1.f, Kelvin = 3000.f;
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
