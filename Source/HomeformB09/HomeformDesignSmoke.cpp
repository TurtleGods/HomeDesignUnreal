// Automated check of the design flow: run with -HomeformDesignSmoke.
// Optional -HomeformPackZip=<file> also installs a pack from a ZIP archive.
#include "B09GameMode.h"
#include "Components/CapsuleComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HomeDesignItem.h"
#include "HomeformWorld.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void AB09Walker::Check(bool bCondition, const TCHAR* What)
{
    if (bCondition) { UE_LOG(LogTemp, Display, TEXT("HOMEFORM_DESIGN_OK %s"), What); return; }
    ++DesignFailures;
    UE_LOG(LogTemp, Error, TEXT("HOMEFORM_DESIGN_FAILED %s"), What);
}

namespace
{
// Pictures are taken a moment after each step, once the interface has laid itself out.
FString PendingCapture;
float CaptureIn = 0;
}

void AB09Walker::TickDesignSmoke(float DeltaSeconds)
{
    if (!PendingCapture.IsEmpty() && (CaptureIn -= DeltaSeconds) <= 0)
    {
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots") / (PendingCapture + TEXT(".png")), true, false);
        PendingCapture.Reset();
    }
    const float Waits[] = { 12.f, 14.f, 8.f, 8.f, 8.f, 8.f, 8.f };
    DesignElapsed += DeltaSeconds;
    if (DesignStep > 6 || DesignElapsed < Waits[DesignStep]) return;
    DesignElapsed = 0;
    auto Capture = [](const TCHAR* Name) { PendingCapture = Name; CaptureIn = 2.5f; };
    if (!World || !World->Document.Root)
    {
        UE_LOG(LogTemp, Error, TEXT("HOMEFORM_DESIGN_FAILED project did not load: %s"), *Notice);
        FPlatformMisc::RequestExitWithStatus(false, 1); bDesignSmoke = false; return;
    }
    auto& Document = World->Document;
    const int32 Total = World->BakedTotal();
    const TCHAR* SofaModel = TEXT("homeform-lounge/soft-sofa-charcoal-230");
    switch (DesignStep++)
    {
    case 0:
    {
        Check(Total == 152 && World->BakedBound() == Total, TEXT("all pre-built blocks are bound to project items"));
        Check(World->BakedActive() == Total && World->RuntimeStructures() == 0, TEXT("an unchanged project keeps the pre-built geometry"));
        Check(View == EHomeView::Plan && bDesign, TEXT("the project opens on its plan"));
        Check(World->Installed.IsEmpty(), TEXT("no furniture is offered before a pack is installed"));

        const FString Lounge = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("SourceAssets/model-packs/lounge"));
        InspectPack(Lounge);
        Check(bPendingPack && PendingPack.Id == TEXT("homeform-lounge") && PendingPack.Models.Num() == 31
            && !IFileManager::Get().DirectoryExists(*(World->Packs.Root / TEXT("homeform-lounge"))), TEXT("a pack is checked and shown before anything is written"));
        InstallPendingPack();
        const auto* Sofa = World->FindModel(SofaModel);
        Check(World->Installed.Num() == 31 && Sofa && !Sofa->MeshPath.IsEmpty(), TEXT("installing the pack offers its 31 models with their prepared meshes"));
        InspectPack(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Config")));
        Check(!bPendingPack, TEXT("a folder without a pack manifest is refused"));
        FString Zip;
        if (FParse::Value(FCommandLine::Get(), TEXT("HomeformPackZip="), Zip))
        {
            const int32 Before = World->Installed.Num();
            InspectPack(Zip);
            const int32 Expected = bPendingPack ? PendingPack.Models.Num() : -1;
            InstallPendingPack();
            Check(Expected > 0 && World->Installed.Num() == Before + Expected, TEXT("a pack installs from a ZIP archive"));
            UE_LOG(LogTemp, Display, TEXT("HOMEFORM_DESIGN_ZIP %s models=%d note=%s"), *Zip, Expected, *Notice);
        }
        if (Sofa)
        {
            const UStaticMesh* Loaded = World->RuntimeMesh(*Sofa);
            Check(Loaded && Loaded->GetBoundingBox().GetSize().Equals(Sofa->Size, 1.0) && Loaded->GetStaticMaterials().Num() > 0,
                TEXT("a pack model loads straight from its GLB at catalogue size"));
        }

        const int32 Count = Document.Items().Num();
        PlaceModel(SofaModel);
        Check(IsPlacing() && Document.Items().Num() == Count, TEXT("choosing a catalogue piece starts a preview without adding it"));
        CancelPlacement();
        Check(!IsPlacing() && Document.Items().Num() == Count, TEXT("a preview can be cancelled"));
        PlaceModel(SofaModel);
        Check(ConfirmPlacementAt(FVector(-160, 260, 0)) && !IsPlacing() && Document.Items().Num() == Count + 1, TEXT("a click sets the piece down"));
        SmokeSofa = SelectedId();
        const auto* Placed = World->FindActor(SmokeSofa);
        Check(Placed && !Placed->bMissingModel, TEXT("catalogue sofa is placed with its real mesh"));
        Document.BeginChange();
        Check(Document.SetPosition(SmokeSofa, FVector(-160, 360, 0)), TEXT("furniture can move"));
        Document.CommitChange(); Changed();
        RotateSelected(180);
        Placed = World->FindActor(SmokeSofa);
        Check(Placed && Placed->GetActorLocation().Equals(FVector(-160, 360, 0), .01), TEXT("moved furniture follows the document"));
        PlaceModel(TEXT("homeform-lounge/metal-pendant-white-38"));
        ConfirmPlacementAt(FVector(-160, 300, 0));
        Check(SelectedHasLight() && World->MasterLights(), TEXT("placed lamp carries its light and switches the room lights on"));
        PlaceBuiltin(TEXT("table"), TEXT("桌子"));
        ConfirmPlacementAt(FVector(-300, 340, 0));
        Check(World->FindActor(SelectedId()) && FHomeformDocument::String(SelectedItem(), TEXT("Kind")) == TEXT("table"), TEXT("a built-in table can be placed"));
        Select(SmokeSofa);
        Capture(TEXT("design-01-plan"));
        break;
    }
    case 1:
    {
        ShowOrbit();
        Check(View == EHomeView::Orbit, TEXT("the 3D view opens"));
        FString Wall;
        for (const auto& Value : Document.Items())
            if (FHomeformDocument::String(Value->AsObject(), TEXT("Kind")) == TEXT("wall")) { Wall = FHomeformDocument::String(Value->AsObject(), TEXT("Id")); break; }
        Check(!Wall.IsEmpty() && !Document.SetPosition(Wall, FVector(0, 0, 0)), TEXT("frozen wall cannot move"));
        Select(Wall);
        ToggleStructureLock();
        Check(!Document.StructuresLocked(), TEXT("structure lock can be released"));
        SetSelectedValue(TEXT("Width"), SelectedValue(TEXT("Width")) + 60);
        Check(World->RuntimeStructures() == 1 && World->BakedActive() == Total - 1, TEXT("an edited wall is rebuilt and its pre-built block retired"));
        UndoEdit(); UndoEdit();
        Check(Document.StructuresLocked() && World->RuntimeStructures() == 0 && World->BakedActive() == Total, TEXT("undo restores the wall and the lock"));
        const int32 Count = Document.Items().Num(), Actors = World->RuntimeActors();
        PlaceBuiltin(TEXT("wall"), TEXT("牆"));
        ConfirmPlacementAt(FVector(900, 0, 0));
        Check(World->RuntimeStructures() == 1 && Document.Items().Num() == Count + 1, TEXT("a new wall can be drawn on the ground"));
        UndoEdit();
        Check(World->RuntimeStructures() == 0 && Document.Items().Num() == Count, TEXT("undo takes the new wall away"));
        Select(SmokeSofa);
        DuplicateSelected();
        Check(Document.Items().Num() == Count + 1 && SelectedId() != SmokeSofa && World->FindActor(SelectedId()), TEXT("duplicate creates a second sofa"));
        DeleteSelected();
        Check(Document.Items().Num() == Count && World->RuntimeActors() == Actors, TEXT("delete removes it again"));
        Select(SmokeSofa);
        const double YawBefore = World->FindActor(SmokeSofa)->GetActorRotation().Yaw;
        RotateSelected(90);
        Check(FMath::Abs(FRotator::NormalizeAxis(World->FindActor(SmokeSofa)->GetActorRotation().Yaw - (YawBefore - 90))) < .01, TEXT("rotation reaches the actor"));
        RotateSelected(-90);
        ToggleItemLock();
        Check(!Document.SetPosition(SmokeSofa, FVector(0, 0, 0)), TEXT("a locked sofa cannot move"));
        ToggleItemLock();
        SaveProject();
        FHomeformDocument Reloaded;
        Check(Reloaded.Load(World->SavePath) && Reloaded.Items().Num() == Count && Reloaded.Find(SmokeSofa), TEXT("saved project reloads with the furniture"));
        Capture(TEXT("design-02-3d"));
        break;
    }
    case 2:
    {
        ShowPlan();
        PlaceBuiltin(TEXT("person"), TEXT("人物 170 cm"));
        Check(!ConfirmPlacementAt(FVector(2500, 2500, 0)) && IsPlacing(), TEXT("a person cannot be set down off the floor"));
        Check(ConfirmPlacementAt(FVector(-100, 250, 0)), TEXT("a person can be set down on free floor"));
        SmokePerson = SelectedId();
        ToggleWalk();
        Check(View == EHomeView::Walk && WalkPersonId == SmokePerson && !bDesign, TEXT("the view switches to the person's eyes"));
        Check(GetActorLocation().Z > 80 && GetActorLocation().Z < 100 && FVector::Dist2D(GetActorLocation(), FVector(-100, 250, 0)) < 2, TEXT("the walker stands where the person was placed"));
        const auto* Body = World->FindActor(SmokePerson);
        Check(Body && Body->IsHidden(), TEXT("the person's own body is not drawn"));
        SmokeGoal = FVector(-300, 240, 0);
        Check(WalkTo(SmokeGoal) && IsPathing(), TEXT("a click on the floor finds a path"));
        Capture(TEXT("design-03-walk"));
        break;
    }
    case 3:
    {
        UE_LOG(LogTemp, Display, TEXT("HOMEFORM_DESIGN_WALKED to=%s"), *GetActorLocation().ToString());
        Check(!IsPathing() && FVector::Dist2D(GetActorLocation(), SmokeGoal) < 30, TEXT("the person walks around the furniture to the clicked spot"));
        Check(Sit(World->FindActor(SmokeSofa)) && bSeated && GetCharacterMovement()->MovementMode == MOVE_None, TEXT("the player can sit on the sofa"));
        Capture(TEXT("design-04-seated"));
        break;
    }
    case 4:
    {
        // The same seat without bounced light, to compare what the pendant alone reaches.
        SetHighQuality(false, false);
        Check(!bHighQuality, TEXT("standard quality can be chosen"));
        Capture(TEXT("design-04b-seated-standard"));
        break;
    }
    case 5:
    {
        SetHighQuality(true, false);
        SitOrStand();
        Check(!bSeated && GetCharacterMovement()->MovementMode == MOVE_Walking, TEXT("X stands the player up"));
        FCollisionQueryParams Query; Query.AddIgnoredActor(this);
        Check(!GetWorld()->OverlapBlockingTestByChannel(GetActorLocation(), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(22.f, 88.f), Query), TEXT("the standing spot is clear of walls and furniture"));
        Check(FVector::Dist2D(GetActorLocation(), StandFallback) > 1, TEXT("standing uses a spot beside the sofa"));
        const FVector Left = GetActorLocation();
        Cancel();
        const auto Person = Document.Find(SmokePerson);
        const auto* Body = World->FindActor(SmokePerson);
        Check(View == EHomeView::Plan && WalkPersonId.IsEmpty(), TEXT("Esc returns to the plan"));
        Check(Person && FVector::Dist2D(AHomeDesignItem::PositionOf(Person), Left) < 2 && Body && !Body->IsHidden(), TEXT("the person stays where the walk ended"));
        // Draw everything from the pack files for the picture, as an arbitrary new pack would be.
        World->bPreferPackFiles = true;
        World->RefreshPacks(); Changed();
        const auto* Sofa = World->FindActor(SmokeSofa);
        Check(Sofa && !Sofa->bMissingModel, TEXT("furniture can be drawn from the pack file alone"));
        Select(SmokeSofa);
        Capture(TEXT("design-05-pack-files"));
        break;
    }
    default:
    {
        World->bPreferPackFiles = false;
        World->RefreshPacks(); Changed();
        const int32 Offered = World->Installed.Num();
        RemovePack(TEXT("homeform-lounge"));
        Check(World->Installed.Num() == Offered && RemovalCandidate == TEXT("homeform-lounge"), TEXT("removing a pack asks first"));
        RemovePack(TEXT("homeform-lounge"));
        const auto* Sofa = World->FindActor(SmokeSofa);
        Check(!World->FindModel(SofaModel) && World->Installed.Num() == Offered - 31, TEXT("a removed pack leaves the catalogue"));
        Check(Sofa && !Sofa->bMissingModel, TEXT("furniture already placed keeps its prepared model"));
        UE_LOG(LogTemp, Display, TEXT("HOMEFORM_DESIGN_SMOKE_COMPLETE failures=%d"), DesignFailures);
        bDesignSmoke = false;
        if (DesignFailures > 0) FPlatformMisc::RequestExitWithStatus(false, 1);
        else if (auto* PC = Cast<APlayerController>(Controller)) PC->ConsoleCommand(TEXT("quit"));
        break;
    }
    }
}
