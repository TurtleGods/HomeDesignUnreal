#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

class UStaticMesh;
class UMaterialInterface;

struct FHomeformPackModel
{
    FString Id, Name, File;
    FVector Size = FVector(100);
    TSharedPtr<FJsonObject> Properties;
};

struct FHomeformPack
{
    FString Id, Version, Name, Directory;
    int32 MaterialCount = 0, EnvironmentCount = 0;
    TArray<FHomeformPackModel> Models;
    FString Summary() const;
};

// The same data-only packs the original application installs: a catalog.json
// (format homeform-model-pack-v1) beside self-contained GLB models, delivered
// as a ZIP or as an unpacked folder. Each version is installed to its own
// directory so saved projects keep the files they were made with.
class FHomeformPackStore
{
public:
    FString Root;
    FString EnvironmentRoot() const { return Root / TEXT(".environments"); }
    FString SurfaceRoot() const { return Root / TEXT(".materials"); }
    static class UTexture* SurfaceMap(const FString& Path, bool bColor);
    TArray<FHomeformPack> List() const;
    TArray<FHomeformPack> Latest() const;
    // Path is a pack ZIP, a pack folder, or the catalog.json inside one.
    // bInspectOnly validates everything and reports the pack without writing.
    bool Install(const FString& Path, FHomeformPack& Out, FString& Error, bool bInspectOnly = false, const FString& Expected = FString()) const;
    bool Remove(const FString& Id, FString& Error) const;
    static int32 CompareVersions(const FString& Left, const FString& Right);
    static FString Sha1(const FString& Filename);
};

// Builds a static mesh from a GLB at run time. Centres X/Z and grounds the
// model exactly like the prepared assets, in centimetres with Z up.
struct FHomeformGlb
{
    static TArray<FString> MaterialNames(const FString& Filename);
    static FString ThumbnailPath(const FString& Filename);
    static TArray<uint8> Thumbnail(const FString& Filename, class IImageWrapperModule& Images);
    // TargetSize (cm, X width, Y depth, Z height) stretches the model to its catalogue dimensions.
    static UStaticMesh* Load(const FString& Filename, UObject* Outer, UMaterialInterface* Parent, const FVector& TargetSize, FString& Error);
};
