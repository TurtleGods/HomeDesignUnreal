// The design agent as a released build has it. The server holds the flow, the model key and what each account spends.
// Here the plan is sent, each trial the server asks for is tried on a copy and drawn, and the outcome is sent back.
// The exchange is described in HomeDesignApi's README under 室內設計.
#include "B09GameMode.h"
#include "HomeformPacks.h"
#include "HomeformUpdates.h"
#include "HomeformWorld.h"
#include "Async/Async.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageUtils.h"
#include "Misc/Base64.h"
#include "Misc/FileHelper.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "TimerManager.h"
#include "Containers/StringConv.h"

namespace RoomReview
{
using Doc=FHomeformDocument;
using Json=TSharedPtr<FJsonObject>;
using Values=TArray<TSharedPtr<FJsonValue>>;
Json Parse(const FString&);
void Prepare(const AHomeformWorld&,const Json&);
Json Layout(const AHomeformWorld&,const Json&);
void Adjust(const AHomeformWorld&,const Json&,const FString&);
void AddCatalog(const AHomeformWorld&,const Json&);

namespace
{
const TCHAR* Stopped=TEXT("已停止設計。原稿未變更，已送出的請求仍可能計費。");

TArray<uint8> Bytes(const Json& Object)
{
    FString Text;
    FJsonSerializer::Serialize(Object.ToSharedRef(),TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
    const FTCHARToUTF8 Utf8(*Text);
    return TArray<uint8>(reinterpret_cast<const uint8*>(Utf8.Get()),Utf8.Length());
}

// A finish as the flow looks at it: a small picture of its colour texture, made once and kept beside the thumbnails.
FString Swatch(const FString& Texture,IImageWrapperModule& Codec)
{
    const auto Stat=IFileManager::Get().GetStatData(*Texture);
    if (!Stat.bIsValid) return {};
    const FString Signature=FPaths::ConvertRelativePathToFull(Texture)+FString::Printf(TEXT("|%lld|%lld"),Stat.FileSize,Stat.ModificationTime.GetTicks());
    const FString File=FPaths::ProjectSavedDir()/TEXT("CatalogThumbs/v1")/(TEXT("swatch-")+FMD5::HashBytes(reinterpret_cast<const uint8*>(*Signature),Signature.Len()*sizeof(TCHAR))+TEXT(".jpg"));
    if (FPaths::FileExists(File)) return File;
    TArray<uint8> Packed;
    if (Stat.FileSize>64000000 || !FFileHelper::LoadFileToArray(Packed,*Texture,FILEREAD_Silent)) return {};
    const auto Format=Codec.DetectImageFormat(Packed.GetData(),Packed.Num());
    const auto Image=Format==EImageFormat::Invalid?nullptr:Codec.CreateImageWrapper(Format);
    TArray64<uint8> Raw;
    if (!Image || !Image->SetCompressed(Packed.GetData(),Packed.Num()) || !Image->GetRaw(ERGBFormat::BGRA,8,Raw)) return {};
    const int32 Width=Image->GetWidth(),Height=Image->GetHeight();
    if (Width<1 || Height<1 || Raw.Num()!=int64(Width)*Height*4) return {};
    constexpr int32 N=160;
    TArray<FColor> Small;
    const TArray<FColor> Full(reinterpret_cast<const FColor*>(Raw.GetData()),Width*Height);
    FImageUtils::ImageResize(Width,Height,Full,N,N,Small,false);
    for (auto& Pixel:Small) Pixel.A=255;
    const auto Jpeg=Codec.CreateImageWrapper(EImageFormat::JPEG);
    if (!Jpeg || !Jpeg->SetRaw(Small.GetData(),Small.Num()*4,N,N,ERGBFormat::BGRA,8)) return {};
    const auto& Out=Jpeg->GetCompressed(85);
    return !Out.IsEmpty() && FFileHelper::SaveArrayToFile(Out,*File)?File:FString();
}
}

class FRemote : public TSharedFromThis<FRemote>
{
public:
    using FAnswer=TFunction<void(int32,FString)>;
    TWeakObjectPtr<AB09Walker> Owner;
    // Id names the design on the server. It is also the request ID of its start.
    FString Id,Stamp,Chat,Account;
    bool Stopping=false,Began=false;
    // The request as it was asked before there was a design agent, for what the server does not take as a design.
    TFunction<void()> Single;
    // A test stands in for the server.
    TFunction<void(const FString&,const FString&,const TArray<uint8>&,FAnswer)> Transport;
    // The start, kept to send again once the pictures the server lacks are there, and where each picture is.
    Json Start;
    // The plan of a change, made ready here, while the server solves its layout.
    Json Staged;
    TMap<FString,FString> Pictures;
    TArray<FString> Queue;
    int32 Flying=0,Sent=0,Rounds=0;
    bool UploadFailed=false,Uploading=false;

    bool Here(const AB09Walker& W) const
    {
        return W.AiChat==Chat && W.AiOwner==Account && W.World && W.bDesign && W.AiSceneStamp()==Stamp;
    }
    AB09Walker* Current()
    {
        auto* W=Owner.Get();
        if (!W || W->RemoteDesign.Get()!=this) return nullptr;
        if (!Here(*W))
        {
            const auto Hold=AsShared();
            Halt(false);
            End(*W);
            W->AiStatus=TEXT("設計稿、素材或對話已變更，已停止並捨棄暫存提案。");
            return nullptr;
        }
        return W;
    }
    // The walker keeps the design alive while it runs or waits for the user. Whoever calls this still holds it.
    void End(AB09Walker& W)
    {
        if (W.RemoteDesign.Get()==this) W.RemoteDesign.Reset();
        W.bAgentRunning=W.bAiBusy=false;
        W.AiPause.Reset();
        ++W.AiRevision;
    }
    void Send(AB09Walker& W,const FString& Verb,const FString& Route,TArray<uint8> Body,const FString& Type,FAnswer Answer)
    {
        if (Transport) Transport(Verb,Route,Body,MoveTemp(Answer));
        // A step is one request to the model and one solve on the server, which allows itself 300 seconds.
        else W.AiSend(Verb,Route,MoveTemp(Body),Type,290,MoveTemp(Answer),false);
    }
    void Later(AB09Walker& W,float Seconds,TFunction<void()> Next)
    {
        FTimerHandle Handle;
        W.GetWorldTimerManager().SetTimer(Handle,FTimerDelegate::CreateLambda([Self=AsShared(),Next=MoveTemp(Next)]{Next();}),Seconds,false);
    }

    void Begin(AB09Walker& W,const FString& Prompt,const FString& Previous,const TArray<FString>& Photos)
    {
        Owner=&W;
        ++W.DesignSerial;
        W.bAgentRunning=W.bAiBusy=true;
        W.AiPause.Reset();
        W.RemoteDesign=AsShared();
        Stamp=W.AiSceneStamp(); Chat=W.AiChat; Account=W.AiOwner;
        Id=FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower);
        W.AiStatus=TEXT("正在整理格局、家具與材質清單…");
        Start=MakeShared<FJsonObject>();
        Start->SetStringField(TEXT("requestId"),Id);
        Start->SetStringField(TEXT("prompt"),Prompt);
        Start->SetObjectField(TEXT("scene"),Doc::Clone(W.World->Document.Root));
        // For a change to what is there, the home is described the way the actions name it.
        Start->SetStringField(TEXT("brief"),W.DesignBrief());
        if (!Previous.IsEmpty()) Start->SetStringField(TEXT("previous"),Previous);
        AddCatalog(*W.World,Start);
        Values Images;
        for (const auto& Photo:Photos) Images.Add(MakeShared<FJsonValueString>(Photo));
        Start->SetArrayField(TEXT("photos"),Images);
        auto Options=MakeShared<FJsonObject>();
        Options->SetNumberField(TEXT("budgetUsd"),FMath::Clamp(W.AiBudgetUsd,.02,1.));
        Options->SetBoolField(TEXT("confirmBrief"),W.bAiConfirmBrief);
        Options->SetBoolField(TEXT("confirmZones"),W.bAiConfirmZones);
        Start->SetObjectField(TEXT("options"),Options);
        // The server knows a picture by the SHA-256 of its bytes, so the same pack names the same pictures on every
        // computer. Paths stay here.
        struct FPicture { Json Row; const TCHAR* Field; FString Source,File,Print; bool Finish; };
        TArray<FPicture> Wanted;
        for (const auto& V:Start->GetArrayField(TEXT("catalog")))
        {
            const auto Row=V->AsObject();
            const FString Glb=Doc::String(Row,TEXT("glb")),Png=Doc::String(Row,TEXT("png"));
            Row->RemoveField(TEXT("glb"));
            Row->RemoveField(TEXT("png"));
            if (!Png.IsEmpty()) Wanted.Add({Row,TEXT("thumb"),Glb,FPaths::ProjectSavedDir()/TEXT("CatalogThumbs/v1")/Png,{},false});
        }
        for (const auto& V:Start->GetArrayField(TEXT("materials")))
        {
            const auto Row=V->AsObject();
            const FString Texture=Doc::String(Row,TEXT("texture"));
            Row->RemoveField(TEXT("texture"));
            if (!Texture.IsEmpty()) Wanted.Add({Row,TEXT("swatch"),Texture,{},{},true});
        }
        auto* Codec=&FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
        auto Read=[Codec](TArray<FPicture>& Rows)
        {
            for (auto& P:Rows)
            {
                if (P.Finish) P.File=Swatch(P.Source,*Codec);
                else if (!FPaths::FileExists(P.File)) FHomeformGlb::Thumbnail(P.Source,*Codec);
                TArray<uint8> Data;
                if (!P.File.IsEmpty() && FFileHelper::LoadFileToArray(Data,*P.File,FILEREAD_Silent) && Data.Num()>0 && Data.Num()<=(1<<20))
                    P.Print=FHomeformUpdates::Sha256(Data.GetData(),Data.Num()).ToLower();
            }
        };
        auto Ask=[Self=AsShared()](const TArray<FPicture>& Rows)
        {
            if (!Self->Current()) return;
            for (const auto& P:Rows)
                if (!P.Print.IsEmpty())
                {
                    P.Row->SetStringField(P.Field,P.Print);
                    Self->Pictures.Add(P.Print,P.File);
                }
            Self->Post(TEXT("/designs"),Self->Start);
        };
        if (Transport)
        {
            Read(Wanted);
            Ask(Wanted);
            return;
        }
        Async(EAsyncExecution::ThreadPool,[Wanted=MoveTemp(Wanted),Read,Ask]() mutable
        {
            Read(Wanted);
            AsyncTask(ENamedThreads::GameThread,[Wanted=MoveTemp(Wanted),Ask]{Ask(Wanted);});
        });
    }

    void Post(const FString& Route,const Json& Body,int32 Attempt=0)
    {
        auto* W=Current();
        if (!W || Stopping) return;
        W->bAiBusy=true;
        Send(*W,TEXT("POST"),Route,Bytes(Body),TEXT("application/json"),[Self=AsShared(),Route,Body,Attempt](int32 Code,FString Data)
        {
            auto* Walker=Self->Current();
            if (!Walker || Self->Stopping) return;
            const auto Reply=Parse(Data);
            const bool Busy=Code==409 && Doc::String(Reply,TEXT("code"))==TEXT("busy");
            // The same request ID gets the same answer and is charged once, so a step lost on the way is sent again.
            if ((Code==0 && Attempt<3) || (Busy && Attempt<60))
            {
                Self->Later(*Walker,Busy?5.f:3.f,[Self,Route,Body,Attempt]{Self->Post(Route,Body,Attempt+1);});
                return;
            }
            Self->Receive(*Walker,Code,Reply,Data);
        });
    }
    void Step(const TCHAR* Type,const Json& Body)
    {
        Body->SetStringField(TEXT("requestId"),FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower));
        Body->SetStringField(TEXT("type"),Type);
        Post(TEXT("/designs/")+Id+TEXT("/steps"),Body);
    }

    void Receive(AB09Walker& W,int32 Code,const Json& Reply,const FString& Raw)
    {
        const FString Type=Doc::String(Reply,TEXT("type"));
        if (Code==404 && !Began && Rounds==0 && Single)
        {
            // A server from before it could design has no such route. The request is asked the way it was then.
            const auto Hold=AsShared();
            End(W);
            W.AiStatus.Reset();
            Single();
            return;
        }
        if (Code!=200 || !Reply) { Fail(W,Code,Raw); return; }
        if (Type==TEXT("upload")) { Upload(W,Reply); return; }
        Began=true;
        Say(W,Reply);
        W.AiStatus=Doc::String(Reply,TEXT("status"));
        if (Type==TEXT("continue")) Step(TEXT("continue"),MakeShared<FJsonObject>());
        else if (Type==TEXT("apply")) Stage(W,Reply);
        else if (Type==TEXT("pause"))
        {
            W.AiPause=Doc::String(Reply,TEXT("kind"));
            W.bAiBusy=false;
        }
        else if (Type==TEXT("done")) Done(W,Reply);
        else if (Type==TEXT("single"))
        {
            const auto Hold=AsShared();
            End(W);
            W.AiStatus.Reset();
            if (Single) Single();
        }
        else Fail(W,0,{});
    }

    // What the server has to say goes into the conversation as it arrives, each zone with its pictures.
    void Say(AB09Walker& W,const Json& Reply)
    {
        const Values* Lines=nullptr;
        if (Reply->TryGetArrayField(TEXT("lines"),Lines))
            for (const auto& V:*Lines)
            {
                const auto Line=V->AsObject();
                TArray<FString> Shots,Files;
                if (!Line) continue;
                Line->TryGetStringArrayField(TEXT("shots"),Shots);
                for (const auto& Encoded:Shots)
                {
                    TArray<uint8> Data;
                    const FString File=FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".jpg");
                    if (Files.Num()<4 && FBase64::Decode(Encoded,Data) && FFileHelper::SaveArrayToFile(Data,*(W.AiFolder/File))) Files.Add(File);
                }
                W.AiLines.Add(AB09Walker::FAiLine{false,Doc::String(Line,TEXT("text")),Files});
            }
        if (Lines && Lines->Num())
        {
            W.bAiUnread=!W.AiShown();
            W.SaveChat();
        }
#if !UE_BUILD_SHIPPING
        if (const auto Usage=Doc::Child(Reply,TEXT("usage")))
            W.AiQuota=FString::Printf(TEXT("這次設計 US$%.4f，%.0f 次請求，本月剩餘 US$%.4f"),Doc::Number(Usage,TEXT("costUsd")),Doc::Number(Usage,TEXT("requests")),Doc::Number(Usage,TEXT("remainingUsd")));
#endif
        ++W.AiRevision;
    }

    void Upload(AB09Walker& W,const Json& Reply)
    {
        TArray<FString> Missing;
        Reply->TryGetStringArrayField(TEXT("missing"),Missing);
        // Asked twice for the same pictures means they are not arriving. Asked for one that was never named is no better.
        if (++Rounds>2 || Missing.IsEmpty() || Missing.ContainsByPredicate([this](const FString& F){return !Pictures.Contains(F);})) { Fail(W,0,{}); return; }
        Queue=MoveTemp(Missing);
        Sent=0;
        UploadFailed=false;
        Uploading=true;
        Pump(W);
    }
    void Pump(AB09Walker& W)
    {
        W.AiStatus=FString::Printf(TEXT("第一次使用這些家具，正在上傳縮圖（%d/%d）…"),Sent,Sent+Flying+Queue.Num());
        while (Flying<4 && !Queue.IsEmpty() && !UploadFailed)
        {
            const FString Print=Queue.Pop();
            TArray<uint8> Data;
            if (!FFileHelper::LoadFileToArray(Data,*Pictures[Print],FILEREAD_Silent)) { UploadFailed=true; break; }
            ++Flying;
            Send(W,TEXT("PUT"),TEXT("/library/")+Print,MoveTemp(Data),TEXT("application/octet-stream"),[Self=AsShared()](int32 Code,FString)
            {
                --Self->Flying;
                ++Self->Sent;
                if (Code!=204) Self->UploadFailed=true;
                auto* Walker=Self->Current();
                if (!Walker || Self->Stopping) return;
                Walker->bAiBusy=true;
                Self->Pump(*Walker);
            });
        }
        // An answer can come back before the request returns, so the round is closed once.
        if (Flying || !Uploading) return;
        Uploading=false;
        if (UploadFailed) Fail(W,0,{});
        else if (Queue.IsEmpty()) Post(TEXT("/designs"),Start);
    }

    void Stage(AB09Walker& W,const Json& Reply)
    {
        auto Plan=Doc::Child(Reply,TEXT("plan"));
        const auto Focus=Doc::Child(Reply,TEXT("focus"));
        auto Body=MakeShared<FJsonObject>();
        if (Plan && Doc::Boolean(Reply,TEXT("solve")))
        {
            // A change is given as coordinates. The server checks them against walls and doors before it is drawn.
            Prepare(*W.World,Plan);
            Staged=Plan;
            Body->SetObjectField(TEXT("layout"),Layout(*W.World,Plan));
            Step(TEXT("solve"),Body);
            return;
        }
        const auto Solved=Doc::Child(Reply,TEXT("solved"));
        if (Plan && Solved)
        {
            if (Staged) Plan=Staged;
            else Prepare(*W.World,Plan);
            Staged.Reset();
            Adjust(*W.World,Plan,Doc::ToString(Solved));
        }
        else if (Plan) Prepare(*W.World,Plan);
        TArray<FString> Shots;
        FString Report;
        Json Scene;
        if (Plan)
        {
            Plan->SetStringField(TEXT("_scene"),Stamp);
            Plan->SetBoolField(TEXT("_agent"),true);
            if (Focus)
            {
                // Look only at the zone under review. A change is looked at across the home.
                Plan->SetObjectField(TEXT("_focus"),Focus);
                if (!Doc::Boolean(Reply,TEXT("whole"))) Plan->SetBoolField(TEXT("_focusOnly"),true);
            }
            Shots=W.RenderProposal(Plan,Report,&Scene);
            Body->SetNumberField(TEXT("applied"),Doc::Number(Plan,TEXT("_applied")));
            Body->SetStringField(TEXT("failed"),Doc::String(Plan,TEXT("_failed")));
            for (const TCHAR* K:{TEXT("_agent"),TEXT("_applied"),TEXT("_failed"),TEXT("_scene"),TEXT("_focus"),TEXT("_focusOnly")}) Plan->RemoveField(K);
            Body->SetObjectField(TEXT("plan"),Plan);
        }
        Values Encoded;
        for (const auto& Shot:Shots) Encoded.Add(MakeShared<FJsonValueString>(Shot));
        // Without pictures or a scene the server ends the design and says so.
        Body->SetArrayField(TEXT("shots"),Encoded);
        Body->SetStringField(TEXT("report"),Report);
        if (Scene) Body->SetObjectField(TEXT("scene"),Scene);
        Step(TEXT("applied"),Body);
    }

    void Done(AB09Walker& W,const Json& Reply)
    {
        const auto Hold=AsShared();
        const bool Said=Reply->HasTypedField<EJson::Array>(TEXT("lines")) && Reply->GetArrayField(TEXT("lines")).Num()>0;
        End(W);
        const auto Room=Doc::Child(Reply,TEXT("room"));
        if (!Room)
        {
            if (Said) W.AiStatus.Reset();
            return;
        }
        auto Offer=MakeShared<FJsonObject>();
        Offer->SetObjectField(TEXT("room"),Room);
        if (const auto Usage=Doc::Child(Reply,TEXT("usage"))) Offer->SetObjectField(TEXT("usage"),Usage);
        W.AcceptDesign(Stamp,200,Doc::ToString(Offer),false);
    }

    void Fail(AB09Walker& W,int32 Code,const FString& Raw)
    {
        const auto Hold=AsShared();
        const auto Reply=Parse(Raw);
        const FString Reason=Doc::String(Reply,TEXT("code"));
        // Refused part-way for the account's allowance or the service's state: the zones already done are still wanted.
        if (Began && !Stopping && (Code==402 || Code==403 || Code==503))
        {
            W.AiLines.Add(AB09Walker::FAiLine{false,Code==402?FString(TEXT("本月的 AI 額度已用完，設計停在這裡。")):
                Code==403?FString(TEXT("此帳號的 AI 功能已關閉，設計停在這裡。")):FString(TEXT("AI 服務暫時無法使用，設計停在這裡。")),{}});
            W.SaveChat();
            Stop(W,true);
            return;
        }
        // Whatever the server still holds for this design is given back.
        if (Code!=404) Halt(false);
        End(W);
        if (Code==0 || Code==200 || Code==404 || Code==409 || Reason==TEXT("engine") || Reason==TEXT("image") || Reason==TEXT("invalid"))
        {
            auto Local=MakeShared<FJsonObject>();
            Local->SetStringField(TEXT("local"),Code==0?TEXT("沒有收到設計服務的回覆，請檢查網路後再試。已送出的請求仍可能計費。"):
                Reason==TEXT("image")?TEXT("參考圖片無法使用：最多四張，每張需為 1 MB 以內的 JPEG。"):
                Code==404?TEXT("這次設計在伺服器上已經結束，請重新送出需求。"):
                TEXT("設計服務無法完成這一步，已停止這次設計。請稍後再試。"));
            W.AcceptDesign(Stamp,500,Doc::ToString(Local),false);
            return;
        }
        W.AcceptDesign(Stamp,Code,Raw,false);
    }

    // Tells the server the design is over. Asked to deliver, what the server kept so far is offered as a finished design.
    // A step still running there has to end first, so a busy answer is asked again.
    void Halt(bool Deliver,int32 Attempt=0)
    {
        auto* W=Owner.Get();
        if (!W) return;
        Send(*W,TEXT("DELETE"),TEXT("/designs/")+Id,{},{},[Self=AsShared(),Deliver,Attempt](int32 Code,FString Data)
        {
            auto* Walker=Self->Owner.Get();
            if (!Walker) return;
            if (Code==409 && Attempt<60)
            {
                Self->Later(*Walker,5,[Self,Deliver,Attempt]{Self->Halt(Deliver,Attempt+1);});
                return;
            }
            if (!Deliver || Walker->RemoteDesign!=Self) return;
            const auto Reply=Parse(Data);
            if (Code==200 && Reply && Self->Here(*Walker))
            {
                Self->Say(*Walker,Reply);
                Walker->AiStatus=Doc::String(Reply,TEXT("status"));
                Self->Done(*Walker,Reply);
                return;
            }
            Self->End(*Walker);
            Walker->AiStatus=Stopped;
        });
    }
    void Stop(AB09Walker& W,bool Keep)
    {
        const auto Hold=AsShared();
        if (!Keep || Stopping || !Here(W))
        {
            // Pressed again, or the conversation has moved on: nothing more is waited for.
            if (!Stopping) Halt(false);
            End(W);
            W.AiStatus=Stopped;
            return;
        }
        Stopping=true;
        W.AiPause.Reset();
        W.bAiBusy=true;
        W.AiStatus=TEXT("正在停止設計，整理已完成的部分…");
        ++W.AiRevision;
        Halt(true);
    }
    void Resume(AB09Walker& W,const FString& Note)
    {
        W.AiPause.Reset();
        auto Body=MakeShared<FJsonObject>();
        Body->SetStringField(TEXT("note"),Note);
        Step(TEXT("resume"),Body);
    }
};
}

// The design agent works on the plan that is open: on the server for a signed-in account, or, in a development build
// started for it, on this computer.
bool AB09Walker::AiDesigns() const { return AiLocal() || (World && bDesign); }

void AB09Walker::StartRemoteDesign(const FString& Prompt,const FString& Previous,const TArray<FString>& Photos,TFunction<void()> Single)
{
    auto Design=MakeShared<RoomReview::FRemote>();
    Design->Single=MoveTemp(Single);
    Design->Begin(*this,Prompt,Previous,Photos);
}

void AB09Walker::StopRemoteDesign(bool bKeep)
{
    if (const auto Design=RemoteDesign) Design->Stop(*this,bKeep);
}

bool AB09Walker::RemoteWaitsHere() const
{
    return bAgentRunning && !AiPause.IsEmpty() && RemoteDesign && RemoteDesign->Here(*this);
}

void AB09Walker::ContinueRemoteDesign(const FString& Note)
{
    const auto Design=RemoteDesign;
    if (!bAgentRunning || AiPause.IsEmpty() || !Design) return;
    if (!Note.IsEmpty())
    {
        AiLines.Add(FAiLine{true,Note,{}});
        SaveChat();
    }
    Design->Resume(*this,Note);
}

#if WITH_DEV_AUTOMATION_TESTS
// -HomeformDesignSmoke -HomeformNordicSmoke -HomeformRemoteSmoke: the client against a stand-in for the server.
// No request leaves this computer.
namespace RoomReview
{
bool RemoteSmoke(AB09Walker& W,const Json& Fixture)
{
    const FString Original=W.AiSceneStamp();
    const auto Lines=W.AiLines;
    const FString Chat=W.AiChat,Folder=W.AiFolder,Room=W.AiRoom;
    W.AiFolder=FPaths::ProjectSavedDir()/TEXT("Tests/DesignAgent");
    IFileManager::Get().MakeDirectory(*W.AiFolder,true);
    W.AiChat=FGuid::NewGuid().ToString(EGuidFormats::Digits);
    W.AiLines.Reset();
    W.AiRoom.Reset();
    const bool Brief=W.bAiConfirmBrief;
    W.bAiConfirmBrief=true;
    auto Plan=Doc::Clone(Fixture);
    Plan->RemoveField(TEXT("_scene"));
    // A plan as the server sends it always says what it could not find.
    Plan->SetArrayField(TEXT("missing"),{});
    Plan->SetStringField(TEXT("note"),TEXT("本機測試"));
    bool Valid=true;
    auto Check=[&Valid](bool Fine,int32 Line){ if (!Fine) { Valid=false; UE_LOG(LogTemp,Display,TEXT("HOMEFORM_REMOTE_FAILED line=%d"),Line); } };
    int32 Starts=0,Puts=0,Steps=0,Deletes=0;
    bool Editing=false;
    TArray<FString> Order;
    FString Shot,Design;
    auto Answer=[](const TCHAR* Type,const FString& Line,const FString& Picture)
    {
        auto A=MakeShared<FJsonObject>();
        A->SetStringField(TEXT("type"),Type);
        A->SetStringField(TEXT("status"),Line);
        auto L=MakeShared<FJsonObject>();
        L->SetStringField(TEXT("text"),Line);
        Values Shots;
        if (!Picture.IsEmpty()) Shots.Add(MakeShared<FJsonValueString>(Picture));
        L->SetArrayField(TEXT("shots"),Shots);
        A->SetArrayField(TEXT("lines"),{MakeShared<FJsonValueObject>(L)});
        auto Usage=MakeShared<FJsonObject>();
        Usage->SetNumberField(TEXT("costUsd"),.01);
        Usage->SetNumberField(TEXT("requests"),1);
        Usage->SetNumberField(TEXT("remainingUsd"),4);
        A->SetObjectField(TEXT("usage"),Usage);
        return A;
    };
    auto Server=[&](const FString& Verb,const FString& Route,const TArray<uint8>& Body,FRemote::FAnswer Done)
    {
        const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Body.GetData()),Body.Num());
        const auto In=Verb==TEXT("POST")?Parse(FString(Text.Length(),Text.Get())):Json();
        const FString Type=Doc::String(In,TEXT("type"));
        Order.Add(Verb==TEXT("POST")?(Route==TEXT("/designs")?FString(TEXT("start")):Type):Verb);
        if (Verb==TEXT("PUT"))
        {
            ++Puts;
            Check(Route==TEXT("/library/")+FHomeformUpdates::Sha256(Body.GetData(),Body.Num()).ToLower() && Body.Num()>100,__LINE__);
            Done(204,{});
        }
        else if (Verb==TEXT("DELETE"))
        {
            ++Deletes;
            Check(Route==TEXT("/designs/")+Design,__LINE__);
            auto A=Answer(TEXT("done"),TEXT("已停止，保留完成的部分。"),{});
            A->SetObjectField(TEXT("room"),Doc::Clone(Plan));
            Done(200,Doc::ToString(A));
        }
        else if (Route==TEXT("/designs"))
        {
            ++Starts;
            Check(In.IsValid() && (Design.IsEmpty() || Starts>2 || Design==Doc::String(In,TEXT("requestId"))),__LINE__);
            Design=Doc::String(In,TEXT("requestId"));
            FString Thumb,Swatch;
            int32 Named=0;
            if (In)
            {
                for (const auto& V:In->GetArrayField(TEXT("catalog")))
                {
                    const auto Row=V->AsObject();
                    // Nothing that names a place on this computer is sent.
                    Check(!Row->HasField(TEXT("glb")) && !Row->HasField(TEXT("png")),__LINE__);
                    const FString Print=Doc::String(Row,TEXT("thumb"));
                    if (Print.Len()==64) { ++Named; if (Thumb.IsEmpty()) Thumb=Print; }
                }
                for (const auto& V:In->GetArrayField(TEXT("materials")))
                {
                    Check(!V->AsObject()->HasField(TEXT("texture")),__LINE__);
                    if (Swatch.IsEmpty()) Swatch=Doc::String(V->AsObject(),TEXT("swatch"));
                }
                Check(Named>10 && Swatch.Len()==64 && In->HasTypedField<EJson::Object>(TEXT("scene")) &&
                    Doc::Boolean(Doc::Child(In,TEXT("options")),TEXT("confirmBrief")) && Doc::Number(Doc::Child(In,TEXT("options")),TEXT("budgetUsd"))>=.02,__LINE__);
            }
            Check(Doc::String(In,TEXT("brief")).Contains(TEXT("MATERIALS id|name")),__LINE__);
            if (!Doc::String(In,TEXT("previous")).IsEmpty())
            {
                // A change: the layout comes back to be solved before anything is drawn.
                auto A=Answer(TEXT("apply"),TEXT("正在檢查。"),{});
                A->SetObjectField(TEXT("plan"),Doc::Clone(Plan));
                A->SetBoolField(TEXT("solve"),true);
                A->SetBoolField(TEXT("whole"),true);
                Editing=true;
                Done(200,Doc::ToString(A));
            }
            else if (Starts==1)
            {
                auto A=MakeShared<FJsonObject>();
                A->SetStringField(TEXT("type"),TEXT("upload"));
                A->SetArrayField(TEXT("missing"),{MakeShared<FJsonValueString>(Thumb),MakeShared<FJsonValueString>(Swatch)});
                Done(200,Doc::ToString(A));
            }
            else if (Starts==2) Done(200,Doc::ToString(Answer(TEXT("continue"),TEXT("正在整理需求。"),{})));
            else if (Starts==3)
            {
                auto A=Answer(TEXT("pause"),TEXT("請確認摘要。"),{});
                A->SetStringField(TEXT("kind"),TEXT("brief"));
                Done(200,Doc::ToString(A));
            }
            else Done(502,TEXT(R"json({"code":"engine"})json"));
        }
        else
        {
            ++Steps;
            Check(Route==TEXT("/designs/")+Design+TEXT("/steps") && Doc::String(In,TEXT("requestId")).Len()==36,__LINE__);
            if (Type==TEXT("continue"))
            {
                auto A=Answer(TEXT("apply"),TEXT("正在試擺客廳。"),{});
                A->SetObjectField(TEXT("plan"),Doc::Clone(Plan));
                Done(200,Doc::ToString(A));
            }
            else if (Type==TEXT("solve"))
            {
                Check(Editing && In->HasTypedField<EJson::Object>(TEXT("layout")) && !Doc::Child(In,TEXT("layout"))->Values.IsEmpty(),__LINE__);
                auto A=Answer(TEXT("apply"),TEXT("正在試擺。"),{});
                A->SetObjectField(TEXT("plan"),Doc::Clone(Plan));
                A->SetObjectField(TEXT("solved"),MakeShared<FJsonObject>());
                A->SetBoolField(TEXT("whole"),true);
                Done(200,Doc::ToString(A));
            }
            else if (Type==TEXT("applied") && Editing)
            {
                TArray<FString> Shots;
                In->TryGetStringArrayField(TEXT("shots"),Shots);
                Check(Shots.Num()>=2 && Doc::Number(In,TEXT("applied"))==10 && In->HasTypedField<EJson::Object>(TEXT("scene")),__LINE__);
                auto A=Answer(TEXT("done"),TEXT("共試擺 1 版。"),Shots.Num()?Shots[0]:FString());
                A->SetObjectField(TEXT("room"),Doc::Clone(Plan));
                Done(200,Doc::ToString(A));
            }
            else if (Type==TEXT("applied"))
            {
                TArray<FString> Shots;
                In->TryGetStringArrayField(TEXT("shots"),Shots);
                Check(Shots.Num()>=2 && In->HasTypedField<EJson::Object>(TEXT("scene")) && Doc::Number(In,TEXT("applied"))==10 &&
                    Doc::String(In,TEXT("failed")).IsEmpty() && In->HasTypedField<EJson::Object>(TEXT("plan")) &&
                    !Doc::Child(In,TEXT("plan"))->HasField(TEXT("_scene")) && !Doc::String(In,TEXT("report")).IsEmpty(),__LINE__);
                if (Shots.Num()) Shot=Shots[0];
                auto A=Answer(TEXT("pause"),TEXT("客廳完成，請確認。"),Shot);
                A->SetStringField(TEXT("kind"),TEXT("zone"));
                Done(200,Doc::ToString(A));
            }
            else if (Type==TEXT("resume"))
            {
                Check(Doc::String(In,TEXT("note"))==TEXT("沙發靠窗"),__LINE__);
                auto A=Answer(TEXT("done"),TEXT("設計完成。"),{});
                A->SetObjectField(TEXT("room"),Doc::Clone(Plan));
                Done(200,Doc::ToString(A));
            }
            else Valid=false;
        }
    };
    auto Begin=[&](const FString& Previous=FString())
    {
        auto R=MakeShared<FRemote>();
        R->Transport=Server;
        R->Begin(W,TEXT("北歐風設計客廳"),Previous,{});
        return R;
    };
    // Pictures the server lacks go up first, then the design runs to its first question.
    Begin();
    Check(Puts==2 && Starts==2 && W.bAgentRunning && W.AiPause==TEXT("zone") && !W.bAiBusy && W.DesignWaitsHere() &&
        W.AiSceneStamp()==Original && W.AiLines.Num()==3 && W.AiLines.Last().Images.Num()==1 && W.AiRoom.IsEmpty(),__LINE__);
    W.ContinueDesignAgent(TEXT("沙發靠窗"));
    Check(!W.bAgentRunning && !W.bAiBusy && W.AiPause.IsEmpty() && !W.RemoteDesign && W.AiRoom.Contains(TEXT("actions")) &&
        W.AiRoom.Contains(Original) && W.AiSceneStamp()==Original && Deletes==0,__LINE__);
    UE_LOG(LogTemp,Display,TEXT("HOMEFORM_REMOTE order=%s lines=%d valid=%d"),*FString::Join(Order,TEXT(",")),W.AiLines.Num(),Valid);
    Check(FString::Join(Order,TEXT(","))==TEXT("start,PUT,PUT,start,continue,applied,resume"),__LINE__);
    // Stopped while it waits, what the server kept is offered.
    W.AiRoom.Reset();
    Begin();
    Check(W.AiPause==TEXT("brief") && W.bAgentRunning,__LINE__);
    W.StopDesignAgent(true);
    Check(Deletes==1 && !W.bAgentRunning && !W.bAiBusy && !W.RemoteDesign && W.AiRoom.Contains(TEXT("actions")),__LINE__);
    // A step the server cannot do ends the design here and gives back what it holds there.
    W.AiRoom.Reset();
    const int32 Before=W.AiLines.Num();
    Begin();
    Check(Deletes==2 && !W.bAgentRunning && !W.bAiBusy && !W.RemoteDesign && W.AiRoom.IsEmpty() && W.AiLines.Num()==Before+1 &&
        W.AiSceneStamp()==Original,__LINE__);
    // A follow-up on a plan not yet applied: prepared here, solved there, then drawn across the home.
    Order.Reset();
    Begin(TEXT(R"json({"actions":[],"missing":[],"note":""})json"));
    UE_LOG(LogTemp,Display,TEXT("HOMEFORM_REMOTE_EDIT order=%s"),*FString::Join(Order,TEXT(",")));
    Check(FString::Join(Order,TEXT(","))==TEXT("start,solve,applied") && !W.bAgentRunning && !W.bAiBusy && !W.RemoteDesign &&
        W.AiRoom.Contains(TEXT("actions")) && W.AiSceneStamp()==Original && W.AiLines.Last(1).Images.Num()==1,__LINE__);
    // A server without the design routes: the request goes the way it did before.
    {
        int32 Old=0,Asked=0;
        auto R=MakeShared<FRemote>();
        R->Transport=[&](const FString&,const FString&,const TArray<uint8>&,FRemote::FAnswer Done){ ++Asked; Done(404,{}); };
        R->Single=[&]{ ++Old; };
        R->Begin(W,TEXT("北歐風設計客廳"),{},{});
        Check(Old==1 && Asked==1 && !W.bAgentRunning && !W.bAiBusy && !W.RemoteDesign,__LINE__);
    }
    UE_LOG(LogTemp,Display,TEXT("HOMEFORM_REMOTE_END starts=%d puts=%d steps=%d deletes=%d valid=%d"),Starts,Puts,Steps,Deletes,Valid);
    W.bAiConfirmBrief=Brief;
    W.AiLines=Lines; W.AiChat=Chat; W.AiFolder=Folder; W.AiRoom=Room;
    W.AiStatus.Reset();
    return Valid;
}
}
#endif
