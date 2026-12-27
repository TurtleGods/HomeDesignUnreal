#pragma once
#include "CoreMinimal.h"
#include "Interfaces/IHttpRequest.h"
#include "HAL/CriticalSection.h"

class FSocket;
class FHomeformAuth : public TSharedFromThis<FHomeformAuth>
{
public:
    ~FHomeformAuth();
    void Start();
    bool bOffline = false;
    void WorkOffline();
    void ShowPrompt() { Message = TEXT("請使用已獲授權的 Google 帳戶登入。"); }
    void Tick();
    void Logout();
    void WithAccess(bool bRenew, TFunction<void(FString)> Callback);
    const FString& Account() const { return Subject; }
    bool CanSync() const;
    // The cloud refused a freshly renewed token: sign in again, keeping the open design.
    void SignInAgain(FString Text) { Fail(MoveTemp(Text)); }
    TSharedRef<SWidget> Screen();
    bool Ready = false;
    bool Exiting = false;
    FString Warning;
private:
    void OpenBrowser(const FString& Client);
    void CloseListener();
    void Renew();
    void Request(const FString& Route, TSharedPtr<FJsonObject> Data = nullptr);
    void Finish(int Status, const FString& Payload);
    void Fail(FString Text);
    FHttpRequestPtr Pending;
    FSocket* Listener = nullptr;
    FSocket* Peer = nullptr;
    int Port = 0;
    FString State, Verifier, Buffer, Refresh, Message, Subject;
    FString Access;
    double Deadline = 0, PeerUntil = 0, Expires = 0;
    TFunction<void(FString)> WaitingForAccess;
    bool GettingClient = false;
    // Homeform windows of one Windows user share the stored credential. Rotate it one window at a time.
    TUniquePtr<FSystemWideCriticalSection> Lock;
    FString Offered;
    double LockUntil = 0;
};
