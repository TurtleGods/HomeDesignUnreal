#include "B09GameMode.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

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
#endif
