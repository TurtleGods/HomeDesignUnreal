#include "B09GameMode.h"
#include "HomeformAuth.h"
#include "HomeformWorld.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/SecureHash.h"
#include "Serialization/JsonSerializer.h"

namespace
{
constexpr const TCHAR* CloudProjectsUrl = TEXT("https://homedesign-api.pigeon-packet.com/api/projects");
FString CloudKey(const FString& Account, const FString& File)
{
    const FString Full = Account + TEXT("|") + FPaths::ConvertRelativePathToFull(File);
    FTCHARToUTF8 Bytes(*Full);
    return TEXT("File") + FMD5::HashBytes(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length());
}

void LinkCloud(const FString& Key, const FString& Id, const FString& Version)
{
    GConfig->SetString(TEXT("HomeformCloud"), *Key, *(Id + TEXT(":") + Version), GGameUserSettingsIni);
    GConfig->Flush(false, GGameUserSettingsIni);
}

TSharedPtr<FJsonObject> CloudJson(const FString& Body)
{
    TSharedPtr<FJsonObject> Json;
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Json);
    return Json;
}
}

void AB09Walker::CloudRequest(FString Route, FString Body, FString Generation, FCloudReply Reply, bool bRetry)
{
    bCloudBusy = true;
    TWeakObjectPtr<AB09Walker> Weak(this);
    Auth->WithAccess(bRetry, [Weak, Route, Body, Generation, Reply, bRetry](FString Token)
    {
        auto* W = Weak.Get();
        if (!W || !W->Auth) return;
        if (Token.IsEmpty()) { Reply(0, {}, {}); return; }
        const auto Req = FHttpModule::Get().CreateRequest();
        Req->SetURL(FString(CloudProjectsUrl) + Route);
        Req->SetTimeout(45);
        Req->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Token);
        Req->SetVerb(Body.IsEmpty() ? TEXT("GET") : TEXT("PUT"));
        if (!Body.IsEmpty())
        {
            Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
            if (Generation.IsEmpty()) Req->SetHeader(TEXT("If-None-Match"), TEXT("*"));
            else Req->SetHeader(TEXT("If-Match"), TEXT("\"") + Generation + TEXT("\""));
            Req->SetContentAsString(Body);
        }
        Req->OnProcessRequestComplete().BindLambda([Weak, Route, Body, Generation, Reply, bRetry](FHttpRequestPtr R, FHttpResponsePtr Response, bool Ok)
        {
            auto* OwnerWalker = Weak.Get();
            if (!OwnerWalker || !OwnerWalker->Auth) return;
            if (!Ok || !Response || R->GetURL() != Response->GetURL()) { Reply(0, {}, {}); return; }
            const int32 Code = Response->GetResponseCode();
            if (Code == 401 && !bRetry)
            {
                OwnerWalker->CloudRequest(Route, Body, Generation, Reply, true);
                return;
            }
            // Still refused with a fresh token: this session is no longer accepted.
            if (Code == 401) OwnerWalker->Auth->SignInAgain(TEXT("雲端服務不接受目前的登入，請重新登入。"));
            Reply(Code, Response->GetContentAsString(), Response->GetHeader(TEXT("ETag")).TrimQuotes());
        });
        if (!Req->ProcessRequest() && W->bCloudBusy) Reply(0, {}, {});
    });
}

void AB09Walker::CloudDone(bool bSuccess, const FString& Message)
{
    bCloudBusy = false;
    Notice = CloudMessage = Message;
    FString Next = MoveTemp(AfterCloud);
    AfterCloud.Reset();
    if (bSuccess && !Next.IsEmpty()) RequestProject(Next);
}

void AB09Walker::UploadCloud(bool bNew)
{
    if (bDesignSmoke || bPackagedSmoke || bSmoke || bModelSmoke || !Auth || !Auth->CanSync()) return;
    const FString Key = CloudKey(Auth->Account(), World->SavePath);
    FString Pair, Id, Version;
    GConfig->GetString(TEXT("HomeformCloud"), *Key, Pair, GGameUserSettingsIni);
    FGuid Parsed;
    if (bNew || !Pair.Split(TEXT(":"), &Id, &Version) || !FGuid::ParseExact(Id, EGuidFormats::DigitsWithHyphens, Parsed))
    {
        Id = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower);
        Version.Reset();
        LinkCloud(Key, Id, Version);
    }
    Notice = TEXT("已儲存本機，正在上傳雲端…");
    CloudRequest(TEXT("/") + Id, World->Document.Serialize(), Version, [this, Id, Key](int32 Code, FString Data, FString Tag)
    {
        if ((Code == 200 || Code == 201) && Tag.IsNumeric())
        {
            LinkCloud(Key, Id, Tag);
            CloudDone(true, TEXT("已儲存本機及雲端。"));
        }
        else CloudDone(false, Code == 412 ? TEXT("本機已儲存，雲端有其他版本。請另存新檔或重新開啟雲端版本。") :
            Code == 401 ? TEXT("本機已儲存。重新登入後請再按儲存，以上傳雲端。") :
            Code == 403 ? TEXT("本機已儲存，但此帳號沒有上傳雲端的權限，請聯絡管理員。") :
            FString::Printf(TEXT("本機已儲存，雲端上傳失敗（%d）。請再按儲存重試。"), Code));
    });
}

void AB09Walker::ListCloud(bool bMore)
{
    if (IsOffline()) { AccountAction(); return; }
    if (bCloudBusy || !World || !Auth || !Auth->CanSync()) return;
    bCloudMenu = true;
    if (!bMore) { CloudRows.Reset(); CloudCursor.Reset(); ++CloudRevision; }
    CloudMessage = TEXT("正在取得雲端設計稿…");
    const FString Route = bMore ? TEXT("?pageToken=") + FGenericPlatformHttp::UrlEncode(CloudCursor) : FString();
    CloudRequest(Route, {}, {}, [this](int32 Code, FString Data, FString)
    {
        const auto Page = CloudJson(Data);
        const TArray<TSharedPtr<FJsonValue>>* Rows;
        if (Code != 200 || !Page || !Page->TryGetArrayField(TEXT("items"), Rows))
        {
            CloudDone(false, Code == 403 ? TEXT("此帳號沒有雲端設計稿的權限，請聯絡管理員。") : FString::Printf(TEXT("無法取得清單（%d），請稍後再試。"), Code));
            return;
        }
        for (const auto& Entry : *Rows)
        {
            auto Row = Entry->AsObject();
            const FString Id = FHomeformDocument::String(Row, TEXT("id"));
            FString Title = FHomeformDocument::String(Row, TEXT("name")).TrimStartAndEnd();
            if (Title.IsEmpty()) Title = TEXT("未命名");
            FDateTime Date;
            if (FDateTime::ParseIso8601(*FHomeformDocument::String(Row, TEXT("updated")), Date))
                Title += TEXT("   ·   ") + (Date + (FDateTime::Now() - FDateTime::UtcNow())).ToString(TEXT("%Y/%m/%d %H:%M"));
            CloudRows.Emplace(Id, Title + TEXT("   ·   ") + Id.Left(6));
        }
        CloudCursor = FHomeformDocument::String(Page, TEXT("nextPageToken"));
        ++CloudRevision;
        CloudDone(true, CloudRows.IsEmpty() ? TEXT("目前沒有雲端設計稿。儲存專案後會出現在這裡。") : TEXT("選擇設計稿以開啟雲端版本。"));
    });
}

void AB09Walker::OpenCloud(FString Id)
{
    FGuid Parsed;
    if (bCloudBusy || !Auth || !Auth->CanSync() || !FGuid::ParseExact(Id, EGuidFormats::DigitsWithHyphens, Parsed)) return;
    CloudMessage = TEXT("正在下載設計稿…");
    CloudRequest(TEXT("/") + Id, {}, {}, [this, Id](int32 Code, FString Data, FString Tag)
    {
        FHomeformDocument Check;
        if (Code != 200 || !Tag.IsNumeric() || !Check.LoadJson(Data))
        {
            CloudDone(false, Code == 403 ? TEXT("此帳號沒有開啟這份設計稿的權限。") : TEXT("無法開啟雲端版本，請重新整理清單。"));
            return;
        }
        // Download into a fresh local copy. Never replace a file with unpublished edits.
        const FString Dir = FHomeformUpdates::UserRoot() / TEXT("Projects/Cloud") / Auth->Account() / Id;
        const FString File = Dir / (FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".homeform.json"));
        if (!Check.Save(File)) { CloudDone(false, Check.Status); return; }
        LinkCloud(CloudKey(Auth->Account(), File), Id, Tag);
        CloudDone(true, TEXT("已下載設計稿。"));
        RequestProject(File);
    });
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

// Explicit opt-in only. Uses the normal desktop login flow and a unique disposable project.
class FHomeformLiveCloud final : public IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    TSharedPtr<FHomeformAuth> Login = MakeShared<FHomeformAuth>();
    FHttpRequestPtr Request;
    FString Id = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower);
    FString Tag;
    const FString TestBody = TEXT("{\"Version\":1,\"Name\":\"雲端連線測試\",\"Room\":{},\"Items\":[]}");
    double Until = FPlatformTime::Seconds() + 35;
    bool bAwaiting = false;
    int32 Step = 0;
public:
    explicit FHomeformLiveCloud(FAutomationTestBase* InTest) : Test(InTest) { Login->Start(); }
    bool Update() override
    {
        Login->Tick();
        if (!Login->Ready)
        {
            if (FPlatformTime::Seconds() < Until) return false;
            Test->AddError(TEXT("No active Homeform desktop sign-in."));
            return true;
        }
        if (Request)
        {
            if (Request->GetStatus() == EHttpRequestStatus::Processing) return false;
            auto Response = Request->GetResponse();
            const int32 Code = Response ? Response->GetResponseCode() : 0;
            const int32 Expected[] = {201, 200, 200, 412, 200, 204};
            if (!Test->TestEqual(FString::Printf(TEXT("Cloud step %d"), Step), Code, Expected[Step]))
            {
                if (Tag.IsEmpty() || Step == 5) return true;
                Step = 5;
            }
            else
            {
                if (Step == 0 || Step == 4) Tag = Response->GetHeader(TEXT("ETag"));
                if (Step == 1) Test->TestTrue(TEXT("Cloud page"), CloudJson(Response->GetContentAsString()).IsValid());
                if (Step == 2) Test->TestEqual(TEXT("Round-trip"), Response->GetContentAsString(), TestBody);
                if (++Step == 6) return true;
            }
            Request.Reset();
        }
        if (bAwaiting) return false;
        bAwaiting = true;
        Login->WithAccess(false, [this](FString Token)
        {
            bAwaiting = false;
            Request = FHttpModule::Get().CreateRequest();
            Request->SetURL(FString(CloudProjectsUrl) + (Step == 1 ? FString() : TEXT("/") + Id));
            Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Token);
            Request->SetTimeout(35);
            if (Step == 0 || Step == 3 || Step == 4)
            {
                Request->SetVerb(TEXT("PUT"));
                Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
                Request->SetContentAsString(TestBody);
                if (Step != 4) Request->SetHeader(TEXT("If-None-Match"), TEXT("*"));
            }
            else Request->SetVerb(Step == 5 ? TEXT("DELETE") : TEXT("GET"));
            if (Step >= 4) Request->SetHeader(TEXT("If-Match"), Tag);
            Request->ProcessRequest();
        });
        return false;
    }
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCloudStorageTest, "Homeform.Cloud.RoundTrip",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCloudStorageTest::RunTest(const FString&)
{
    TestTrue(TEXT("Different accounts"), CloudKey(TEXT("a"), TEXT("客廳")) != CloudKey(TEXT("b"), TEXT("客廳")));
    TestTrue(TEXT("Unicode paths"), CloudKey(TEXT("a"), TEXT("客廳")) != CloudKey(TEXT("a"), TEXT("房間")));
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformLiveCloud")))
        ADD_LATENT_AUTOMATION_COMMAND(FHomeformLiveCloud(this));
    return true;
}
#endif
