// Projects on AB09Walker: new rooms, opening, saving under a chosen name, and the room's own measurements.
#include "B09GameMode.h"
#include "HomeformAuth.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/Guid.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericWindow.h"
#include "HomeDesignItem.h"
#include "HomeformWorld.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Misc/MessageDialog.h"
#include "Widgets/SWindow.h"
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <commdlg.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
// Asks the system for a project file to open or to write. Empty when the user cancels.
FString BrowseProject(bool bSave, const FString& Suggested)
{
#if PLATFORM_WINDOWS
    TCHAR File[1024] = TEXT("");
    FCString::Strncpy(File, *Suggested, UE_ARRAY_COUNT(File));
    OPENFILENAMEW Dialog;
    FMemory::Memzero(Dialog);
    Dialog.lStructSize = sizeof(Dialog);
    if (GEngine && GEngine->GameViewport && GEngine->GameViewport->GetWindow().IsValid() && GEngine->GameViewport->GetWindow()->GetNativeWindow().IsValid())
        Dialog.hwndOwner = static_cast<HWND>(GEngine->GameViewport->GetWindow()->GetNativeWindow()->GetOSWindowHandle());
    Dialog.lpstrFilter = TEXT("Homeform 專案 (*.homeform.json)\0*.homeform.json\0所有檔案 (*.*)\0*.*\0");
    Dialog.lpstrFile = File;
    Dialog.nMaxFile = UE_ARRAY_COUNT(File);
    Dialog.lpstrTitle = bSave ? TEXT("另存專案") : TEXT("開啟專案");
    Dialog.Flags = OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY | (bSave ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (!(bSave ? GetSaveFileNameW(&Dialog) : GetOpenFileNameW(&Dialog))) return FString();
    FString Chosen = FString(File).Replace(TEXT("\\"), TEXT("/"));
    if (bSave && !Chosen.EndsWith(TEXT(".json")))
    {
        Chosen += TEXT(".homeform.json");
        // Windows checked the name before the extension was added.
        if (FPaths::FileExists(Chosen) && FMessageDialog::Open(EAppMsgType::YesNo,
            FText::FromString(FString::Printf(TEXT("檔案已存在，要覆寫「%s」嗎？"), *Chosen))) != EAppReturnType::Yes) return {};
    }
    return Chosen;
#elif PLATFORM_MAC
    FString Chosen = FHomeformUpdates::MacChooseFile(bSave, bSave ? TEXT("另存專案") : TEXT("開啟專案"), FPaths::GetCleanFilename(Suggested));
    if (bSave && !Chosen.IsEmpty() && !Chosen.EndsWith(TEXT(".json"))) Chosen += TEXT(".homeform.json");
    return Chosen;
#else
    return FString();
#endif
}
}

void AB09Walker::RequestProject(const FString& Action)
{
    if (!World) return;
    if (bCloudBusy) { Notice = TEXT("請等雲端操作完成後再試。"); return; }
    bCloudMenu = false;
    if (Action != TEXT("quit") && !bDesign) { Notice = TEXT("請先回到平面圖，再更換專案。"); return; }
    // Unsaved work is never dropped without asking.
    if (World->Document.Root && World->Document.IsDirty()) { PendingProject = Action; return; }
    RunProject(Action);
}

void AB09Walker::ConfirmProject(bool bSave)
{
    const FString Action = PendingProject;
    PendingProject.Reset();
    if (bSave && !SaveProjectNow()) return;
    if (bSave && bCloudBusy) { AfterCloud = Action; return; }
    RunProject(Action);
}

void AB09Walker::RunProject(const FString& Action)
{
    if (Action == TEXT("logout") && Auth)
    {
        bQuitConfirmed = true;
        ResetChats();
        Auth->Logout();
        return;
    }
    if (Action == TEXT("quit"))
    {
        bQuitConfirmed = true;
        if (auto* PC = Cast<APlayerController>(Controller)) PC->ConsoleCommand(TEXT("quit"));
        return;
    }
    bool bOpened = false;
    if (Action == TEXT("open"))
    {
        const FString File = BrowseProject(false, FString());
        if (File.IsEmpty()) return;
        bOpened = World->LoadProject(File);
    }
    else if (Action == TEXT("ai:room")) bOpened = World->NewRoom(AiRoom);
    else if (Action.StartsWith(TEXT("new:"))) bOpened = World->NewProject(Action.RightChop(4));
    else if (!Action.IsEmpty()) bOpened = World->LoadProject(Action);
    if (bOpened) ProjectOpened(); else Notice = World->Document.Status;
    if (bOpened && Action == TEXT("ai:room")) Notice = TEXT("已依 AI 的建議建立房間。尚未儲存，滿意的話請按儲存。");
}

void AB09Walker::ProjectOpened()
{
    CancelPlacement();
    bDragging = bSeated = false;
    if (bPhoto) TogglePhoto();
    Lens = Exposure = WhiteK = FocusCm = PhotoSize = 0;
    PhotoSlot = 1;
    bLevelPhoto = false;
    bFreeWalk = bHaveFreeView = false;
    WalkPersonId.Reset(); WalkPath.Reset();
    if (!FHomeformDocument::String(World->Document.Root, TEXT("Panorama")).IsEmpty()) bDay = true;
    ResetRoomView();
    SetView(EHomeView::Plan);
    ApplyLighting();
    if (!bDesignSmoke) { GConfig->SetString(TEXT("Homeform"), TEXT("LastProject"), *World->SourcePath, GGameUserSettingsIni); GConfig->Flush(false, GGameUserSettingsIni); }
    Notice = FString::Printf(TEXT("已開啟「%s」。"), *World->ProjectName());
}

bool AB09Walker::SaveProjectNow(bool bUpload)
{
    if (!World || !World->Document.Root) return false;
    if (bCloudBusy) { Notice = TEXT("正在處理雲端檔案，完成後請再儲存。"); return false; }
    if (World->SavePath.IsEmpty()) return SaveProjectAs(bUpload);
    const bool bSaved = World->Save();
    Notice = World->Document.Status;
    if (bSaved && bUpload) UploadCloud(false);
    return bSaved;
}

bool AB09Walker::SaveProjectAs(bool bUpload)
{
    if (!World || !World->Document.Root) return false;
    if (bCloudBusy) { Notice = TEXT("請等雲端操作完成後再另存。"); return false; }
    // The dialog opens in the user's project folder with the design's own name filled in. An automated run has nobody to ask.
    const FString Suggested = bDesignSmoke ? FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Tests/design-smoke.homeform.json")) : World->SuggestedSave();
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Suggested), true);
    const FString File = bDesignSmoke ? Suggested : BrowseProject(true, Suggested.Replace(TEXT("/"), TEXT("\\")));
    if (File.IsEmpty()) return false;
    const bool bSameFile = !World->SavePath.IsEmpty() && FPaths::IsSamePath(File, World->SavePath);
    if (!World->SaveAs(File)) { Notice = World->Document.Status; return false; }
    Notice = World->Document.Status;
    if (bUpload) UploadCloud(!bSameFile);
    if (!bDesignSmoke) { GConfig->SetString(TEXT("Homeform"), TEXT("LastProject"), *World->SourcePath, GGameUserSettingsIni); GConfig->Flush(false, GGameUserSettingsIni); }
    return true;
}

double AB09Walker::RoomValue(const FString& Field) const
{ return World ? FHomeformDocument::Number(World->Document.Room(), Field) * 100 : 0; }

void AB09Walker::SetRoomValue(const FString& Field, double Centimetres)
{
    if (!World || !World->Document.Root) return;
    const bool bChanged = Field == TEXT("Height") ? World->Document.SetRoomHeight(Centimetres / 100)
        : World->Document.SetRoomNumber(Field, FMath::Clamp(Centimetres / 100, 1.0, 40.0));
    if (!bChanged) return;
    Changed();
    Notice = Field == TEXT("Height") ? TEXT("已調整天花板高度；全高的牆跟著調整。") : TEXT("已調整房間尺寸。");
}

void AB09Walker::SetProjectName(const FString& Name)
{
    const FString Clean = Name.TrimStartAndEnd().Left(60);
    if (World && !Clean.IsEmpty() && World->Document.SetRootString(TEXT("Name"), Clean)) Notice = FString::Printf(TEXT("專案名稱：%s"), *Clean);
}

// Door and window openings in the back and left walls of a plain room.
void AB09Walker::AddRoomOpening(const FString& Wall, bool bWindow)
{
    if (!World || !World->HasShell()) return;
    if (World->Document.StructuresLocked()) { Notice = TEXT("結構已凍結，請先解除。"); return; }
    const bool bChanged = World->Document.Edit(FString(), [&](const TSharedPtr<FJsonObject>& Root)
    {
        const auto Room = FHomeformDocument::Child(Root, TEXT("Room"), true);
        TArray<TSharedPtr<FJsonValue>> Openings;
        const TArray<TSharedPtr<FJsonValue>>* Existing;
        if (Room->TryGetArrayField(TEXT("Openings"), Existing)) Openings = *Existing;
        const auto Opening = MakeShared<FJsonObject>();
        Opening->SetStringField(TEXT("Id"), FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower());
        Opening->SetStringField(TEXT("Wall"), Wall);
        Opening->SetBoolField(TEXT("IsWindow"), bWindow);
        Opening->SetNumberField(TEXT("Center"), 0);
        Opening->SetNumberField(TEXT("Width"), bWindow ? 1.2 : .9);
        Opening->SetNumberField(TEXT("Height"), bWindow ? 1.1 : 2.1);
        Opening->SetNumberField(TEXT("SillHeight"), .85);
        Openings.Add(MakeShared<FJsonValueObject>(Opening));
        Room->SetArrayField(TEXT("Openings"), Openings);
    });
    if (bChanged) { Changed(); Notice = bWindow ? TEXT("已加入窗戶，可在右側調整位置與尺寸。") : TEXT("已加入門洞，可在右側調整位置與尺寸。"); }
}

void AB09Walker::RemoveRoomOpening(int32 Index)
{
    if (!World || !World->HasShell()) return;
    if (World->Document.StructuresLocked()) { Notice = TEXT("結構已凍結，請先解除。"); return; }
    const bool bChanged = World->Document.Edit(FString(), [&](const TSharedPtr<FJsonObject>& Root)
    {
        const auto Room = FHomeformDocument::Child(Root, TEXT("Room"));
        const TArray<TSharedPtr<FJsonValue>>* Existing;
        if (!Room || !Room->TryGetArrayField(TEXT("Openings"), Existing) || !Existing->IsValidIndex(Index)) return;
        TArray<TSharedPtr<FJsonValue>> Openings = *Existing;
        Openings.RemoveAt(Index);
        Room->SetArrayField(TEXT("Openings"), Openings);
    });
    if (bChanged) { Changed(); Notice = TEXT("已移除開口。"); }
}

bool AB09Walker::ScreenOf(const FVector& Point, FVector2D& Out) const
{
    const auto* PC = Cast<APlayerController>(Controller);
    return PC && PC->ProjectWorldLocationToScreen(Point, Out);
}

// Room notes written on the floors of the plan.
void AB09Walker::PlanLabels(TArray<TPair<FVector2D, FString>>& Out) const
{
    if (View != EHomeView::Plan || !World || !World->Document.Root) return;
    for (const auto& Value : World->Document.Items())
    {
        const auto Item = Value->AsObject();
        const FString Label = FHomeformDocument::String(Item, TEXT("PlanLabel"));
        FVector2D Screen;
        if (!Label.IsEmpty() && FHomeformDocument::String(Item, TEXT("Kind")) == TEXT("floorzone") && ScreenOf(AHomeDesignItem::PositionOf(Item), Screen)) Out.Emplace(Screen, Label);
    }
}

// Save only the staged proposal, without changing the open project, its history or cloud destination.
void AB09Walker::SaveAgentCopy()
{
    if (!World || !bDesign || bAiBusy || bDragging || IsPlacing() || bApplyingActions || AiRoom.IsEmpty()) return;
    TSharedPtr<FJsonObject> Plan;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(AiRoom),Plan) || !Plan ||
        !Plan->HasField(TEXT("actions")) || FHomeformDocument::String(Plan,TEXT("_scene"))!=AiSceneStamp())
    { AiStatus=TEXT("原稿已變更，請重新規劃。"); return; }
    FString Suggestion=FPaths::Combine(FPaths::GetPath(World->SuggestedSave()),TEXT("Design-Agent.homeform.json"));
    const FString File=bDesignSmoke ? FPaths::ProjectSavedDir()/TEXT("Tests/DesignAgent/copy.homeform.json") :
        BrowseProject(true,Suggestion.Replace(TEXT("/"),TEXT("\\")));
    if (File.IsEmpty()) return;
    if ((!World->SavePath.IsEmpty() && FPaths::IsSamePath(File,World->SavePath)) ||
        (!World->SourcePath.IsEmpty() && FPaths::IsSamePath(File,World->SourcePath)))
    { AiStatus=TEXT("請選擇另一個檔名以保留原稿。"); return; }
    FHomeformDocument Trial;
    Trial.Root=FHomeformDocument::Clone(World->Document.Root);
    Trial.SelectedId=World->Document.SelectedId;
    Trial.ExtraSelection=World->Document.ExtraSelection;
    Swap(Trial,World->Document);
    Plan->SetBoolField(TEXT("_agent"),true);
    const FString Report=ApplyActions(Plan,true);
    Swap(Trial,World->Document);
    if (!FHomeformDocument::Number(Plan,TEXT("_applied"))) { AiStatus=Report; return; }
    const auto Skipped=FHomeformDocument::String(Plan,TEXT("_failed"));
    if (Trial.Save(File)) AiStatus=TEXT("已另存提案，原稿未變更。")+(Skipped.IsEmpty()?FString():FString(TEXT(" 略過衝突項目。")))+File;
    else AiStatus=Trial.Status;
    ++AiRevision;
}
