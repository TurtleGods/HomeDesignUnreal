#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonValue.h"

struct FHomeUpdate
{
    // Kind is "app" for the application itself "models" for furniture or "materials" for finishes.
    FString Kind, Id, Version, Name, Notes, AssetName, Url, Digest, ChecksumUrl;
    int64 Size = 0, ChecksumSize = 0;
    // An older version of this is already installed; false for something the user does not have yet.
    bool bInstalled = false;
};

// Updates published as GitHub releases of this project: the application as
// tag vX.Y.Z with Homeform-<platform>.zip, object packs as models-<slug>-vX.Y.Z
// with a single pack ZIP. Every download is checked against a SHA-256.
// No credentials are embedded: the release feed must be a public repository.
class FHomeformUpdates
{
public:
    static const TCHAR* Repository;
    static FString CurrentVersion();
    static FString Platform();
    // Where the user's own files live: beside the application once packaged, the project's Saved folder while developing.
    static FString UserRoot();
    static FString Cache();
    // Picks, from the release list GitHub returns, the newest version of each thing that is newer than what is installed.
    static bool Select(const FString& ReleasesJson, const FString& Platform, const TMap<FString, FString>& Installed, const FString& Current, TArray<FHomeUpdate>& Out);
    static void Select(const TArray<TSharedPtr<FJsonValue>>& Releases, const FString& Platform, const TMap<FString, FString>& Installed, const FString& Current, TArray<FHomeUpdate>& Out);
    // Only release attachments of this project, over HTTPS from github.com.
    static bool ValidUrl(const FString& Url);
    static bool ParseChecksum(const FString& Content, const FString& AssetName, FString& OutHex);
    static FString Sha256(const uint8* Data, int64 Size);
    static FString Sha256(const FString& Filename);
    // Hands a verified application ZIP to a separate updater, which unpacks it beside the installation, swaps the
    // application's own files once this process has exited, restarts it, and puts the old files back if it fails to start.
    static bool StartApplicationUpdate(const FString& Zip, const FString& Project, FString& Error);
    // Tells a waiting updater that this (new) version started correctly.
    static void AcknowledgeStartup();
    // What the last update did, reported once.
    static FString TakeLastResult();
#if PLATFORM_MAC
    // The system's own file dialog, asked for through AppleScript. Empty when cancelled. Not yet run on a Mac.
    static FString MacChooseFile(bool bSave, const FString& Prompt, const FString& SuggestedName);
#endif
};
