#include "HomeDesignItem.h"
#include "HomeformPacks.h"
#include "HomeformWorld.h"
#include "Engine/Texture.h"
#include "Components/SceneComponent.h"
#include "Materials/Material.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

using Doc = FHomeformDocument;

AHomeDesignItem::AHomeDesignItem()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    auto* Root = CreateDefaultSubobject<USceneComponent>(TEXT("DesignRoot"));
    Root->SetMobility(EComponentMobility::Movable);
    SetRootComponent(Root);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Voile(TEXT("/Game/Homeform/Materials/M_CurtainVoile.M_CurtainVoile"));
    CurtainMaterial = Voile.Object;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    FallbackMesh = Cube.Object;
}
FVector AHomeDesignItem::SizeOf(const TSharedPtr<FJsonObject>& Item)
{ return FVector(Doc::Number(Item, TEXT("Width"), 1), Doc::Number(Item, TEXT("Depth"), 1), Doc::Number(Item, TEXT("Height"), 1)) * 100; }
FVector AHomeDesignItem::PositionOf(const TSharedPtr<FJsonObject>& Item)
{ return FVector(Doc::Number(Item, TEXT("X")), Doc::Number(Item, TEXT("Z")), Doc::Number(Item, TEXT("Y"))) * 100; }
void AHomeDesignItem::ClearGeometry()
{
    if (CeilingBounce) { CeilingBounce->DestroyComponent(); CeilingBounce = nullptr; }
    if (CurtainBack) { CurtainBack->DestroyComponent(); CurtainBack = nullptr; }
    if (CurtainTop) { CurtainTop->DestroyComponent(); CurtainTop = nullptr; }
    for (UStaticMeshComponent* Component : Geometry) if (Component) Component->DestroyComponent();
    for (USceneComponent* Component : SwimRoots) if (Component) Component->DestroyComponent();
    for (ULightComponent* Component : Sources) if (Component) Component->DestroyComponent();
    FinishLabels.Reset();
    OriginalFinishes.Reset();
    Geometry.Reset(); SwimRoots.Reset(); Sources.Reset(); Properties.Reset(); bMissingModel = false;
    SetActorTickEnabled(false);
}
void AHomeDesignItem::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (SwimRoots.IsEmpty() || bPreview || IsHidden()) return;
    SwimTime += FMath::Min(DeltaSeconds, .1f);
    const FVector Scale = SizeOf(Data) / FVector(60, 45, 45);
    for (int32 Index = 0; Index < SwimRoots.Num(); ++Index)
    {
        USceneComponent* Fish = SwimRoots[Index];
        if (!Fish) continue;
        const float Speed = .28f + .045f * Index;
        const float T = SwimTime * Speed + Index * 2.1f;
        const float X = 17.f * FMath::Sin(T), Y = (Index - 1) * 4.5f + 7.f * FMath::Sin(T * .73f + Index);
        const float Z = 21.f + Index * 3.f + 1.5f * FMath::Sin(T * 1.6f + Index);
        const float DX = 17.f * FMath::Cos(T), DY = 5.11f * FMath::Cos(T * .73f + Index);
        Fish->SetRelativeLocation(FVector(X * Scale.X, Y * Scale.Y, Z * Scale.Z));
        Fish->SetRelativeRotation(FRotator(0, FMath::RadiansToDegrees(FMath::Atan2(DY, DX)), 0));
    }
}
void AHomeDesignItem::ApplyTransform()
{
    SetActorLocationAndRotation(PositionOf(Data), FRotator(0, -FMath::RadiansToDegrees(Doc::Number(Data, TEXT("Rotation"))), 0));
}
static void ApplyFinish(UStaticMeshComponent* Component, int32 Slot, const FHomeformPart& Part, const FTransform& Transform)
{
    if (auto* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Homeform/Materials/M_Surface.M_Surface")))
    {
        auto* Material = UMaterialInstanceDynamic::Create(Parent, Component);
        const FVector Box = Transform.GetScale3D() * 100, Centre = Transform.GetLocation();
        Material->SetVectorParameterValue(TEXT("BoxSize"), FLinearColor(Box.X, Box.Y, Box.Z, 0));
        Material->SetVectorParameterValue(TEXT("Offset"), FLinearColor(Centre.X, Centre.Y, Centre.Z, 0));
        Material->SetScalarParameterValue(TEXT("Roughness"), Part.Roughness);
        const FHomeformSurface* Finish = Part.Surface;
        Material->SetVectorParameterValue(TEXT("Tint"), Finish ? FLinearColor::White : Part.Tint);
        Material->SetVectorParameterValue(TEXT("Layout"), FLinearColor(Part.Repeat.X, Part.Repeat.Y, FMath::DegreesToRadians(Part.SurfaceRotation), Finish && Finish->bMirror ? 1.f : 0.f));
        if (Finish)
        {
            if (auto* Map = FHomeformPackStore::SurfaceMap(Finish->Color, true)) Material->SetTextureParameterValue(TEXT("ColorMap"), Map);
            if (auto* Map = FHomeformPackStore::SurfaceMap(Finish->Normal, false)) { Material->SetTextureParameterValue(TEXT("NormalMap"), Map); Material->SetScalarParameterValue(TEXT("NormalDepth"), Finish->NormalDepth); }
            if (auto* Map = FHomeformPackStore::SurfaceMap(Finish->Roughness, false))
            {
                Material->SetTextureParameterValue(TEXT("RoughnessMap"), Map);
                Material->SetScalarParameterValue(TEXT("RoughnessScale"), Finish->RoughnessScale);
                Material->SetScalarParameterValue(TEXT("MapWeight"), 1);
            }
            Material->SetVectorParameterValue(TEXT("Region"), Finish->Region);
        }
        Component->SetMaterial(Slot, Material);
    }
}

void AHomeDesignItem::AddPart(const FHomeformPart& Part, const FVector& Scale)
{
    auto* Component = NewObject<UStaticMeshComponent>(this);
    Component->SetupAttachment(GetRootComponent());
    Component->SetMobility(EComponentMobility::Movable);
    auto* PreparedMesh = Part.Mesh ? Part.Mesh : LoadObject<UStaticMesh>(nullptr, *Part.MeshPath);
    if (!PreparedMesh)
    {
        bMissingModel = true;
        UE_LOG(LogTemp, Warning, TEXT("HOMEFORM_MISSING_MESH %s"), *Part.MeshPath);
    }
    Component->SetStaticMesh(PreparedMesh);
    FTransform Transform = Part.LocalTransform;
    Transform.SetLocation(Transform.GetLocation() * Scale);
    Transform.SetScale3D(Transform.GetScale3D() * Scale);
    Component->SetRelativeTransform(Transform);
    Component->SetCollisionProfileName(bPreview ? TEXT("NoCollision") : TEXT("BlockAll"));
    Component->SetGenerateOverlapEvents(false);
    Component->SetCastShadow(!bPreview);
    Component->bCastVolumetricTranslucentShadow = Part.bSheer && !bPreview;
    if (!Part.MaterialPath.IsEmpty())
        if (auto* Material = LoadObject<UMaterialInterface>(nullptr, *Part.MaterialPath)) Component->SetMaterial(0, Material);
    if (Part.bSurface) ApplyFinish(Component, 0, Part, Transform);
    else if (Part.bTint)
        if (auto* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Homeform/Materials/M_PackModel.M_PackModel")))
        {
            auto* Material = UMaterialInstanceDynamic::Create(Parent, Component);
            Material->SetVectorParameterValue(TEXT("Tint"), Part.Tint);
            Component->SetMaterial(0, Material);
        }
    if (bPreview)
        if (auto* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Homeform/Materials/M_Preview.M_Preview")))
        {
            auto* Material = UMaterialInstanceDynamic::Create(Parent, Component);
            Material->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.2f, .46f, .9f));
            for (int32 Slot = 0; Slot < FMath::Max(1, Component->GetNumMaterials()); ++Slot) Component->SetMaterial(Slot, Material);
            Component->bAffectDynamicIndirectLighting = false;
        }
    if (Part.bCeiling) Component->ComponentTags.Add(TEXT("Ceiling"));
    if (Part.bGlass) { Component->SetCastShadow(false); Component->bAffectDynamicIndirectLighting = false; Component->bAffectDistanceFieldLighting = false; }
    Component->RegisterComponent();
    AddInstanceComponent(Component);
    Geometry.Add(Component);
    // Virtual shadow maps omit the translucent weave. Keep diffuse fill and
    // the visible fabric, but intercept direct rays with a shadow-only copy.
    if (Part.bSheer && !bPreview && PreparedMesh)
    {
        auto* Shade = NewObject<UStaticMeshComponent>(this);
        Shade->SetupAttachment(Component);
        Shade->SetMobility(EComponentMobility::Movable);
        Shade->SetStaticMesh(PreparedMesh);
        for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
            Shade->SetMaterial(Slot, UMaterial::GetDefaultMaterial(MD_Surface));
        Shade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Shade->SetGenerateOverlapEvents(false);
        Shade->SetCanEverAffectNavigation(false);
        Shade->bAffectDynamicIndirectLighting = false;
        Shade->bAffectDistanceFieldLighting = false;
        Shade->bCastShadowAsTwoSided = true;
        Shade->SetHiddenInGame(true);
        Shade->bCastHiddenShadow = true;
        Shade->SetCastShadow(!IsHidden());
        Shade->ComponentTags.Add(TEXT("SheerShadow"));
        Shade->RegisterComponent();
        AddInstanceComponent(Shade);
        // Material editing expects the visible model at Geometry.Last().
        Geometry.Insert(Shade, Geometry.Num() - 1);
    }
}
FLinearColor AHomeDesignItem::ColorOf(const TSharedPtr<FJsonObject>& Item)
{
    const FString Hex = Doc::String(Item, TEXT("Color"), TEXT("#9fac9f"));
    return Hex.Len() >= 6 ? FLinearColor(FColor::FromHex(Hex)) : FLinearColor(.35f, .41f, .35f);
}
FString AHomeDesignItem::Type() const
{
    const FString Kind = Doc::String(Data, TEXT("Kind"));
    return Kind == TEXT("model") ? Doc::String(Properties, TEXT("type"), TEXT("object")) : Kind;
}
void AHomeDesignItem::SetGlow(float Glow)
{
    for (UStaticMeshComponent* Component : Geometry)
        if (auto* Material = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0))) Material->SetScalarParameterValue(TEXT("Glow"), Glow);
}
void AHomeDesignItem::SetShown(bool bShown)
{
    SetActorHiddenInGame(!bShown);
    for (UStaticMeshComponent* Mesh : Geometry)
        if (Mesh->ComponentHasTag(TEXT("SheerShadow"))) Mesh->SetCastShadow(bShown);
    SetActorEnableCollision(bShown && !bPreview);
}
void AHomeDesignItem::BuildModel(const TSharedPtr<FJsonObject>& Item, const FHomeformCatalogEntry* Model, UStaticMesh* RuntimeMesh, const FHomeformCatalogEntry* Shape)
{
    ClearGeometry(); Data = Item; ApplyTransform();
    const TSharedPtr<FJsonObject>* SavedProperties;
    Properties = Item->TryGetObjectField(TEXT("Properties"), SavedProperties) ? *SavedProperties : (Model ? Doc::Clone(Model->Properties) : MakeShared<FJsonObject>());
    if (Model && Doc::String(Properties, TEXT("type")) == TEXT("aquarium"))
    {
        BuildAquarium(SizeOf(Item));
        return;
    }
    const FHomeformCatalogEntry* Source = Shape ? Shape : Model;
    if (Model && (!Source->MeshPath.IsEmpty() || RuntimeMesh))
    {
        FHomeformPart Part; Part.MeshPath = Source->MeshPath; Part.Mesh = Source->MeshPath.IsEmpty() ? RuntimeMesh : nullptr;
        const FVector Size = SizeOf(Item), Native = Model->NativeSize();
        FVector Scale = Size / Native;
        const TArray<TSharedPtr<FJsonValue>>* Offset;
        if (Shape)
        {
            // The open shape is as large as it was modelled beside the closed one, however the item is stretched,
            // and its own floor centre lies variant_offset_m (glTF axes) from the closed model's.
            const FVector Stretch = Size / Model->Size;
            Scale = Stretch * Shape->Size / Shape->NativeSize();
            if (Shape->Properties->TryGetArrayField(TEXT("variant_offset_m"), Offset) && Offset->Num() == 3)
                Part.LocalTransform.SetLocation(FVector((*Offset)[0]->AsNumber(), (*Offset)[2]->AsNumber(), (*Offset)[1]->AsNumber()) * 100 * Stretch / Scale);
        }
        SourceHeight = 0;
        if (Properties->HasTypedField<EJson::Object>(TEXT("hanging")))
        {
            // A pendant keeps its shade in proportion to its diameter. A cord longer than the model's own is
            // made up with an extra length of cord and a ceiling cup; a shorter one compresses the model.
            const double Proportional = Native.Z * Scale.X;
            if (Size.Z > Proportional + .5)
            {
                Scale.Z = Scale.X;
                SourceHeight = Proportional;
                FHomeformPart Cord;
                Cord.MeshPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder"); Cord.bTint = true; Cord.Tint = FLinearColor(.02f, .02f, .022f);
                Cord.LocalTransform = FTransform(FRotator::ZeroRotator, FVector(0, 0, (Proportional + Size.Z) / 2), FVector(.008, .008, (Size.Z - Proportional) / 100));
                AddPart(Cord, FVector::OneVector);
                Cord.LocalTransform = FTransform(FRotator::ZeroRotator, FVector(0, 0, Size.Z - 1), FVector(.1, .1, .02));
                AddPart(Cord, FVector::OneVector);
            }
        }
        Part.bSheer = Model->Id == TEXT("homeform-lounge/daylight-roman-blind-275")
            || Model->Id == TEXT("homeform-lounge/ivory-wave-curtain-275");
        AddPart(Part, Scale);
        // The paper ribs surround the bulb. Keep their detail visible without
        // projecting rings, while walls and furniture still occlude the light.
        if (Model->Id == TEXT("homeform-lounge/paper-globe-pendant-45"))
            for (UStaticMeshComponent* Piece : Geometry) Piece->SetCastShadow(false);
    }
    else
    {
        // A model whose pack is not installed keeps its place as a grey box.
        bMissingModel = Doc::String(Item, TEXT("Kind")) == TEXT("model");
        FHomeformPart Part; Part.MeshPath = TEXT("/Engine/BasicShapes/Cube.Cube"); Part.bTint = true; Part.Tint = FLinearColor(.33f, .34f, .35f);
        Part.LocalTransform.SetLocation(FVector(0, 0, 50));
        AddPart(Part, SizeOf(Item) / 100);
    }
    // Drawn back, the curtain no longer covers the window it would glow in front of.
    if (!bPreview && !bMissingModel && !Shape && Model && Model->Id == TEXT("homeform-lounge/ivory-wave-curtain-275")
        && Doc::Boolean(Data, TEXT("CurtainGlow"))) BuildCurtainLights();
    CreateFixture();
}
void AHomeDesignItem::BuildParts(const TSharedPtr<FJsonObject>& Item, const TArray<FHomeformPart>& Parts, const FVector& SourceSize)
{
    ClearGeometry(); Data = Item; ApplyTransform();
    for (const auto& Part : Parts) AddPart(Part, SizeOf(Item) / SourceSize);
    Properties = MakeShared<FJsonObject>();
    CreateFixture();
}
void AHomeDesignItem::BuildAquarium(const FVector& Size)
{
    // Native dimensions are centimetres. The enclosing frame stays exactly 60 x 45 x 45.
    const FVector Scale = Size / FVector(60, 45, 45);
    const TCHAR* Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
    const TCHAR* Sphere = TEXT("/Engine/BasicShapes/Sphere.Sphere");
    const FLinearColor Oak(.53f, .36f, .20f), Charcoal(.055f, .065f, .068f);
    auto Shape = [&](const TCHAR* Mesh, const FVector& Centre, const FVector& Extent, const FLinearColor& Tint, bool bGlass = false)
    {
        FHomeformPart Part;
        Part.MeshPath = Mesh;
        Part.LocalTransform = FTransform(FRotator::ZeroRotator, Centre, Extent / 100);
        Part.bGlass = bGlass;
        if (bGlass) Part.MaterialPath = TEXT("/Game/Homeform/Materials/M_Glass.M_Glass");
        else { Part.bTint = true; Part.Tint = Tint; }
        AddPart(Part, Scale);
        return Geometry.Last().Get();
    };
    // Plinth, walnut-toned cap, and a thin dark rim hide the ends of the glass.
    Shape(Cube, FVector(0, 0, 2), FVector(60, 45, 4), Oak);
    Shape(Cube, FVector(0, 0, 5), FVector(59, 44, 2), Charcoal);
    Shape(Cube, FVector(0, 0, 43.5), FVector(60, 45, 3), Oak);
    Shape(Cube, FVector(0, 0, 41.8), FVector(59, 44, .8), Charcoal);
    const FLinearColor Sand(.40f, .35f, .27f), Stone(.28f, .31f, .29f);
    Shape(Cube, FVector(0, 0, 7), FVector(57, 42, 2), Sand);
    // Set dressing stays behind the glass, with enough open water for the fish.
    Shape(Sphere, FVector(-19, 9, 9), FVector(9, 6, 5), Stone);
    Shape(Sphere, FVector(15, 10, 8.5), FVector(7, 5, 4), Stone * .8f);
    Shape(Sphere, FVector(4, -12, 8), FVector(5, 4, 3), Stone * 1.12f);
    const FLinearColor Leaf(.12f, .32f, .19f), LeafLight(.20f, .43f, .23f);
    for (int32 Group = 0; Group < 3; ++Group)
    {
        const float X = Group == 0 ? -21.f : Group == 1 ? 21.f : -6.f;
        const float Y = Group == 2 ? 12.f : 14.f;
        for (int32 Stem = 0; Stem < 4; ++Stem)
        {
            const float H = 10.f + ((Stem + Group) % 3) * 4.f;
            Shape(Sphere, FVector(X + Stem * 1.8f, Y - Stem * 1.7f, 9 + H / 2), FVector(1.0f, 1.1f, H), Stem % 2 ? Leaf : LeafLight);
        }
    }
    // Four separate panes keep the interior visible from every side.
    Shape(Cube, FVector(0, -21.9, 24), FVector(58, .45, 35), FLinearColor::White, true);
    Shape(Cube, FVector(0, 21.9, 24), FVector(58, .45, 35), FLinearColor::White, true);
    Shape(Cube, FVector(-28.9, 0, 24), FVector(.45, 43, 35), FLinearColor::White, true);
    Shape(Cube, FVector(28.9, 0, 24), FVector(.45, 43, 35), FLinearColor::White, true);
    // A clear surface sits just under the lid. No opaque water block obscures the fish.
    Shape(Cube, FVector(0, 0, 40.2), FVector(57.5, 42.5, .18), FLinearColor::White, true)->SetCollisionProfileName(TEXT("NoCollision"));
    if (!bPreview)
    {
        const FLinearColor FishColors[] = { FLinearColor(.82f, .38f, .11f), FLinearColor(.22f, .53f, .62f), FLinearColor(.88f, .68f, .22f) };
        for (int32 Index = 0; Index < 3; ++Index)
        {
            auto* Root = NewObject<USceneComponent>(this);
            Root->SetupAttachment(GetRootComponent());
            Root->SetMobility(EComponentMobility::Movable);
            Root->RegisterComponent(); AddInstanceComponent(Root); SwimRoots.Add(Root);
            auto FishPart = [&](const FVector& Centre, const FVector& Extent, const FLinearColor& Tint)
            {
                auto* Part = Shape(Sphere, Centre, Extent, Tint);
                Part->AttachToComponent(Root, FAttachmentTransformRules::KeepRelativeTransform);
                Part->SetCollisionProfileName(TEXT("NoCollision"));
                Part->SetCastShadow(false);
            };
            FishPart(FVector(0, 0, 0), FVector(5.5, 2.5, 3.2), FishColors[Index]);
            FishPart(FVector(-3.9, 0, .2), FVector(2.5, 1.0, 3.7), FishColors[Index] * .83f);
            FishPart(FVector(1.8, 0, 2.2), FVector(2.4, .7, 1.9), FishColors[Index] * .75f);
            FishPart(FVector(2.2, -1.9, .7), FVector(.55, .4, .55), FLinearColor(.015f, .02f, .025f));
            FishPart(FVector(2.2, 1.9, .7), FVector(.55, .4, .55), FLinearColor(.015f, .02f, .025f));
        }
        SetActorTickEnabled(true);
        Tick(0);
    }
}
int32 AHomeDesignItem::PhotoEmitterCount() const
{
    if (Sources.IsEmpty() || !Doc::Boolean(Data, TEXT("LightEnabled"), true) || Doc::String(Data, TEXT("ModelId")) != TEXT("homeform-lounge/light-channel-down-corner-100")) return 0;
    return FMath::Max(1, FMath::RoundToInt(SizeOf(Data).X * .6)); // 60 LEDs per metre
}

void AHomeDesignItem::SetPhotoEmitters(bool bEnabled)
{
    if (!PhotoEmitterCount()) return;
    for (ULightComponent* Component : Sources) Component->DestroyComponent();
    Sources.Reset();
    CreateFixture(bEnabled);
}

bool AHomeDesignItem::IsB03Uplight(const TSharedPtr<FJsonObject>& Item)
{
    return Doc::String(Item, TEXT("ModelId")) == TEXT("homeform-b03/b03-uplight");
}

double AHomeDesignItem::UplightDensity(const TSharedPtr<FJsonObject>& Item)
{
    // Older copies stored total output at the catalogue length of 2.4 m.
    return FMath::Clamp(Doc::Number(Item, TEXT("StripLumensPerMeter"), Doc::Number(Item, TEXT("Brightness"), .85) * 800 / 2.4), 0., 5000.);
}

void AHomeDesignItem::CreateFixture(bool bIndividual)
{
    const TSharedPtr<FJsonObject>* Definition;
    const auto Light = Properties && Properties->TryGetObjectField(TEXT("light"), Definition) ? *Definition : nullptr;
    const FString Kind = Doc::String(Data, TEXT("Kind"));
    if (bPreview || (!Light && Kind != TEXT("light") && Kind != TEXT("lightstrip"))) return;
    if (Light && !Doc::Boolean(Light, TEXT("enabled"), true)) return;
    if (Kind == TEXT("model") && !Doc::Boolean(Data, TEXT("EmitsLight"), true)) return;
    const bool bLine = Kind == TEXT("lightstrip") || Doc::Boolean(Light, TEXT("line"));
    const bool bOmni = Doc::String(Light, TEXT("kind")) == TEXT("omni") || Kind == TEXT("light");
    const FVector Size = SizeOf(Data);
    FVector Position(0, 0, Size.Z * .9);
    FVector Aim(0, 0, -1);
    const TArray<TSharedPtr<FJsonValue>>* Values;
    if (Light && Light->TryGetArrayField(TEXT("position_ratio"), Values) && Values->Num() == 3)
        Position = FVector((*Values)[0]->AsNumber() * Size.X, (*Values)[2]->AsNumber() * Size.Y, (*Values)[1]->AsNumber() * (SourceHeight > 0 ? SourceHeight : Size.Z));
    if (Light && Light->TryGetArrayField(TEXT("offset_m"), Values) && Values->Num() == 3)
        Position += FVector((*Values)[0]->AsNumber(), (*Values)[2]->AsNumber(), (*Values)[1]->AsNumber()) * 100;
    if (Light && Light->TryGetArrayField(TEXT("aim"), Values) && Values->Num() == 3)
        Aim = FVector((*Values)[0]->AsNumber(), (*Values)[2]->AsNumber(), (*Values)[1]->AsNumber()).GetSafeNormal();
    if (Kind == TEXT("lightstrip")) Aim = FVector(0, 0, Doc::Boolean(Data, TEXT("Uplight"), true) ? 1 : -1);
    // Older saves embed the LED position plus a 20 cm offset outside the housing.
    // The downward outlet lies between the back plate and curved lip, at
    // -52.1 .. -33.1 mm on the 110.201 mm deep profile. Scale with the mesh.
    const bool bDownChannel = bLine && Doc::String(Data, TEXT("ModelId")) == TEXT("homeform-lounge/light-channel-down-corner-100");
    // The project stores brightness as energy; the original app shows it as 800 lm per unit.
    Lumens = Data->HasTypedField<EJson::Number>(TEXT("Brightness")) ? Doc::Number(Data, TEXT("Brightness")) * 800 : Doc::Number(Light, TEXT("lumens"), 1000);
    const bool bUpChannel = IsB03Uplight(Data);
    if (bUpChannel)
        Lumens = UplightDensity(Data) * Size.X / 100 * FMath::Clamp(Doc::Number(Data, TEXT("StripDimmer"), 1.), 0., 1.);
    if (Kind == TEXT("lightstrip"))
        Lumens = Doc::Number(Data, TEXT("StripLumensPerMeter"), 800) * Size.X / 100 * Doc::Number(Data, TEXT("StripDimmer"), 1);
    const double RangeCm = Doc::Number(Light, TEXT("range_m"), Doc::Number(Data, TEXT("LightRange"), 5)) * 100;
    // Keep neighboring emitters overlapping at short throws and bound the cost of long runs.
    const double Step = FMath::Clamp(RangeCm / 3., 10., 30.);
    const int32 Count = !bDownChannel && !bUpChannel ? 1 : bIndividual ? FMath::Max(1, FMath::RoundToInt(Size.X * .6))
        : FMath::Clamp(FMath::CeilToInt(Size.X / Step), 1, 24);
    const double Pitch = Size.X / Count;
    const double Aperture = bUpChannel ? Size.Y * .2125 : bDownChannel ? Size.Y * (18.0 / 110.201) : FMath::Max(2., Size.Y);
    for (int32 Index = 0; Index < Count; ++Index)
    {
        auto* Source = bLine ? static_cast<ULightComponent*>(NewObject<URectLightComponent>(this))
            : bOmni ? static_cast<ULightComponent*>(NewObject<UPointLightComponent>(this)) : static_cast<ULightComponent*>(NewObject<USpotLightComponent>(this));
        Source->SetupAttachment(GetRootComponent());
        Source->SetMobility(EComponentMobility::Movable);
        if (bUpChannel)
        {
            // Keep the aperture above the rim and the long edge parallel to local X.
            Position = FVector((Index + .5) * Pitch - Size.X * .5, 0, Size.Z + 1.);
            Source->SetRelativeRotation(FRotationMatrix::MakeFromXY(FVector::UpVector, FVector::ForwardVector).Rotator());
        }
        else if (bDownChannel)
        {
            Position = FVector((Index + .5) * Pitch - Size.X * .5, -Size.Y * (42.6 / 110.201), -.2);
            // Keep the rectangle's width along the channel even when pointing straight down.
            Source->SetRelativeRotation(FRotationMatrix::MakeFromXY(-FVector::UpVector, FVector::ForwardVector).Rotator());
        }
        else Source->SetRelativeRotation(Aim.Rotation());
        Source->SetRelativeLocation(Position);
        Source->SetCastShadows(Doc::Boolean(Data, TEXT("CastShadows"), true));
        if (auto* Local = Cast<ULocalLightComponent>(Source))
        {
            Local->SetIntensityUnits(ELightUnits::Lumens);
            Local->SetAttenuationRadius(RangeCm);
        }
        if (auto* Spot = Cast<USpotLightComponent>(Source)) Spot->SetOuterConeAngle(Doc::Number(Light, TEXT("spot_angle_degrees"), 55));
        if (auto* Rect = Cast<URectLightComponent>(Source))
        {
            Rect->SetSourceWidth(bIndividual ? FMath::Min(.5, Pitch) : Pitch);
            Rect->SetSourceHeight(bIndividual ? FMath::Min(.5, Aperture) : Aperture);
        }
        Source->RegisterComponent(); AddInstanceComponent(Source); Sources.Add(Source);
    }
    ApplyLightState(true);
}
void AHomeDesignItem::BuildCurtainLights()
{
    const FVector Size = SizeOf(Data);
    auto MakeLight = [this](FVector Position, FRotator Rotation, float Width, float Height, float Range)
    {
        auto* Rect = NewObject<URectLightComponent>(this);
        Rect->SetupAttachment(GetRootComponent());
        Rect->SetMobility(EComponentMobility::Movable);
        Rect->SetRelativeLocationAndRotation(Position, Rotation);
        Rect->SetIntensityUnits(ELightUnits::Lumens);
        Rect->SetIntensity(0);
        Rect->SetUseTemperature(true);
        Rect->SetTemperature(FMath::Clamp(Doc::Number(Data, TEXT("CurtainKelvin"), 3200), 2000., 6500.));
        Rect->SetSourceWidth(Width);
        Rect->SetSourceHeight(Height);
        Rect->SetAttenuationRadius(Range);
        Rect->SetCastShadows(true);
        Rect->RegisterComponent();
        AddInstanceComponent(Rect);
        return Rect;
    };
    // Local +Y faces into the room. Keep the backlight just behind the deepest fold.
    CurtainBack = MakeLight(FVector(0, -Size.Y * .5 - .3, Size.Z * .43), FRotator(0, 90, 0),
        Size.X * .958, Size.Z * .815, FMath::Max(50., FMath::Max(Size.X, Size.Z) * .89));
}

float AHomeDesignItem::WashFraction() const
{
    return FMath::Clamp(Doc::Number(Data, TEXT("CurtainWash"), 10), 0., 100.) / 100.;
}

void AHomeDesignItem::ApplyCurtainLights(bool bEnabled, bool bHasChannel)
{
    if (!CurtainBack) return;
    CurtainBack->SetIntensity(bEnabled ? FMath::Clamp(Doc::Number(Data, TEXT("CurtainLumens"), 400), 0., 2000.) : 0.);
    const float Wash = bEnabled && !bHasChannel ? 50.f * WashFraction() : 0.f;
    if (!CurtainTop && Wash > 0)
    {
        const FVector Size = SizeOf(Data);
        CurtainTop = NewObject<URectLightComponent>(this);
        CurtainTop->SetupAttachment(GetRootComponent());
        CurtainTop->SetMobility(EComponentMobility::Movable);
        CurtainTop->SetRelativeLocation(FVector(0, Size.Y * .5 + 4., Size.Z * .96));
        CurtainTop->SetRelativeRotation(FRotationMatrix::MakeFromXY(-FVector::UpVector, FVector::ForwardVector).Rotator());
        CurtainTop->SetIntensityUnits(ELightUnits::Lumens);
        CurtainTop->SetSourceWidth(Size.X * .9);
        CurtainTop->SetSourceHeight(1.8f);
        CurtainTop->SetUseTemperature(true);
        CurtainTop->SetTemperature(CurtainBack->Temperature);
        CurtainTop->SetAttenuationRadius(FMath::Max(50., Size.X * .85));
        CurtainTop->SetCastShadows(true);
        CurtainTop->RegisterComponent();
        AddInstanceComponent(CurtainTop);
    }
    if (CurtainTop) CurtainTop->SetIntensity(Wash);
}

void AHomeDesignItem::ApplyLightState(bool bMasterEnabled, float OutputScale, double BounceCeilingCm)
{
    const bool bEnabled = bMasterEnabled && Doc::Boolean(Data, TEXT("LightEnabled"), true);
    const TSharedPtr<FJsonObject>* Definition;
    const auto Light = Properties && Properties->TryGetObjectField(TEXT("light"), Definition) ? *Definition : nullptr;
    const float Temperature = Doc::Number(Data, TEXT("ColorTemperatureKelvin"), Doc::Number(Light, TEXT("color_temperature_kelvin"), 3000));
    for (ULightComponent* Source : Sources)
    {
        Source->SetIntensity(bEnabled ? Lumens * OutputScale / Sources.Num() : 0);
        Source->SetUseTemperature(true); Source->SetTemperature(Temperature);
    }
    if (Sources.IsEmpty()) return;
    const FString Kind = Doc::String(Data, TEXT("Kind"));
    if (IsB03Uplight(Data))
    {
        // Standard quality has no diffuse GI. Approximate the illuminated ceiling patch
        // just beyond the room-facing lip, never count it on top of Lumen.
        const FVector Size = SizeOf(Data);
        const double Ceiling = BounceCeilingCm - GetActorLocation().Z;
        const double Gap = Ceiling - Size.Z - 1.;
        const double Range = Doc::Number(Light, TEXT("range_m"), 2.8) * 100;
        const bool bBounce = bEnabled && BounceCeilingCm > 0 && Gap > 2 && Gap < Range && Lumens > 0;
        if (bBounce && !CeilingBounce)
        {
            CeilingBounce = NewObject<URectLightComponent>(this);
            CeilingBounce->SetupAttachment(GetRootComponent());
            CeilingBounce->SetMobility(EComponentMobility::Movable);
            CeilingBounce->SetRelativeRotation(FRotationMatrix::MakeFromXY(-FVector::UpVector, FVector::ForwardVector).Rotator());
            CeilingBounce->SetIntensityUnits(ELightUnits::Lumens);
            CeilingBounce->SetIntensity(0);
            CeilingBounce->SetUseTemperature(true);
            CeilingBounce->SetCastShadows(true);
            CeilingBounce->SetIndirectLightingIntensity(0);
            CeilingBounce->SetSpecularScale(0);
            CeilingBounce->RegisterComponent();
            AddInstanceComponent(CeilingBounce);
        }
        if (CeilingBounce)
        {
            if (bBounce)
            {
                const double Spread = FMath::Clamp(Gap, 8., 45.);
                CeilingBounce->SetRelativeLocation(FVector(0, Size.Y * .5 + Spread, Ceiling - 2));
                CeilingBounce->SetSourceWidth(Size.X);
                CeilingBounce->SetSourceHeight(Spread * 2);
                CeilingBounce->SetAttenuationRadius(Range * 1.6);
                CeilingBounce->SetTemperature(Temperature);
            }
            CeilingBounce->SetIntensity(bBounce ? Lumens * .32f * FMath::Square(1. - Gap / Range) : 0.);
        }
    }
    const bool bBuiltin = Kind == TEXT("light") || Kind == TEXT("lightstrip");
    float Glow = 1.f;
    if (IsB03Uplight(Data))
        Glow = Lumens / FMath::Max(1., SizeOf(Data).X / 100. * (680. / 2.4));
    else if (Light && Doc::Boolean(Light, TEXT("line")))
        Glow = Lumens / FMath::Max(1.f, static_cast<float>(Doc::Number(Light, TEXT("lumens"), 800)));
    for (UStaticMeshComponent* Component : Geometry)
        for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
        {
            auto* Material = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(Slot));
            if (!Material) Material = Component->CreateAndSetMaterialInstanceDynamic(Slot);
            if (!Material) continue;
            // M_LED uses Glow (default 2), imported materials use a LightOn multiplier.
            const float Strength = bEnabled && Lumens > 0 ? Glow * OutputScale : 0.f;
            if (bBuiltin) Material->SetScalarParameterValue(TEXT("Glow"), 2.f * Strength);
            else Material->SetScalarParameterValue(TEXT("LightOn"), Strength);
        }
}
bool AHomeDesignItem::LightPosition(FVector& Out) const
{
    if (Sources.IsEmpty() || !Sources[0]) return false;
    Out = (Sources[0]->GetComponentLocation() + Sources.Last()->GetComponentLocation()) * .5;
    return true;
}
void AHomeDesignItem::SetCeilingsVisible(bool bVisible)
{
    for (UStaticMeshComponent* Component : Geometry)
    {
        if (!Component->ComponentHasTag(TEXT("Ceiling"))) continue;
        // Hidden ceilings keep bouncing light in the cut-away view, but must not catch the cursor.
        Component->bAffectIndirectLightingWhileHidden = true; Component->bCastHiddenShadow = true;
        Component->SetHiddenInGame(!bVisible);
        Component->SetCollisionEnabled(bVisible ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
        Component->MarkRenderStateDirty();
    }
}
void AHomeDesignItem::SetSelected(bool bSelected)
{ for (UStaticMeshComponent* Component : Geometry) Component->SetRenderCustomDepth(bSelected); }
bool AHomeDesignItem::CanSit() const
{
    const FString Kind = Doc::String(Data, TEXT("Kind"));
    return Doc::Boolean(Properties, TEXT("can_sit")) || Kind == TEXT("sofa") || Kind == TEXT("chair") || Kind == TEXT("bed");
}
float AHomeDesignItem::SeatHeight() const
{ return GetActorLocation().Z + SizeOf(Data).Z * Doc::Number(Properties, TEXT("seat_height_ratio"), .57); }
FVector AHomeDesignItem::SeatPosition() const
{
    const float Back = Doc::Number(Properties, TEXT("seat_back_ratio"), -.2);
    const float Depth = Doc::Number(Properties, TEXT("seat_depth_ratio"), 1);
    const float Hip = FMath::Max(Back, FMath::Min(.5f, Back + Depth) - .47f * 100 / static_cast<float>(SizeOf(Data).Y));
    return GetActorTransform().TransformPosition(FVector(0, SizeOf(Data).Y * Hip, SeatHeight() - GetActorLocation().Z));
}
FVector AHomeDesignItem::Facing() const { return GetActorRotation().RotateVector(FVector(0, 1, 0)); }

namespace
{
// Prepared meshes use M_<source index> and runtime GLBs use mat_<source index>.
// Never persist the section order: importers can reorder or omit unused slots.
int32 SourceMaterialIndex(const FStaticMaterial& Material, int32 Fallback)
{
    FString Name = Material.MaterialSlotName.ToString();
    if (Name.RemoveFromStart(TEXT("mat_")) && Name.IsNumeric()) return FCString::Atoi(*Name);
    if (Material.MaterialInterface)
    {
        Name = Material.MaterialInterface->GetName();
        if (Name.RemoveFromStart(TEXT("M_")) && Name.IsNumeric()) return FCString::Atoi(*Name);
    }
    return Fallback;
}

FString FurnitureLabel(const FString& Id, int32 Index)
{
    static const TMap<FString, TArray<FString>> Labels = {
        { TEXT("homeform-art/white-dog"), { TEXT("畫芯"), TEXT("橡木外框") } },
        { TEXT("homeform-lounge/round-table-oak-black-105"), { TEXT("桌面"), TEXT("桌腳與桌緣") } },
        { TEXT("homeform-lounge/reference-coffee-table-oak-110"), { TEXT("桌體"), TEXT("底座") } },
        { TEXT("homeform-sofa/piped-sofa-230"), { TEXT("座墊"), TEXT("靠背"), TEXT("扶手") } },
        { TEXT("homeform-sofa/piped-sofa-230-ink-green-weave"), { TEXT("座墊"), TEXT("靠背"), TEXT("扶手") } },
        { TEXT("homeform-sofa/teddy-sofa-olive-219"), { TEXT("座墊"), TEXT("靠背"), TEXT("扶手"), TEXT("底座") } },
        { TEXT("homeform-sofa/soft-sofa-charcoal-230"), { TEXT("沙發布面"), TEXT("滾邊"), TEXT("沙發腳") } },
        { TEXT("homeform-lounge/shell-chair-oak-black-52"), { TEXT("椅面"), TEXT("椅緣"), TEXT("椅腳") } },
        { TEXT("homeform-lounge/office-chair-cognac-64"), { TEXT("椅面"), TEXT("椅架"), TEXT("升降桿") } },
        { TEXT("homeform-lounge/desk-white-two-drawers-142"), { TEXT("白色板件"), TEXT("框架與五金"), TEXT("木層板"), TEXT("線孔飾框"), TEXT("收邊") } }
    };
    const auto* Names = Labels.Find(Id);
    if (Names && Names->IsValidIndex(Index)) return (*Names)[Index];
    return FString::Printf(TEXT("材質區 %d"), Index + 1);
}
}

void AHomeDesignItem::ApplyFurnitureFinishes(const AHomeformWorld& Scene)
{
    if (Geometry.IsEmpty() || bMissingModel || bPreview) return;
    const auto Styles = Doc::Child(Data, TEXT("PartFinishes"));
    auto Bind = [&](UStaticMeshComponent* Component, int32 Slot, const FString& Key, const FString& Label)
    {
        FinishLabels.Add(Key, Label);
        const auto Group = Doc::Child(Styles, Key);
        if (!Group) return;
        FHomeformPart Part;
        Scene.Dress(Part, Doc::Child(Group, TEXT("Surface")));
        // Leave original model materials intact for reset and missing packs.
        if (Part.Surface) ApplyFinish(Component, Slot, Part, Component->GetRelativeTransform());
    };
    const FString Kind = Doc::String(Data, TEXT("Kind"));
    if (Kind == TEXT("model"))
    {
        // BuildModel appends the model after any procedural pendant cord.
        auto* Component = Geometry.Last().Get();
        const UStaticMesh* Mesh = Component->GetStaticMesh();
        if (!Mesh) return;
        const FString Id = Doc::String(Data, TEXT("ModelId"));
        const auto& Slots = Mesh->GetStaticMaterials();
        for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
        {
            const int32 Index = SourceMaterialIndex(Slots[Slot], Slot);
            // Keep the imported fabric at its native transmission, including on first activation.
            if (CurtainBack && CurtainMaterial && (Index == 0 || Index == 1) && Doc::Number(Data, TEXT("CurtainTransmission"), 19) != 19.)
            {
                auto* Fabric = Component->CreateDynamicMaterialInstance(Slot, CurtainMaterial);
                const double Transmission = FMath::Clamp(Doc::Number(Data, TEXT("CurtainTransmission"), 19), 0., 100.) / 100.;
                // The doubled hem transmits less than the main fabric (6% vs 19%).
                if (Fabric) Fabric->SetScalarParameterValue(TEXT("Opacity"), 1. - Transmission * (Index == 1 ? 6. / 19. : 1.));
            }
            Bind(Component, Slot, FString::Printf(TEXT("mat_%d"), Index), FurnitureLabel(Id, Index));
        }
        return;
    }

    // Groups follow the component order of the procedural furniture in BuildVisual.
    auto Group = [&](int32 First, int32 End, const TCHAR* Key, const TCHAR* Label)
    {
        if (Geometry.IsValidIndex(First))
        {
            FLinearColor Tint;
            auto* Material = Geometry[First]->GetMaterial(0);
            if (Material && Material->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Tint")), Tint))
                OriginalFinishes.Add(Key, TEXT("純色 #") + Tint.ToFColorSRGB().ToHex().Left(6));
        }
        for (int32 I = First; I < End && I < Geometry.Num(); ++I) Bind(Geometry[I], 0, Key, Label);
    };
    if (Kind == TEXT("table"))
    {
        Group(0, 1, TEXT("Top"), TEXT("桌面"));
        Group(1, 5, TEXT("Legs"), TEXT("桌腳"));
    }
    else if (Kind == TEXT("chair") || Kind == TEXT("sofa"))
    {
        Group(0, 1, TEXT("Seat"), TEXT("座面"));
        Group(1, 2, TEXT("Back"), TEXT("靠背"));
        if (Kind == TEXT("chair")) Group(2, 6, TEXT("Legs"), TEXT("椅腳"));
        else Group(2, 4, TEXT("Arms"), TEXT("扶手"));
    }
    else if (Kind == TEXT("bed"))
    {
        Group(0, 1, TEXT("Base"), TEXT("床身"));
        Group(1, 2, TEXT("Headboard"), TEXT("床頭板"));
        Group(2, 3, TEXT("Pillow"), TEXT("枕頭"));
    }
    else if (Kind == TEXT("sink") || Kind == TEXT("cooktop"))
    {
        Group(0, 1, TEXT("Base"), TEXT("櫃體"));
        Group(1, 2, TEXT("Top"), TEXT("檯面"));
        Group(2, 3, TEXT("Insert"), Kind == TEXT("sink") ? TEXT("水槽") : TEXT("爐面"));
    }
}
