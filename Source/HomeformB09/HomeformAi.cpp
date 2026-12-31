#include "B09GameMode.h"
#include "HomeformAuth.h"
#include "HomeformWorld.h"
#include "HttpModule.h"
#include "Misc/Base64.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonSerializer.h"

// The design assistant. The server holds the model key, checks the account's
// permission and allowance, and answers with a plain description of a room.
// What is built from it is decided here.
namespace
{
using D = FHomeformDocument;
constexpr const TCHAR* AiUrl = TEXT("https://homedesign-api.pigeon-packet.com/api/ai");
// A development build can be pointed at an API run on this computer: -HomeformApi=http://127.0.0.1:5188
FString AiBase()
{
#if !UE_BUILD_SHIPPING
    FString Local;
    if (FParse::Value(FCommandLine::Get(), TEXT("HomeformApi="), Local) && Local.StartsWith(TEXT("http://127.0.0.1:")))
        return Local.LeftChop(Local.EndsWith(TEXT("/")) ? 1 : 0) + TEXT("/api/ai");
#endif
    return AiUrl;
}

const TCHAR* PieceName(const FString& Kind)
{
    static const TMap<FString, const TCHAR*> Names = {
        {TEXT("chair"),TEXT("椅子")},{TEXT("sofa"),TEXT("沙發")},{TEXT("bed"),TEXT("床")},{TEXT("table"),TEXT("桌子")},
        {TEXT("cabinet"),TEXT("廚櫃")},{TEXT("sink"),TEXT("水槽")},{TEXT("cooktop"),TEXT("爐台")},{TEXT("fridge"),TEXT("冰箱")},
        {TEXT("light"),TEXT("吸頂燈")}
    };
    const auto* Name = Names.Find(Kind);
    return Name ? *Name : nullptr;
}

TSharedPtr<FJsonObject> ReadJson(const FString& Text)
{
    TSharedPtr<FJsonObject> Json;
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json);
    return Json;
}

struct FAiPiece { FString Kind; double X, Y; int32 Degrees; };
struct FAiRoom
{
    FString Name, Note;
    // Centimetres, as the assistant gives them.
    double Width = 0, Depth = 0, Height = 0;
    TArray<FAiPiece> Pieces;
};

// False unless the text describes a room this program is willing to build.
// Pieces it does not know are left out rather than guessed at.
bool ReadRoom(const FString& Spec, FAiRoom& Out)
{
    const auto Json = ReadJson(Spec);
    const TArray<TSharedPtr<FJsonValue>>* Items;
    if (!Json || !Json->TryGetNumberField(TEXT("widthCm"), Out.Width) || !Json->TryGetNumberField(TEXT("depthCm"), Out.Depth)
        || !Json->TryGetNumberField(TEXT("heightCm"), Out.Height) || !Json->TryGetArrayField(TEXT("items"), Items)) return false;
    if (Out.Width < 200 || Out.Width > 1500 || Out.Depth < 200 || Out.Depth > 1500 || Out.Height < 220 || Out.Height > 400 || Items->Num() > 30) return false;
    Out.Name = D::String(Json, TEXT("name")).TrimStartAndEnd().Left(60);
    if (Out.Name.IsEmpty()) Out.Name = TEXT("AI 房間");
    Out.Note = D::String(Json, TEXT("note")).TrimStartAndEnd().Left(300);
    for (const auto& Value : *Items)
    {
        const auto Item = Value && Value->Type == EJson::Object ? Value->AsObject() : nullptr;
        FAiPiece Piece;
        double Turn = 0;
        if (!Item || !Item->TryGetStringField(TEXT("kind"), Piece.Kind) || !PieceName(Piece.Kind)
            || !Item->TryGetNumberField(TEXT("xCm"), Piece.X) || !Item->TryGetNumberField(TEXT("yCm"), Piece.Y)
            || !Item->TryGetNumberField(TEXT("rotation"), Turn) || !FMath::IsFinite(Piece.X + Piece.Y + Turn)) continue;
        Piece.Degrees = ((FMath::RoundToInt32(Turn / 90) % 4) + 4) % 4 * 90;
        Out.Pieces.Add(Piece);
    }
    return true;
}

// The assistant measures from the left and back walls; the design from the room's centre.
// A piece is kept wholly inside the walls whatever position was asked for.
void PlaceInside(const TSharedPtr<FJsonObject>& Item, const FAiPiece& Piece, double RoomWidth, double RoomDepth)
{
    const bool bSideways = Piece.Degrees % 180 != 0;
    const double Across = D::Number(Item, bSideways ? TEXT("Depth") : TEXT("Width")), Along = D::Number(Item, bSideways ? TEXT("Width") : TEXT("Depth"));
    auto Inside = [](double FromWall, double Room, double Size)
    { return Size >= Room ? 0.0 : FMath::Clamp(FromWall - Room / 2, -Room / 2 + Size / 2, Room / 2 - Size / 2); };
    Item->SetNumberField(TEXT("X"), Inside(Piece.X / 100, RoomWidth, Across));
    Item->SetNumberField(TEXT("Z"), Inside(Piece.Y / 100, RoomDepth, Along));
    // At zero a piece has its back to the back wall; a quarter turn puts it against the left wall.
    Item->SetNumberField(TEXT("Rotation"), FMath::DegreesToRadians(double(Piece.Degrees)));
}

FString Describe(const FAiRoom& Room)
{
    TArray<FString> Order;
    TMap<FString, int32> Count;
    for (const auto& Piece : Room.Pieces) { if (!Count.Contains(Piece.Kind)) Order.Add(Piece.Kind); ++Count.FindOrAdd(Piece.Kind); }
    FString Text = FString::Printf(TEXT("%s：寬 %.0f × 深 %.0f × 高 %.0f 公分"), *Room.Name, Room.Width, Room.Depth, Room.Height);
    TArray<FString> Parts;
    for (const FString& Kind : Order) Parts.Add(FString::Printf(TEXT("%s %d"), PieceName(Kind), Count[Kind]));
    Text += Parts.IsEmpty() ? TEXT("\n沒有放置家具。") : TEXT("\n") + FString::Join(Parts, TEXT("、"));
    if (!Room.Note.IsEmpty()) Text += TEXT("\n") + Room.Note;
    return Text;
}

#if !UE_BUILD_SHIPPING
FString Dollars(const TSharedPtr<FJsonObject>& Json, const TCHAR* Field)
{ return FString::Printf(TEXT("US$%.4f"), D::Number(Json, Field)); }
#endif
}

bool AHomeformWorld::NewRoom(const FString& Spec)
{
    FAiRoom Plan;
    // Checked before anything is replaced: a reply that cannot be built leaves the open design alone.
    if (!ReadRoom(Spec, Plan)) { Document.Status = TEXT("AI 回傳的房間無法建立。"); return false; }
    if (!NewProject(TEXT("empty"))) return false;
    // One undo step, and unsaved: the room is kept only if the user saves it.
    Document.BeginHold();
    Document.SetRootString(TEXT("Name"), Plan.Name);
    Document.SetRoomNumber(TEXT("Width"), Plan.Width / 100);
    Document.SetRoomNumber(TEXT("Depth"), Plan.Depth / 100);
    Document.SetRoomHeight(Plan.Height / 100);
    for (const auto& Piece : Plan.Pieces)
    {
        const auto Item = NewBuiltinItem(Piece.Kind, PieceName(Piece.Kind));
        PlaceInside(Item, Piece, Plan.Width / 100, Plan.Depth / 100);
        Document.Add(Item);
    }
    Document.EndHold();
    Document.SelectedId.Reset();
    Opened();
    return true;
}

void AB09Walker::AiRequest(FString Route, FString Body, TFunction<void(int32, FString)> Reply, bool bRetry)
{
    const FTCHARToUTF8 Utf8(*Body);
    // A room can take the model most of a minute.
    AiSend(Body.IsEmpty() ? TEXT("GET") : TEXT("POST"), MoveTemp(Route), TArray<uint8>(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length()),
        TEXT("application/json"), 120, MoveTemp(Reply), bRetry, true);
}

void AB09Walker::AiSend(FString Verb, FString Route, TArray<uint8> Body, FString Type, float Seconds, TFunction<void(int32, FString)> Reply, bool bRetry, bool bBusy)
{
    if (bBusy) bAiBusy = true;
    if (!Auth) { if (bBusy) bAiBusy = false; Reply(0, {}); return; }
    TWeakObjectPtr<AB09Walker> Weak(this);
    Auth->WithAccess(bRetry, [Weak, Verb, Route, Body = MoveTemp(Body), Type, Seconds, Reply, bRetry, bBusy, Account = AiOwner](FString Token)
    {
        auto* W = Weak.Get();
        if (!W || !W->Auth) return;
        if (W->Auth->Account() != Account || W->AiOwner != Account) { if (bBusy) W->bAiBusy = false; return; }
        if (Token.IsEmpty()) { if (bBusy) W->bAiBusy = false; Reply(0, {}); return; }
        const auto Req = FHttpModule::Get().CreateRequest();
        Req->SetURL(AiBase() + Route);
        Req->SetTimeout(Seconds);
        Req->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Token);
        Req->SetVerb(Verb);
        if (!Body.IsEmpty())
        {
            Req->SetHeader(TEXT("Content-Type"), Type);
            Req->SetContent(Body);
        }
        Req->OnProcessRequestComplete().BindLambda([Weak, Verb, Route, Body, Type, Seconds, Reply, bRetry, bBusy, Account](FHttpRequestPtr R, FHttpResponsePtr Response, bool Ok)
        {
            auto* Walker = Weak.Get();
            if (!Walker || !Walker->Auth) return;
            if (bBusy) Walker->bAiBusy = false;
            if (Walker->Auth->Account() != Account || Walker->AiOwner != Account) return;
            if (!Ok || !Response || R->GetURL() != Response->GetURL()) { Reply(0, {}); return; }
            const int32 Code = Response->GetResponseCode();
            // Refused before anything was reserved, so the same request may be sent again with a renewed token.
            if (Code == 401 && !bRetry) { Walker->AiSend(Verb, Route, Body, Type, Seconds, Reply, true, bBusy); return; }
            if (Code == 401) Walker->Auth->SignInAgain(TEXT("AI 服務不接受目前的登入，請重新登入。"));
            Reply(Code, Response->GetContentAsString());
        });
        if (!Req->ProcessRequest()) { if (bBusy) W->bAiBusy = false; Reply(0, {}); }
    });
}

namespace
{
TArray<TSharedPtr<FJsonValue>> ImageNames(const TArray<FString>& Files)
{
    TArray<TSharedPtr<FJsonValue>> Values;
    for (const auto& File : Files) Values.Add(MakeShared<FJsonValueString>(File));
    return Values;
}
TArray<FString> ReadNames(const TSharedPtr<FJsonObject>& Obj)
{
    TArray<FString> Files;
    Obj->TryGetStringArrayField(TEXT("images"), Files);
    Files.RemoveAll([](const FString& File) {
        FGuid Id;
        return !File.EndsWith(TEXT(".jpg")) || !FGuid::ParseExact(File.LeftChop(4), EGuidFormats::Digits, Id);
    });
    return Files;
}
}

void AB09Walker::ResetChats()
{
    if (bAgentRunning) StopDesignAgent();
    RemoteDesign.Reset();
    bAiMenu = bAiUnread = false;
    AiOwner.Reset(); AiFolder.Reset(); AiChat.Reset(); AiTitle.Reset(); AiQuota.Reset();
    AiLines.Reset(); AiRoom.Reset(); AiThreads.Reset(); AiAttachments.Reset(); AiDraft.Reset();
    ++AiRevision;
}

bool AB09Walker::SaveChat()
{
    if (AiChat.IsEmpty()) return false;
    auto Obj = MakeShared<FJsonObject>();
    Obj->SetStringField(TEXT("title"), AiTitle);
    Obj->SetStringField(TEXT("room"), AiRoom);
    Obj->SetStringField(TEXT("draft"), AiDraft);
    Obj->SetArrayField(TEXT("images"), ImageNames(AiAttachments));
    TArray<TSharedPtr<FJsonValue>> Messages;
    for (const auto& Line : AiLines)
    {
        auto Msg = MakeShared<FJsonObject>();
        Msg->SetBoolField(TEXT("user"), Line.User);
        Msg->SetStringField(TEXT("text"), Line.Text);
        Msg->SetArrayField(TEXT("images"), ImageNames(Line.Images));
        if (!Line.Needs.IsEmpty()) Msg->SetArrayField(TEXT("missing"), Line.Needs);
        Messages.Add(MakeShared<FJsonValueObject>(Msg));
    }
    Obj->SetArrayField(TEXT("messages"), Messages);
    const FString Path = AiFolder / (AiChat + TEXT(".json"));
    const FString Temp = Path + TEXT(".tmp");
    if (!FFileHelper::SaveStringToFile(D::ToString(Obj), *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
        || !IFileManager::Get().Move(*Path, *Temp, true))
    {
        AiStatus = TEXT("無法儲存對話，請檢查本機空間與權限。");
        return false;
    }
    AiThreads.RemoveAll([this](const auto& Pair){return Pair.Key == AiChat;});
    AiThreads.Insert(TPair<FString,FString>(AiChat,AiTitle),0);
    return true;
}

void AB09Walker::SelectChat(FString Id)
{
    if (bAiBusy) return;
    // A design waiting for the user belongs to the chat it was asked in. Leaving that chat ends it, keeping what is done.
    if (bAgentRunning && !AiPause.IsEmpty()) StopDesignAgent();
    if (!AiChat.IsEmpty() && !SaveChat()) return;
    FString Raw;
    TSharedPtr<FJsonObject> Obj;
    if (!Id.IsEmpty())
    {
        if (!FFileHelper::LoadFileToString(Raw, *(AiFolder / (Id + TEXT(".json")))) || !(Obj = ReadJson(Raw)))
        { AiStatus = TEXT("無法讀取對話。"); return; }
    }
    AiStatus.Reset(); AiRoom.Reset(); AiLines.Reset(); AiAttachments.Reset(); AiDraft.Reset();
    AiChat = Obj ? Id : FGuid::NewGuid().ToString(EGuidFormats::Digits);
    AiTitle = Obj ? D::String(Obj,TEXT("title")) : TEXT("新對話");
    if (Obj)
    {
        AiDraft = D::String(Obj,TEXT("draft"));
        AiAttachments = ReadNames(Obj);
        AiRoom = D::String(Obj,TEXT("room"));
        const TArray<TSharedPtr<FJsonValue>>* Messages = nullptr;
        if (Obj->TryGetArrayField(TEXT("messages"), Messages))
            for (const auto& Value : *Messages)
            {
                const TSharedPtr<FJsonObject>* Msg = nullptr;
                if (Value->TryGetObject(Msg))
                {
                    AiLines.Add(FAiLine{D::Boolean(*Msg,TEXT("user")), D::String(*Msg,TEXT("text")), ReadNames(*Msg)});
                    const TArray<TSharedPtr<FJsonValue>>* Needs=nullptr;
                    if ((*Msg)->TryGetArrayField(TEXT("missing"),Needs)) AiLines.Last().Needs=*Needs;
                }
            }
    }
    SaveChat();
    ++AiRevision;
}

void AB09Walker::DeleteChat()
{
    if (bAiBusy || AiChat.IsEmpty()) return;
    if (!IFileManager::Get().Delete(*(AiFolder / (AiChat + TEXT(".json"))),true))
    { AiStatus = TEXT("無法刪除對話。"); return; }
    for (const auto& Line : AiLines)
        for (const auto& File : Line.Images) IFileManager::Get().Delete(*(AiFolder / File));
    for (const auto& File : AiAttachments) IFileManager::Get().Delete(*(AiFolder / File));
    AiThreads.RemoveAll([this](const auto& Pair){return Pair.Key == AiChat;});
    AiChat.Reset();
    SelectChat(AiThreads.IsEmpty() ? FString() : AiThreads[0].Key);
}

void AB09Walker::ToggleAi()
{
    if (bPhoto) return;
    if (bAiMenu) bAiMenu = false; else OpenAi();
}

void AB09Walker::OpenAi()
{
    const bool bLocal = AiLocal();
    static bool bOptionsRead = false;
    if (!bOptionsRead && !bDesignSmoke) { bOptionsRead = true; LoadAgentOptions(); }
    if (!bLocal && IsOffline()) { AccountAction(); return; }
    if (!bLocal && (!Auth || !Auth->CanSync())) { Notice = TEXT("登入後才能使用 AI 設計助理。"); return; }
    // Conversations held without an account are kept apart from every account's.
    const FString Account = Auth && !IsOffline() ? Auth->Account() : FString(TEXT("local"));
    if (AiOwner != Account || AiChat.IsEmpty())
    {
        ResetChats();
        AiOwner = Account;
        AiFolder = FString(FPlatformProcess::UserSettingsDir()) / TEXT("HomeformB09/Ai") / AiOwner;
        auto& Files = IFileManager::Get();
        Files.MakeDirectory(*AiFolder,true);
        TArray<FString> Names;
        Files.FindFiles(Names, *(AiFolder / TEXT("*.json")),true,false);
        Names.Sort([&](const FString& A,const FString& B){return Files.GetTimeStamp(*(AiFolder/A)) > Files.GetTimeStamp(*(AiFolder/B));});
        for (const auto& Name : Names)
        {
            FGuid Id;
            FString Raw;
            if (!FGuid::ParseExact(Name.LeftChop(5),EGuidFormats::Digits,Id) || !FFileHelper::LoadFileToString(Raw,*(AiFolder/Name))) continue;
            if (auto Obj = ReadJson(Raw)) AiThreads.Emplace(Name.LeftChop(5),D::String(Obj,TEXT("title")));
        }
        SelectChat(AiThreads.IsEmpty() ? FString() : AiThreads[0].Key);
        FString Legacy;
        if (Names.Num()==1 && Names[0]==TEXT("history.json") && FFileHelper::LoadFileToString(Legacy,*(AiFolder/Names[0])))
            if (auto Old = ReadJson(Legacy))
            {
                TArray<FString> Lines;
                Old->TryGetStringArrayField(TEXT("lines"),Lines);
                for(const auto& Line : Lines) if(!Line.IsEmpty()) AiLines.Add(FAiLine{Line[0]=='U',Line.Mid(1),{}});
                AiRoom = D::String(Old,TEXT("room"));
                AiTitle = TEXT("先前對話");
                if (SaveChat()) Files.Delete(*(AiFolder/Names[0]));
            }
    }
    bAiMenu = true;
    if (bAiMake) ShowMake(true);
    if (bAiBusy) return;
    if (bLocal)
    {
        AiStatus.Reset();
        AiQuota = FString::Printf(TEXT("開發版本機直連：不經伺服器，用這台電腦的 API key。本次開啟累計 US$%.4f"), AiLocalSpent);
        return;
    }
    AiStatus = TEXT("正在取得本月額度…");
    AiRequest(TEXT("/usage"), {}, [this](int32 Code, FString Data)
    {
        const auto Json = ReadJson(Data);
        if (Code != 200 || !Json) { AiStatus = Code == 0 ? TEXT("無法連線到 AI 服務。") : FString::Printf(TEXT("無法取得額度（%d）。"), Code); return; }
#if !UE_BUILD_SHIPPING
        AiQuota = FString::Printf(TEXT("本月額度 %s，剩餘 %s"), *Dollars(Json, TEXT("limitUsd")), *Dollars(Json, TEXT("remainingUsd")));
#endif
        AiStatus = D::Boolean(Json, TEXT("enabled")) ? FString() : TEXT("AI 功能尚未啟用。");
    });
}

void AB09Walker::AskAi(const FString& Prompt)
{
    FString Text = Prompt.TrimStartAndEnd();
    // A design that waits for the user takes what is typed as a note on the brief, then goes on.
    if (bAgentRunning && !AiPause.IsEmpty())
    {
        if (DesignWaitsHere()) { AiDraft.Reset(); ContinueDesignAgent(Text.Left(600)); return; }
        // It waits in another chat or on a plan changed since. What is typed here is a new request, not a note on it.
        StopDesignAgent();
        AiStatus.Reset();
    }
    if (Text.IsEmpty() && !AiAttachments.IsEmpty()) Text = TEXT("請依照參考圖片規劃房間。");
    if (AiChat.IsEmpty() || bAiBusy || Text.IsEmpty() || (!AiLocal() && (!Auth || !Auth->CanSync()))) return;
    if (Text.Len() > 2000) { AiStatus = TEXT("描述請在 2000 字以內。"); return; }
    TArray<TSharedPtr<FJsonValue>> Images;
    TArray<FString> Pictures;
    for (const auto& File : AiAttachments)
    {
        TArray<uint8> Data;
        if (!FFileHelper::LoadFileToArray(Data, *(AiFolder / File)) || Data.IsEmpty())
        { AiStatus = TEXT("找不到附件，請移除後再加入。"); return; }
        Pictures.Add(FBase64::Encode(Data));
        Images.Add(MakeShared<FJsonValueString>(Pictures.Last()));
    }
    if (AiLines.IsEmpty() && AiTitle == TEXT("新對話")) AiTitle = Text.Left(26).Replace(TEXT("\n"),TEXT(" "));
    AiLines.Add(FAiLine{true,Text,AiAttachments});
    AiAttachments.Reset(); AiDraft.Reset();
    if (!SaveChat())
    {
        AiAttachments = AiLines.Last().Images;
        AiLines.Pop(); AiDraft = Prompt;
        return;
    }
    ++AiRevision;
    AiStatus = TEXT("AI 正在設計，可能需要一分鐘…");
    const auto Request = MakeShared<FJsonObject>();
    Request->SetStringField(TEXT("requestId"), FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower));
    Request->SetStringField(TEXT("prompt"), Text);
    // A follow-up changes the room already on the table.
    if (const auto Previous = ReadJson(AiRoom); Previous && !IsFurnish(AiRoom)) Request->SetObjectField(TEXT("previous"), Previous);
    if (!Images.IsEmpty()) Request->SetArrayField(TEXT("images"), Images);
    const FString SceneStamp = AiDesigns() ? AiSceneStamp() : FString();
    // With a plan open the assistant works on it. Without one the server draws a new plain room.
    // A plan offered for this very home and not yet applied is what a follow-up changes.
    auto PendingPlan = AiDesigns() ? ReadJson(AiRoom) : nullptr;
    if (!PendingPlan || D::String(PendingPlan,TEXT("_scene")) != SceneStamp) PendingPlan.Reset();
    else PendingPlan->RemoveField(TEXT("_scene"));
    const FString Unapplied = PendingPlan ? D::ToString(PendingPlan) : FString();
    if (AiLocal()) StartDesignAgent(Text, Unapplied, Pictures);
    else
    {
        const auto Plain = [this, Route = FString(Images.IsEmpty() ? TEXT("/rooms") : TEXT("/rooms-with-images")), Body = D::ToString(Request)]
        {
            AiStatus = TEXT("AI 正在設計，可能需要一分鐘…");
            AiRequest(Route, Body, [this](int32 Code, FString Data) { AcceptDesign({}, Code, Data, false); });
        };
        // With a plan open the server designs it zone by zone. What it does not take as a design is asked the old way.
        if (AiDesigns()) StartRemoteDesign(Text, Unapplied, Pictures, Plain);
        else Plain();
    }
}

void AB09Walker::AcceptDesign(const FString& SceneStamp,int32 Code,FString Data,bool bReview)
{
    const auto Json = ReadJson(Data);
    const FString Reason = D::String(Json, TEXT("code"));
#if !UE_BUILD_SHIPPING // Dollar amounts are for development; customers do not see them.
    const TSharedPtr<FJsonObject>* Usage = nullptr;
    if (Json && Json->TryGetObjectField(TEXT("usage"), Usage) && D::Boolean(*Usage, TEXT("local")))
        AiQuota = FString::Printf(TEXT("本機直連｜輸入 %.0f、輸出 %.0f tokens｜估計 %s，累計 US$%.4f"), D::Number(*Usage,TEXT("inputTokens")), D::Number(*Usage,TEXT("outputTokens")), *Dollars(*Usage, TEXT("costUsd")), AiLocalSpent);
    else if (Json && Json->TryGetObjectField(TEXT("usage"), Usage))
        AiQuota = FString::Printf(TEXT("這次 %s，本月剩餘 %s"), *Dollars(*Usage, TEXT("costUsd")), *Dollars(*Usage, TEXT("remainingUsd")));
#endif
    const TSharedPtr<FJsonObject>* Room = nullptr;
    FAiRoom Plan;
    FString Answer;
    // A plan for the open design is told apart by its shape; it is carried out here, not in a new project.
    if (Code == 200 && Json && Json->TryGetObjectField(TEXT("room"), Room) && IsFurnish(D::ToString(*Room)))
    {
        const bool Actions = (*Room)->HasTypedField<EJson::Array>(TEXT("actions"));
        if (Actions) (*Room)->SetStringField(TEXT("_scene"),SceneStamp);
        const auto& Wanted = (*Room)->GetArrayField(Actions ? TEXT("actions") : TEXT("items"));
        const FString Colours = D::String(*Room, TEXT("wallColour")) + D::String(*Room, TEXT("floorColour")) + D::String(*Room, TEXT("ceilingColour"));
        if (Actions && (SceneStamp.IsEmpty() || SceneStamp != AiSceneStamp())) { Answer = TEXT("等待期間設計稿或素材已變更，請重新規劃。"); AiRoom.Reset(); }
        else
        {
            Answer = DescribeFurnish(D::ToString(*Room));
            if (Wanted.IsEmpty() && Colours.IsEmpty() && !D::Number(*Room, TEXT("kelvin")) && !D::Number(*Room, TEXT("brightnessPercent")))
            {
                if (bReview && Actions) Answer+=TEXT("\n審查未提供修訂操作，已保留原提案。");
                else AiRoom.Reset();
            }
            else { AiRoom = D::ToString(*Room); Answer += TEXT("\n\n按「套用到目前的設計稿」，或繼續描述要調整的地方。"); }
        }
    }
    else if (Code == 200 && Json && Json->TryGetObjectField(TEXT("room"), Room) && ReadRoom(D::ToString(*Room), Plan))
    {
        if (Plan.Pieces.IsEmpty() && !Plan.Note.IsEmpty()) Answer = Plan.Note;
        else { AiRoom = D::ToString(*Room); Answer = Describe(Plan) + TEXT("\n按「使用提案建立新設計稿」開啟，或繼續描述要調整的地方。"); }
    }
    else if (Code==409) Answer=TEXT("設計稿已變更，請重新規劃。");
    else Answer = !D::String(Json, TEXT("local")).IsEmpty() ? D::String(Json, TEXT("local")) : Code == 404 ? TEXT("伺服器尚未支援圖片，請更新 AI 服務後重試。")
        : Code == 0 ? TEXT("沒有收到回覆，請檢查網路後再試。若這次已完成，用量會算在本月額度內。")
        : Code == 200 ? TEXT("AI 回傳的房間無法建立，請換個說法再試。")
        : Code == 401 ? TEXT("請重新登入後再試。")
        : Code == 402 ? TEXT("本月的 AI 額度已用完。")
        : Code == 403 ? TEXT("此帳號尚未開通 AI 功能，請聯絡管理員。")
        : Code == 422 ? TEXT("AI 無法處理這個要求：") + D::String(Json, TEXT("message"))
        : Reason == TEXT("incomplete") ? TEXT("AI 沒有回傳可用的房間，請換個說法再試。")
        : Reason == TEXT("disabled") ? TEXT("AI 功能尚未啟用。")
        : Reason == TEXT("budget") ? TEXT("本月的 AI 服務預算已用完，請下個月再試或聯絡管理員。")
        : FString::Printf(TEXT("AI 服務暫時無法使用（%d），請稍後再試。"), Code);
    if (bReview) Answer=TEXT("渲染審查（原稿未變更）\n")+Answer;
    AiLines.Add(FAiLine{false,Answer,{}});
    const TArray<TSharedPtr<FJsonValue>>* Needs=nullptr;
    if (Room && Room->IsValid() && SceneStamp==AiSceneStamp() && (*Room)->TryGetArrayField(TEXT("missing"),Needs))
        AiLines.Last().Needs=*Needs;
    bAiUnread = !AiShown();
    ++AiRevision;
    AiStatus.Reset();
    SaveChat();
}

// ---- Building furniture ----

void AB09Walker::ShowMake(bool bShow)
{
    bAiMake = bShow;
    if (bShow && !Maker.IsOpen()) Maker.Open(FString(FPlatformProcess::UserSettingsDir()) / TEXT("HomeformB09/Make"));
    MakeStatus.Reset();
}

bool AB09Walker::MakeFurniture(const FString& Feedback)
{
    MakeStatus.Reset();
    return World && Maker.Start(Feedback, World->Packs.SurfaceRoot());
}

void AB09Walker::TickMake()
{
    // Ctrl+V with the window open adds the picture on the clipboard, wherever the keyboard is. Inside a text box the
    // window itself sees the key first.
    if (const auto* PC = Cast<APlayerController>(GetController()); PC && AiShown() && PC->WasInputKeyJustPressed(EKeys::V)
        && (PC->IsInputKeyDown(EKeys::LeftControl) || PC->IsInputKeyDown(EKeys::RightControl))) PasteImages();
    if (!World || !Maker.IsOpen()) return;
    const bool bWas = Maker.Busy();
    const bool bBuilt = Maker.Tick();
    if (bWas && !Maker.Busy() && !(AiShown() && bAiMake)) bAiUnread = true;
    if (!bBuilt) return;
    // The piece joins the catalogue at once; one already standing in the room takes on the new model.
    FHomeformPack Pack; FString Error;
    if (!World->Packs.Install(Maker.RunFolder(Maker.Built) / TEXT("pack"), Pack, Error)) { MakeStatus = TEXT("無法加入「我的家具」：") + Error; return; }
    World->RefreshPacks();
    Changed();
    Notice = TEXT("「") + Maker.Name + TEXT("」建立完成，已加入「我的家具」。");
}

void AB09Walker::PlaceMade()
{
    if (!World) return;
    if (!World->FindModel(Maker.ModelId()))
    {
        // Removed under "installed packs" since; it is still kept with the photos.
        FHomeformPack Pack; FString Error;
        if (!World->Packs.Install(Maker.RunFolder(Maker.Built) / TEXT("pack"), Pack, Error)) { MakeStatus = Error; return; }
        World->RefreshPacks();
    }
    bAiMenu = false;
    PlaceModel(Maker.ModelId());
    Notice = TEXT("移動滑鼠選位置，左鍵放下，右鍵取消。");
}

void AB09Walker::DeleteMade()
{
    if (!World || Maker.Busy()) return;
    FString Error;
    if (!World->Packs.Remove(Maker.PackId(), Error)) { MakeStatus = Error; return; }
    Maker.Delete();
    CancelPlacement();
    World->RefreshPacks();
    Changed();
    Notice = TEXT("已刪除這件家具。");
}

void AB09Walker::RemoveMakePhoto(const FString& File)
{
    if (Maker.Busy() || !Maker.Photos.Remove(File)) return;
    IFileManager::Get().Delete(*(Maker.Folder() / File));
    Maker.Save(); ++Maker.Revision;
}

void AB09Walker::BuildAiRoom()
{
    if (bAiBusy || AiRoom.IsEmpty()) return;
    if (IsFurnish(AiRoom))
    {
        if (IsPlacing() || bDragging) { AiStatus=TEXT("請先完成放置或拖曳，再套用提案。"); return; }
        // Placed once: what stands in the room afterwards is part of the design the next request describes.
        AiLines.Add(FAiLine{false, ApplyFurnish(AiRoom), {}});
        AiRoom.Reset();
        ++AiRevision;
        SaveChat();
        return;
    }
    bAiMenu = false;
    RequestProject(TEXT("ai:room"));
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHomeformAiRoomTest, "Homeform.Ai.Room",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHomeformAiRoomTest::RunTest(const FString&)
{
    FAiRoom Room;
    TestTrue(TEXT("A described room is read"), ReadRoom(TEXT("{\"name\":\" 客廳 \",\"widthCm\":400,\"depthCm\":500,\"heightCm\":260,\"note\":\"n\",\"items\":[")
        TEXT("{\"kind\":\"sofa\",\"xCm\":0,\"yCm\":250,\"rotation\":90},{\"kind\":\"piano\",\"xCm\":1,\"yCm\":1,\"rotation\":0},")
        TEXT("{\"kind\":\"sofa\",\"xCm\":200,\"yCm\":9000,\"rotation\":-180},{\"kind\":\"light\",\"xCm\":200}]}"), Room));
    TestEqual(TEXT("Name"), Room.Name, FString(TEXT("客廳")));
    TestEqual(TEXT("Unknown and incomplete pieces are left out"), Room.Pieces.Num(), 2);
    TestTrue(TEXT("Summary"), Describe(Room).Contains(TEXT("沙發 2")));
    if (Room.Pieces.Num() == 2)
    {
        const auto Sofa = MakeShared<FJsonObject>();
        Sofa->SetNumberField(TEXT("Width"), 2); Sofa->SetNumberField(TEXT("Depth"), .9);
        PlaceInside(Sofa, Room.Pieces[0], 4, 5);
        // Turned a quarter, its 0.9 m depth lies across the room: the centre stops 0.45 m from the left wall.
        TestEqual(TEXT("Kept off the left wall"), D::Number(Sofa, TEXT("X")), -1.55, 1e-6);
        TestEqual(TEXT("Centred along the depth"), D::Number(Sofa, TEXT("Z")), 0.0, 1e-6);
        TestEqual(TEXT("Faces away from the left wall"), D::Number(Sofa, TEXT("Rotation")), double(HALF_PI), 1e-6);
        PlaceInside(Sofa, Room.Pieces[1], 4, 5);
        TestEqual(TEXT("Kept off the front edge"), D::Number(Sofa, TEXT("Z")), 2.05, 1e-6);
        TestEqual(TEXT("Half a turn"), D::Number(Sofa, TEXT("Rotation")), double(PI), 1e-6);
        PlaceInside(Sofa, Room.Pieces[0], 4, .5);
        TestEqual(TEXT("A piece wider than the room is centred"), D::Number(Sofa, TEXT("Z")), 0.0, 1e-6);
    }
    for (const TCHAR* Bad : { TEXT(""), TEXT("[]"), TEXT("{\"widthCm\":400,\"depthCm\":500,\"heightCm\":260}"),
        TEXT("{\"widthCm\":40,\"depthCm\":500,\"heightCm\":260,\"items\":[]}"), TEXT("{\"widthCm\":400,\"depthCm\":500,\"heightCm\":900,\"items\":[]}") })
    {
        FAiRoom Refused;
        TestFalse(FString::Printf(TEXT("Refused: %s"), Bad), ReadRoom(Bad, Refused));
    }
    return true;
}
#endif
