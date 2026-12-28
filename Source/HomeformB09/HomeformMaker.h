#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformProcess.h"

// One size the user fills in, in centimetres.
struct FMakeField { FString Id, Label; bool bOptional = false; };

// Furniture the user has built from photos and sizes. Each piece is a folder on this computer with its photos, what was
// filled in (job.json) and one run-N folder for each time it was built or changed. The building is done by
// make.mjs from Scripts/AiLab, started in the background; it reports in run-N/state.json and leaves a model pack.
class FHomeformMaker
{
public:
    ~FHomeformMaker() { Stop(); }
    // How far one run may go, in US dollars.
    static constexpr double Limit = .10;

    // ---- What the user fills in ----
    FString Id, Name, Shape = TEXT("box"), Corner = TEXT("left"), Details;
    TMap<FString, FString> Sizes;
    TArray<FString> Functions, Photos;

    // ---- The run being shown ----
    struct FRun
    {
        int32 Number = 0;
        bool bDone = false, bOk = false;
        FString Text, Summary, Warning, Preview, Feedback;
        TArray<FString> Views;
        int32 Step = 0, Steps = 0;
        double Cost = 0, Seconds = 0;
    };
    FRun Run;
    // The run whose model is installed; 0 before there is one.
    int32 Built = 0;
    // Shows the form although the piece is already built.
    bool bEditing = false;
    double Total = 0;
    int32 Revision = 0;

    struct FPast { FString Id, Name; bool bBuilt; };
    TArray<FPast> Past;

    void Open(const FString& InRoot);
    bool IsOpen() const { return !Root.IsEmpty(); }
    void New();
    bool Load(const FString& InId);
    void Save();
    // Called when something was typed; written shortly after.
    void Touch() { SaveDue = FPlatformTime::Seconds() + .6; }
    bool Delete();
    void Toggle(const FString& Function);

    static const TArray<TPair<FString, FString>>& Shapes();
    static const TArray<TPair<FString, FString>>& AllFunctions();
    TArray<FMakeField> Fields() const;
    TArray<FMakeField> FunctionFields() const;
    // Why it cannot be built yet, in words for the user; empty when it can.
    FString Missing() const;
    // The request make.mjs reads.
    TSharedRef<FJsonObject> Request(const FString& Feedback) const;

    bool Busy() const { return bRunning; }
    bool Start(const FString& Feedback, const FString& Materials);
    void Cancel();
    void Stop();
    // True once, when a run has ended with a model.
    bool Tick();

    FString Folder() const { return Root / Id; }
    FString RunFolder(int32 Number) const { return Folder() / FString::Printf(TEXT("run-%d"), Number); }
    FString PackId() const { return TEXT("my-") + Id.Left(16); }
    FString ModelId() const { return PackId() + TEXT("/object"); }
    static bool IsMine(const FString& Pack) { return Pack.StartsWith(TEXT("my-")); }
    static FString KeyFile();

private:
    FString Root;
    FProcHandle Process;
    bool bRunning = false;
    double SaveDue = 0, NextLook = 0, Began = 0;
    void List();
    bool ReadRun(int32 Number, FRun& Out) const;
    static bool Tool(FString& Program, FString& Script);
};
