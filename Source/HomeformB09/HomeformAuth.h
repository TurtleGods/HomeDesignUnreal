#pragma once
#include "CoreMinimal.h"
#include "Interfaces/IHttpRequest.h"

class FSocket;
class FHomeformAuth : public TSharedFromThis<FHomeformAuth>
{
public:
    ~FHomeformAuth();
    void Start();
    void ShowPrompt() { Message = TEXT("請使用已獲授權的 Google 帳戶登入。"); }
    void Tick();
    void Logout();
    TSharedRef<SWidget> Screen();
    bool Ready = false;
    bool Exiting = false;
    FString Warning;
private:
    void OpenBrowser(const FString& Client);
    void CloseListener();
    void Request(const FString& Route, TSharedPtr<FJsonObject> Data = nullptr);
    void Finish(int Status, const FString& Payload);
    void Fail(FString Text);
    FHttpRequestPtr Pending;
    FSocket* Listener = nullptr;
    FSocket* Peer = nullptr;
    int Port = 0;
    FString State, Verifier, Buffer, Refresh, Message, Subject;
    double Deadline = 0, PeerUntil = 0, NextCheck = 0, RetryUntil = 0;
    bool GettingClient = false;
};
