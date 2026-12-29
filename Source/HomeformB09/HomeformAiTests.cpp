#include "B09GameMode.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "HomeformDocument.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHomeformChatTest,"Homeform.Ai.LocalChats",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHomeformChatTest::RunTest(const FString&)
{
    UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game,false);
    AB09Walker* Walker = TestWorld->SpawnActor<AB09Walker>();
    if (!TestNotNull(TEXT("Chat owner"), Walker)) { TestWorld->DestroyWorld(false); return false; }
    const FString Root = FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString(EGuidFormats::Digits);
    auto& Files = IFileManager::Get();
    Files.MakeDirectory(*Root,true);
    Walker->AiFolder = Root;
    Walker->SelectChat({});
    const FString First = Walker->AiChat;
    Walker->AiTitle = TEXT("客廳");
    Walker->AiDraft = TEXT("未送出的文字");
    auto Image = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper")).CreateImageWrapper(EImageFormat::PNG);
    TArray<uint8> Pixels;
    Pixels.Init(255,1200*16*4);
    Image->SetRaw(Pixels.GetData(),Pixels.Num(),1200,16,ERGBFormat::BGRA,8);
    const auto Data = Image->GetCompressed();
    Walker->AddAiImage(Data);
    if (TestEqual(TEXT("One valid image"),Walker->AiAttachments.Num(),1))
    {
        const FString Photo = Walker->AiAttachments[0];
        Walker->SelectChat({});
        TestTrue(TEXT("Independent attachments"),Walker->AiAttachments.IsEmpty());
        const FString Second = Walker->AiChat;
        Walker->AddAiImage(Data);
        Walker->AiLines.Add(AB09Walker::FAiLine{true,TEXT("第二個對話"),Walker->AiAttachments});
        Walker->AiAttachments.Reset();
        Walker->SelectChat(First);
        TestEqual(TEXT("Draft restored"),Walker->AiDraft,FString(TEXT("未送出的文字")));
        TestTrue(TEXT("Image restored"),Walker->AiAttachments.Contains(Photo) && Files.FileExists(*(Root/Photo)));
        Walker->DeleteChat();
        TestFalse(TEXT("Deleted photo"),Files.FileExists(*(Root/Photo)));
        TestEqual(TEXT("Other chat selected"),Walker->AiChat,Second);
        TestTrue(TEXT("Other message intact"), Walker->AiLines.Num()==1 && Walker->AiLines[0].Images.Num()==1
            && Files.FileExists(*(Root/Walker->AiLines[0].Images[0])));
    }
    Walker->ResetChats();
    TestTrue(TEXT("Account cleared"),Walker->AiLines.IsEmpty() && Walker->AiThreads.IsEmpty());
    TestWorld->DestroyWorld(false);
    Files.DeleteDirectory(*Root,false,true);
    return true;
}

// The development route to the provider: what is asked, and what each kind of answer becomes. Nothing is sent.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHomeformLocalRoomTest,"Homeform.Ai.LocalRoom",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHomeformLocalRoomTest::RunTest(const FString&)
{
    using D = FHomeformDocument;
    auto Read = [](const FString& Text) { TSharedPtr<FJsonObject> Json; FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json); return Json; };
    const auto Plain = Read(AB09Walker::LocalRoomBody(TEXT("小客廳"), {}, {}));
    TestTrue(TEXT("A plain request"), Plain && D::String(Plain, TEXT("input")) == TEXT("小客廳") && !D::String(Plain, TEXT("model")).IsEmpty()
        && !D::Boolean(Plain, TEXT("store"), true) && D::Child(D::Child(D::Child(Plain, TEXT("text")), TEXT("format")), TEXT("schema")).IsValid());
    const auto Change = Read(AB09Walker::LocalRoomBody(TEXT("加一張椅子"), TEXT("{\"name\":\"a\"}"), { TEXT("/9j/AA==") }));
    const TArray<TSharedPtr<FJsonValue>>* Turns = nullptr;
    TestTrue(TEXT("A change with a picture"), Change && Change->TryGetArrayField(TEXT("input"), Turns) && Turns->Num() == 1
        && (*Turns)[0]->AsObject()->GetArrayField(TEXT("content")).Num() == 2
        && (*Turns)[0]->AsObject()->GetArrayField(TEXT("content"))[0]->AsObject()->GetStringField(TEXT("text")).Contains(TEXT("Current room:")));

    FString Out;
    double Cost = 0;
    const FString Room = TEXT("{\\\"name\\\":\\\"客廳\\\",\\\"widthCm\\\":400,\\\"depthCm\\\":300,\\\"heightCm\\\":280,\\\"items\\\":[{\\\"kind\\\":\\\"sofa\\\",\\\"xCm\\\":200,\\\"yCm\\\":50,\\\"rotation\\\":0}],\\\"note\\\":\\\"\\\"}");
    const FString Good = TEXT("{\"status\":\"completed\",\"usage\":{\"input_tokens\":1000,\"output_tokens\":200},\"output\":[{\"type\":\"reasoning\"},{\"type\":\"message\",\"content\":[{\"type\":\"output_text\",\"text\":\"") + Room + TEXT("\"}]}]}");
    TestEqual(TEXT("A room is passed on"), AB09Walker::LocalRoomReply(200, Good, Out, Cost), 200);
    const auto Reply = Read(Out);
    TestTrue(TEXT("with its cost"), Reply && D::Number(D::Child(Reply, TEXT("room")), TEXT("widthCm")) == 400 && D::Boolean(D::Child(Reply, TEXT("usage")), TEXT("local"))
        && FMath::IsNearlyEqual(Cost, .0002, 1e-9) && FMath::IsNearlyEqual(D::Number(D::Child(Reply, TEXT("usage")), TEXT("costUsd")), .0002, 1e-9));
    const FString Refused = TEXT("{\"status\":\"completed\",\"usage\":{\"input_tokens\":10,\"output_tokens\":5},\"output\":[{\"type\":\"message\",\"content\":[{\"type\":\"refusal\",\"refusal\":\"no\"}]}]}");
    TestEqual(TEXT("A refusal"), AB09Walker::LocalRoomReply(200, Refused, Out, Cost), 422);
    TestEqual(TEXT("An answer cut short"), AB09Walker::LocalRoomReply(200, TEXT("{\"status\":\"incomplete\",\"output\":[]}"), Out, Cost), 502);
    TestEqual(TEXT("A rejected key"), AB09Walker::LocalRoomReply(401, TEXT("{\"error\":{}}"), Out, Cost), 500);
    TestTrue(TEXT("says so"), Read(Out) && !D::String(Read(Out), TEXT("local")).IsEmpty() && Cost == 0);
    TestEqual(TEXT("No answer"), AB09Walker::LocalRoomReply(0, {}, Out, Cost), 0);
    return true;
}
#endif
