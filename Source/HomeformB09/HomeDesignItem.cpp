#include "HomeDesignItem.h"
#include "Components/SceneComponent.h"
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
    auto* Root = CreateDefaultSubobject<USceneComponent>(TEXT("DesignRoot"));
    Root->SetMobility(EComponentMobility::Movable);
    SetRootComponent(Root);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    FallbackMesh = Cube.Object;
}
FVector AHomeDesignItem::SizeOf(const TSharedPtr<FJsonObject>& Item)
{ return FVector(Doc::Number(Item, TEXT("Width"), 1), Doc::Number(Item, TEXT("Depth"), 1), Doc::Number(Item, TEXT("Height"), 1)) * 100; }
FVector AHomeDesignItem::PositionOf(const TSharedPtr<FJsonObject>& Item)
{ return FVector(Doc::Number(Item, TEXT("X")), Doc::Number(Item, TEXT("Z")), Doc::Number(Item, TEXT("Y"))) * 100; }
void AHomeDesignItem::ClearGeometry()
{
    for (UStaticMeshComponent* Component : Geometry) if (Component) Component->DestroyComponent();
    for (ULightComponent* Component : Sources) if (Component) Component->DestroyComponent();
    Geometry.Reset(); Sources.Reset(); Properties.Reset(); bMissingModel = false;
}
void AHomeDesignItem::ApplyTransform()
{
    SetActorLocationAndRotation(PositionOf(Data), FRotator(0, -FMath::RadiansToDegrees(Doc::Number(Data, TEXT("Rotation"))), 0));
}
void AHomeDesignItem::AddPart(const FHomeformPart& Part, const FVector& Scale)
{
    auto* Component = NewObject<UStaticMeshComponent>(this);
    Component->SetupAttachment(GetRootComponent());
    Component->SetMobility(EComponentMobility::Movable);
    auto* PreparedMesh = LoadObject<UStaticMesh>(nullptr, *Part.MeshPath);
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
    Component->SetCollisionProfileName(TEXT("BlockAll"));
    Component->SetGenerateOverlapEvents(false);
    Component->SetCastShadow(true);
    if (!Part.MaterialPath.IsEmpty())
        if (auto* Material = LoadObject<UMaterialInterface>(nullptr, *Part.MaterialPath)) Component->SetMaterial(0, Material);
    if (Part.bCeiling) Component->ComponentTags.Add(TEXT("Ceiling"));
    Component->RegisterComponent();
    AddInstanceComponent(Component);
    Geometry.Add(Component);
}
void AHomeDesignItem::BuildModel(const TSharedPtr<FJsonObject>& Item, const FHomeformCatalogEntry* Model)
{
    ClearGeometry(); Data = Item; ApplyTransform();
    const TSharedPtr<FJsonObject>* SavedProperties;
    Properties = Item->TryGetObjectField(TEXT("Properties"), SavedProperties) ? *SavedProperties : (Model ? Doc::Clone(Model->Properties) : MakeShared<FJsonObject>());
    if (Model)
    {
        FHomeformPart Part; Part.MeshPath = Model->MeshPath;
        AddPart(Part, SizeOf(Item) / Model->Size);
    }
    else
    {
        bMissingModel = Doc::String(Item, TEXT("Kind")) == TEXT("model");
        FHomeformPart Part; Part.MeshPath = TEXT("/Engine/BasicShapes/Cube.Cube"); Part.MaterialPath = TEXT("/Game/B09/Materials/M_Cabinet.M_Cabinet");
        Part.LocalTransform.SetLocation(FVector(0, 0, 50));
        AddPart(Part, SizeOf(Item) / 100);
    }
    CreateFixture();
}
void AHomeDesignItem::BuildParts(const TSharedPtr<FJsonObject>& Item, const TArray<FHomeformPart>& Parts, const FVector& SourceSize)
{
    ClearGeometry(); Data = Item; ApplyTransform();
    for (const auto& Part : Parts) AddPart(Part, SizeOf(Item) / SourceSize);
    Properties = MakeShared<FJsonObject>();
    CreateFixture();
}
void AHomeDesignItem::CreateFixture()
{
    const TSharedPtr<FJsonObject>* Definition;
    const auto Light = Properties && Properties->TryGetObjectField(TEXT("light"), Definition) ? *Definition : nullptr;
    const FString Kind = Doc::String(Data, TEXT("Kind"));
    if (!Light && Kind != TEXT("light") && Kind != TEXT("lightstrip")) return;
    if (Light && !Doc::Boolean(Light, TEXT("enabled"), true)) return;
    const bool bLine = Kind == TEXT("lightstrip") || Doc::Boolean(Light, TEXT("line"));
    const bool bOmni = Doc::String(Light, TEXT("kind")) == TEXT("omni") || Kind == TEXT("light");
    auto* Source = bLine ? static_cast<ULightComponent*>(NewObject<URectLightComponent>(this))
        : bOmni ? static_cast<ULightComponent*>(NewObject<UPointLightComponent>(this)) : static_cast<ULightComponent*>(NewObject<USpotLightComponent>(this));
    Source->SetupAttachment(GetRootComponent());
    Source->SetMobility(EComponentMobility::Movable);
    const FVector Size = SizeOf(Data);
    FVector Position(0, 0, Size.Z * .9);
    FVector Aim(0, 0, -1);
    const TArray<TSharedPtr<FJsonValue>>* Values;
    if (Light && Light->TryGetArrayField(TEXT("position_ratio"), Values) && Values->Num() == 3)
        Position = FVector((*Values)[0]->AsNumber() * Size.X, (*Values)[2]->AsNumber() * Size.Y, (*Values)[1]->AsNumber() * Size.Z);
    if (Light && Light->TryGetArrayField(TEXT("offset_m"), Values) && Values->Num() == 3)
        Position += FVector((*Values)[0]->AsNumber(), (*Values)[2]->AsNumber(), (*Values)[1]->AsNumber()) * 100;
    if (Light && Light->TryGetArrayField(TEXT("aim"), Values) && Values->Num() == 3)
        Aim = FVector((*Values)[0]->AsNumber(), (*Values)[2]->AsNumber(), (*Values)[1]->AsNumber()).GetSafeNormal();
    if (Kind == TEXT("lightstrip")) Aim = FVector(0, 0, Doc::Boolean(Data, TEXT("Uplight"), true) ? 1 : -1);
    Source->SetRelativeLocation(Position);
    Source->SetRelativeRotation(Aim.Rotation());
    Source->SetCastShadows(true);
    if (auto* Local = Cast<ULocalLightComponent>(Source))
    {
        Local->SetIntensityUnits(ELightUnits::Lumens);
        Local->SetAttenuationRadius(Doc::Number(Light, TEXT("range_m"), Doc::Number(Data, TEXT("LightRange"), 5)) * 100);
    }
    if (auto* Spot = Cast<USpotLightComponent>(Source)) Spot->SetOuterConeAngle(Doc::Number(Light, TEXT("spot_angle_degrees"), 55));
    if (auto* Rect = Cast<URectLightComponent>(Source)) { Rect->SetSourceWidth(Size.X); Rect->SetSourceHeight(FMath::Max(2.f, static_cast<float>(Size.Y))); }
    Lumens = Doc::Number(Light, TEXT("lumens"), Doc::Number(Data, TEXT("Brightness"), 2) * 500);
    if (bLine) Lumens = Doc::Number(Data, TEXT("StripLumensPerMeter"), Doc::Number(Light, TEXT("lumens"), 800)) * Size.X / 100 * Doc::Number(Data, TEXT("StripDimmer"), 1);
    Source->RegisterComponent(); AddInstanceComponent(Source); Sources.Add(Source);
    ApplyLightState(true);
}
void AHomeDesignItem::ApplyLightState(bool bMasterEnabled)
{
    const bool bEnabled = bMasterEnabled && Doc::Boolean(Data, TEXT("LightEnabled"), true);
    const TSharedPtr<FJsonObject>* Definition;
    const auto Light = Properties && Properties->TryGetObjectField(TEXT("light"), Definition) ? *Definition : nullptr;
    const float Temperature = Doc::Number(Data, TEXT("ColorTemperatureKelvin"), Doc::Number(Light, TEXT("color_temperature_kelvin"), 3000));
    for (ULightComponent* Source : Sources)
    {
        Source->SetIntensity(bEnabled ? Lumens : 0);
        Source->SetUseTemperature(true); Source->SetTemperature(Temperature);
    }
    if (Sources.IsEmpty()) return;
    for (UStaticMeshComponent* Component : Geometry)
        for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
        {
            auto* Material = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(Slot));
            if (!Material) Material = Component->CreateAndSetMaterialInstanceDynamic(Slot);
            if (Material) Material->SetScalarParameterValue(TEXT("LightOn"), bEnabled ? 1 : 0);
        }
}
void AHomeDesignItem::SetCeilingsVisible(bool bVisible)
{ for (UStaticMeshComponent* Component : Geometry) if (Component->ComponentHasTag(TEXT("Ceiling"))) Component->SetVisibility(bVisible); }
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
