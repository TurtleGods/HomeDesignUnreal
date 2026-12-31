// Room planning without the server, for development builds only.
// A released build always asks the server, which holds the key and counts what each account uses. Here the request
// goes straight to the provider with the key on this computer, so the assistant can be tried without signing in.
// The instructions and the answer's shape repeat HomeDesignApi's OpenAi.cs and must be changed together with it.
#include "B09GameMode.h"
#include "HomeformAuth.h"
#include "HomeformDocument.h"
#include "HomeformMaker.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

#if UE_BUILD_SHIPPING
bool AB09Walker::AiLocal() const { return false; }
FString AB09Walker::LocalRoomBody(const FString&, const FString&, const TArray<FString>&) { return {}; }
FString AB09Walker::LocalRequest(const FString&, const FString&, const FString&, const FString&, const TArray<FString>&, const FString&, const FString&, int32) { return {}; }
int32 AB09Walker::LocalRoomReply(int32, const FString&, FString& Out, double&) { Out.Reset(); return 0; }
void AB09Walker::AskLocalRoom(const FString&, TFunction<void(int32, FString)> Reply) { Reply(0, {}); }
#else
namespace
{
using D = FHomeformDocument;
// The same model the furniture maker uses, and its price in USD per million tokens.
constexpr const TCHAR* LocalModel = TEXT("gpt-6-luna");
constexpr double LocalInput = .10, LocalOutput = .50;

const TCHAR* LocalInstructions =
    TEXT("You lay out one rectangular room for a home design application. Reply in the language of the request.\n")
    TEXT("Measurements are whole centimetres. x runs along the width from the left wall, y along the depth from the back wall,\n")
    TEXT("and each piece is placed by its centre. rotation says which way the front of a piece faces: 0 towards larger y\n")
    TEXT("(its back to the back wall), 90 towards larger x (its back to the left wall), 180 towards the back wall, 270 towards\n")
    TEXT("the left wall. Sizes are fixed, width by depth at rotation 0: chair 55x55, sofa 200x90, bed 160x200 with the\n")
    TEXT("headboard at its back, table 120x70 (a low table), cabinet 180x60, sink 90x60, cooktop 90x60, fridge 70x70,\n")
    TEXT("light 24x24 on the ceiling. At 90 or 270 width and depth swap. Keep every piece wholly inside the room and clear\n")
    TEXT("of the others (lights excepted), leave walkways of at least 70 cm, and put large furniture against a wall.\n")
    TEXT("Use only these kinds. Ask for nothing: if the request is vague, choose sensible sizes for the room it names.\n")
    TEXT("When a current room is given, return the whole room with the requested change applied and the rest kept.\n")
    TEXT("If the request is not about a room, return an empty items list and say so in note.");

const TCHAR* LocalSchema = TEXT(R"json({
  "type": "object", "additionalProperties": false,
  "required": ["name", "widthCm", "depthCm", "heightCm", "items", "note"],
  "properties": {
    "name": { "type": "string", "maxLength": 40 },
    "widthCm": { "type": "integer", "minimum": 200, "maximum": 1500 },
    "depthCm": { "type": "integer", "minimum": 200, "maximum": 1500 },
    "heightCm": { "type": "integer", "minimum": 220, "maximum": 400 },
    "items": {
      "type": "array", "maxItems": 30,
      "items": {
        "type": "object", "additionalProperties": false,
        "required": ["kind", "xCm", "yCm", "rotation"],
        "properties": {
          "kind": { "type": "string", "enum": ["chair", "sofa", "bed", "table", "cabinet", "sink", "cooktop", "fridge", "light"] },
          "xCm": { "type": "integer", "minimum": 0, "maximum": 1500 },
          "yCm": { "type": "integer", "minimum": 0, "maximum": 1500 },
          "rotation": { "type": "integer", "enum": [0, 90, 180, 270] }
        }
      }
    },
    "note": { "type": "string", "maxLength": 300 }
  }
})json");

TSharedPtr<FJsonObject> LocalJson(const FString& Text)
{
    TSharedPtr<FJsonObject> Json;
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json);
    return Json;
}

FString LocalFailure(const FString& Message)
{
    const auto Json = MakeShared<FJsonObject>();
    Json->SetStringField(TEXT("local"), Message);
    return D::ToString(Json);
}
}

// Signed out, or asked for on the command line; and only with a key to pay with.
bool AB09Walker::AiLocal() const
{
    return (IsOffline() || FParse::Param(FCommandLine::Get(), TEXT("HomeformAiLocal"))) && FPaths::FileExists(FHomeformMaker::KeyFile());
}

FString AB09Walker::LocalRoomBody(const FString& Prompt, const FString& Previous, const TArray<FString>& Images)
{
    const FString Text = Previous.IsEmpty() ? Prompt : FString::Printf(TEXT("Current room:\n%s\n\nRequested change:\n%s"), *Previous, *Prompt);
    return LocalRequest(LocalInstructions, LocalSchema, TEXT("room"), Text, Images, TEXT("low"), TEXT("low"), 3000);
}

// One question with one answer in a fixed shape. Detail is how closely the pictures are looked at.
FString AB09Walker::LocalRequest(const FString& Instructions, const FString& Schema, const FString& Name, const FString& Text,
    const TArray<FString>& Images, const FString& Thought, const FString& Detail, int32 MostOutput)
{
    const auto Body = MakeShared<FJsonObject>();
    Body->SetStringField(TEXT("model"), LocalModel);
    Body->SetStringField(TEXT("instructions"), Instructions);
    if (Images.IsEmpty()) Body->SetStringField(TEXT("input"), Text);
    else
    {
        TArray<TSharedPtr<FJsonValue>> Content;
        const auto Words = MakeShared<FJsonObject>();
        Words->SetStringField(TEXT("type"), TEXT("input_text")); Words->SetStringField(TEXT("text"), Text);
        Content.Add(MakeShared<FJsonValueObject>(Words));
        for (const FString& Image : Images)
        {
            const auto Picture = MakeShared<FJsonObject>();
            Picture->SetStringField(TEXT("type"), TEXT("input_image"));
            Picture->SetStringField(TEXT("image_url"), TEXT("data:image/jpeg;base64,") + Image);
            Picture->SetStringField(TEXT("detail"), Detail);
            Content.Add(MakeShared<FJsonValueObject>(Picture));
        }
        const auto Turn = MakeShared<FJsonObject>();
        Turn->SetStringField(TEXT("role"), TEXT("user")); Turn->SetArrayField(TEXT("content"), Content);
        Body->SetArrayField(TEXT("input"), { MakeShared<FJsonValueObject>(Turn) });
    }
    Body->SetNumberField(TEXT("max_output_tokens"), MostOutput);
    Body->SetBoolField(TEXT("store"), false);
    const auto Effort = MakeShared<FJsonObject>();
    Effort->SetStringField(TEXT("effort"), Thought);
    Body->SetObjectField(TEXT("reasoning"), Effort);
    const auto Format = MakeShared<FJsonObject>();
    Format->SetStringField(TEXT("type"), TEXT("json_schema")); Format->SetStringField(TEXT("name"), Name);
    Format->SetBoolField(TEXT("strict"), true); Format->SetObjectField(TEXT("schema"), LocalJson(Schema));
    const auto Reply = MakeShared<FJsonObject>();
    Reply->SetObjectField(TEXT("format"), Format);
    Body->SetObjectField(TEXT("text"), Reply);
    return D::ToString(Body);
}

// The provider's answer, turned into what the server would have sent: a code, and a room with what it cost.
int32 AB09Walker::LocalRoomReply(int32 Http, const FString& Body, FString& Out, double& Cost)
{
    Cost = 0;
    const auto Json = LocalJson(Body);
    if (Http == 0) { Out=LocalFailure(TEXT("未收到 OpenAI 的 HTTP 回應，請檢查網路連線。")); return 0; }
    if (Http == 401 || Http == 403) { Out = LocalFailure(TEXT("OpenAI 不接受這台電腦上的 API key，請確認 key 是否仍有效。")); return 500; }
    if (Http == 429) { Out = LocalFailure(TEXT("OpenAI 帳戶的額度不足或請求太頻繁，請稍後再試。")); return 500; }
    if (Http < 200 || Http >= 300 || !Json) { Out = LocalFailure(FString::Printf(TEXT("OpenAI 回覆了錯誤（%d），請稍後再試。"), Http)); return 500; }
    const TSharedPtr<FJsonObject>* Usage = nullptr;
    if (Json->TryGetObjectField(TEXT("usage"), Usage))
    {
        // The stronger tier, when one is set up, has its own price. OpenAI answers with the model it used.
        double In = LocalInput, Outp = LocalOutput;
        FString Strong = TEXT("gpt-6.3-astra"), Named;
        double StrongIn = 8, StrongOut = 40;
        if (GConfig->GetString(TEXT("HomeformAi"), TEXT("StrongModel"), Named, GGameUserSettingsIni))
        {
            Strong = Named;
            GConfig->GetDouble(TEXT("HomeformAi"), TEXT("StrongInputUsd"), StrongIn, GGameUserSettingsIni);
            GConfig->GetDouble(TEXT("HomeformAi"), TEXT("StrongOutputUsd"), StrongOut, GGameUserSettingsIni);
        }
        if (!Strong.IsEmpty() && D::String(Json, TEXT("model")).StartsWith(Strong)) { In = StrongIn; Outp = StrongOut; }
        Cost = (D::Number(*Usage, TEXT("input_tokens")) * In + D::Number(*Usage, TEXT("output_tokens")) * Outp) / 1e6;
    }
    FString Text, Refusal;
    TSharedPtr<FJsonObject> Tool;
    const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
    if (Json->TryGetArrayField(TEXT("output"), Items))
        for (const auto& Item : *Items)
        {
            const TSharedPtr<FJsonObject>* Message = nullptr;
            const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
            if (!Item->TryGetObject(Message)) continue;
            if (D::String(*Message,TEXT("type"))==TEXT("function_call"))
            {
                Tool=*Message;
                continue;
            }
            if (D::String(*Message, TEXT("type")) != TEXT("message") || !(*Message)->TryGetArrayField(TEXT("content"), Parts)) continue;
            for (const auto& Part : *Parts)
            {
                const TSharedPtr<FJsonObject>* Piece = nullptr;
                if (!Part->TryGetObject(Piece)) continue;
                const FString Kind = D::String(*Piece, TEXT("type"));
                if (Kind == TEXT("output_text")) Text += D::String(*Piece, TEXT("text"));
                if (Kind == TEXT("refusal")) Refusal = D::String(*Piece, TEXT("refusal"));
            }
        }
    const auto Reply = MakeShared<FJsonObject>();
    const auto Spent = MakeShared<FJsonObject>();
    Spent->SetNumberField(TEXT("costUsd"), Cost); Spent->SetBoolField(TEXT("local"), true);
    if (Usage && *Usage)
    {
        Spent->SetNumberField(TEXT("inputTokens"), D::Number(*Usage,TEXT("input_tokens")));
        Spent->SetNumberField(TEXT("outputTokens"), D::Number(*Usage,TEXT("output_tokens")));
    }
    Reply->SetObjectField(TEXT("usage"), Spent);
    if (!Refusal.IsEmpty())
    {
        Reply->SetStringField(TEXT("code"), TEXT("refused")); Reply->SetStringField(TEXT("message"), Refusal);
        Out = D::ToString(Reply);
        return 422;
    }
    if (Tool && D::String(Json,TEXT("status"))==TEXT("completed"))
    {
        Reply->SetStringField(TEXT("tool"),D::String(Tool,TEXT("name")));
        auto Args=LocalJson(D::String(Tool,TEXT("arguments")));
        if (!Args)
        {
            Reply->SetStringField(TEXT("local"),TEXT("模型的工具參數不是完整 JSON，未執行操作。"));
            Out=D::ToString(Reply); return 502;
        }
        Reply->SetObjectField(TEXT("args"),Args);
        Out=D::ToString(Reply);
        return 200;
    }
    const auto Room = LocalJson(Text);
    if (D::String(Json, TEXT("status")) != TEXT("completed") || !Room)
    {
        Reply->SetStringField(TEXT("code"), TEXT("incomplete"));
        if (D::String(Json,TEXT("status"))==TEXT("completed"))
            Reply->SetStringField(TEXT("local"),TEXT("回覆已結束，但缺少可解析的設計或工具操作。"));
        else if (D::String(D::Child(Json,TEXT("incomplete_details")),TEXT("reason"))!=TEXT("max_output_tokens"))
            Reply->SetStringField(TEXT("local"),TEXT("模型未完成回覆，已停止本輪設計。"));
        Out = D::ToString(Reply);
        return 502;
    }
    Reply->SetObjectField(TEXT("room"), Room);
    Out = D::ToString(Reply);
    return 200;
}

void AB09Walker::AskLocalRoom(const FString& Body, TFunction<void(int32, FString)> Reply)
{
    FString Key;
    FFileHelper::LoadFileToString(Key, *FHomeformMaker::KeyFile());
    Key.TrimStartAndEndInline();
    if (Key.IsEmpty() || Key.Contains(TEXT("\n"))) { Reply(500, LocalFailure(TEXT("讀不到 OpenAI API key。請把 key 單獨放在一行，存成 ") + FHomeformMaker::KeyFile())); return; }
    bAiBusy = true;
    TWeakObjectPtr<AB09Walker> Weak(this);
    const auto Req = FHttpModule::Get().CreateRequest();
    Req->SetURL(TEXT("https://api.openai.com/v1/responses"));
    // Non-streaming scene generation may be silent far longer than UE's 30 s activity limit.
    Req->SetActivityTimeout(180.f);
    Req->SetTimeout(210.f);
    const double Started=FPlatformTime::Seconds();
    Req->SetVerb(TEXT("POST"));
    Req->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Key);
    Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
    Req->SetContentAsString(Body);
    Req->OnProcessRequestComplete().BindLambda([Weak, Reply, Started, Account = AiOwner, Serial=DesignSerial](FHttpRequestPtr R, FHttpResponsePtr Response, bool Ok)
    {
        auto* Walker = Weak.Get();
        if (!Walker || Walker->DesignSerial!=Serial) return;
        Walker->CancelAgentRequest=nullptr;
        Walker->bAiBusy = false;
        if (Walker->AiOwner != Account) return;
        // An answer from anywhere but the address asked is not the provider's.
        const bool bGood = Ok && Response && R->GetURL() == Response->GetURL();
        FString Data;
        double Cost = 0;
        const int32 Code = LocalRoomReply(bGood ? Response->GetResponseCode() : 0, bGood ? Response->GetContentAsString() : FString(), Data, Cost);
        const double Elapsed=FPlatformTime::Seconds()-Started;
        if (!bGood)
        {
            const auto Failure=R->GetFailureReason();
            FString Why=TEXT("連線中斷，未收到有效的 HTTP 回應");
            // UE reports its own no-activity abort as ConnectionError, not TimedOut.
            if (Failure==EHttpFailureReason::TimedOut || (Failure==EHttpFailureReason::ConnectionError && Elapsed>=170)) Why=TEXT("OpenAI 請求逾時");
            else if (Failure==EHttpFailureReason::ResponseTooLarge) Why=TEXT("回覆超過可接收的大小");
            else if (Response && R->GetURL()!=Response->GetURL()) Why=TEXT("回覆來源與送出網址不符");
            Data=LocalFailure(FString::Printf(TEXT("%s（%.0f 秒，%s）。未自動重送。"),*Why,Elapsed,LexToString(Failure)));
        }
        UE_LOG(LogTemp,Display,TEXT("HOMEFORM_AGENT_HTTP status=%d failure=%s elapsed=%.1fs parsed=%d"),
            Response?Response->GetResponseCode():0,LexToString(R->GetFailureReason()),Elapsed,Code);
        Walker->AiLocalSpent += Cost;
        Reply(Code, Data);
    });
    if (bAgentRunning) CancelAgentRequest=[Req](){Req->CancelRequest();};
    if (!Req->ProcessRequest()) { CancelAgentRequest=nullptr; bAiBusy = false; Reply(0, LocalFailure(TEXT("無法啟動 HTTP 請求。"))); }
}
#endif
