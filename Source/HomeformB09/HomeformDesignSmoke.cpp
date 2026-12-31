// Automated check of the design flow: run with -HomeformDesignSmoke.
// Optional -HomeformPackZip=<file> also installs a pack from a ZIP archive.
#include "B09GameMode.h"
namespace RoomReview { bool NordicSmoke(AB09Walker& Walker); bool Smoke(AB09Walker& Walker); bool LiveStart(AB09Walker&); void LiveEnd(AB09Walker&); }
#include "Camera/CameraComponent.h"
#include "Camera/CameraActor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Components/CapsuleComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInterface.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HomeDesignItem.h"
#include "HomeformWorld.h"
#include "HomeformHanging.h"
#include "HomeformPanel.h"
#include "HomeformAuth.h"
#include "Framework/Application/SlateApplication.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SViewport.h"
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
#if !UE_BUILD_SHIPPING
    // -HomeformAgentLive -HomeformLivePrompt=<utf-8 file> [-HomeformLiveProject=new:b9|<file>] [-HomeformLivePhotos=a.jpg;b.jpg]
    // [-HomeformLiveName=<folder>] [-HomeformLiveOld] [-HomeformLiveCap=<usd>]: a real, paid design. See HomeformDesignAgent.cpp.
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformAgentLive")))
    {
        DesignElapsed += DeltaSeconds;
        if (DesignElapsed < 3.f) return;
        static float Waited = 0;
        if (DesignStep == 0)
        {
            FString Project = TEXT("new:b9");
            FParse::Value(FCommandLine::Get(), TEXT("HomeformLiveProject="), Project);
            RunProject(Project); ShowPlan();
        }
        else if (DesignStep == 1) { if (!RoomReview::LiveStart(*this)) { FPlatformMisc::RequestExitWithStatus(false, 1); bDesignSmoke = false; return; } }
        else
        {
            Waited += DesignElapsed;
            if ((bAgentRunning || bAiBusy) && Waited < 1200) { DesignElapsed = 0; return; }
            if (bAgentRunning) StopDesignAgent();
            RoomReview::LiveEnd(*this);
            FPlatformMisc::RequestExitWithStatus(false, 0); bDesignSmoke = false; return;
        }
        DesignElapsed = 0; ++DesignStep;
        return;
    }
#endif
    // Use a copy of the furnished B9 supplied with -HomeformProject.
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformCurtainSmoke")))
    {
        const FString ClothId = TEXT("C18C9DB5494CE773627834A99463AADD");
        const FString LampId = TEXT("4C746FB34CCC9E95295E4A906C9EEECF");
        const FString Dir = FPaths::ProjectSavedDir() / TEXT("Tests/CurtainGlow");
        const FString Saved = Dir / TEXT("roundtrip.homeform.json");
        const int32 Frame = DesignStep++;
        const int32 Step = Frame / 70;
        if (Frame == 0)
        {
            if (!World->FindActor(ClothId) || !World->FindActor(LampId))
            {
                Check(false, TEXT("B9 curtain and channel present"));
                FPlatformMisc::RequestExitWithStatus(false, 1);
                return;
            }
            IFileManager::Get().MakeDirectory(*Dir, true);
            SetView(EHomeView::Walk);
            bCove = false;
            ApplyLighting();
            auto* Cam = GetWorld()->SpawnActor<ACameraActor>(FVector(-65,291,152), FRotator(0,180,0));
            Cam->GetCameraComponent()->FieldOfView = 84;
            Cam->GetCameraComponent()->bConstrainAspectRatio = false;
            Cam->GetCameraComponent()->PostProcessSettings.bOverride_AutoExposureBias = true;
            Cam->GetCameraComponent()->PostProcessSettings.AutoExposureBias = -3;
            CastChecked<APlayerController>(GetController())->SetViewTarget(Cam);
            Select(ClothId);
        }
        if (Frame % 70 == 0)
        {
            switch (Step)
            {
            case 1: SetSelectedFlag(TEXT("CurtainGlow"), true); break;
            case 2: SetSelectedValue(TEXT("CurtainLumens"), 150); break;
            case 3: SetSelectedValue(TEXT("CurtainKelvin"), 6000); break;
            case 4: SetSelectedValue(TEXT("CurtainWash"), 80); break;
            case 5: SetSelectedValue(TEXT("CurtainTransmission"), 65); break;
            case 6:
                Check(World->Document.Save(Saved) && World->LoadProject(Saved), TEXT("Reload curtain settings"));
                Select(ClothId);
                Check(SelectedValue(TEXT("CurtainTransmission")) == 65, TEXT("Saved transmission"));
                break;
            case 7: SetSelectedFlag(TEXT("CurtainGlow"), false); break;
            case 8:
            {
                SetSelectedValue(TEXT("X"), -200);
                SetSelectedFlag(TEXT("CurtainGlow"), true);
                TInlineComponentArray<URectLightComponent*> Standalone(World->FindActor(ClothId));
                Check(Standalone.Num() == 2, TEXT("Standalone curtain supplies its own top wash"));
                World->Document.SetRootBoolean(TEXT("RoomLightsEnabled"), false);
                World->ApplyLights();
                for (auto* Light : Standalone) Check(Light->Intensity == 0, TEXT("Curtain obeys master switch"));
                UE_LOG(LogTemp, Display, TEXT("CURTAIN_COMPLETE failures=%d"), DesignFailures);
                FPlatformMisc::RequestExitWithStatus(false, DesignFailures ? 1 : 0);
                return;
            }
            }
            auto* Cloth = World->FindActor(ClothId);
            auto* Lamp = World->FindActor(LampId);
            if (!Cloth || !Lamp) { FPlatformMisc::RequestExitWithStatus(false, 1); return; }
            TInlineComponentArray<URectLightComponent*> Back(Cloth), Top(Lamp);
            const bool bOn = Step > 0 && Step < 7;
            Check(Back.Num() == (bOn ? 1 : 0), TEXT("Reuse existing top channel"));
            if (bOn && Back.Num() == 1)
            {
                Check(FMath::IsNearlyEqual(Back[0]->Intensity, Step == 1 ? 400.f : 150.f), TEXT("Backlight lumens"));
                Check(Back[0]->Temperature == (Step < 3 ? 3200.f : 6000.f), TEXT("Backlight temperature"));
            }
            float Total = 0;
            for (auto* Rect : Top) Total += Rect->Intensity;
            Check(FMath::IsNearlyEqual(Total, !bOn ? 50.f : Step < 4 ? 5.f : 40.f, .01f), TEXT("Wash dimming and restoration"));
        }
        if (Frame % 70 == 60)
            FScreenshotRequest::RequestScreenshot(Dir / FString::Printf(TEXT("B9-%d.png"), Step), false, false);
        return;
    }
    // -HomeformOpenSmoke: fridges and curtains swap to their open shape, and the state is saved, undone and reloaded.
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformOpenSmoke")))
    {
        static TArray<FString> Ids;
        static const TCHAR* Models[] = { TEXT("homeform-appliances/black-glass-fridge-913"), TEXT("homeform-appliances/silver-side-by-side-fridge-912"),
            TEXT("homeform-lounge/ivory-wave-curtain-275"), TEXT("homeform-lounge/daylight-roman-blind-275") };
        const FString Dir = FPaths::ProjectSavedDir() / TEXT("Tests/Open");
        const int32 Frame = DesignStep++, Step = Frame / 70;
        auto MeshOf = [this](const FString& Id)
        {
            auto* Actor = World->FindActor(Id);
            TInlineComponentArray<UStaticMeshComponent*> Pieces(Actor);
            // The sheer's shadow copy is a child of the visible mesh; either names the shape.
            return Pieces.IsEmpty() || !Pieces[0]->GetStaticMesh() ? FString() : Pieces[0]->GetStaticMesh()->GetName();
        };
        auto AllOpen = [&](bool bOpen)
        {
            bool bAll = Ids.Num() == UE_ARRAY_COUNT(Models);
            for (const FString& Id : Ids) bAll &= MeshOf(Id).EndsWith(TEXT("_open")) == bOpen && FHomeformDocument::Boolean(World->Document.Find(Id), TEXT("Open")) == bOpen;
            return bAll;
        };
        if (Frame == 0)
        {
            Ids.Reset();
            IFileManager::Get().MakeDirectory(*Dir, true);
            RunProject(TEXT("new:empty"));
            ShowOrbit();
            for (const TCHAR* Name : { TEXT("lounge"), TEXT("appliances") })
            {
                FHomeformPack Pack; FString Error;
                Check(World->Packs.Install(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("SourceAssets/model-packs") / Name), Pack, Error), TEXT("Install a pack with open shapes"));
            }
            World->RefreshPacks();
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(Models); ++Index)
            {
                const auto* Entry = World->FindModel(Models[Index]);
                const auto* Shape = World->OpenShape(Entry);
                Check(Entry && Shape && AHomeformWorld::IsVariant(*Shape) && !World->OpenShape(Shape), TEXT("The model has an open shape, which has none itself"));
                PlaceModel(Models[Index]);
                Check(ConfirmPlacementAt(FVector(-270 + 180 * Index + (Index > 1 ? 140 * (Index - 1.5) : 0), Index > 1 ? -150 : 0, 0)), TEXT("Place something that opens"));
                Ids.Add(SelectedId());
                Check(CanOpen(SelectedItem()) && !OpenLabel(SelectedItem()).IsEmpty(), TEXT("The inspector offers to open it"));
            }
            PlaceModel(TEXT("homeform-lounge/rounded-oak-table-105"));
            Check(ConfirmPlacementAt(FVector(-300, 250, 0)) && !CanOpen(SelectedItem()), TEXT("A plain table does not open"));
            DeleteSelected();
            Check(AllOpen(false), TEXT("Everything starts closed"));
            Focus = FVector(0, -40, 90); OrbitDistance = 620; OrbitPitch = -12; OrbitYaw = -90;
        }
        else if (Frame % 70 == 0)
        {
            const FString Saved = Dir / TEXT("roundtrip.homeform.json");
            switch (Step)
            {
            case 1:
                for (const FString& Id : Ids) Check(ToggleOpen(Id), TEXT("Open"));
                Check(AllOpen(true), TEXT("Each actor wears its open shape"));
                break;
            case 2:
            {
                auto* Fridge = World->FindActor(Ids[0]);
                auto* Shell = Fridge ? Fridge->FindComponentByClass<UStaticMeshComponent>() : nullptr;
                // Doors forward: the open shape's centre lies in front of the closed case, and local +Y is the front.
                Check(Shell && FMath::IsNearlyEqual(Shell->GetRelativeLocation().Y, 21.98, .05) && Shell->GetRelativeScale3D().Equals(FVector::OneVector, .001),
                    TEXT("The open fridge stays in place at its own scale"));
                Check(World->Document.Save(Saved) && World->LoadProject(Saved) && AllOpen(true), TEXT("Open state survives saving and reloading"));
                break;
            }
            case 3:
                Check(World->Document.SetItemLocked(Ids[0], true) && ToggleOpen(Ids[0]) && MeshOf(Ids[0]) == TEXT("SM_black_glass_fridge_913"), TEXT("A locked fridge can still be closed"));
                UndoEdit();
                Check(MeshOf(Ids[0]).EndsWith(TEXT("_open")), TEXT("Undo opens it again"));
                break;
            case 4:
                for (const FString& Id : Ids) Check(ToggleOpen(Id), TEXT("Close"));
                Check(AllOpen(false), TEXT("Each actor wears its closed shape again"));
                break;
            case 5:
                // Stand in front of the second fridge and look at it.
                ToggleWalk();
                SetActorLocation(World->FindActor(Ids[1])->GetActorLocation() + FVector(0, 190, 140));
                GetController()->SetControlRotation(FRotator(0, -90, 0));
                break;
            case 6:
                Check(OpenTarget.Get() == World->FindActor(Ids[1]) && StatusText().Contains(TEXT("F")), TEXT("Looking at the fridge offers to open it"));
                UseKey();
                Check(MeshOf(Ids[1]).EndsWith(TEXT("_open")) && !MeshOf(Ids[0]).EndsWith(TEXT("_open")), TEXT("F opens what the walker looks at, and nothing else"));
                break;
            case 7:
                UE_LOG(LogTemp, Display, TEXT("HOMEFORM_OPEN_COMPLETE failures=%d"), DesignFailures);
                FPlatformMisc::RequestExitWithStatus(false, DesignFailures ? 1 : 0);
                return;
            }
        }
        if (Frame % 70 == 60) FScreenshotRequest::RequestScreenshot(Dir / FString::Printf(TEXT("open-%d.png"), Step), false, false);
        return;
    }
    // -HomeformPackShow -HomeformPackZip=<folder>[+<folder>...]: stands every model of the packs in a row in an empty room and uses it:
    // a person sits on it, something is put on it, it opens. Pictures in Saved/Tests/PackShow.
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformPackShow")))
    {
        using D = FHomeformDocument;
        static TArray<FString> Shown;
        const FString Dir = FPaths::ProjectSavedDir() / TEXT("Tests/PackShow");
        const int32 Frame = DesignStep++, Step = Frame / 120;
        if (Frame == 0)
        {
            Shown.Reset();
            IFileManager::Get().MakeDirectory(*Dir, true);
            RunProject(TEXT("new:empty"));
            ShowOrbit();
            FString Given, Error; TArray<FString> Folders;
            FParse::Value(FCommandLine::Get(), TEXT("HomeformPackZip="), Given);
            Given.ParseIntoArray(Folders, TEXT("+"));
            TArray<FHomeformPack> Packs;
            for (const FString& Folder : Folders)
                Check(World->Packs.Install(Folder, Packs.AddDefaulted_GetRef(), Error), *FString::Printf(TEXT("Install the pack %s"), *Error));
            World->RefreshPacks();
            double X = -270;
            for (const auto& Pack : Packs)
            for (const auto& Model : Pack.Models)
            {
                const FHomeformPackModel* Small = Pack.Models.FindByPredicate([](const auto& Other) { return D::Boolean(Other.Properties, TEXT("rests_on_surfaces")); });
                if (Model.Properties->HasField(TEXT("variant_of")) || &Model == Small) continue;
                PlaceModel(Pack.Id / Model.Id);
                const FVector Where(X + Model.Size.X / 2, -60, 0);
                X += Model.Size.X + 35;
                Check(ConfirmPlacementAt(Where), *FString::Printf(TEXT("Place %s"), *Model.Id));
                const FString Id = SelectedId();
                Shown.Add(Id);
                if (D::Boolean(Model.Properties, TEXT("can_sit")))
                {
                    BeginPlacement(World->NewBuiltinItem(TEXT("person"), TEXT("人物")));
                    ConfirmPlacementAt(Where + FVector(-Model.Size.X * .2, Model.Size.Y / 2 + 40, 0));
                    Check(SitPerson(SelectedId()) && D::String(SelectedItem(), TEXT("SeatId")) == Id, *FString::Printf(TEXT("Sit on %s"), *Model.Id));
                }
                if (Small && Model.Properties->HasField(TEXT("support_surface_height_m")))
                {
                    PlaceModel(Pack.Id / Small->Id);
                    ConfirmPlacementAt(Where);
                    Check(FMath::IsNearlyEqual(AHomeDesignItem::PositionOf(SelectedItem()).Z, D::Number(Model.Properties, TEXT("support_surface_height_m")) * 100, .5), *FString::Printf(TEXT("Put something on %s"), *Model.Id));
                }
            }
            Select(TEXT(""));
            Focus = FVector(-20, -40, 60); OrbitDistance = 520; OrbitPitch = -12; OrbitYaw = -90;
        }
        else if (Frame % 120 == 0 && Step == 1)
        {
            for (const FString& Id : Shown)
                if (CanOpen(World->Document.Find(Id)))
                {
                    Check(ToggleOpen(Id), TEXT("Open it"));
                    Focus = World->FindActor(Id)->GetActorLocation() + FVector(0, 20, 85); OrbitDistance = 330; OrbitPitch = -10; OrbitYaw = -105;
                }
        }
        else if (Frame % 120 == 0 && Step - 2 < Shown.Num())
        {
            const auto* Actor = World->FindActor(Shown[Step - 2]);
            Focus = Actor->GetActorLocation() + FVector(0, 0, AHomeDesignItem::SizeOf(Actor->Data).Z * .5);
            OrbitDistance = 110 + AHomeDesignItem::SizeOf(Actor->Data).Size() * .75; OrbitPitch = -15; OrbitYaw = -65;
        }
        else if (Frame % 120 == 0)
        {
            UE_LOG(LogTemp, Display, TEXT("HOMEFORM_PACK_SHOW_COMPLETE failures=%d"), DesignFailures);
            FPlatformMisc::RequestExitWithStatus(false, DesignFailures ? 1 : 0);
            return;
        }
        if (Frame % 120 == 110) FScreenshotRequest::RequestScreenshot(Dir / FString::Printf(TEXT("show-%d.png"), Step), false, false);
        return;
    }
    // -HomeformFunctionSmoke -HomeformPackZip=<folder>: the pack from Scripts/AiLab/functions-pack.mjs sits, opens,
    // opens to either side, carries things and clothes, and gives light.
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformFunctionSmoke")))
    {
        static FString Screen, Cabinet;
        const FString Dir = FPaths::ProjectSavedDir() / TEXT("Tests/Functions"), Pre = TEXT("homeform-ai-functions-test/");
        const int32 Frame = DesignStep++, Step = Frame / 70;
        auto Item = [this](const FString& Id) { return World->Document.Find(Id); };
        // Where the drawn shape's middle lies along the item's width: what opens left goes to -X.
        auto Side = [this](const FString& Id)
        {
            auto* Actor = World->FindActor(Id);
            const auto* Mesh = Actor ? Actor->FindComponentByClass<UStaticMeshComponent>() : nullptr;
            const auto* Shape = World->OpenShape(World->Document.Find(Id));
            const bool bOpen = FHomeformDocument::Boolean(World->Document.Find(Id), TEXT("Open"));
            return !Mesh || Actor->bMissingModel ? FString(TEXT("missing")) : !bOpen ? FString(TEXT("closed")) : Mesh->GetStaticMesh() == World->RuntimeMesh(*Shape) ? FHomeformDocument::String(Shape->Properties, TEXT("open_direction")) : FString(TEXT("wrong"));
        };
        auto Place = [this, &Pre](const TCHAR* Name, const FVector& Where)
        {
            PlaceModel(Pre + Name);
            Check(ConfirmPlacementAt(Where), *FString::Printf(TEXT("Place %s"), Name));
            return SelectedId();
        };
        auto LookFrom = [this](const FVector& Eye, const FVector& At) { SetActorLocation(Eye - FVector(0, 0, 72)); Notice.Reset(); GetController()->SetControlRotation((At - Eye).Rotation()); };
        if (Frame == 0)
        {
            IFileManager::Get().MakeDirectory(*Dir, true);
            RunProject(TEXT("new:empty"));
            ShowOrbit();
            FString Folder, Error; FHomeformPack Pack;
            FParse::Value(FCommandLine::Get(), TEXT("HomeformPackZip="), Folder);
            Check(World->Packs.Install(Folder, Pack, Error), TEXT("Install the pack of functions"));
            World->RefreshPacks();
            const FString Chair = Place(TEXT("fn-chair"), FVector(-250, 0, 0));
            BeginPlacement(World->NewBuiltinItem(TEXT("person"), TEXT("人物")));
            Check(ConfirmPlacementAt(FVector(-250, 80, 0)), TEXT("Place a person"));
            Check(SitPerson(SelectedId(), Chair) && SelectedSeated(), TEXT("The chair is sat on"));
            Cabinet = Place(TEXT("fn-cabinet"), FVector(-120, 0, 0));
            Check(CanOpen(SelectedItem()) && OpenDirections(SelectedItem()).IsEmpty(), TEXT("The cabinet opens one way only"));
            Place(TEXT("fn-vase"), FVector(-120, 0, 0));
            Check(FMath::IsNearlyEqual(AHomeDesignItem::PositionOf(SelectedItem()).Z, 76., .3), TEXT("The vase stands on the cabinet"));
            const FString Rail = Place(TEXT("fn-clothes-rail"), FVector(20, -100, 0));
            Place(TEXT("fn-hanger"), FVector(20, 100, 0));
            const auto Hanger = SelectedItem();
            Hanger->SetStringField(TEXT("HangParent"), Rail);
            Check(HomeHanging::Apply(Hanger, Item(Rail)) && FMath::IsNearlyEqual(AHomeDesignItem::PositionOf(Hanger).Z + FHomeformDocument::Number(Hanger, TEXT("Height")) * 100, 151.6, 1.), TEXT("The hanger hangs from the rail"));
            World->SyncItem(SelectedId());
            Place(TEXT("fn-pendant"), FVector(-120, 120, 0));
            Check(SelectedHasLight(), TEXT("The pendant gives light"));
            Screen = Place(TEXT("fn-window-screen"), FVector(200, 0, 0));
            Check(OpenDirections(SelectedItem()) == TArray<FString>({ TEXT("left"), TEXT("right") }) && Side(Screen) == TEXT("closed"), TEXT("The screen opens to either side"));
            Check(OpenLabel(SelectedItem(), TEXT("right")).Contains(TEXT("右")), TEXT("Each way has its own label"));
            Focus = FVector(0, 0, 90); OrbitDistance = 620; OrbitPitch = -12; OrbitYaw = -90;
        }
        else if (Frame % 70 == 0)
        {
            const FString Saved = Dir / TEXT("roundtrip.homeform.json");
            const FVector At = World->FindActor(Screen)->GetActorLocation() + FVector(0, 0, 80);
            switch (Step)
            {
            case 1:
                Check(ToggleOpen(Cabinet) && FHomeformDocument::Boolean(Item(Cabinet), TEXT("Open")), TEXT("The cabinet opens"));
                Select(Screen);
                Check(OpenTowards(Screen, TEXT("left")) && Side(Screen) == TEXT("left"), TEXT("Open to the left"));
                break;
            case 2:
                Check(OpenTowards(Screen, TEXT("right")) && Side(Screen) == TEXT("right"), TEXT("Straight over to the right"));
                UndoEdit();
                Check(Side(Screen) == TEXT("left"), TEXT("One undo returns to the left"));
                OpenTowards(Screen, TEXT("right"));
                Check(!OpenTowards(Screen, TEXT("up")), TEXT("A direction it does not have is refused"));
                break;
            case 3:
                Check(World->Document.Save(Saved) && World->LoadProject(Saved) && Side(Screen) == TEXT("right"), TEXT("The direction survives saving and reloading"));
                Check(World->Document.SetItemLocked(Screen, true) && ToggleOpen(Screen) && Side(Screen) == TEXT("closed") && ToggleOpen(Screen) && Side(Screen) == TEXT("right"), TEXT("Locked, it closes and opens the way it last did"));
                ToggleOpen(Screen);
                // Stand in front and look at its left side.
                ToggleWalk();
                LookFrom(At + FVector(0, 150, 0), At + FVector(-15, 0, 0));
                break;
            case 4:
                Check(OpenTarget.Get() == World->FindActor(Screen) && OpenAim == TEXT("left") && StatusText().Contains(TEXT("往左")), TEXT("Looking at the mesh on the left offers to open left"));
                LookFrom(At + FVector(0, 150, 0), At + FVector(35, 0, 0));
                break;
            case 5:
                Check(OpenTarget.Get() == World->FindActor(Screen) && OpenAim == TEXT("right") && StatusText().Contains(TEXT("往右")), TEXT("Looking through the gap on the right offers to open right"));
                UseKey();
                Check(Side(Screen) == TEXT("right"), TEXT("F opens it to the side looked at"));
                ToggleOpen(Screen);
                LookFrom(At + FVector(0, -150, 0), At + FVector(35, 0, 0));
                break;
            case 6:
                Check(OpenAim == TEXT("right") && bOpenFromBehind && StatusText().Contains(TEXT("往左")), TEXT("From behind, the words follow the viewer"));
                break;
            case 7:
                UE_LOG(LogTemp, Display, TEXT("HOMEFORM_FUNCTION_COMPLETE failures=%d"), DesignFailures);
                FPlatformMisc::RequestExitWithStatus(false, DesignFailures ? 1 : 0);
                return;
            }
        }
        if (Frame % 70 == 60) FScreenshotRequest::RequestScreenshot(Dir / FString::Printf(TEXT("function-%d.png"), Step), false, false);
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformFixtureSmoke")))
    {
        if (DesignStep++ != 0) return;
        RunProject(TEXT("new:empty"));
        ShowOrbit();
        FString Zip, Error;
        FHomeformPack Pack;
        FParse::Value(FCommandLine::Get(), TEXT("HomeformPackZip="), Zip);
        Check(World->Packs.Install(Zip, Pack, Error), TEXT("Install furniture"));
        World->RefreshPacks();
        auto CheckOutput = [this](float Expected)
        {
            auto* Actor = World->FindActor(SelectedId());
            TArray<URectLightComponent*> Lights;
            if (Actor) Actor->GetComponents(Lights);
            float Total = 0;
            for (auto* Rect : Lights)
            {
                Check(Rect->IntensityUnits == ELightUnits::Lumens, TEXT("Rect uses lumens"));
                Total += Rect->Intensity;
            }
            Check(!Lights.IsEmpty() && FMath::IsNearlyEqual(Total, Expected, .01f), TEXT("Total light matches inspector"));
        };
        PlaceModel(TEXT("homeform-lounge/light-channel-down-corner-100"));
        Check(ConfirmPlacementAt(FVector::ZeroVector), TEXT("Place channel"));
        SetSelectedValue(TEXT("Width"),110);
        SetSelectedValue(TEXT("Brightness"),5);
        CheckOutput(5);
        SetSelectedValue(TEXT("Width"),200);
        CheckOutput(5);
        auto* Channel = World->FindActor(SelectedId());
        auto* Outlet = Channel ? Channel->FindComponentByClass<URectLightComponent>() : nullptr;
        FVector Center;
        Check(Outlet && Channel->LightPosition(Center)
            && Channel->GetActorTransform().InverseTransformPosition(Center).Equals(FVector(0, -4.26, -.2), .01)
            && Outlet->GetRelativeRotation().Vector().Equals(-FVector::UpVector, .001)
            && FMath::Abs(Outlet->GetRelativeRotation().RotateVector(FVector::RightVector).X) > .999
            && FMath::IsNearlyEqual(Outlet->SourceWidth, 200.f / 7.f, .01f)
            && FMath::IsNearlyEqual(Outlet->SourceHeight, 1.8f, .01f)
            && Outlet->CastShadows, TEXT("Downlight stays inside the channel outlet after resizing"));
        SetSelectedValue(TEXT("Brightness"),50);
        CheckOutput(50);
        Check(World->SetPhotoEmitters(true), TEXT("Enable individual LEDs"));
        CheckOutput(50);
        TArray<URectLightComponent*> LEDs;
        if (Channel) Channel->GetComponents(LEDs);
        Check(LEDs.Num() == 120, TEXT("Two metres use 120 LEDs"));
        World->SetPhotoEmitters(false);
        CheckOutput(50);
        SetSelectedValue(TEXT("Brightness"),0);
        CheckOutput(0);
        DeleteSelected();
        PlaceBuiltin(TEXT("lightstrip"), TEXT("燈條"));
        Check(ConfirmPlacementAt(FVector::ZeroVector), TEXT("Place strip"));
        SetSelectedValue(TEXT("Width"),200);
        SetSelectedValue(TEXT("StripLumensPerMeter"),600);
        SetSelectedValue(TEXT("StripDimmer"),25);
        CheckOutput(300);
        DeleteSelected();
        PlaceModel(TEXT("homeform-lounge/paper-globe-pendant-45"));
        Check(ConfirmPlacementAt(FVector::ZeroVector), TEXT("Place paper globe"));
        auto* Globe = World->FindActor(SelectedId());
        auto* Bulb = Globe ? Globe->FindComponentByClass<UPointLightComponent>() : nullptr;
        Check(Bulb && Bulb->CastShadows && Bulb->Intensity > 0, TEXT("Paper globe respects room occlusion"));
        if (Globe)
        {
            TInlineComponentArray<UStaticMeshComponent*> Pieces(Globe);
            Check(!Pieces.IsEmpty(), TEXT("Paper globe mesh present"));
            for (auto* Piece : Pieces) Check(!Piece->CastShadow, TEXT("Paper globe projects no rings"));
        }
        DeleteSelected();
        for (const TCHAR* Id : {TEXT("homeform-lounge/daylight-roman-blind-275"), TEXT("homeform-lounge/ivory-wave-curtain-275")})
        {
            PlaceModel(Id);
            Check(ConfirmPlacementAt(FVector::ZeroVector), TEXT("Place sheer"));
            auto* Actor = World->FindActor(SelectedId());
            auto* ClothMesh = Actor ? Actor->FindComponentByClass<UStaticMeshComponent>() : nullptr;
            Check(ClothMesh && ClothMesh->CastShadow && ClothMesh->bCastVolumetricTranslucentShadow, TEXT("Sheer casts translucent shadows"));
            DeleteSelected();
        }
        UE_LOG(LogTemp, Display, TEXT("HOMEFORM_FIXTURE_COMPLETE failures=%d"), DesignFailures);
        FPlatformMisc::RequestExitWithStatus(false, DesignFailures ? 1 : 0);
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformSupportSmoke")))
    {
        if (DesignStep++ != 0) return;
        RunProject(TEXT("new:empty"));
        ShowPlan();
        FString Zip, Error;
        FHomeformPack Pack;
        FParse::Value(FCommandLine::Get(), TEXT("HomeformPackZip="), Zip);
        Check(World->Packs.Install(Zip, Pack, Error), TEXT("Install furniture for placement"));
        World->RefreshPacks();
        PlaceModel(TEXT("homeform-lounge/pale-wood-pedestal-table-90"));
        Check(ConfirmPlacementAt(FVector(-100,0,0)), TEXT("Place table"));
        PlaceModel(TEXT("homeform-lounge/metal-wall-shelf-bracket-120"));
        Check(ConfirmPlacementAt(FVector(100,0,0)), TEXT("Place shelf"));
        const FString Shelf = SelectedId();
        World->Document.SetPosition(Shelf, FVector(100,0,100));
        World->SyncItem(Shelf);
        for (const TCHAR* Toy : {TEXT("homeform-lounge/rice-boy-plush-13"), TEXT("homeform-lounge/baguette-cat-plush-25")})
        {
            PlaceModel(Toy);
            Check(ConfirmPlacementAt(FVector(-100,0,0)), TEXT("Place toy"));
            const auto Item = SelectedItem();
            if (!Item) continue;
            Check(FMath::IsNearlyEqual(AHomeDesignItem::PositionOf(Item).Z,72.5,.2), TEXT("Toy rests on table"));
            FHomeformDocument::Child(Item,TEXT("Properties"),true)->RemoveField(TEXT("rests_on_surfaces"));
            Check(RestsOnFurniture(Item), TEXT("Old saved toy inherits placement"));
            FVector P(100,0,0);
            Check(FurniturePoint(Item,P,false) && FMath::IsNearlyEqual(P.Z,105.,.2), TEXT("Move to shelf"));
            P = FVector(-100,0,0);
            Check(FurniturePoint(Item,P,false) && FMath::IsNearlyEqual(P.Z,72.5,.2), TEXT("Ignore dragged toy"));
            P = FVector(0,150,0);
            Check(!FurniturePoint(Item,P,false), TEXT("Clear floor"));
            DeleteSelected();
        }
        UE_LOG(LogTemp, Display, TEXT("HOMEFORM_SUPPORT_COMPLETE failures=%d"), DesignFailures);
        FPlatformMisc::RequestExitWithStatus(false, DesignFailures ? 1 : 0);
        return;
    }
    if (!PendingCapture.IsEmpty() && (CaptureIn -= DeltaSeconds) <= 0)
    {
        const bool LightingTest = FParse::Param(FCommandLine::Get(), TEXT("HomeformPlanLightSmoke"))
            || FParse::Param(FCommandLine::Get(), TEXT("HomeformUplightSmoke"))
            || FParse::Param(FCommandLine::Get(), TEXT("HomeformSheerSmoke"));
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots") / (PendingCapture + TEXT(".png")), !LightingTest, false);
        PendingCapture.Reset();
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformUplightSmoke")))
    {
        DesignElapsed += DeltaSeconds;
        // Allow Lumen's temporal history to clear before measuring the dark frame.
        if (DesignElapsed < (DesignStep == 7 ? 14.f : 4.f) || !PendingCapture.IsEmpty()) return;
        DesignElapsed = 0;
        static FString LampId;
        if (DesignStep == 0)
        {
            for (const auto& Value : World->Document.Items())
            {
                const auto Item = Value->AsObject();
                if (AHomeDesignItem::IsB03Uplight(Item)) LampId = FHomeformDocument::String(Item, TEXT("Id"));
                else { Item->SetBoolField(TEXT("LightEnabled"), false); Item->SetBoolField(TEXT("CurtainGlow"), false); }
            }
            World->Document.Root->SetBoolField(TEXT("LightsOnly"), true);
            World->Document.Root->SetBoolField(TEXT("RoomLightsEnabled"), true);
            World->Sync();
            bDay = bCove = bDirect = false;
            SetView(EHomeView::Walk);
            ApplyLighting();
            auto* Cam = GetWorld()->SpawnActor<ACameraActor>(FVector(193,-121,154), FRotator(13,90,0));
            Cam->GetCameraComponent()->FieldOfView = 90;
            Cam->GetCameraComponent()->bConstrainAspectRatio = false;
            CastChecked<APlayerController>(GetController())->SetViewTarget(Cam);
        }
        auto* Lamp = World->FindActor(LampId);
        if (!Lamp || Lamp->bMissingModel || !Lamp->HasLight())
        {
            Check(false, TEXT("B03 uplight model required"));
            FPlatformMisc::RequestExitWithStatus(false, 1);
            return;
        }
        if (DesignStep >= 7)
        {
            UE_LOG(LogTemp, Display, TEXT("HOMEFORM_UPLIGHT_COMPLETE failures=%d"), DesignFailures);
            FPlatformMisc::RequestExitWithStatus(false, DesignFailures ? 1 : 0);
            return;
        }
        const bool High = DesignStep >= 4;
        const bool DirectOnly = DesignStep == 1;
        const bool On = DirectOnly || DesignStep == 2 || DesignStep == 5;
        SetHighQuality(High, false);
        if (DirectOnly) World->SetUplightBounce(false);
        if (World->MasterLights() != On)
        {
            ToggleMasterLights();
            TArray<TSharedPtr<FJsonObject>> Fixtures;
            LightItems(Fixtures);
            for (const auto& Fixture : Fixtures)
            {
                Check(World->LightSwitchOn(Fixture) == On && FHomeformDocument::Boolean(Fixture, TEXT("LightEnabled"), !On) == On,
                    TEXT("Master overwrites every B03 fixture switch"));
                // Isolate the channel for the pixel comparison only after verifying the global command.
                const FString Id = FHomeformDocument::String(Fixture, TEXT("Id"));
                if (On && Id != LampId) ToggleLight(Id);
            }
        }
        Check(World->LightSwitchOn(Lamp->Data) == On, TEXT("B03 uplight follows master"));
        World->ApplyLights();
        TInlineComponentArray<URectLightComponent*> Lights(Lamp);
        double Output = 0, Bounce = 0;
        int32 Segments = 0;
        for (auto* Light : Lights)
        {
            if (Light->GetForwardVector().Z < 0) { Bounce += Light->Intensity; continue; }
            ++Segments;
            Output += Light->Intensity;
            Check(Light->GetForwardVector().Z > .999 && FMath::Abs(Light->GetRightVector().X) > .999
                && FMath::IsNearlyEqual(Light->GetComponentLocation().Z,311.,.1), TEXT("Upward along B03 channel above rim"));
        }
        Check(WalkFillIntensity() == 0 && LightsOnly() && !bDay, TEXT("No fill or sun"));
        Check(Segments == 8 && FMath::IsNearlyEqual(Output, On ? 345.1 : 0., .1), TEXT("B03 2.38 m at 145 lm/m"));
        Check(On && !High && !DirectOnly ? Bounce > 0 : Bounce == 0, TEXT("Only standard uses simulated bounce"));
        PendingCapture = FString::Printf(TEXT("b03-%s-%s"), High ? TEXT("high") : TEXT("standard"),
            DirectOnly ? TEXT("direct") : On ? TEXT("on") : (DesignStep == 0 || DesignStep == 4) ? TEXT("off") : TEXT("off-again"));
        ++DesignStep;
        CaptureIn = DesignStep == 7 ? 12.f : 3.f;
        return;
    }
    // -HomeformAiSmoke: the assistant's button and window. Uses a scratch conversation and sends nothing.
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformAiSmoke")))
    {
        DesignElapsed += DeltaSeconds;
        if (DesignElapsed < 1.6f) return;
        DesignElapsed = 0;
        const FString Dir = FPaths::ProjectSavedDir() / TEXT("Tests/Ai");
        const auto Typing = []()
        {
            const auto Focused = FSlateApplication::Get().GetKeyboardFocusedWidget();
            return Focused && Focused->GetTypeAsString().Contains(TEXT("MultiLineEditable"));
        };
        switch (DesignStep)
        {
        case 0:
            ShowOrbit();
            IFileManager::Get().MakeDirectory(*Dir, true);
            AiOwner = Auth->Account(); AiFolder = Dir;
            SelectChat({});
            break;
        case 1:
        {
            const auto Screen = GetWorld()->GetGameViewport()->GetGameViewportWidget();
            Check(Screen && Screen->HasKeyboardFocus(), TEXT("switching the view leaves the keyboard with the view, so Tab switches again"));
            bAiMenu = true;
            break;
        }
        case 2:
            Check(Typing(), TEXT("opening the assistant puts the cursor in its input"));
            ToggleAi();
            bAiBusy = true;
            break;
        case 3:
            Check(!bAiMenu && !Typing(), TEXT("closing the assistant returns the keyboard"));
            bAiBusy = false; bAiUnread = true;
            break;
        case 4: ToggleWalk(); bAiMenu = true; break;
        case 5:
            Check(!bAiUnread, TEXT("opening the assistant clears the new-answer mark"));
            Cancel();
            Check(!bAiMenu && bFreeWalk, TEXT("Esc closes the assistant before it leaves the walk"));
            break;
        case 6: TogglePhoto(); ToggleAi(); Check(!bAiMenu, TEXT("photo mode keeps the assistant away")); break;
        default:
            ResetChats();
            IFileManager::Get().DeleteDirectory(*Dir, false, true);
            UE_LOG(LogTemp, Display, TEXT("HOMEFORM_AI_COMPLETE failures=%d"), DesignFailures);
            FPlatformMisc::RequestExitWithStatus(false, DesignFailures ? 1 : 0);
            return;
        }
        PendingCapture = FString::Printf(TEXT("ai-%d"), DesignStep++);
        CaptureIn = .8f;
        return;
    }
    // -HomeformMakeSmoke -HomeformMakePhoto=<image> -HomeformMakeScript=<make-stand-in.mjs> -HomeformPackRoot=<scratch folder>:
    // furniture from the form to the room, a change, a cancel and a delete, with recorded answers instead of the AI.
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformMakeSmoke")))
    {
        using D = FHomeformDocument;
        static FString Placed, Chair;
        const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Tests/Make"));
        // The left button goes down or up over a point of the room, through Slate as from a real mouse.
        auto Mouse = [this](const FVector& Point, int32 Act)
        {
            const bool bDown = Act < 2;
            FVector2D Screen;
            Cast<APlayerController>(GetController())->ProjectWorldLocationToScreen(Point, Screen);
            const FVector2D At = GetWorld()->GetGameViewport()->GetGameViewportWidget()->GetCachedGeometry().GetAbsolutePosition() + Screen;
            auto& Slate = FSlateApplication::Get();
            TSet<FKey> Held;
            if (bDown) Held.Add(EKeys::LeftMouseButton);
            Slate.SetCursorPos(At);
            Slate.ProcessMouseMoveEvent(FPointerEvent(0, At, At, Held, EKeys::Invalid, 0, FModifierKeysState()));
            const FPointerEvent Button(0, At, At, Held, EKeys::LeftMouseButton, 0, FModifierKeysState());
            if (Act == 0) Slate.ProcessMouseButtonDownEvent(nullptr, Button); else if (Act == 2) Slate.ProcessMouseButtonUpEvent(Button);
        };
        DesignElapsed += DeltaSeconds;
        // The steps after a start wait for the run to end.
        const bool bWait = (DesignStep == 4 || DesignStep == 8) && Maker.Busy();
        if (bWait && DesignElapsed > 90) { Check(false, TEXT("the run ends")); Maker.Cancel(); }
        static bool bShown = false;
        if (bWait && !bShown && !Maker.Run.Preview.IsEmpty()) { bShown = true; PendingCapture = TEXT("make-progress"); CaptureIn = .3f; }
        if (DesignElapsed < 1.6f || bWait) return;
        DesignElapsed = 0;
        switch (DesignStep)
        {
        case 0:
        {
            FString Photo, Tool, Packs;
            Check(FParse::Value(FCommandLine::Get(), TEXT("HomeformMakePhoto="), Photo) && FParse::Value(FCommandLine::Get(), TEXT("HomeformMakeScript="), Tool)
                && FParse::Value(FCommandLine::Get(), TEXT("HomeformPackRoot="), Packs), TEXT("the check has its photo, its recorded answers and a scratch folder"));
            // Never without them: it would spend money, or touch the user's own furniture.
            if (DesignFailures) { FPlatformMisc::RequestExitWithStatus(false, 1); return; }
            IFileManager::Get().DeleteDirectory(*Dir, false, true);
            RunProject(TEXT("new:empty"));
            ShowOrbit();
            AiOwner = Auth->Account(); AiFolder = Dir;
            Maker.Open(Dir); ShowMake(true); bAiMenu = true;
            Check(!Maker.Missing().IsEmpty() && !MakeFurniture({}), TEXT("an empty form cannot be started"));
            AttachFiles({Photo});
            Check(Maker.Photos.Num() == 1 && MakeStatus.IsEmpty(), TEXT("a photo joins the form"));
            break;
        }
        case 1:
            Maker.Name = TEXT("木紋圓桌");
            Maker.Sizes = {{TEXT("w"), TEXT("90")}, {TEXT("h"), TEXT("7400")}};
            Maker.Toggle(TEXT("sit")); Maker.Toggle(TEXT("open")); Maker.Toggle(TEXT("left"));
            Check(!Maker.Functions.Contains(TEXT("open")) && Maker.Functions.Contains(TEXT("left")), TEXT("opening out and to a side exclude each other"));
            Check(Maker.Missing().Contains(TEXT("高")), TEXT("a size out of range is refused"));
            break;
        case 2:
            Maker.Sizes.Add(TEXT("h"), TEXT("74")); Maker.Toggle(TEXT("sit")); Maker.Toggle(TEXT("left")); Maker.Toggle(TEXT("support")); ++Maker.Revision;
            Check(Maker.Missing().IsEmpty(), TEXT("a round table needs a diameter and a height, and no depth"));
            break;
        case 3: Check(MakeFurniture({}) && Maker.Busy(), TEXT("start building")); break;
        case 4:
        {
            Check(Maker.Run.bOk && Maker.Built == 1 && Maker.Run.Warning.IsEmpty(), *FString::Printf(TEXT("it is built: %s %s"), *Maker.Run.Text, *Maker.Run.Warning));
            const auto* Entry = World->FindModel(Maker.ModelId());
            Check(Entry && FMath::IsNearlyEqual(Entry->Size.X, 90, 1) && FMath::IsNearlyEqual(Entry->Size.Y, 90, 1) && FMath::IsNearlyEqual(Entry->Size.Z, 74, 1), TEXT("it is in the catalogue at its size"));
            break;
        }
        case 5:
            PlaceMade();
            Check(!bAiMenu && ConfirmPlacementAt(FVector(0, 0, 0)), TEXT("put it in the room"));
            Placed = SelectedId();
            PlaceBuiltin(TEXT("chair"), TEXT("椅子")); ConfirmPlacementAt(FVector(90, 0, 0));
            Chair = SelectedId();
            Select(TEXT(""));
            Focus = FVector(0, 0, 40); OrbitDistance = 330; OrbitPitch = -22; OrbitYaw = -60;
            break;
        case 6: bAiMenu = true; break;
        case 7: Check(MakeFurniture(TEXT("桌面換成深胡桃木色")), TEXT("ask for a change")); break;
        case 8:
        {
            Check(Maker.Run.bOk && Maker.Built == 2, *FString::Printf(TEXT("the change is made: %s"), *Maker.Run.Text));
            const auto Item = World->Document.Find(Placed);
            const auto* Entry = Item ? World->FindModel(D::String(Item, TEXT("ModelId"))) : nullptr;
            Check(Entry && Entry->Id == Maker.ModelId() && Entry->GlbPath.Contains(TEXT("1.0.2")), TEXT("the one in the room is the new version"));
            break;
        }
        case 9: bAiMenu = false; Focus = FVector(0, 0, 40); OrbitDistance = 330; OrbitPitch = -22; OrbitYaw = -60; break;
        case 10:
            bAiMenu = true;
            Check(MakeFurniture(TEXT("x")), TEXT("start another change"));
            Maker.Cancel();
            Check(!Maker.Busy() && Maker.Built == 2 && World->FindModel(Maker.ModelId()), TEXT("cancelling keeps the finished version"));
            break;
        case 11:
        {
            const FString Id = Maker.Id;
            Maker.New();
            Check(Maker.Past.Num() == 1 && Maker.Load(Id) && Maker.Run.bOk && Maker.Name == TEXT("木紋圓桌"), TEXT("it can be opened again"));
            break;
        }
        case 12:
            DeleteMade();
            Check(!World->FindModel(TEXT("my-")) && !World->Installed.ContainsByPredicate([](const auto& Entry) { return FHomeformMaker::IsMine(Entry.Pack); }) && Maker.Past.IsEmpty(), TEXT("deleting removes it"));
            break;
        case 13:
            bAiMenu = false; ShowPlan();
            // As after signing in from the assistant's button.
            SetLoginVisible(true); SetLoginVisible(false);
            Check(!GetWorld()->GetGameViewport()->HideCursorDuringCapture(), TEXT("signing in leaves the pointer visible while dragging"));
            break;
        case 14: Mouse(FVector(90, 0, 40), 0); break;
        case 15:
            Check(SelectedId() == Chair, TEXT("after building, a click in the plan still selects a piece"));
            Mouse(FVector(150, 40, 40), 1);
            break;
        case 16:
            Mouse(FVector(150, 40, 40), 2);
            break;
        case 17:
        {
            const auto Item = World->Document.Find(Chair);
            Check(Item && AHomeDesignItem::PositionOf(Item).X > 120, TEXT("and a drag still moves it"));
            break;
        }
        case 18: bAiMenu = true; break;
        case 19: Mouse(FVector(-150, 0, 40), 0); break;
        case 20:
            Mouse(FVector(-150, 0, 40), 2);
            Check(!bAiMenu, TEXT("a press outside the assistant folds it away"));
            break;
        default:
            IFileManager::Get().DeleteDirectory(*Dir, false, true);
            UE_LOG(LogTemp, Display, TEXT("HOMEFORM_MAKE_COMPLETE failures=%d"), DesignFailures);
            FPlatformMisc::RequestExitWithStatus(false, DesignFailures ? 1 : 0);
            return;
        }
        PendingCapture = FString::Printf(TEXT("make-%d"), DesignStep++);
        CaptureIn = .8f;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformLibrarySmoke")))
    {
        DesignElapsed += DeltaSeconds;
        if (DesignElapsed < 1.6f) return;
        DesignElapsed = 0;
        if (DesignStep==0)
        {
            RunProject(TEXT("new:empty"));
            ShowOrbit();
            FString Zip, Error;
            FHomeformPack Pack;
            FParse::Value(FCommandLine::Get(), TEXT("HomeformPackZip="), Zip);
            Check(World->Packs.Install(Zip,Pack,Error),TEXT("Install wood for library"));
            World->RefreshPacks();
            const auto* Walnut = World->FindSurface(TEXT("homeform-wood@1.1.1/walnut-c0"));
            if (Walnut)
            {
                FHomeformSurface Earlier = *Walnut;
                Earlier.Key = TEXT("homeform-wood@1.0.0/walnut-c0");
                World->Surfaces.Add(Earlier);
                ChooseSurface(TEXT("Room.WallSurface"),Earlier.Key);
            }
        }
        if (DesignStep>5)
        {
            UE_LOG(LogTemp,Display,TEXT("HOMEFORM_LIBRARY_COMPLETE failures=%d"),DesignFailures);
            FPlatformMisc::RequestExitWithStatus(false,DesignFailures?1:0);
            return;
        }
        Check(Panel && StaticCastSharedPtr<SHomeformPanel>(Panel)->TestMaterialLibrary(DesignStep),TEXT("Material library results"));
        PendingCapture=FString::Printf(TEXT("library-%d"),DesignStep++);
        CaptureIn=.8f;
        return;
    }
    // -HomeformViewSmoke -HomeformProject=<file>: pictures of a design as it was saved, from above and in 3D.
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformViewSmoke")))
    {
        DesignElapsed += DeltaSeconds;
        if (DesignElapsed < 3.f) return;
        DesignElapsed = 0;
        if (DesignStep == 0) ShowPlan(); else if (DesignStep == 1) ShowOrbit();
        else { UE_LOG(LogTemp, Display, TEXT("HOMEFORM_VIEW_COMPLETE")); FPlatformMisc::RequestExitWithStatus(false, 0); return; }
        PendingCapture = FString::Printf(TEXT("view-%d"), DesignStep++);
        CaptureIn = 1.5f;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformFurnishSmoke")))
    {
        using D = FHomeformDocument;
        DesignElapsed += DeltaSeconds;
        if (DesignElapsed < 2.5f) return;
        DesignElapsed = 0;
        static int32 Before = 0;
        static FString Living;
        switch (DesignStep)
        {
        case 0: RunProject(TEXT("new:b9")); ShowPlan(); break;
        case 1:
        {
            Check(World->SavePath.IsEmpty() && World->SuggestedSave().EndsWith(TEXT("B9.homeform.json")), TEXT("new B9 suggests a name without selecting a save destination"));
            if (FParse::Param(FCommandLine::Get(),TEXT("HomeformNordicSmoke")))
                Check(RoomReview::NordicSmoke(*this),TEXT("B09 Nordic wall TV, lamp, curtain, rug, preview and undo"));
            const FString Brief = DesignBrief();
            FFileHelper::SaveStringToFile(Brief, *(FPaths::ProjectSavedDir() / TEXT("Tests/furnish-brief.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
            Check(Brief.Contains(TEXT("ROOMS")) && Brief.Contains(TEXT("CATALOGUE")) && Brief.Contains(TEXT("doorway|")) && Brief.Contains(TEXT("MATERIALS")), TEXT("the brief lists rooms, openings and the catalogue"));
            FVector2D Centre(0, 0);
            for (const auto& Value : World->Document.Items())
                if (D::String(Value->AsObject(), TEXT("Name")).Contains(TEXT("B9 客餐廳地板")))
                { Living = D::String(Value->AsObject(), TEXT("Id")).Left(6); Centre = FVector2D(D::Number(Value->AsObject(), TEXT("X")), D::Number(Value->AsObject(), TEXT("Z"))) * 100; }
            auto First = [this](const TCHAR* Type) { for (const auto& Entry : World->Installed) if (!AHomeformWorld::IsVariant(Entry) && D::String(Entry.Properties, TEXT("type")) == Type) return Entry.Id; return FString(); };
            const FString Sofa = First(TEXT("sofa")), Table = First(TEXT("table")), Rug = First(TEXT("rug"));
            Check(!Living.IsEmpty() && !Sofa.IsEmpty() && !Table.IsEmpty(), TEXT("the living room and furniture to try are there"));
            const auto Fixture = World->NewBuiltinItem(TEXT("light"), TEXT("Test light"));
            Fixture->SetNumberField(TEXT("X"), Centre.X / 100);
            Fixture->SetNumberField(TEXT("Z"), Centre.Y / 100);
            Fixture->SetNumberField(TEXT("Brightness"), 1.);
            const FString FixtureId = World->Document.Add(Fixture);
            Before = World->Document.Items().Num();
            const FString Spec = FString::Printf(TEXT("{\"room\":\"%s\",\"items\":[{\"model\":\"%s\",\"xCm\":%d,\"yCm\":%d,\"rotation\":180},{\"model\":\"%s\",\"xCm\":%d,\"yCm\":%d,\"rotation\":0},{\"model\":\"%s\",\"xCm\":%d,\"yCm\":%d,\"rotation\":0},{\"model\":\"%s\",\"xCm\":%d,\"yCm\":%d,\"rotation\":180},{\"model\":\"no-such-model\",\"xCm\":0,\"yCm\":0,\"rotation\":0}],\"kelvin\":2800,\"brightnessPercent\":75,\"wallColour\":\"#c9d3c0\",\"floorColour\":\"\",\"ceilingColour\":\"\",\"missing\":[{\"name\":\"TV wall\",\"widthCm\":300,\"depthCm\":40,\"heightCm\":240,\"reason\":\"none\"}],\"note\":\"n\"}"),
                *Living, *Sofa, int32(Centre.X), int32(Centre.Y) + 5000, *Table, int32(Centre.X), int32(Centre.Y), *Rug, int32(Centre.X), int32(Centre.Y), *Sofa, int32(Centre.X), int32(Centre.Y) + 5000);
            Check(DescribeFurnish(Spec).Contains(TEXT("2800 K")) && DescribeFurnish(Spec).Contains(TEXT("75%")), TEXT("light preview"));
            Check(IsFurnish(Spec) && DescribeFurnish(Spec).Contains(TEXT("TV wall")) && DescribeFurnish(Spec).Contains(TEXT("no-such-model")) && DescribeFurnish(Spec).Contains(TEXT("300 × 40 × 240")), TEXT("the plan is read and names what the catalogue lacks"));
            const FString Done = ApplyFurnish(Spec);
            const auto Tuned = World->Document.Find(FixtureId);
            Check(Tuned && D::Number(Tuned, TEXT("ColorTemperatureKelvin")) == 2800 && D::Number(Tuned, TEXT("Brightness")) == .75, TEXT("room lighting applied"));
            bool PaintedWall = false;
            for (const auto& V : World->Document.Items())
                if (D::String(V->AsObject(), TEXT("Kind")) == TEXT("wall") && D::String(V->AsObject(), TEXT("Color")) == TEXT("#c9d3c0")) PaintedWall = true;
            Check(PaintedWall, TEXT("living room wall painted"));
            UE_LOG(LogTemp, Display, TEXT("HOMEFORM_FURNISH %s"), *Done.Replace(TEXT("\n"), TEXT(" / ")));
            Check(Done.Contains(TEXT("no-such-model")) && Done.Contains(TEXT("與其他家具重疊")) && World->FindModel(Sofa) && Done.Contains(World->FindModel(Sofa)->Name), TEXT("a skipped piece is named and its conflict explained"));
            // Sofa kept inside the room, table, rug under it; the second sofa on the same spot and the unknown model are left out.
            Check(World->Document.Items().Num() == Before + (Rug.IsEmpty() ? 2 : 3), TEXT("what fits is placed, what overlaps or is unknown is not"));
            break;
        }
        case 2: ShowOrbit(); break;
        case 3:
            Check(World->Document.Undo() && World->Document.Items().Num() == Before, TEXT("one undo takes the whole plan back"));
            Changed();
            {
                auto& Doc=World->Document;
                const FString State=Doc.Serialize();
                const FString Body=FurnishBody(TEXT("test"),DesignBrief(),FString(),{TEXT("testjpeg")});
                Check(Body.Contains(TEXT("design_actions")) && Body.Contains(TEXT("input_image")) && Body.Contains(TEXT("addOpening")), TEXT("action schema and image input"));
                int32 Wall=0;
                for (int32 I=0;I<Doc.Items().Num();++I)
                {
                    const auto A=Doc.Items()[I]->AsObject();
                    if (D::String(A,TEXT("Kind"))==TEXT("wall") && !D::Boolean(A,TEXT("Locked"))) {Wall=I+1;break;}
                }
                if (!Wall) { Check(false,TEXT("no editable wall")); break; }
                const FString WallId=D::String(Doc.Items()[Wall-1]->AsObject(),TEXT("Id"));
                const FString Fixture=D::String(Doc.Items().Last()->AsObject(),TEXT("Id"));
                const auto FixtureItem=Doc.Find(Fixture);
                const FString Actions=FString::Printf(TEXT(R"json({"_scene":"%s","actions":[
                  {"op":"edit","target":"I%d","source":"","changes":[{"field":"Color","value":"#112233"}]},
                  {"op":"edit","target":"I%d","source":"","changes":[{"field":"Brightness","value":"400"},{"field":"ColorTemperatureKelvin","value":"3150"}]},
                  {"op":"add","target":"N1","source":"light","changes":[{"field":"X","value":"%.1f"},{"field":"Z","value":"%.1f"},{"field":"Name","value":"New fixture"}]},
                  {"op":"edit","target":"N1","source":"","changes":[{"field":"Name","value":"bad"},{"field":"AssetPath","value":"x"}]},
                  {"op":"add","target":"N2","source":"M999999","changes":[{"field":"X","value":"0"},{"field":"Z","value":"0"}]},
                  {"op":"add","target":"N3","source":"chair","changes":[{"field":"X","value":"8000"},{"field":"Z","value":"8000"}]}
                ],"missing":[{"name":"oak panel","quantity":2,"widthCm":60,"depthCm":2,"heightCm":240,"reason":"wall"}],"note":"test"})json"),
                    *AiSceneStamp(),Wall,Doc.Items().Num(),100*D::Number(FixtureItem,TEXT("X")),100*D::Number(FixtureItem,TEXT("Z")));
                Check(IsFurnish(Actions) && DescribeFurnish(Actions).Contains(TEXT("oak panel")) && State==Doc.Serialize(),TEXT("action preview is read-only"));
                const FString Result=ApplyFurnish(Actions);
                UE_LOG(LogTemp,Display,TEXT("HOMEFORM_ACTIONS %s"),*Result);
                Check(D::String(Doc.Find(WallId),TEXT("Color"))==TEXT("#112233") && D::Number(Doc.Find(Fixture),TEXT("Brightness"))==.5,TEXT("individual wall and lamp"));
                Check(Result.Contains(TEXT("AssetPath")) && Result.Contains(TEXT("M999999")) && Doc.Items().Num()==Before+1 && D::String(Doc.Items().Last()->AsObject(),TEXT("Name"))==TEXT("New fixture"),TEXT("rollback invalid commands and reject outside"));
                Check(ApplyFurnish(Actions).Contains(TEXT("已變更")),TEXT("stale plan rejected"));
                Check(Doc.Undo() && Doc.Serialize()==State,TEXT("undo action batch"));
                Changed();
            }

            break;
        case 4:
            RunProject(TEXT("new:empty"));
            ShowPlan();
            break;
        case 5:
        {
            auto& Doc=World->Document;
            const FString State=Doc.Serialize();
            if (FParse::Param(FCommandLine::Get(),TEXT("HomeformReviewSmoke")))
                Check(RoomReview::Smoke(*this) && State==Doc.Serialize(),TEXT("solver, preview, image measurements and original document"));
            Check(World->HasShell() && !World->Surfaces.IsEmpty(),TEXT("test shell and materials"));
            const FString Spec=FString::Printf(TEXT(R"json({"_scene":"%s","actions":[
             {"op":"edit","target":"room","source":"","changes":[{"field":"Room.WallSurface.Material","value":"T1"},{"field":"Room.WallSurface.Width","value":"140"},{"field":"Room.WallSurface.RotationDegrees","value":"90"}]},
             {"op":"addOpening","target":"N1","source":"BackWindow","changes":[{"field":"Width","value":"150"},{"field":"Center","value":"10"}]},
             {"op":"add","target":"N2","source":"chair","changes":[{"field":"X","value":"-110"},{"field":"Z","value":"0"}]},
             {"op":"duplicate","target":"N3","source":"N2","changes":[{"field":"X","value":"110"},{"field":"Z","value":"0"}]},
             {"op":"transformGroup","target":"N2,N3","source":"","changes":[{"field":"Rotation","value":"90"},{"field":"X","value":"10"}]},
             {"op":"copyGroup","target":"N2,N3","source":"","changes":[{"field":"X","value":"110"}]},
             {"op":"removeGroup","target":"N2,N3","source":"","changes":[]},
             {"op":"add","target":"N4","source":"table","changes":[{"field":"X","value":"0"},{"field":"Z","value":"0"},{"field":"Locked","value":"true"}]},
             {"op":"remove","target":"N4","source":"","changes":[]},
             {"op":"add","target":"N5","source":"chair","changes":[{"field":"X","value":"0"},{"field":"Z","value":"0"}]},
             {"op":"add","target":"N6","source":"chair","changes":[{"field":"X","value":"-170"},{"field":"Z","value":"0"}]},
             {"op":"remove","target":"N6","source":"","changes":[]}
            ],"missing":[],"note":"test"})json"),*AiSceneStamp());
            const FString Result=ApplyFurnish(Spec);
            UE_LOG(LogTemp,Display,TEXT("HOMEFORM_ACTIONS shell %s"),*Result);
            const auto Finish=D::Child(Doc.Room(),TEXT("WallSurface"));
            Check(!World->Surfaces.IsEmpty() && D::String(Finish,TEXT("Material"))==World->Surfaces[0].Key && D::Number(Finish,TEXT("Width"))==1.4 && D::Number(Finish,TEXT("RotationDegrees"))==90,TEXT("wall texture scale and angle"));
            const auto& Openings=Doc.Room()->GetArrayField(TEXT("Openings"));
            Check(Openings.Num()==1 && D::Number(Openings[0]->AsObject(),TEXT("Width"))==1.5,TEXT("shell opening"));
            Check(Doc.Items().Num()==3 && FMath::IsNearlyEqual(D::Number(Doc.Items()[0]->AsObject(),TEXT("X")),1.2) && Result.Contains(TEXT("鎖定")) && Result.Contains(TEXT("重疊")),TEXT("group rotation, copy, delete, locks and collision"));
            Check(Doc.Undo() && Doc.Serialize()==State,TEXT("shell and group undo"));
            Changed();
            break;
        }
        default:
            UE_LOG(LogTemp, Display, TEXT("HOMEFORM_FURNISH_COMPLETE failures=%d"), DesignFailures);
            FPlatformMisc::RequestExitWithStatus(false, DesignFailures ? 1 : 0);
            return;
        }
        PendingCapture = FString::Printf(TEXT("furnish-%d"), DesignStep++);
        CaptureIn = 1.2f;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformPaintSmoke")))
    {
        DesignElapsed += DeltaSeconds;
        if (DesignElapsed < 1.6f) return;
        DesignElapsed = 0;
        if (DesignStep == 0) { RunProject(TEXT("new:empty")); ShowOrbit(); }
        if (DesignStep > 3)
        {
            UE_LOG(LogTemp, Display, TEXT("HOMEFORM_PAINT_COMPLETE failures=%d"), DesignFailures);
            FPlatformMisc::RequestExitWithStatus(false, DesignFailures ? 1 : 0);
            return;
        }
        Check(Panel && StaticCastSharedPtr<SHomeformPanel>(Panel)->TestPaint(DesignStep), *FString::Printf(TEXT("paint step %d"), DesignStep));
        PendingCapture = FString::Printf(TEXT("paint-%d"), DesignStep++);
        CaptureIn = .8f;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformSheerSmoke")))
    {
        DesignElapsed += DeltaSeconds;
        if (DesignElapsed < 2.5f) return;
        DesignElapsed = 0;
        if (DesignStep == 0)
        {
            RunProject(TEXT("new:empty"));
            ShowOrbit();
            FString Zip, Error;
            FHomeformPack Pack;
            FParse::Value(FCommandLine::Get(), TEXT("HomeformPackZip="), Zip);
            Check(World->Packs.Install(Zip, Pack, Error), TEXT("Install curtains"));
            World->RefreshPacks();
            if (!bDay) ToggleDay();
            auto* Floor = NewObject<UStaticMeshComponent>(this);
            Floor->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
            Floor->SetWorldTransform(FTransform(FRotator::ZeroRotator,FVector(0,0,995),FVector(9,9,.1)));
            Floor->RegisterComponent();
            Focus = FVector(100,50,1000-World->RoomHeight()*30);
            OrbitDistance = 560; OrbitPitch = -78; OrbitYaw = 90;
            UpdateDesignCamera();
            PendingCapture = TEXT("sheer-open");
        }
        else if (DesignStep <= 2)
        {
            if (DesignStep == 2) DeleteSelected();
            PlaceModel(DesignStep == 1 ? TEXT("homeform-lounge/ivory-wave-curtain-275") : TEXT("homeform-lounge/daylight-roman-blind-275"));
            Check(ConfirmPlacementAt(FVector::ZeroVector), TEXT("Place curtain"));
            if (auto* Cloth = World->FindActor(SelectedId()))
                Cloth->SetActorLocationAndRotation(FVector(0,0,1000), FRotator(0,90,0));
            PendingCapture = DesignStep == 1 ? TEXT("sheer-wave") : TEXT("sheer-roman");
        }
        else if (DesignStep == 3)
        {
            auto* Cloth = World->FindActor(SelectedId());
            Check(Cloth != nullptr, TEXT("Hide placed curtain"));
            if (Cloth) Cloth->SetShown(false);
            PendingCapture = TEXT("sheer-hidden");
        }
        else { FPlatformMisc::RequestExitWithStatus(false, DesignFailures ? 1 : 0); return; }
        ++DesignStep;
        CaptureIn = 2.f;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformPlanLightSmoke")))
    {
        DesignElapsed += DeltaSeconds;
        if (DesignElapsed < 2.f) return;
        DesignElapsed = 0;
        switch (DesignStep++)
        {
        case 0: SetHighQuality(false, false); if (!bDay) ToggleDay(); PendingCapture = TEXT("plan-neutral-day"); break;
        case 1: ToggleDay(); PendingCapture = TEXT("plan-neutral-night"); break;
        case 2: SetHighQuality(true, false); PendingCapture = TEXT("plan-neutral-high-night"); break;
        case 3: ToggleDay(); PendingCapture = TEXT("plan-neutral-high-day"); break;
        case 4: ShowOrbit(); PendingCapture = TEXT("plan-return-orbit"); break;
        case 5: ShowPlan(); ToggleDay(); ToggleWalk(); PendingCapture = TEXT("plan-return-walk-night"); break;
        case 6: ToggleDay(); PendingCapture = TEXT("plan-return-walk-day"); break;
        case 7:
        {
            if (LightsOnly()) ToggleLightsOnly();
            if (!World->MasterLights()) ToggleMasterLights();
            Check(World->MasterLights() && WalkFillIntensity() > 0, TEXT("Start light checks with power on"));
            for (const TCHAR* Kind : {TEXT("light"), TEXT("lightstrip")})
            {
                const FString Id = World->AddItem(World->NewBuiltinItem(Kind, TEXT("Smoke light")));
                Check(!Id.IsEmpty(), TEXT("Place test fixture"));
                auto Verify = [this, Id](bool bOn)
                {
                    auto* Item = World->FindActor(Id);
                    auto* Source = Item ? Item->FindComponentByClass<ULightComponent>() : nullptr;
                    auto* Mesh = Item ? Item->FindComponentByClass<UStaticMeshComponent>() : nullptr;
                    auto* Mat = Mesh ? Mesh->GetMaterial(0) : nullptr;
                    float Glow = -1.f;
                    Check(Source && (bOn ? Source->Intensity > 0 : Source->Intensity == 0), TEXT("Fixture power"));
                    Check(Mat && Mat->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Glow")), Glow)
                        && (bOn ? Glow > 0 : Glow == 0), TEXT("LED emission follows power"));
                };
                Verify(true);
                ToggleMasterLights();
                Verify(false);
                Check(WalkFillIntensity() == 0 && bDay, TEXT("Master cuts walk fill but preserves daylight"));
                ToggleMasterLights();
                Verify(true);
                Check(WalkFillIntensity() > 0, TEXT("Master restores walk fill"));
                ToggleLight(Id);
                Verify(false);
                ToggleMasterLights();
                Verify(false);
                ToggleLight(Id);
                Verify(true);
                TArray<TSharedPtr<FJsonObject>> Fixtures;
                LightItems(Fixtures);
                for (const auto& Fixture : Fixtures)
                    Check(World->LightSwitchOn(Fixture) == (FHomeformDocument::String(Fixture, TEXT("Id")) == Id),
                        TEXT("Only the individually switched lamp is on"));
                ToggleLight(Id);
                Verify(false);
                ToggleMasterLights();
                Verify(true);
                for (const auto& Fixture : Fixtures)
                    Check(World->LightSwitchOn(Fixture), TEXT("Master powers even previously disabled lamps"));
            }
            ToggleDay();
            PendingCapture = TEXT("master-on-night");
            break;
        }
        case 8: ToggleMasterLights(); PendingCapture = TEXT("master-off-night"); break;
        default:
            UE_LOG(LogTemp, Display, TEXT("HOMEFORM_PLAN_LIGHT_COMPLETE failures=%d"), DesignFailures);
            FPlatformMisc::RequestExitWithStatus(false, DesignFailures ? 1 : 0);
            return;
        }
        const bool Plan = View == EHomeView::Plan;
        const bool Sun = !Plan && bDay;
        const auto& PP = DesignCamera->GetCameraComponent()->PostProcessSettings;
        if (bDesign)
            Check(PP.AutoExposureBias == (Sun ? -7.f : -2.f) && PP.bOverride_DynamicGlobalIlluminationMethod == Plan,
                TEXT("Drawing exposure and GI overrides"));
        int32 Sources = 0;
        for (TActorIterator<AActor> It(GetWorld()); It; ++It)
        {
            if (auto* Sky = It->FindComponentByClass<USkyLightComponent>())
            {
                Check(Sky->Intensity == (Sun ? 1.f : 0.f), TEXT("Sky intensity"));
                ++Sources;
            }
            if (It->ActorHasTag(TEXT("Day")))
                if (auto* Light = It->FindComponentByClass<UDirectionalLightComponent>())
                {
                    Check(Light->Intensity == (Sun ? 6250.f : 0.f), TEXT("Sun intensity"));
                    ++Sources;
                }
        }
        Check(Sources >= 2, TEXT("Sun and sky present"));
        CaptureIn = 1.4f;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformScenerySmoke")))
    {
        DesignElapsed += DeltaSeconds;
        if (DesignElapsed < 3.f) return;
        DesignElapsed = 0;
        if (DesignStep == 0)
        {
            RunProject(TEXT("new:empty"));
            AddRoomOpening(TEXT("Back"), true);
            FString Zip, Error;
            FHomeformPack Pack;
            FParse::Value(FCommandLine::Get(), TEXT("SceneryZip="), Zip);
            Check(World->Packs.Install(Zip, Pack, Error), TEXT("Install scenery"));
            World->RefreshPacks();
            Check(World->Panoramas.Num() == 2, TEXT("Shymkent and Maldives"));
            World->Document.Root->SetNumberField(TEXT("PanoramaYaw"), 90);
            if (!World->Panoramas.IsEmpty()) SelectPanorama(World->Panoramas[0].Id);
            PendingCapture = TEXT("landscape-panel");
            CaptureIn = 1.7f;
            ++DesignStep;
            return;
        }
        if (DesignStep == 1)
        {
            // Use the same back window and camera position as the previous city.
            const FString City = TEXT("homeform-landscapes/hotel_rooftop_balcony");
            World->Document.Root->SetNumberField(TEXT("PanoramaYaw"), 114);
            SelectPanorama(City);
            Check(bDay && World->PanoramaPreview(), TEXT("City panorama loaded"));
            if (bDesign) ToggleWalk();
            SetActorLocation(FVector(0, -135, FreeHeight));
            Controller->SetControlRotation(FRotator(0, -90, 0));
            PendingCapture = TEXT("shymkent-level");
        }
        else if (DesignStep == 2)
        {
            Check(GetActorLocation().Equals(FVector(0, -135, FreeHeight), .1), TEXT("Same window viewpoint"));
            Controller->SetControlRotation(FRotator(-28, -90, 0));
            PendingCapture = TEXT("shymkent-down");
        }
        else if (DesignStep == 3)
        {
            World->Document.Root->SetNumberField(TEXT("PanoramaYaw"), 0);
            SelectPanorama(TEXT("homeform-landscapes/maldives"));
            Check(World->PanoramaPreview() && World->PanoramaPreview()->GetSizeX() == 8192, TEXT("8K Maldives loaded"));
            Controller->SetControlRotation(FRotator(0, -90, 0));
            PendingCapture = TEXT("maldives-level");
        }
        else if (DesignStep == 4)
        {
            Controller->SetControlRotation(FRotator(-28, -90, 0));
            PendingCapture = TEXT("maldives-down");
        }
        else if (DesignStep == 5)
        {
            World->Document.Root->SetNumberField(TEXT("PanoramaYaw"), -90);
            World->ApplyPanorama();
            Controller->SetControlRotation(FRotator(-12, -90, 0));
            PendingCapture = TEXT("maldives-seam");
        }
        else if (DesignStep == 6)
        {
            ToggleDay();
            PendingCapture = TEXT("landscape-night");
        }
        else
        {
            UE_LOG(LogTemp, Display, TEXT("HOMEFORM_SCENERY_COMPLETE failures=%d"), DesignFailures);
            FPlatformMisc::RequestExitWithStatus(false, DesignFailures ? 1 : 0);
        }
        CaptureIn = 1.7f;
        ++DesignStep;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformPhotoSmoke")))
    {
        DesignElapsed += DeltaSeconds;
        if (DesignElapsed < 3.f || Warmup || !PendingPhoto.IsEmpty()) return;
        DesignElapsed = 0;
        switch (DesignStep++)
        {
        case 0:
        {
            RequestProject(TEXT("new:empty"));
            if (PendingProject == TEXT("new:empty")) ConfirmProject(false);
            SetRoomValue(TEXT("Width"), 540);
            SetRoomValue(TEXT("Depth"), 500);
            FString MaterialFolder;
            if (FParse::Value(FCommandLine::Get(), TEXT("HomeformMaterialTest="), MaterialFolder))
            {
                InspectPack(MaterialFolder / TEXT("Homeform-wood-1.0.0.zip"));
                InstallPendingPack();
            }
            InspectPack(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("SourceAssets/model-packs/sofa")));
            InstallPendingPack();
            InspectPack(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("SourceAssets/model-packs/lounge")));
            InstallPendingPack();
            World->RefreshPacks();
            ClearSelection();
            ChooseSurface(TEXT("Room.FloorSurface"), TEXT("homeform-wood@1.0.0/oak_wood_planks"));
            CycleSurface(TEXT("Room.WallSurface"));
            AddRoomOpening(TEXT("Left"), true);
            auto Place = [&](const TCHAR* Name, double X, double Y)
            {
                PlaceModel(FString(TEXT("homeform-lounge/")) + Name);
                Check(ConfirmPlacementAt(FVector(X, Y, 0)), Name);
            };
            PlaceModel(TEXT("homeform-sofa/soft-sofa-charcoal-230"));
            Check(ConfirmPlacementAt(FVector(0, -170, 0)), TEXT("standalone sofa"));
            Place(TEXT("reference-coffee-table-oak-110"), 0, -48);
            Place(TEXT("floor-lamp-blue-182"), 145, -170);
            Place(TEXT("reference-indoor-tree-150"), -170, -168);
            Place(TEXT("corduroy-swivel-chair-orange-63"), -142, -38);
            RotateSelected(105);
            FString Poster;
            if (FParse::Value(FCommandLine::Get(), TEXT("HomeformPoster="), Poster))
            {
                InspectPack(Poster);
                Check(bPendingPack && PendingPack.Models.Num() == 1, TEXT("wall art pack validated"));
                InstallPendingPack();
                World->RefreshPacks();
                PlaceModel(TEXT("homeform-art/white-dog"));
                Check(ConfirmPlacementAt(FVector(0,-245,0)), TEXT("wall art placed"));
                const auto* Art = World->FindActor(SelectedId());
                Check(Art && !Art->bMissingModel && Art->FinishLabels.Num() == 2 &&
                      FMath::IsNearlyEqual(SelectedValue(TEXT("Y")),135.,.01), TEXT("framed print has two slots and correct elevation"));
            }
            ClearSelection();
            SetHighQuality(false, false);
            ToggleWalk();
            SetActorLocation(FVector(112, 185, 160));
            Controller->SetControlRotation(FRotator(-12, -110, 0));
            TogglePhoto();
            Check(bPhoto && bHighQuality && GetActorLocation().Equals(FVector(112,185,160)), TEXT("photo mode preserves eye and enables Lumen"));
            ChangePhotoSetting(0, 1);
            ChangePhotoSetting(1, 1);
            ChangePhotoSetting(3, 1);
            ChangePhotoSetting(7, 1);
            Check(FMath::IsNearlyZero(GetControlRotation().Pitch) && FocusCm == 50 && Exposure == 1, TEXT("level, focus and exposure"));
            ChangePhotoSetting(8, 1);
            Lens = 3;
            ApplyPhoto();
            PhotoBookmark(true);
            AdjustFreeHeight(-40);
            ChangePhotoSetting(0, 1);
            PhotoBookmark(false);
            Check(Lens == 3 && FreeHeight == 160 && HasPhotoBookmark(), TEXT("bookmark restores lens and height"));
            FHomeformDocument Reload;
            Check(Reload.LoadJson(FHomeformDocument::ToString(World->Document.Root)) && Reload.Root->HasTypedField<EJson::Object>(TEXT("PhotoView1")), TEXT("project round trip keeps camera bookmark"));
            AdjustFreeHeight(-30);
            Controller->SetControlRotation(FRotator(-12, -110, 0));
            PendingCapture = !Poster.IsEmpty() ? TEXT("poster-controls") : TEXT("photo-controls");
            CaptureIn = 1.f;
            break;
        }
        case 1: case 2: case 3:
            if (DesignStep > 2) Check(Notice.StartsWith(TEXT("已輸出")), TEXT("PNG was saved"));
            PhotoSize = DesignStep - 2;
            ShootPhoto();
            break;
        default:
            Check(Notice.StartsWith(TEXT("已輸出")), TEXT("4K PNG was saved"));
            if (DesignStep == 5 && World->FindModel(TEXT("homeform-art/white-dog")))
            {
                AdjustFreeHeight(158.245 - FreeHeight);
                SetActorLocation(FVector(0,-140,FreeHeight));
                Controller->SetControlRotation(FRotator(0,-90,0));
                Lens = 4;
                PhotoSize = 0;
                ApplyPhoto();
                ShootPhoto();
                return;
            }
            Cancel();
            Check(!bPhoto && bFreeWalk && !bHighQuality && FindComponentByClass<UCameraComponent>()->FieldOfView == 80.f, TEXT("Esc restores walk and prior quality"));
            bDesignSmoke = false;
            UE_LOG(LogTemp, Display, TEXT("HOMEFORM_PHOTO_COMPLETE failures=%d"), DesignFailures);
            FPlatformMisc::RequestExitWithStatus(false, DesignFailures ? 1 : 0);
        }
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformFillSmoke")))
    {
        DesignElapsed += DeltaSeconds;
        if (DesignElapsed < 4.f) return;
        DesignElapsed = 0;
        switch (DesignStep++)
        {
        case 0:
            RequestProject(TEXT("new:empty"));
            if (PendingProject == TEXT("new:empty")) ConfirmProject(false);
            ShowOrbit();
            SetHighQuality(false, false);
            Check(World->HasShell() && View == EHomeView::Orbit && !bHighQuality && !LightsOnly(), TEXT("standard orbit with ordinary lighting"));
            PendingCapture = TEXT("fill-standard");
            break;
        case 1:
            OrbitYaw += 180;
            UpdateDesignCamera();
            PendingCapture = TEXT("fill-reverse");
            break;
        case 2:
            OrbitYaw -= 180;
            UpdateDesignCamera();
            ToggleLightsOnly();
            PendingCapture = TEXT("fill-only");
            break;
        case 3:
            ToggleLightsOnly();
            SetHighQuality(true, false);
            SetHighQuality(false, false);
            PendingCapture = TEXT("fill-restored");
            break;
        case 4:
            if (bDay) ToggleDay();
            if (World->MasterLights()) ToggleMasterLights();
            ShowPlan();
            ShowOrbit();
            ToggleLightsOnly();
            ToggleLightsOnly();
            PendingCapture = TEXT("fill-master-off");
            break;
        case 5:
            SetHighQuality(true, false);
            PendingCapture = TEXT("fill-master-off-high");
            break;
        case 6:
            ToggleLightsOnly();
            PendingCapture = TEXT("fill-master-off-only");
            break;
        default:
            bDesignSmoke = false;
            UE_LOG(LogTemp, Display, TEXT("HOMEFORM_FILL_COMPLETE failures=%d"), DesignFailures);
            FPlatformMisc::RequestExitWithStatus(false, DesignFailures ? 1 : 0);
            return;
        }
        float FillPower = DesignFill ? DesignFill->GetLightComponent()->Intensity : 0.f;
        TInlineComponentArray<UDirectionalLightComponent*> Fills(DesignCamera);
        for (const auto* Fill : Fills) FillPower += Fill->Intensity;
        Check(LightsOnly() ? FillPower == 0.f : FillPower > 0.f, TEXT("Orbit fill follows B"));
        if (DesignStep >= 5) Check(!World->MasterLights() && WalkFillIntensity() == 0.f, TEXT("No power restored by editing fill"));
        CaptureIn = 1.5f;
        return;
    }
    const float Waits[] = { 12.f, 14.f, 8.f, 8.f, 8.f, 8.f, 8.f, 6.f, 8.f, 8.f, 8.f };
    DesignElapsed += DeltaSeconds;
    if (DesignStep > 10 || DesignElapsed < Waits[DesignStep]) return;
    DesignElapsed = 0;
    auto Capture = [](const TCHAR* Name) { PendingCapture = Name; CaptureIn = 2.5f; };
    if (!World || !World->Document.Root)
    {
        UE_LOG(LogTemp, Error, TEXT("HOMEFORM_DESIGN_FAILED project did not load: %s"), *Notice);
        FPlatformMisc::RequestExitWithStatus(false, 1); bDesignSmoke = false; return;
    }
    auto& Document = World->Document;
    const int32 Total = World->BakedTotal();
    const TCHAR* SofaModel = TEXT("homeform-sofa/soft-sofa-charcoal-230");
    // However many models the lounge pack lists today. Read from the pack when it is
    // inspected, so the pack can grow without this test being told.
    static int32 LoungeModels = 0;
    switch (DesignStep++)
    {
    case 0:
    {
        Check(Total == 152 && World->BakedBound() == Total, TEXT("all pre-built blocks are bound to project items"));
        SmokeBaked = World->BakedActive();
        SmokeRuntime = World->RuntimeStructures();
        Check(SmokeBaked > 0 && SmokeBaked < Total && SmokeRuntime > 0, TEXT("B9 combines joined walls with pre-built geometry"));
        Check(View == EHomeView::Plan && bDesign, TEXT("the project opens on its plan"));
        Check(World->Installed.IsEmpty(), TEXT("no furniture is offered before a pack is installed"));

        FString MaterialFolder;
        if (FParse::Value(FCommandLine::Get(), TEXT("HomeformMaterialTest="), MaterialFolder))
        {
            for (const TCHAR* Slug : { TEXT("wood"), TEXT("tiles"), TEXT("walls") })
            {
                InspectPack(MaterialFolder / FString::Printf(TEXT("Homeform-%s-1.0.0.zip"), Slug));
                Check(bPendingPack && PendingPack.MaterialCount == 10, TEXT("residential material ZIP validates"));
                InstallPendingPack();
            }
            World->RefreshPacks();
            Check(World->Surfaces.Num() == 32 && World->Installed.IsEmpty(), TEXT("30 additional finishes persist separately from furniture"));
        }
        const FString Lounge = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("SourceAssets/model-packs/lounge"));
        InspectPack(Lounge);
        LoungeModels = bPendingPack ? PendingPack.Models.Num() : 0;
        Check(bPendingPack && PendingPack.Id == TEXT("homeform-lounge") && LoungeModels > 0
            && !IFileManager::Get().DirectoryExists(*(World->Packs.Root / TEXT("homeform-lounge"))), TEXT("a pack is checked and shown before anything is written"));
        InstallPendingPack();
        Check(World->Installed.Num() == LoungeModels && !World->FindModel(SofaModel), TEXT("lounge no longer includes sofas"));
        InspectPack(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("SourceAssets/model-packs/sofa")));
        const int32 SofaModels = bPendingPack ? PendingPack.Models.Num() : 0;
        InstallPendingPack();
        const auto* Sofa = World->FindModel(SofaModel);
        Check(World->Installed.Num() == LoungeModels + SofaModels && Sofa && !Sofa->MeshPath.IsEmpty(), TEXT("installing the pack offers its models with their prepared meshes"));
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
        Check(SelectedHasLight() && World->LightSwitchOn(SelectedItem()), TEXT("placed lamp carries its own power"));
        {
            const double Mount = SelectedValue(TEXT("Mount")), Shade = SelectedValue(TEXT("ShadeDiameter"));
            SetSelectedValue(TEXT("Cord"), 90);
            Check(FMath::IsNearlyEqual(SelectedValue(TEXT("Cord")), 90.0, .1) && FMath::IsNearlyEqual(SelectedValue(TEXT("Mount")), Mount, .1) && FMath::IsNearlyEqual(SelectedValue(TEXT("ShadeDiameter")), Shade, .1),
                TEXT("a pendant's cord lengthens while its ceiling mount and shade stay"));
            FVector2D Screen; FString Text;
            Check(LightMarker(Screen, Text) && Text.Contains(TEXT("光源")), TEXT("a selected lamp marks where its light comes from"));
            SetSelectedText(TEXT("LightSwitchName"), TEXT("餐桌吊燈"));
            TArray<TSharedPtr<FJsonObject>> Lamps;
            LightItems(Lamps);
            Check(Lamps.Num() >= 1 && SelectedText(TEXT("LightSwitchName")) == TEXT("餐桌吊燈"), TEXT("lamps are listed as switches and can be named"));
        }
        PlaceBuiltin(TEXT("table"), TEXT("桌子"));
        ConfirmPlacementAt(FVector(-300, 340, 0));
        Check(World->FindActor(SelectedId()) && FHomeformDocument::String(SelectedItem(), TEXT("Kind")) == TEXT("table"), TEXT("a built-in table can be placed"));
        if (World->Surfaces.Num() >= 2)
        {
            const FString Top = TEXT("PartFinishes.Top.Surface"), Legs = TEXT("PartFinishes.Legs.Surface");
            const FString A = World->Surfaces[0].Key, B = World->Surfaces[1].Key;
            auto CountMaps = [&](const FString& Key)
            {
                int32 Matches = 0;
                const auto* Surface = World->FindSurface(Key);
                auto* Expected = Surface ? FHomeformPackStore::SurfaceMap(Surface->Color, true) : nullptr;
                auto* Furniture = World->FindActor(SelectedId());
                if (!Expected || !Furniture) return 0;
                TArray<UStaticMeshComponent*> Meshes;
                Furniture->GetComponents(Meshes);
                for (auto* Mesh : Meshes)
                    for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
                    {
                        UTexture* Map = nullptr;
                        auto* Mat = Mesh->GetMaterial(Slot);
                        if (Mat && Mat->GetTextureParameterValue(FMaterialParameterInfo(TEXT("ColorMap")), Map) && Map == Expected) ++Matches;
                    }
                return Matches;
            };
            ChooseSurface(Top, A);
            ChooseSurface(Legs, B);
            Check(CountMaps(A) == 1 && CountMaps(B) == 4, TEXT("tabletop and four legs have separate finishes"));
            ChooseSurface(Top, FString());
            Check(CountMaps(A) == 0 && CountMaps(B) == 4, TEXT("resetting tabletop preserves the legs"));
            UndoEdit();
            Check(CountMaps(A) == 1 && CountMaps(B) == 4, TEXT("undo restores tabletop independently"));
            const FString TableId = SelectedId();
            DuplicateSelected();
            const FString OtherTable = SelectedId();
            Check(!OtherTable.IsEmpty() && OtherTable != TableId, TEXT("table duplicate has its own identity"));
            if (!OtherTable.IsEmpty() && OtherTable != TableId)
            {
                ChooseSurface(Legs, A);
                Check(CountMaps(A) == 5, TEXT("a duplicate can be refinished separately"));
                Select(TableId);
                Check(CountMaps(A) == 1 && CountMaps(B) == 4, TEXT("the original table retains both finishes"));
                Document.Remove(OtherTable);
                Changed();
            }
            const auto* Round = World->FindModel(TEXT("homeform-lounge/round-table-oak-black-105"));
            Check(Round != nullptr, TEXT("round table available for material test"));
            if (Round)
            {
                const FString Id = Document.Add(World->NewModelItem(*Round));
                Changed();
                Select(Id);
                ChooseSurface(TEXT("PartFinishes.mat_0.Surface"), A);
                ChooseSurface(TEXT("PartFinishes.mat_1.Surface"), B);
                Check(CountMaps(A) == 1 && CountMaps(B) == 1, TEXT("prepared round table supports separate slots"));
                World->bPreferPackFiles = true;
                World->RefreshPacks(); Changed();
                Check(CountMaps(A) == 1 && CountMaps(B) == 1, TEXT("runtime GLB restores both slots"));
                Document.Remove(Id);
                World->bPreferPackFiles = false;
                World->RefreshPacks(); Changed();
                Select(TableId);
            }
        }
        Select(SmokeSofa);
        {
            TArray<FHomeClearance> Gaps;
            Clearances(Gaps);
            Check(Gaps.Num() >= 2, TEXT("the gaps from a selected piece to the walls are measured"));
            if (!Gaps.IsEmpty())
            {
                const FString Field = FString::Printf(TEXT("Clear%d"), Gaps[0].Side);
                SetSelectedValue(Field, 25);
                Check(FMath::IsNearlyEqual(SelectedValue(Field), 25.0, .2), TEXT("typing a gap moves the piece to that distance from the wall"));
                UndoEdit();
            }
            SetSelectedFlag(TEXT("Properties.can_sit"), false);
            Check(!SelectedFlag(TEXT("Properties.can_sit"), true), TEXT("furniture properties can be edited"));
            UndoEdit();
            Check(SelectedFlag(TEXT("Properties.can_sit")), TEXT("a property edit can be undone"));
            SetSelectedText(TEXT("Name"), TEXT("客廳沙發"));
            Check(SelectedText(TEXT("Name")) == TEXT("客廳沙發"), TEXT("a piece can be renamed"));
            TArray<FHomeRoomGroup> Groups;
            ObjectGroups(Groups);
            int32 Listed = 0;
            for (const auto& Group : Groups) Listed += Group.Items.Num();
            Check(Groups.Num() > 3 && Listed == Document.Items().Num(), TEXT("every piece is listed under a room"));
        }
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
        Check(World->FindActor(Wall) && !World->UsesBaked(Wall), TEXT("an edited wall is rebuilt and its pre-built block retired"));
        UndoEdit(); UndoEdit();
        Check(Document.StructuresLocked() && World->RuntimeStructures() == SmokeRuntime && World->BakedActive() == SmokeBaked, TEXT("undo restores the wall and the lock"));
        const int32 Count = Document.Items().Num(), Actors = World->RuntimeActors();
        PlaceBuiltin(TEXT("wall"), TEXT("牆"));
        ConfirmPlacementAt(FVector(900, 0, 0));
        Check(World->RuntimeStructures() >= SmokeRuntime && World->FindActor(SelectedId()) && Document.Items().Num() == Count + 1, TEXT("a new wall can be drawn on the ground"));
        UndoEdit();
        Check(World->RuntimeStructures() == SmokeRuntime && Document.Items().Num() == Count, TEXT("undo takes the new wall away"));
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
        const int32 BeforeWalk = Document.Items().Num();
        ToggleWalk();
        Check(bFreeWalk && !IsPlacing() && Document.Items().Num() == BeforeWalk, TEXT("free walk requires no person"));
        Cancel();
        PlaceBuiltin(TEXT("person"), TEXT("人物 170 cm"));
        Check(!ConfirmPlacementAt(FVector(2500, 2500, 0)) && IsPlacing(), TEXT("a person cannot be set down off the floor"));
        Check(ConfirmPlacementAt(FVector(-100, 250, 0)), TEXT("a person can be set down on free floor"));
        SmokePerson = SelectedId();
        SetSelectedValue(TEXT("Height"), 187);
        EnterWalk(SmokePerson);
        Check(View == EHomeView::Walk && WalkPersonId == SmokePerson && !bDesign, TEXT("the view switches to the person's eyes"));
        Check(FMath::IsNearlyEqual(FindComponentByClass<UCameraComponent>()->GetRelativeLocation().Z, 88.0, .01), TEXT("187 cm standing eyes scale by ten percent"));
        Check(GetActorLocation().Z > 80 && GetActorLocation().Z < 100 && FVector::Dist2D(GetActorLocation(), FVector(-100, 250, 0)) < 2, TEXT("the walker stands where the person was placed"));
        const auto* Body = World->FindActor(SmokePerson);
        Check(Body && Body->IsHidden(), TEXT("the person's own body is not drawn"));
        SmokeGoal = FVector(-300, 240, 0);
        Check(WalkTo(SmokeGoal) && IsPathing(), TEXT("a click on the floor finds a path"));
        // The master cuts the camera fill without changing the saved lighting mode.
        if (!World->MasterLights()) ToggleMasterLights();
        ToggleMasterLights();
        Check(!LightsOnly() && WalkFillIntensity() == 0 && !World->MasterLights(), TEXT("master cuts fill at the placed person"));
        Capture(TEXT("design-03-walk"));
        break;
    }
    case 3:
    {
        UE_LOG(LogTemp, Display, TEXT("HOMEFORM_DESIGN_WALKED to=%s"), *GetActorLocation().ToString());
        Check(!IsPathing() && FVector::Dist2D(GetActorLocation(), SmokeGoal) < 30, TEXT("the person walks around the furniture to the clicked spot"));
        ToggleMasterLights();
        ToggleLightsOnly();
        Check(LightsOnly() && WalkFillIntensity() == 0, TEXT("lights only removes the fill light"));
        Check(Sit(World->FindActor(SmokeSofa)) && bSeated && GetCharacterMovement()->MovementMode == MOVE_None, TEXT("the player can sit on the sofa"));
        if (const auto* Seat = World->FindActor(SmokeSofa))
            Check(FMath::IsNearlyEqual(FindComponentByClass<UCameraComponent>()->GetComponentLocation().Z, Seat->SeatHeight() + 77.0, .5), TEXT("187 cm seated eyes scale above the sofa"));
        Cancel();
        const FString SeatedState = FHomeformDocument::ToString(Document.Find(SmokePerson));
        const auto* Sofa = World->FindActor(SmokeSofa);
        const FVector Front = Sofa ? Sofa->GetActorLocation() + Sofa->Facing() * (AHomeDesignItem::SizeOf(Sofa->Data).Y / 2 + 35) : FVector::ZeroVector;
        const FString Obstacle = Document.Add(World->NewBuiltinItem(TEXT("table"), TEXT("Seat blocker")));
        Document.SetPosition(Obstacle, Front);
        Changed();
        ToggleWalk();
        const auto* Reference = World->FindActor(SmokePerson);
        Check(bFreeWalk && Reference && GetCapsuleComponent()->GetCollisionEnabled() == ECollisionEnabled::NoCollision && !Reference->IsHidden(), TEXT("ghost camera leaves seated person visible"));
        ZoomOut();
        SetActorLocation(FVector(Front.X, Front.Y, FreeHeight));
        Forward(1);
        TickWalk();
        Forward(0);
        const FVector SavedEye = GetActorLocation();
        Check(FVector::Dist2D(SavedEye, Front) > 0 && FMath::IsNearlyEqual(SavedEye.Z, 155.), TEXT("free camera moves over table at chosen height"));
        Cancel();
        ToggleWalk();
        Check(GetActorLocation().Equals(SavedEye), TEXT("free camera resumes at saved position"));
        Cancel();
        Check(SeatedState == FHomeformDocument::ToString(Document.Find(SmokePerson)), TEXT("free walk preserves seated reference"));
        Check(!CanStandAt(FVector2D(Front), Front.Z), TEXT("table blocks the old standing spot"));
        Check(EnterWalk(SmokePerson) && bSeated, TEXT("seated view opens with a table in front"));
        Cancel();
        Check(SeatedState == FHomeformDocument::ToString(Document.Find(SmokePerson)), TEXT("exiting seated view preserves seat and position"));
        Document.Remove(Obstacle);
        Changed();
        Check(EnterWalk(SmokePerson) && bSeated, TEXT("person remains seated on re-entry"));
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
        ToggleLightsOnly();
        Check(!LightsOnly() && WalkFillIntensity() > 0, TEXT("ordinary lighting brings the fill light back"));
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
    case 6:
    {
        World->bPreferPackFiles = false;
        World->RefreshPacks(); Changed();
        const int32 Offered = World->Installed.Num();
        RemovePack(TEXT("homeform-lounge"));
        Check(World->Installed.Num() == Offered && RemovalCandidate == TEXT("homeform-lounge"), TEXT("removing a pack asks first"));
        RemovePack(TEXT("homeform-lounge"));
        const auto* Sofa = World->FindActor(SmokeSofa);
        Check(World->FindModel(SofaModel) && World->Installed.Num() == Offered - LoungeModels, TEXT("removing lounge keeps the standalone sofa"));
        Check(Sofa && !Sofa->bMissingModel, TEXT("furniture already placed keeps its prepared model"));
        break;
    }
    case 7:
    {
        // A plain rectangular room, drawn from the Room record alone.
        ShowPlan();
        RequestProject(TEXT("new:empty"));
        Check(PendingProject == TEXT("new:empty"), TEXT("unsaved work is not dropped without asking"));
        ConfirmProject(false);
        Check(World->HasShell() && World->Document.Items().Num() == 0 && World->BakedActive() == 0 && World->FindActor(AHomeformWorld::ShellId()), TEXT("a new empty room draws its own shell"));
        Check(View == EHomeView::Plan && World->SavePath.IsEmpty(), TEXT("a new room has no file until it is saved"));
        {
            auto Segment = World->NewBuiltinItem(TEXT("wall"), TEXT("Joint"));
            Segment->SetNumberField(TEXT("X"), 0);
            Segment->SetNumberField(TEXT("Z"), 0);
            FString First = Document.Add(Segment);
            Segment->SetNumberField(TEXT("Rotation"), UE_DOUBLE_HALF_PI);
            const FString Second = Document.Add(Segment);
            Changed();
            auto Pieces = [&]()
            {
                TArray<UStaticMeshComponent*> Result;
                for (const FString& Id : { First, Second })
                    if (auto* Actor = World->FindActor(Id))
                    {
                        TArray<UStaticMeshComponent*> Components;
                        Actor->GetComponents(Components);
                        Result.Append(Components);
                    }
                return Result;
            };
            const auto Original = Pieces();
            double Volume = 0;
            for (auto* Piece : Original)
            {
                const FVector Scale = Piece->GetRelativeScale3D();
                Volume += Scale.X * Scale.Y * Scale.Z;
            }
            const FVector Size = AHomeDesignItem::SizeOf(Segment) / 100;
            Check(Original.Num() == 3 && FMath::IsNearlyEqual(Volume, (2 * Size.X - Size.Y) * Size.Y * Size.Z, .0001), TEXT("crossing walls share the intersection exactly once"));
            const FString Table = Document.Add(World->NewBuiltinItem(TEXT("table"), TEXT("Overlap")));
            Document.SetPosition(Table, FVector::ZeroVector);
            Changed();
            Check(Pieces() == Original, TEXT("overlapping furniture reuses all wall components"));
            Document.Remove(Table);
            Document.Remove(Second);
            Changed();
            Check(Pieces().Num() == 1 && FMath::IsNearlyEqual(Pieces()[0]->GetRelativeScale3D().X, Size.X, .001), TEXT("removing a crossing restores the complete wall"));
            const FString Pillar = Document.Add(World->NewBuiltinItem(TEXT("column"), TEXT("柱子")));
            Changed();
            Check(Pieces().Num() == 2 && FMath::IsNearlyEqual(Pieces()[0]->GetRelativeScale3D().X, (Size.X - .5) / 2, .001), TEXT("column removes the shared section of a wall"));
            Document.SetPosition(Pillar, FVector(180,0,0));
            Changed();
            Check(Pieces().Num() == 1 && FMath::IsNearlyEqual(Pieces()[0]->GetRelativeScale3D().X, Size.X, .001), TEXT("moving a column restores the wall"));
            Document.Remove(First);
            Changed();
            const double CeilingCm = World->RoomHeight() * 100;
            PlaceBuiltin(TEXT("beam"), TEXT("橫樑"));
            Check(ConfirmPlacementAt(FVector::ZeroVector) && FMath::IsNearlyEqual(SelectedValue(TEXT("Y")), CeilingCm - 40., .01), TEXT("new beam is mounted to ceiling"));
            First = SelectedId();
            SetSelectedValue(TEXT("Height"), 35);
            Check(FMath::IsNearlyEqual(SelectedValue(TEXT("Y")), CeilingCm - 35, .01) && CanStandAt(FVector2D::ZeroVector, 0), TEXT("beam grows downward and leaves standing clearance"));
            Document.SetRoomHeight(3.2);
            Changed();
            Check(FMath::IsNearlyEqual(SelectedValue(TEXT("Y")), 285., .01) && FMath::IsNearlyEqual(AHomeDesignItem::SizeOf(Document.Find(Pillar)).Z,320.,.01), TEXT("ceiling moves beam and stretches column"));
            Document.SetPosition(Pillar, FVector::ZeroVector);
            Changed();
            Check(Pieces().Num() == 2, TEXT("beam is cut at a column"));
            Document.Remove(Pillar);
            Changed();
            Check(Pieces().Num() == 1, TEXT("removing column restores beam"));
            FHomeformDocument BeamCopy;
            Check(BeamCopy.LoadJson(Document.Serialize()) && FMath::IsNearlyEqual(AHomeDesignItem::PositionOf(BeamCopy.Find(First)).Z, 285., .01), TEXT("ceiling beam survives reload"));
            PlaceBuiltin(TEXT("table"), TEXT("樑下桌"));
            Check(ConfirmPlacementAt(FVector::ZeroVector), TEXT("table placed below beam"));
            const FString UnderBeam = SelectedId();
            ClearSelection();
            Check(PickAt(FVector(0,0,500), FVector::DownVector) == UnderBeam, TEXT("plan picks furniture below overhead beam"));
            Document.Remove(UnderBeam);
            Document.Remove(First);
            Document.SetRoomHeight(CeilingCm / 100);
            Changed();
        }
        SetRoomValue(TEXT("Width"), 640);
        SetRoomValue(TEXT("Height"), 300);
        Check(FMath::IsNearlyEqual(RoomValue(TEXT("Width")), 640.0, .01) && FMath::IsNearlyEqual(World->RoomHeight(), 3.0, .001), TEXT("the room can be resized"));
        SetProjectName(TEXT("測試房間"));
        PlaceBuiltin(TEXT("sofa"), TEXT("沙發"));
        Check(ConfirmPlacementAt(FVector(0, 60, 0)), TEXT("furniture stands on the new room's floor"));
        const FString RoomSofa = SelectedId();
        PlaceBuiltin(TEXT("person"), TEXT("人物 170 cm"));
        Check(ConfirmPlacementAt(FVector(-120, -60, 0)), TEXT("a person can stand in the new room"));
        const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Tests/empty-room.homeform.json"));
        Check(World->SaveAs(File) && !World->Document.IsDirty() && World->SavePath == File, TEXT("the new room saves under a chosen name"));
        FHomeformDocument Reloaded;
        Check(Reloaded.Load(File) && Reloaded.Items().Num() == 2 && FHomeformDocument::String(Reloaded.Root, TEXT("Name")) == TEXT("測試房間"), TEXT("the saved room reloads with its name and contents"));
        {
            const FString Person = SelectedId();
            const auto* Body = World->FindActor(Person);
            Check(Body && !Body->bMissingModel && Body->GetComponentsBoundingBox().GetSize().Z > 165, TEXT("a person is drawn with the prepared standing figure"));
            Document.BeginChange(); Document.SetPosition(Person, FVector(-60, -20, 0)); Document.CommitChange(); Changed();
            Check(SitPerson(Person) && SelectedSeated(), TEXT("a person beside a sofa can sit on it"));
            Body = World->FindActor(Person);
            const double Seated = Body ? Body->GetComponentsBoundingBox().GetSize().Z : 0;
            Check(Body && !Body->bMissingModel && Seated > 100 && Seated < 150, TEXT("a seated person is drawn with the seated figure"));
            const FVector Before = AHomeDesignItem::PositionOf(World->Document.Find(Person));
            Document.BeginChange(); Document.SetPosition(RoomSofa, FVector(40, 60, 0)); Document.CommitChange(); Changed();
            Check(FMath::IsNearlyEqual(AHomeDesignItem::PositionOf(World->Document.Find(Person)).X - Before.X, 40.0, .5), TEXT("a seated person moves with their seat"));
            Check(StandPerson(Person) && !SelectedSeated(), TEXT("a seated person can stand up again"));
            SitPerson(Person);
            PlaceBuiltin(TEXT("person"), TEXT("人物 170 cm"));
            ConfirmPlacementAt(FVector(-200, -100, 0));
        }
        // Finishes: porcelain on the floor, plaster on the walls, and a recoloured ceiling.
        ClearSelection();
        CycleSurface(TEXT("Room.FloorSurface")); CycleSurface(TEXT("Room.FloorSurface"));
        CycleSurface(TEXT("Room.WallSurface"));
        Check(World->Surfaces.Num() >= 2 && World->FindSurface(SelectedText(TEXT("Room.FloorSurface.Material"))) && SelectedText(TEXT("Room.FloorSurface.Material")) != SelectedText(TEXT("Room.WallSurface.Material")),
            TEXT("bundled finishes can be laid on the room's floor and walls"));
        if (World->FindSurface(TEXT("homeform-wood@1.0.0/oak_wood_planks")))
        {
            const FString Key = TEXT("homeform-wood@1.0.0/oak_wood_planks");
            ChooseSurface(TEXT("Room.FloorSurface"), Key);
            ChooseSurface(TEXT("Room.WallSurface"), TEXT("homeform-walls@1.0.0/clay_plaster"));
            const auto* Oak = World->FindSurface(Key);
            Check(IFileManager::Get().FileSize(*(Oak->Color + TEXT(".thumb"))) == 64 * 64 * 4, TEXT("installed oak has a lightweight swatch"));
            auto* ColorMap = FHomeformPackStore::SurfaceMap(Oak->Color, true);
            auto* NormalMap = FHomeformPackStore::SurfaceMap(Oak->Normal, false);
            auto* RoughMap = FHomeformPackStore::SurfaceMap(Oak->Roughness, false);
            Check(ColorMap && ColorMap->SRGB && NormalMap && !NormalMap->SRGB && RoughMap && !RoughMap->SRGB, TEXT("material maps use sRGB color and linear normals and roughness"));
            FHomeformDocument Copy;
            Check(Copy.LoadJson(FHomeformDocument::ToString(Document.Root)) && FHomeformDocument::String(FHomeformDocument::Child(Copy.Room(), TEXT("FloorSurface")), TEXT("Material")) == Key, TEXT("project round-trip preserves the versioned oak key"));
        }
        SetSelectedValue(TEXT("Room.FloorSurface.Width"), 80);
        Check(FMath::IsNearlyEqual(SelectedValue(TEXT("Room.FloorSurface.Width")), 80.0, .01), TEXT("a finish's repeat size can be set"));
        AddRoomOpening(TEXT("Back"), true); AddRoomOpening(TEXT("Left"), false);
        SetSelectedValue(TEXT("Room.Openings.1.Center"), 90);
        Check(FMath::IsNearlyEqual(SelectedValue(TEXT("Room.Openings.1.Center")), 90.0, .01), TEXT("room walls take door and window openings"));
        ShowOrbit();
        if (World->FindSurface(TEXT("homeform-wood@1.0.0/dark_wood")) && World->FindSurface(TEXT("homeform-tiles@1.0.0/marble_01")))
        {
            PlaceBuiltin(TEXT("table"), TEXT("桌子"));
            Check(ConfirmPlacementAt(FVector(40, 175, 0)), TEXT("sample furniture placed"));
            const FString Top = TEXT("PartFinishes.Top.Surface"), Legs = TEXT("PartFinishes.Legs.Surface");
            const FString Id = SelectedId();
            ChooseSurface(Top, TEXT("homeform-tiles@1.0.0/marble_01"));
            ChooseSurface(Legs, TEXT("homeform-wood@1.0.0/dark_wood"));
            SetSelectedValue(Top + TEXT(".RotationDegrees"), 45);
            const FString Sample = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Tests/furniture-finishes.homeform.json"));
            const bool bLoaded = World->SaveAs(Sample) && World->LoadProject(Sample);
            Select(Id);
            Check(bLoaded && SelectedText(Top + TEXT(".Material")) == TEXT("homeform-tiles@1.0.0/marble_01") &&
                SelectedText(Legs + TEXT(".Material")) == TEXT("homeform-wood@1.0.0/dark_wood") &&
                SelectedValue(Top + TEXT(".RotationDegrees")) == 45 && SelectedValue(Legs + TEXT(".RotationDegrees")) == 0,
                TEXT("different furniture finishes and rotation survive file reload"));
            ShowOrbit();
            Focus = FVector(40, 175, 0);
            OrbitYaw = -115;
            OrbitPitch = -25;
            OrbitDistance = 340;
            UpdateDesignCamera();
        }
        Capture(TEXT("design-06-empty-room"));
        break;
    }
    case 8:
    {
        RequestProject(TEXT("new:b03f07"));
        ConfirmProject(false);
        Check(PendingProject.IsEmpty() && World->ProjectName().Contains(TEXT("B03F07")) && World->Document.Items().Num() == 52, TEXT("the B03F07 plan opens"));
        Check(!World->HasShell() && World->BakedActive() == 0 && World->RuntimeStructures() > 20, TEXT("another plan is built at run time without the pre-built flat"));
        TArray<TPair<FVector2D, FString>> Labels;
        PlanLabels(Labels);
        Check(Labels.Num() > 0, TEXT("room notes are written on the plan"));
        Capture(TEXT("design-07-b03f07-plan"));
        break;
    }
    case 9:
    {
        ShowOrbit();
        // Structure aids on a plan that is drawn entirely at run time.
        FString Door, Wall, Window;
        for (const auto& Value : World->Document.Items())
        {
            const auto Item = Value->AsObject();
            const FString Kind = FHomeformDocument::String(Item, TEXT("Kind")), Id = FHomeformDocument::String(Item, TEXT("Id"));
            if (Kind == TEXT("slidingdoor")) Door = Id; else if (Kind == TEXT("wall") && Wall.IsEmpty()) Wall = Id; else if (Kind == TEXT("windowwall") && Window.IsEmpty()) Window = Id;
        }
        if (World->Document.StructuresLocked()) ToggleStructureLock();
        Select(Wall);
        TArray<FHomeHandle> Handles;
        ResizeHandles(Handles);
        Check(Handles.Num() >= 2, TEXT("a selected wall shows handles that pull its ends"));
        SetSelectedText(TEXT("Color"), TEXT("#8fa3b0"));
        Check(SelectedText(TEXT("Color")) == TEXT("#8fa3b0"), TEXT("a wall can be recoloured"));
        CycleSurface(TEXT("Surface"));
        Check(!SelectedText(TEXT("Surface.Material")).IsEmpty(), TEXT("a wall takes a finish"));
        Select(Window);
        SetSelectedValue(TEXT("OpeningWidth"), 90); SetSelectedValue(TEXT("SillHeight"), 100);
        Check(FMath::IsNearlyEqual(SelectedValue(TEXT("OpeningWidth")), 90.0, .1) && FMath::IsNearlyEqual(SelectedValue(TEXT("SillHeight")), 100.0, .1), TEXT("a window's opening and sill can be set"));
        Select(Door);
        const auto DoorItem = SelectedItem();
        Check(DoorItem.IsValid(), TEXT("the plan has a sliding door"));
        if (DoorItem)
        {
            const FVector Middle = AHomeDesignItem::PositionOf(DoorItem);
            const FVector2D Through(Middle.X - FMath::Cos(FMath::DegreesToRadians(World->FindActor(Door)->GetActorRotation().Yaw)) * FHomeformDocument::Number(DoorItem, TEXT("OpeningWidth"), 1) * 25,
                Middle.Y - FMath::Sin(FMath::DegreesToRadians(World->FindActor(Door)->GetActorRotation().Yaw)) * FHomeformDocument::Number(DoorItem, TEXT("OpeningWidth"), 1) * 25);
            Check(!CanStandAt(Through, Middle.Z), TEXT("a closed sliding door blocks the way"));
            SetSelectedValue(TEXT("SlideAmount"), 100);
            Check(CanStandAt(Through, Middle.Z), TEXT("slid open, the door lets a person through"));
        }
        PlaceBuiltin(TEXT("column"), TEXT("柱子"));
        Check(ConfirmPlacementAt(FVector(1200, 0, 0)) && FHomeformDocument::String(SelectedItem(), TEXT("Kind")) == TEXT("column"), TEXT("a column can be added"));
        DeleteSelected();
        Select(Door);
        Capture(TEXT("design-08-b03f07-3d"));
        break;
    }
    default:
    {
        // A room described by the design assistant: measured from the left and back walls, built here around the centre.
        AiRoom = TEXT("{\"name\":\"AI 臥室\",\"widthCm\":360,\"depthCm\":400,\"heightCm\":270,\"note\":\"\",\"items\":[")
            TEXT("{\"kind\":\"bed\",\"xCm\":180,\"yCm\":20,\"rotation\":0},{\"kind\":\"chair\",\"xCm\":0,\"yCm\":300,\"rotation\":90},{\"kind\":\"light\",\"xCm\":180,\"yCm\":200,\"rotation\":0}]}");
        RequestProject(TEXT("ai:room"));
        if (!PendingProject.IsEmpty()) ConfirmProject(false);
        FVector Bed = FVector::ZeroVector, Chair = FVector::ZeroVector;
        for (const auto& Value : World->Document.Items())
        {
            const auto Item = Value->AsObject();
            const auto* Piece = World->FindActor(FHomeformDocument::String(Item, TEXT("Id")));
            if (!Piece) continue;
            if (FHomeformDocument::String(Item, TEXT("Kind")) == TEXT("bed")) Bed = Piece->GetActorLocation();
            if (FHomeformDocument::String(Item, TEXT("Kind")) == TEXT("chair")) Chair = Piece->GetActorLocation();
        }
        Check(World->HasShell() && World->ProjectName() == TEXT("AI 臥室") && World->Document.Items().Num() == 3 && World->SavePath.IsEmpty() && World->Document.IsDirty()
            && FMath::IsNearlyEqual(RoomValue(TEXT("Width")), 360.0, .1) && FMath::IsNearlyEqual(RoomValue(TEXT("Depth")), 400.0, .1) && FMath::IsNearlyEqual(RoomValue(TEXT("Height")), 270.0, .1),
            TEXT("an assistant's room opens as an unsaved design of its own"));
        // The bed asked for against the back wall and the chair on the left wall both end up wholly inside.
        Check(Bed.Equals(FVector(0, -100, 0), .5) && Chair.Equals(FVector(-152.5, 100, 0), .5), TEXT("the assistant's pieces are kept inside the walls"));
        AiRoom = TEXT("{\"widthCm\":20,\"depthCm\":400,\"heightCm\":270,\"items\":[]}");
        RequestProject(TEXT("ai:room"));
        if (!PendingProject.IsEmpty()) ConfirmProject(false);
        Check(World->Document.Items().Num() == 3, TEXT("a room that cannot be built leaves the open design alone"));
        Check(World->Document.Undo() && World->Document.Items().Num() == 0 && !World->Document.CanUndo(), TEXT("the assistant's room is one undo step"));
        RequestProject(TEXT("new:b9"));
        if (!PendingProject.IsEmpty()) ConfirmProject(false);
        Check(World->BakedActive() == SmokeBaked && World->RuntimeStructures() == SmokeRuntime, TEXT("returning to B9 restores the pre-built flat"));
        UE_LOG(LogTemp, Display, TEXT("HOMEFORM_DESIGN_SMOKE_COMPLETE failures=%d"), DesignFailures);
        bDesignSmoke = false;
        if (DesignFailures > 0) FPlatformMisc::RequestExitWithStatus(false, 1);
        else if (auto* PC = Cast<APlayerController>(Controller)) PC->ConsoleCommand(TEXT("quit"));
        break;
    }
    }
}
