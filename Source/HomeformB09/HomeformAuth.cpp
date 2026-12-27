#include "HomeformAuth.h"
#include "HttpModule.h"
#include "Brushes/SlateImageBrush.h"
#include "Misc/Paths.h"
#include "Widgets/Images/SImage.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/Base64.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "SocketSubsystem.h"
#include "Sockets.h"
#include "IPAddress.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_START
#include <wincred.h>
#include <bcrypt.h>
THIRD_PARTY_INCLUDES_END
#include "Windows/HideWindowsPlatformTypes.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogHomeformAuth, Log, All);

namespace
{
bool LocalAuth()
{
#if WITH_EDITOR
    return FParse::Param(FCommandLine::Get(), TEXT("HomeformLocalAuth"));
#else
    return false;
#endif
}
#if PLATFORM_WINDOWS
const wchar_t* CredentialName()
{
    return LocalAuth() ? L"HomeformStudio/127.0.0.1-5187/homeform" : L"HomeformStudio/auth.pigeon-packet.com/homeform";
}
#endif

FString ReadCredential(FString* Account = nullptr)
{
#if PLATFORM_WINDOWS
    PCREDENTIALW Record = nullptr;
    if (CredReadW(CredentialName(), CRED_TYPE_GENERIC, 0, &Record))
    {
        if (Account) *Account = Record->UserName;
        FString Value(Record->CredentialBlobSize / sizeof(TCHAR), reinterpret_cast<TCHAR*>(Record->CredentialBlob));
        CredFree(Record);
        return Value;
    }
#endif
    return {};
}

bool SaveCredential(const FString& Value, const FString& Account = {})
{
#if PLATFORM_WINDOWS
    if (Value.IsEmpty()) return CredDeleteW(CredentialName(), CRED_TYPE_GENERIC, 0) || ::GetLastError() == ERROR_NOT_FOUND;
    CREDENTIALW Record{};
    Record.Type = CRED_TYPE_GENERIC;
    Record.TargetName = const_cast<wchar_t*>(CredentialName());
    Record.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<TCHAR*>(*Value));
    Record.CredentialBlobSize = Value.Len() * sizeof(TCHAR);
    Record.UserName = const_cast<wchar_t*>(*Account);
    Record.Persist = CRED_PERSIST_LOCAL_MACHINE;
    return CredWriteW(&Record, 0) != 0;
#else
    return false;
#endif
}

bool MakeProof(FString& State, FString& Verifier, FString& Challenge)
{
#if PLATFORM_WINDOWS
    uint8 Random[64], Hash[32];
    if (BCryptGenRandom(nullptr, Random, sizeof(Random), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return false;
    State = BytesToHex(Random, 32);
    Verifier = BytesToHex(Random + 32, 32);
    FTCHARToUTF8 Utf(*Verifier);
    BCRYPT_ALG_HANDLE Algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&Algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return false;
    auto Result = BCryptHash(Algorithm, nullptr, 0, (PUCHAR)Utf.Get(), Utf.Length(), Hash, sizeof(Hash));
    BCryptCloseAlgorithmProvider(Algorithm, 0);
    if (Result != 0) return false;
    Challenge = FBase64::Encode(Hash, sizeof(Hash)).Replace(TEXT("+"), TEXT("-")).Replace(TEXT("/"), TEXT("_")).Replace(TEXT("="), TEXT(""));
    return true;
#else
    return false;
#endif
}

bool ParseCallback(const FString& Header, const FString& Expected, int Port, FString& Code)
{
    FString Line, Tail;
    if (Expected.IsEmpty() || !Header.Split(TEXT("\r\n"), &Line, &Tail) ||
        !Tail.Contains(FString::Printf(TEXT("Host: 127.0.0.1:%d\r\n"), Port)) ||
        !Line.RemoveFromStart(TEXT("GET /?")) || !Line.RemoveFromEnd(TEXT(" HTTP/1.1"))) return false;
    TArray<FString> Fields;
    Line.ParseIntoArray(Fields, TEXT("&"));
    FString Seen;
    Code.Reset();
    for (const FString& Field : Fields)
    {
        FString Key, Value;
        if (!Field.Split(TEXT("="), &Key, &Value)) continue;
        if (Key == TEXT("state"))
        {
            if (!Seen.IsEmpty()) return false;
            Seen = Value;
        }
        if (Key == TEXT("code"))
        {
            if (!Code.IsEmpty()) return false;
            Code = FGenericPlatformHttp::UrlDecode(Value);
        }
    }
    return Seen.Equals(Expected, ESearchCase::CaseSensitive);
}

TSharedPtr<FJsonObject> TokenBody(const FString& Value)
{
    auto Body = MakeShared<FJsonObject>();
    Body->SetStringField(TEXT("refreshToken"), Value);
    return Body;
}

bool IsHomeform(const FString& Value)
{
    TArray<FString> Parts;
    Value.ParseIntoArray(Parts, TEXT("."), false);
    return Parts.Num() == 3 && Parts[0].Len() == 32 && Parts[1] == TEXT("homeform") && Parts[2].Len() == 43;
}

// Only inspect tokens from the direct HTTPS session response. The server
// authorizes access. Keep an open document bound to the original account.
bool SessionOwner(const FString& Token, FString& Owner, double* Expiry = nullptr)
{
    TArray<FString> Parts;
    Token.ParseIntoArray(Parts, TEXT("."), false);
    FString Payload, App;
    TSharedPtr<FJsonObject> Claims;
    return Parts.Num() == 3 && !Parts[2].IsEmpty()
        && FBase64::Decode(Parts[1], Payload, EBase64Mode::UrlSafe)
        && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Payload), Claims) && Claims
        && Claims->TryGetStringField(TEXT("app"), App) && App == TEXT("homeform")
        && (!Expiry || Claims->TryGetNumberField(TEXT("exp"), *Expiry))
        && Claims->TryGetStringField(TEXT("sub"), Owner) && !Owner.IsEmpty();
}
}

FHomeformAuth::~FHomeformAuth()
{
    CloseListener();
    if (Pending) Pending->CancelRequest();
}

void FHomeformAuth::CloseListener()
{
    for (auto* S : {Peer, Listener})
        if (S) { S->Close(); ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(S); }
    Peer = Listener = nullptr;
    Buffer.Reset();
    State.Reset();
    Verifier.Reset();
}

void FHomeformAuth::Fail(FString Text)
{
    Ready = false;
    Access.Reset();
    LockUntil = 0;
    if (WaitingForAccess) { auto Done = MoveTemp(WaitingForAccess); Done({}); }
    Message = MoveTemp(Text);
    CloseListener();
}

void FHomeformAuth::WorkOffline()
{
    if (Pending || Exiting) return;
    CloseListener();
    LockUntil = 0;
    Lock.Reset();
    Access.Reset();
    Refresh.Reset();
    // Keep the account pinned for an open design after a failed renewal.
    bOffline = true;
    Ready = true;
}

void FHomeformAuth::Start()
{
    Refresh = ReadCredential();
    if (IsHomeform(Refresh))
    {
        Message = TEXT("正在確認登入狀態…");
        Renew();
    }
    else ShowPrompt();
}

void FHomeformAuth::Renew()
{
    const double Now = FPlatformTime::Seconds();
    if (LockUntil == 0) LockUntil = Now + 30;
    Lock = MakeUnique<FSystemWideCriticalSection>(TEXT("HomeformStudioCredential"));
    if (!Lock->IsValid())
    {
        Lock.Reset();
        if (Now < LockUntil) return; // Tick tries again while another window renews.
    }
    LockUntil = 0;
    // Another window of the same account may already hold a newer token; the one in memory is then spent.
    FString Owner;
    const FString Stored = ReadCredential(&Owner);
    if (IsHomeform(Stored) && (Subject.IsEmpty() || Owner == Subject)) Refresh = Stored;
    Offered = Refresh;
    Request(TEXT("/api/auth/refresh-token"), TokenBody(Refresh));
}

void FHomeformAuth::OpenBrowser(const FString& Client)
{
    FString Challenge;
    if (!Client.EndsWith(TEXT(".apps.googleusercontent.com")) || !MakeProof(State, Verifier, Challenge))
        return Fail(TEXT("無法啟動 Google 登入，請確認桌面用戶端設定。"));
    auto* Sub = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
    auto Addr = Sub->CreateInternetAddr();
    Addr->SetIp(0x7f000001);
    Addr->SetPort(0);
    Listener = Sub->CreateSocket(NAME_Stream, TEXT("Homeform login"), FNetworkProtocolTypes::IPv4);
    if (!Listener || !Listener->Bind(*Addr) || !Listener->Listen(4) || !Listener->SetNonBlocking(true))
        return Fail(TEXT("無法啟動本機登入連線。"));
    Port = Listener->GetPortNo();
    const FString Redirect = FString::Printf(TEXT("http://127.0.0.1:%d/"), Port);
    const FString Url = FString::Printf(TEXT("https://accounts.google.com/o/oauth2/v2/auth?client_id=%s&redirect_uri=%s&response_type=code&scope=openid%%20email%%20profile&state=%s&code_challenge=%s&code_challenge_method=S256&prompt=select_account"),
        *FGenericPlatformHttp::UrlEncode(Client), *FGenericPlatformHttp::UrlEncode(Redirect), *State, *Challenge);
    Deadline = FPlatformTime::Seconds() + 180;
    Message = TEXT("請在瀏覽器完成登入，再回到 Homeform。");
    FString Error;
    FPlatformProcess::LaunchURL(*Url, nullptr, &Error);
    if (!Error.IsEmpty()) Fail(TEXT("無法開啟預設瀏覽器。"));
}

bool FHomeformAuth::CanSync() const { return Ready && !bOffline && !LocalAuth() && !Subject.IsEmpty(); }

void FHomeformAuth::WithAccess(bool bRenew, TFunction<void(FString)> Callback)
{
    if (!CanSync() || Pending || WaitingForAccess) { Callback({}); return; }
    if (!bRenew && !Access.IsEmpty() && Expires > FDateTime::UtcNow().ToUnixTimestamp() + 60)
    {
        Callback(Access);
        return;
    }
    WaitingForAccess = MoveTemp(Callback);
    Renew();
}

void FHomeformAuth::Tick()
{
    const double Now = FPlatformTime::Seconds();
    if (LockUntil != 0 && !Pending) Renew();
    if (!Listener) return;
    if (Now > Deadline) return Fail(TEXT("登入逾時，請重新登入。"));
    bool Waiting = false;
    if (!Peer && Listener->HasPendingConnection(Waiting) && Waiting)
    {
        Peer = Listener->Accept(TEXT("Homeform callback"));
        if (Peer) Peer->SetNonBlocking(true);
        PeerUntil = Now + 3;
    }
    if (!Peer) return;
    uint32 Size = 0;
    if (Peer->HasPendingData(Size))
    {
        uint8 Data[4097];
        int32 Read = 0;
        if (Peer->Recv(Data, 4096, Read))
        {
            Data[Read] = 0;
            Buffer += UTF8_TO_TCHAR(reinterpret_cast<const char*>(Data));
        }
    }
    if (!Buffer.Contains(TEXT("\r\n\r\n")) && Buffer.Len() < 16384 && Now < PeerUntil) return;
    FString Code;
    const bool Valid = ParseCallback(Buffer, State, Port, Code);
    const ANSICHAR* Reply = Valid
        ? "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nCache-Control: no-store\r\nConnection: close\r\n\r\nReturn to Homeform Studio. You can close this tab."
        : "HTTP/1.1 400 Bad Request\r\nConnection: close\r\n\r\n";
    int32 Sent;
    Peer->Send(reinterpret_cast<const uint8*>(Reply), FCStringAnsi::Strlen(Reply), Sent);
    Peer->Close();
    ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(Peer);
    Peer = nullptr;
    Buffer.Reset();
    if (!Valid) return;
    if (Code.IsEmpty()) return Fail(TEXT("已取消登入。"));
    auto Body = MakeShared<FJsonObject>();
    Body->SetStringField(TEXT("code"), Code);
    Body->SetStringField(TEXT("verifier"), Verifier);
    Body->SetNumberField(TEXT("port"), Port);
    CloseListener();
    Message = TEXT("正在確認 Homeform 使用權限…");
    Request(TEXT("/api/desktop/homeform/google"), Body);
}

void FHomeformAuth::Request(const FString& Route, TSharedPtr<FJsonObject> Data)
{
    GettingClient = !Data;
    auto Req = FHttpModule::Get().CreateRequest();
    Pending = Req;
    const FString BaseUrl = LocalAuth() ? TEXT("http://127.0.0.1:5187") : TEXT("https://auth.pigeon-packet.com");
    Req->SetURL(BaseUrl + Route);
    Req->SetTimeout(Exiting ? 6 : 25);
    Req->SetVerb(Data ? TEXT("POST") : TEXT("GET"));
    if (Data)
    {
        FString Body;
        FJsonSerializer::Serialize(Data.ToSharedRef(), TJsonWriterFactory<>::Create(&Body));
        Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
        Req->SetContentAsString(Body);
    }
    Req->OnProcessRequestComplete().BindSPLambda(AsShared(), [this](FHttpRequestPtr R, FHttpResponsePtr Response, bool Success)
    {
        if (R != Pending) return;
        Pending.Reset();
        if (!Success || !Response || Response->GetURL() != R->GetURL()) Finish(0, {});
        else Finish(Response->GetResponseCode(), Response->GetContentAsString());
    });
    if (!Req->ProcessRequest() && Pending == Req) { Pending.Reset(); Finish(0, {}); }
}

void FHomeformAuth::Finish(int Status, const FString& Payload)
{
    // Held until this window has stored the token it was given.
    const auto Held = MoveTemp(Lock);
    if (Status != 200) UE_LOG(LogHomeformAuth, Warning, TEXT("Sign-in service answered %d"), Status);
    const FString Used = MoveTemp(Offered);
    Offered.Reset();
    if (Exiting)
    {
        if (Status >= 200 && Status < 300) FPlatformMisc::RequestExit(false);
        else
        {
            Exiting = false;
            Fail(TEXT("本機已登出，伺服器未確認撤銷。請關閉視窗或重新登入。"));
        }
        return;
    }
    if (Status == 401 || Status == 403)
    {
        // Remove only the token this window sent. Another window may have stored a valid one since.
        if (!Used.IsEmpty() && ReadCredential() == Used) SaveCredential({});
        Refresh.Reset();
        return Fail(Status == 403 ? TEXT("此帳號未獲 Homeform 授權，請聯絡管理員。") : TEXT("登入失效或帳號已停用，請重新登入。"));
    }
    if (Status != 200)
    {
        if (Ready && WaitingForAccess)
        {
            auto Done = MoveTemp(WaitingForAccess);
            Done({});
            return;
        }
        return Fail(Status == 503 || Status == 404 ? TEXT("伺服器尚未啟用 Homeform 登入。") : TEXT("無法連線至登入服務，請確認網路後重試。"));
    }
    TSharedPtr<FJsonObject> Json;
    FString Value;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Payload), Json) || !Json)
        return Fail(TEXT("登入服務回應格式錯誤。"));
    if (GettingClient)
    {
        Json->TryGetStringField(TEXT("clientId"), Value);
        return OpenBrowser(Value);
    }
    FString Token, Owner;
    if (!Json->TryGetStringField(TEXT("token"), Token) || !SessionOwner(Token, Owner, &Expires) ||
        !Json->TryGetStringField(TEXT("refreshToken"), Value) || !IsHomeform(Value))
        return Fail(TEXT("服務未回傳 Homeform 登入憑證。"));
    if (!Subject.IsEmpty() && Owner != Subject)
        return Fail(TEXT("請使用原帳號重新登入，以繼續編輯目前的設計。"));
    bOffline = false;
    Subject = Owner;
    Refresh = Value;
    if (!SaveCredential(Value, Subject)) Warning = TEXT("登入成功，但無法儲存自動登入憑證。");
    Ready = true;
    Access = MoveTemp(Token);
    if (WaitingForAccess) { auto Done = MoveTemp(WaitingForAccess); Done(Access); }
}

void FHomeformAuth::Logout()
{
    if (Pending)
    {
        auto Previous = Pending;
        Pending.Reset();
        Previous->CancelRequest();
    }
    Lock.Reset();
    Offered.Reset();
    LockUntil = 0;
    Ready = false;
    if (!SaveCredential({}))
        return Fail(TEXT("無法清除 Windows 認證，請在認證管理員移除 HomeformStudio。"));
    Access.Reset();
    Exiting = true;
    Message = TEXT("正在登出…");
    Request(TEXT("/api/auth/revoke-token"), TokenBody(Refresh));
    Refresh.Reset();
}

TSharedRef<SWidget> FHomeformAuth::Screen()
{
    const auto Self = AsShared();
    static const FSlateVectorImageBrush Logo(
        FPaths::ProjectContentDir() / TEXT("Homeform/UI/PigeonWhite.svg"), FVector2D(84, 70));
    return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
        .BorderBackgroundColor(FLinearColor(.016f,.026f,.041f,1))
        .HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SBox).WidthOverride(400)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()
                    .HAlign(HAlign_Center).Padding(0,0,0,20)
                [ SNew(SImage).Image(&Logo) ]
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                [ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",28)).Text(FText::FromString(TEXT("Homeform Studio"))) ]
                + SVerticalBox::Slot().AutoHeight().Padding(0,16,0,24)
                [ SNew(STextBlock).AutoWrapText(true).Justification(ETextJustify::Center).Text_Lambda([Self]{return FText::FromString(Self->Message);}) ]
                + SVerticalBox::Slot().AutoHeight()
                [
                    SNew(SButton).HAlign(HAlign_Center).ContentPadding(14)
                    .IsEnabled_Lambda([Self]{return !Self->Pending && !Self->Exiting;})
                    .Text(FText::FromString(TEXT("繼續離線使用（僅存本機）")))
                    .OnClicked_Lambda([Self]{ Self->WorkOffline(); return FReply::Handled(); })
                ]
                + SVerticalBox::Slot().AutoHeight().Padding(0,10,0,0)
                [
                    SNew(SButton).HAlign(HAlign_Center).ContentPadding(14)
                    .IsEnabled_Lambda([Self]{return !Self->Pending && !Self->Exiting;})
                    .Text_Lambda([Self]{return FText::FromString(Self->Listener ? TEXT("取消登入") : TEXT("使用 Google 帳戶登入"));})
                    .OnClicked_Lambda([Self]()
                    {
                        if (Self->Listener) Self->Fail(TEXT("已取消登入。"));
                        else
                        {
                            Self->Message = TEXT("正在連線…");
                            Self->Request(TEXT("/api/desktop/homeform/google"));
                        }
                        return FReply::Handled();
                    })
                ]
            ]
        ];
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

// Explicit opt-in only. Windows of one account take turns renewing the stored credential,
// each holding a spent token by its turn. A last window then starts from what is stored.
class FHomeformSharedLogin final : public IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    TSharedPtr<FHomeformAuth> Windows[3] = { MakeShared<FHomeformAuth>(), MakeShared<FHomeformAuth>(), MakeShared<FHomeformAuth>() };
    const TCHAR* Steps[6] = { TEXT("S0"), TEXT("S1"), TEXT("R0"), TEXT("R1"), TEXT("R0"), TEXT("S2") };
    double Until = FPlatformTime::Seconds() + 90;
    int32 Step = 0;
    bool bIssued = false, bDone = false, bRenewed = false;
public:
    explicit FHomeformSharedLogin(FAutomationTestBase* InTest) : Test(InTest) {}
    bool Update() override
    {
        for (auto& Window : Windows) Window->Tick();
        if (Step == UE_ARRAY_COUNT(Steps)) return true;
        if (FPlatformTime::Seconds() > Until)
        {
            Test->AddError(FString::Printf(TEXT("Shared sign-in stopped at %s."), Steps[Step]));
            return true;
        }
        const bool bStart = Steps[Step][0] == 'S';
        auto& Window = *Windows[Steps[Step][1] - '0'];
        if (!bIssued)
        {
            bIssued = true;
            if (bStart) Window.Start();
            else Window.WithAccess(true, [this](FString Token) { bRenewed = !Token.IsEmpty(); bDone = true; });
        }
        else if (bStart ? Window.Ready : bDone)
        {
            if (!bStart) Test->TestTrue(Steps[Step], bRenewed);
            bIssued = bDone = false;
            ++Step;
        }
        return false;
    }
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHomeformAuthTest, "Homeform.Login.Callback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHomeformAuthTest::RunTest(const FString&)
{
    FString Code, State, Verifier, Challenge;
    TestTrue(TEXT("PKCE"), MakeProof(State, Verifier, Challenge) && Challenge.Len() == 43 && Verifier.Len() == 64);
    const FString Header = TEXT("GET /?code=a%2Fb&state=Case HTTP/1.1\r\nHost: 127.0.0.1:59101\r\n\r\n");
    TestTrue(TEXT("Callback"), ParseCallback(Header, TEXT("Case"), 59101, Code) && Code == TEXT("a/b"));
    TestFalse(TEXT("State mismatch"), ParseCallback(Header, TEXT("case"), 59101, Code));
    TestFalse(TEXT("Port mismatch"), ParseCallback(Header, TEXT("Case"), 59102, Code));
    FString Owner;
    auto MakeToken = [](FString App)
    {
        return TEXT("header.") + FBase64::Encode(TEXT("{\"app\":\"") + App + TEXT("\",\"sub\":\"user1\"}"), EBase64Mode::UrlSafe) + TEXT(".signature");
    };
    TestTrue(TEXT("Homeform account"), SessionOwner(MakeToken(TEXT("homeform")), Owner) && Owner == TEXT("user1"));
    TestFalse(TEXT("Reject another application"), SessionOwner(MakeToken(TEXT("other")), Owner));
    TestFalse(TEXT("Other service"), IsHomeform(TEXT("00000000000000000000000000000000.other.aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa")));
    if (FParse::Param(FCommandLine::Get(), TEXT("HomeformLiveCloud")))
        ADD_LATENT_AUTOMATION_COMMAND(FHomeformSharedLogin(this));
    return true;
}
#endif
