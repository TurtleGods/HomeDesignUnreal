#include "HomeformMaker.h"
#include "HomeformDocument.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

namespace
{
using D = FHomeformDocument;
TSharedPtr<FJsonObject> ReadFile(const FString& Path)
{
    FString Text;
    TSharedPtr<FJsonObject> Json;
    if (FFileHelper::LoadFileToString(Text, *Path, FFileHelper::EHashOptions::None, FILEREAD_Silent | FILEREAD_AllowWrite))
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json);
    return Json;
}
bool WriteFile(const FString& Path, const TSharedRef<FJsonObject>& Json)
{
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
    const FString Temp = Path + TEXT(".tmp");
    return FFileHelper::SaveStringToFile(D::ToString(Json), *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && IFileManager::Get().Move(*Path, *Temp, true);
}
TArray<TSharedPtr<FJsonValue>> Strings(const TArray<FString>& List)
{
    TArray<TSharedPtr<FJsonValue>> Values;
    for (const FString& Text : List) Values.Add(MakeShared<FJsonValueString>(Text));
    return Values;
}
// Millimetres, or 0 when it is not a usable length.
double Length(const TMap<FString, FString>& Sizes, const FString& Id)
{
    const FString Text = Sizes.FindRef(Id).TrimStartAndEnd();
    double Value = 0;
    return Text.IsNumeric() && LexTryParseString(Value, *Text) && FMath::IsFinite(Value) && Value >= .5 && Value <= 1000 ? FMath::RoundToDouble(Value * 100) / 10 : 0;
}
bool IsJob(const FString& Name) { FGuid Guid; return FGuid::ParseExact(Name, EGuidFormats::Digits, Guid); }
}

const TArray<TPair<FString, FString>>& FHomeformMaker::Shapes()
{
    static const TArray<TPair<FString, FString>> List = {{TEXT("box"),TEXT("方形")},{TEXT("round"),TEXT("圓形")},{TEXT("oval"),TEXT("橢圓形")},{TEXT("l"),TEXT("L 形")},{TEXT("flat"),TEXT("薄片")}};
    return List;
}
const TArray<TPair<FString, FString>>& FHomeformMaker::AllFunctions()
{
    static const TArray<TPair<FString, FString>> List = {{TEXT("sit"),TEXT("可以坐")},{TEXT("open"),TEXT("可以打開")},{TEXT("left"),TEXT("往左開")},{TEXT("right"),TEXT("往右開")},
        {TEXT("support"),TEXT("可以放東西")},{TEXT("rest"),TEXT("放在桌面上")},{TEXT("rail"),TEXT("可以掛衣服")},{TEXT("hook"),TEXT("可以被掛起來")},{TEXT("light"),TEXT("可以發光")}};
    return List;
}
FString FHomeformMaker::KeyFile() { return FString(FPlatformProcess::UserHomeDir()) / TEXT(".homeform/openai-key.txt"); }

// Only the sizes that mean something for the shape: a round table has a diameter, not a width and a depth.
TArray<FMakeField> FHomeformMaker::Fields() const
{
    if (Shape == TEXT("round")) return {{TEXT("w"),TEXT("直徑")},{TEXT("h"),TEXT("高")}};
    if (Shape == TEXT("oval")) return {{TEXT("w"),TEXT("長")},{TEXT("d"),TEXT("寬")},{TEXT("h"),TEXT("高")}};
    if (Shape == TEXT("l")) return {{TEXT("w"),TEXT("總寬")},{TEXT("d"),TEXT("總深")},{TEXT("h"),TEXT("高")},{TEXT("main"),TEXT("主體深度")}};
    if (Shape == TEXT("flat")) return {{TEXT("w"),TEXT("寬")},{TEXT("h"),TEXT("高")},{TEXT("t"),TEXT("厚度"),true}};
    return {{TEXT("w"),TEXT("寬")},{TEXT("d"),TEXT("深")},{TEXT("h"),TEXT("高")}};
}
TArray<FMakeField> FHomeformMaker::FunctionFields() const
{
    TArray<FMakeField> List;
    if (Functions.Contains(TEXT("sit"))) List.Append({{TEXT("seatHeight"),TEXT("座面高"),true},{TEXT("seatDepth"),TEXT("座深"),true},{TEXT("seatWidth"),TEXT("座寬"),true}});
    if (Functions.Contains(TEXT("rail"))) List.Add({TEXT("railHeight"),TEXT("衣桿高"),true});
    return List;
}
void FHomeformMaker::Toggle(const FString& Function)
{
    if (!Functions.Remove(Function))
    {
        // Pairs that cannot both be true of one piece.
        auto Drop = [&](const TCHAR* A, const TCHAR* B) { if (Function == A) Functions.Remove(B); if (Function == B) Functions.Remove(A); };
        Drop(TEXT("open"), TEXT("left")); Drop(TEXT("open"), TEXT("right")); Drop(TEXT("rail"), TEXT("hook"));
        Functions.Add(Function);
    }
    Touch();
}

FString FHomeformMaker::Missing() const
{
    if (Photos.IsEmpty()) return TEXT("請加入至少一張照片。");
    if (Name.TrimStartAndEnd().IsEmpty()) return TEXT("請填寫名稱。");
    for (const FMakeField& Field : Fields())
    {
        const bool bEmpty = Sizes.FindRef(Field.Id).TrimStartAndEnd().IsEmpty();
        if (bEmpty && !Field.bOptional) return FString::Printf(TEXT("請填寫%s。"), *Field.Label);
        if (!bEmpty && !Length(Sizes, Field.Id)) return FString::Printf(TEXT("%s請填 0.5 到 1000 公分的數字。"), *Field.Label);
    }
    if (Length(Sizes, TEXT("h")) > 8000) return TEXT("高度不能超過 800 公分。");
    if (Shape == TEXT("l") && Length(Sizes, TEXT("main")) >= Length(Sizes, TEXT("d"))) return TEXT("主體深度要小於總深。");
    for (const FMakeField& Field : FunctionFields())
        if (!Sizes.FindRef(Field.Id).TrimStartAndEnd().IsEmpty())
        {
            const double Value = Length(Sizes, Field.Id);
            if (!Value) return FString::Printf(TEXT("%s請填 0.5 到 1000 公分的數字，或留空。"), *Field.Label);
            const bool bHeight = Field.Id.EndsWith(TEXT("Height"));
            if (bHeight && Value > Length(Sizes, TEXT("h"))) return FString::Printf(TEXT("%s不能大於總高。"), *Field.Label);
        }
    if (!FPaths::FileExists(KeyFile())) return TEXT("這台電腦還沒有 OpenAI API key。請把 key 單獨放在一行，存成 ") + KeyFile();
    return {};
}

TSharedRef<FJsonObject> FHomeformMaker::Request(const FString& Feedback) const
{
    auto Json = MakeShared<FJsonObject>();
    Json->SetStringField(TEXT("id"), TEXT("object"));
    Json->SetStringField(TEXT("pack"), PackId());
    Json->SetStringField(TEXT("name"), Name.TrimStartAndEnd().Left(60));
    Json->SetStringField(TEXT("shape"), Shape);
    Json->SetStringField(TEXT("details"), Details.TrimStartAndEnd().Left(1000));
    Json->SetArrayField(TEXT("functions"), Strings(Functions));
    Json->SetArrayField(TEXT("photos"), Strings(Photos));
    // Width, height, depth. A thickness that was not measured is null.
    const double Width = Length(Sizes, TEXT("w")), Depth = Shape == TEXT("round") ? Width : Length(Sizes, Shape == TEXT("flat") ? TEXT("t") : TEXT("d"));
    TArray<TSharedPtr<FJsonValue>> Size = {MakeShared<FJsonValueNumber>(Width), MakeShared<FJsonValueNumber>(Length(Sizes, TEXT("h")))};
    if (Depth) Size.Add(MakeShared<FJsonValueNumber>(Depth)); else Size.Add(MakeShared<FJsonValueNull>());
    Json->SetArrayField(TEXT("size"), Size);
    auto Form = MakeShared<FJsonObject>();
    if (Shape == TEXT("l")) { Form->SetStringField(TEXT("corner"), Corner); Form->SetNumberField(TEXT("main"), Length(Sizes, TEXT("main"))); }
    for (const FMakeField& Field : FunctionFields()) if (const double Value = Length(Sizes, Field.Id)) Form->SetNumberField(Field.Id, Value);
    Json->SetObjectField(TEXT("form"), Form);
    Json->SetNumberField(TEXT("limit"), Limit);
    if (!Feedback.IsEmpty() && Built)
    {
        Json->SetStringField(TEXT("from"), FString::Printf(TEXT("run-%d/model.js"), Built));
        Json->SetStringField(TEXT("feedback"), Feedback.TrimStartAndEnd().Left(1000));
    }
    return Json;
}

// ---- Folders ----

void FHomeformMaker::Open(const FString& InRoot)
{
    if (Root == InRoot) return;
    Stop();
    Root = InRoot;
    if (const auto Spent = ReadFile(Root / TEXT("spent.json"))) Total = D::Number(Spent, TEXT("usd"));
    New();
}

void FHomeformMaker::List()
{
    Past.Reset();
    TArray<FString> Names;
    auto& Files = IFileManager::Get();
    Files.FindFiles(Names, *(Root / TEXT("*")), false, true);
    Names.RemoveAll([](const FString& Folder) { return !IsJob(Folder); });
    Names.Sort([&](const FString& A, const FString& B) { return Files.GetTimeStamp(*(Root / A / TEXT("job.json"))) > Files.GetTimeStamp(*(Root / B / TEXT("job.json"))); });
    for (const FString& Folder : Names)
        if (const auto Job = ReadFile(Root / Folder / TEXT("job.json")))
        {
            const FString Title = D::String(Job, TEXT("name")).TrimStartAndEnd();
            Past.Add({Folder, Title.IsEmpty() ? TEXT("未命名") : Title, D::Number(Job, TEXT("built")) > 0});
        }
}

void FHomeformMaker::New()
{
    if (Busy() || !IsOpen()) return;
    if (SaveDue) Save();
    Id = FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
    Name.Reset(); Details.Reset(); Shape = TEXT("box"); Corner = TEXT("left");
    Sizes.Reset(); Functions.Reset(); Photos.Reset();
    Run = FRun(); Built = 0; bEditing = false; SaveDue = 0;
    List(); ++Revision;
}

void FHomeformMaker::Save()
{
    SaveDue = 0;
    if (!IsOpen() || (Name.IsEmpty() && Photos.IsEmpty() && !Built)) return;
    auto Json = MakeShared<FJsonObject>();
    Json->SetStringField(TEXT("name"), Name);
    Json->SetStringField(TEXT("shape"), Shape);
    Json->SetStringField(TEXT("corner"), Corner);
    Json->SetStringField(TEXT("details"), Details);
    auto Lengths = MakeShared<FJsonObject>();
    for (const auto& Pair : Sizes) Lengths->SetStringField(Pair.Key, Pair.Value);
    Json->SetObjectField(TEXT("sizes"), Lengths);
    Json->SetArrayField(TEXT("functions"), Strings(Functions));
    Json->SetArrayField(TEXT("photos"), Strings(Photos));
    Json->SetNumberField(TEXT("built"), Built);
    Json->SetNumberField(TEXT("run"), Run.Number);
    WriteFile(Folder() / TEXT("job.json"), Json);
}

bool FHomeformMaker::ReadRun(int32 Number, FRun& Out) const
{
    const auto Json = ReadFile(RunFolder(Number) / TEXT("state.json"));
    if (!Json) return false;
    Out.Number = Number;
    Out.bDone = D::Boolean(Json, TEXT("done")); Out.bOk = D::Boolean(Json, TEXT("ok"));
    Out.Text = D::String(Json, TEXT("text")); Out.Summary = D::String(Json, TEXT("summary")); Out.Warning = D::String(Json, TEXT("warning"));
    Out.Preview = D::String(Json, TEXT("preview"));
    Out.Step = D::Number(Json, TEXT("step")); Out.Steps = D::Number(Json, TEXT("steps"));
    Out.Cost = D::Number(Json, TEXT("cost")); Out.Seconds = D::Number(Json, TEXT("seconds"));
    Out.Views.Reset();
    Json->TryGetStringArrayField(TEXT("views"), Out.Views);
    return true;
}

bool FHomeformMaker::Load(const FString& InId)
{
    if (Busy() || !IsJob(InId)) return false;
    const auto Json = ReadFile(Root / InId / TEXT("job.json"));
    if (!Json) return false;
    New();
    Id = InId;
    Name = D::String(Json, TEXT("name")); Details = D::String(Json, TEXT("details"));
    const FString Given = D::String(Json, TEXT("shape"));
    if (Shapes().ContainsByPredicate([&](const auto& Pair) { return Pair.Key == Given; })) Shape = Given;
    Corner = D::String(Json, TEXT("corner")) == TEXT("right") ? TEXT("right") : TEXT("left");
    if (const auto Lengths = D::Child(Json, TEXT("sizes")))
        for (const auto& Pair : Lengths->Values) Sizes.Add(FString(Pair.Key), Pair.Value->AsString());
    Json->TryGetStringArrayField(TEXT("functions"), Functions);
    Functions.RemoveAll([](const FString& Text) { return !AllFunctions().ContainsByPredicate([&](const auto& Pair) { return Pair.Key == Text; }); });
    Json->TryGetStringArrayField(TEXT("photos"), Photos);
    Photos.RemoveAll([this](const FString& File) { return FPaths::GetCleanFilename(File) != File || !FPaths::FileExists(Folder() / File); });
    Built = D::Number(Json, TEXT("built"));
    // The last good model is what is shown; a run that was cut off is only counted.
    const int32 Last = D::Number(Json, TEXT("run"));
    if (Built && !ReadRun(Built, Run)) Built = 0;
    Run.Number = FMath::Max(Last, Built);
    ++Revision;
    return true;
}

bool FHomeformMaker::Delete()
{
    if (Busy() || !IsOpen() || !IsJob(Id)) return false;
    IFileManager::Get().DeleteDirectory(*Folder(), false, true);
    SaveDue = 0;
    New();
    return true;
}

// ---- Building ----

bool FHomeformMaker::Tool(FString& Program, FString& Script)
{
#if WITH_EDITOR
    Program = TEXT("node.exe");
    Script = FPaths::ProjectDir() / TEXT("Scripts/AiLab/make.mjs");
#else
    // Placed here by Scripts/package.ps1.
    const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Homeform/Maker"));
    Program = Folder / TEXT("node.exe");
    Script = Folder / TEXT("AiLab/make.mjs");
#endif
#if !UE_BUILD_SHIPPING
    // Automated runs use a stand-in for the AI.
    FParse::Value(FCommandLine::Get(), TEXT("HomeformMakeScript="), Script);
#endif
    Script = FPaths::ConvertRelativePathToFull(Script);
    return FPaths::FileExists(Script) && (FPaths::IsRelative(Program) || FPaths::FileExists(Program));
}

bool FHomeformMaker::Start(const FString& Feedback, const FString& Materials)
{
    if (Busy() || !IsOpen() || !Missing().IsEmpty()) return false;
    const int32 Number = Run.Number + 1;
    Run = FRun(); Run.Number = Number; Run.Feedback = Feedback;
    auto Fail = [&](const TCHAR* Text) { Run.bDone = true; Run.Text = Text; ++Revision; return false; };
    const auto Json = Request(Feedback);
    Json->SetStringField(TEXT("version"), FString::Printf(TEXT("1.0.%d"), Number));
    Json->SetStringField(TEXT("materials"), FPaths::ConvertRelativePathToFull(Materials));
    Save();
    FString Program, Script;
    if (!Tool(Program, Script)) return Fail(TEXT("找不到建模工具，請重新安裝或更新程式。"));
    if (!WriteFile(RunFolder(Number) / TEXT("request.json"), Json)) return Fail(TEXT("無法寫入資料，請檢查磁碟空間與權限。"));
    const FString Arguments = FString::Printf(TEXT("\"%s\" \"%s\" %u"), *Script, *FPaths::ConvertRelativePathToFull(RunFolder(Number)), FPlatformProcess::GetCurrentProcessId());
    // Below normal priority, so that the room stays smooth while the model is computed.
    Process = FPlatformProcess::CreateProc(*Program, *Arguments, false, true, true, nullptr, -1, *FPaths::GetPath(Script), nullptr);
    if (!Process.IsValid()) return Fail(TEXT("無法啟動建模工具。"));
    Run.Text = TEXT("正在準備");
    bRunning = true; bEditing = false; Began = FPlatformTime::Seconds(); NextLook = 0;
    ++Revision;
    return true;
}

void FHomeformMaker::Stop()
{
    if (SaveDue) Save();
    if (Process.IsValid())
    {
        if (FPlatformProcess::IsProcRunning(Process)) FPlatformProcess::TerminateProc(Process, true);
        FPlatformProcess::CloseProc(Process);
        Process.Reset();
    }
    bRunning = false;
}

void FHomeformMaker::Cancel()
{
    if (!Busy()) return;
    Stop();
    Run.bDone = true; Run.bOk = false;
    Run.Text = TEXT("已取消。AI 正在回答的那一步可能仍會計費。");
    ++Revision;
}

bool FHomeformMaker::Tick()
{
    const double Now = FPlatformTime::Seconds();
    if (SaveDue && Now >= SaveDue) Save();
    if (!Busy() || Now < NextLook) return false;
    NextLook = Now + .3;
    // Asked before reading, or a run that ends in between would look like a crash.
    const bool bAlive = FPlatformProcess::IsProcRunning(Process);
    const FString Preview = Run.Preview;
    FRun Read = Run;
    if (ReadRun(Run.Number, Read)) Run = Read;
    Run.Seconds = Now - Began;
    if (!Run.bDone && !bAlive) { Run.bDone = true; Run.bOk = false; Run.Text = TEXT("建模工具意外停止，請再試一次。"); }
    if (Run.bDone)
    {
        FPlatformProcess::CloseProc(Process); Process.Reset();
        bRunning = false;
        if (const auto Spent = ReadFile(Root / TEXT("spent.json"))) Total = D::Number(Spent, TEXT("usd"));
        if (Run.bOk) Built = Run.Number;
        Save(); List();
    }
    if (Run.bDone || Run.Preview != Preview) ++Revision;
    return Run.bDone && Run.bOk;
}
