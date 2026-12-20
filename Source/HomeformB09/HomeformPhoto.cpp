#include "B09GameMode.h"
#include "Camera/CameraComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HighResScreenshot.h"
#include "HomeformWorld.h"
#include "UnrealClient.h"

namespace
{
constexpr int32 Lenses[] = {0, 16, 20, 24, 28, 35, 50, 85};
constexpr int32 PhotoWidths[] = {1920, 2560, 3840};
FString PhotoDirectory() { return FHomeformUpdates::UserRoot() / TEXT("Photos"); }
FString SlotKey(int32 Slot) { return FString::Printf(TEXT("PhotoView%d"), Slot); }
}

void AB09Walker::RestorePhotoEmitters()
{
    if (!bPhotoLED) return;
    if (IsValid(World)) World->SetPhotoEmitters(false);
    if (auto* Projection = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.OnePassProjection")))
        Projection->Set(PriorShadowProjection, ECVF_SetByCode);
    bPhotoLED = false;
}

void AB09Walker::TogglePhotoLED()
{
    if (!bPhoto || !World || Warmup || !PendingPhoto.IsEmpty()) return;
    if (bPhotoLED)
    {
        RestorePhotoEmitters();
        Notice.Reset();
        return;
    }
    if (!World->SetPhotoEmitters(true))
    {
        Notice = TEXT("逐顆 LED 上限為 256 顆，保留分段照明。");
        return;
    }
    // The one-pass shadow mask overflows when dozens of emitters overlap.
    if (auto* Projection = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.OnePassProjection")))
    {
        PriorShadowProjection = Projection->GetInt();
        Projection->Set(0, ECVF_SetByCode);
    }
    bPhotoLED = true;
    Notice.Reset();
}

void AB09Walker::TogglePhoto()
{
    if (!bFreeWalk && !bPhoto) return;
    RestorePhotoEmitters();
    bPhoto = !bPhoto;
    bHidePhotoUI = false;
    Notice.Reset();
    Warmup = 0;
    if (bPhoto) bPriorQuality = bHighQuality;
    if (bHighQuality != (bPhoto || bPriorQuality)) SetHighQuality(bPhoto || bPriorQuality, false);
    ApplyPhoto();
}

void AB09Walker::TogglePhotoUI()
{
    if (bPhoto) bHidePhotoUI = !bHidePhotoUI;
}

void AB09Walker::ApplyPhoto()
{
    auto* Camera = FindComponentByClass<UCameraComponent>();
    Camera->bConstrainAspectRatio = bPhoto;
    Camera->AspectRatio = 16.f / 9.f;
    Camera->bOverrideAspectRatioAxisConstraint = bPhoto;
    Camera->SetAspectRatioAxisConstraint(AspectRatio_MaintainXFOV);
    Camera->SetFieldOfView(bPhoto && Lens ? FMath::RadiansToDegrees(2.f * FMath::Atan(18.f / Lenses[Lens])) : 80.f);
    auto& PP = Camera->PostProcessSettings;
    PP.AutoExposureBias = (bDay ? -6.f : -1.f) + (bPhoto ? Exposure * .5f : 0.f);
    PP.bOverride_WhiteTemp = bPhoto && WhiteK;
    PP.WhiteTemp = WhiteK ? WhiteK : 6500;
    PP.bOverride_DepthOfFieldFocalDistance = bPhoto;
    PP.DepthOfFieldFocalDistance = bPhoto ? FocusCm : 0;
    PP.bOverride_DepthOfFieldFstop = bPhoto && FocusCm;
    PP.DepthOfFieldFstop = 2.8f;
    if (bPhoto && bLevelPhoto && Controller)
        Controller->SetControlRotation(FRotator(0, GetControlRotation().Yaw, 0));
}

FString AB09Walker::PhotoSetting(int32 Index) const
{
    switch (Index)
    {
    case 0: return Lens ? FString::Printf(TEXT("焦距  %d mm"), Lenses[Lens]) : FString(TEXT("漫遊視角  80°"));
    case 1: return FString::Printf(TEXT("曝光  %+.1f EV"), Exposure * .5);
    case 2: return WhiteK ? FString::Printf(TEXT("白平衡  %d K"), WhiteK) : FString(TEXT("白平衡  場景"));
    case 3: return FocusCm ? FString::Printf(TEXT("對焦  %d cm"), FocusCm) : FString(TEXT("景深  關閉"));
    case 4: return FString::Printf(TEXT("高度  %.0f cm"), FreeHeight);
    case 5: return FString::Printf(TEXT("%d × %d"), PhotoWidths[PhotoSize], PhotoWidths[PhotoSize] * 9 / 16);
    default: return FString::Printf(TEXT("機位 %d  ·  %s"), PhotoSlot, HasPhotoBookmark() ? TEXT("已設定") : TEXT("空白"));
    }
}

void AB09Walker::ChangePhotoSetting(int32 Index, int32 Direction)
{
    if (!bPhoto || Warmup) return;
    Notice.Reset();
    switch (Index)
    {
    case 0: Lens = (Lens + Direction + 8) % 8; break;
    case 1: Exposure = FMath::Clamp(Exposure + Direction, -8, 8); break;
    case 2:
        WhiteK = WhiteK ? WhiteK + 250 * Direction : (Direction > 0 ? 2500 : 9500);
        if (WhiteK < 2500 || WhiteK > 9500) WhiteK = 0;
        break;
    case 3: FocusCm = FMath::Clamp(FocusCm + Direction * 50, 0, 2000); break;
    case 4: AdjustFreeHeight(Direction * 5); break;
    case 5: PhotoSize = (PhotoSize + Direction + 3) % 3; break;
    case 6: PhotoSlot = 1 + (PhotoSlot - 1 + Direction + 6) % 6; break;
    case 7: bLevelPhoto = !bLevelPhoto; break;
    case 8: Lens = Exposure = WhiteK = FocusCm = 0; bLevelPhoto = false; break;
    }
    ApplyPhoto();
}

bool AB09Walker::HasPhotoBookmark() const
{
    return World && World->Document.Root && World->Document.Root->HasTypedField<EJson::Object>(SlotKey(PhotoSlot));
}

void AB09Walker::PhotoBookmark(bool bSave)
{
    if (!bPhoto || Warmup || !World || !World->Document.Root) return;
    auto& Doc = World->Document;
    const FString Key = SlotKey(PhotoSlot);
    if (bSave)
    {
        const auto Data = MakeShared<FJsonObject>();
        const FVector Eye = GetActorLocation();
        const FRotator Aim = GetControlRotation().GetNormalized();
        Data->SetNumberField(TEXT("X"), Eye.X);
        Data->SetNumberField(TEXT("Y"), Eye.Y);
        Data->SetNumberField(TEXT("Height"), FreeHeight);
        Data->SetNumberField(TEXT("Yaw"), Aim.Yaw);
        Data->SetNumberField(TEXT("Pitch"), Aim.Pitch);
        Data->SetNumberField(TEXT("Lens"), Lens);
        Data->SetNumberField(TEXT("Exposure"), Exposure);
        Data->SetNumberField(TEXT("WhiteK"), WhiteK);
        Data->SetNumberField(TEXT("FocusCm"), FocusCm);
        Data->SetBoolField(TEXT("Level"), bLevelPhoto);
        Doc.BeginChange();
        Doc.Root->SetObjectField(Key, Data);
        Doc.CommitChange();
        Notice = TEXT("已記錄機位，請儲存專案以保留設定。");
        return;
    }
    if (!HasPhotoBookmark()) { Notice = TEXT("此機位尚未設定。"); return; }
    const auto Data = Doc.Root->GetObjectField(Key);
    auto Read = [&](const TCHAR* Field, double Low, double High)
    { return FMath::Clamp(FHomeformDocument::Number(Data, Field), Low, High); };
    FreeHeight = Read(TEXT("Height"), 10, 500);
    SetActorLocation(FVector(Read(TEXT("X"), -1.e6, 1.e6), Read(TEXT("Y"), -1.e6, 1.e6), FreeHeight));
    Controller->SetControlRotation(FRotator(Read(TEXT("Pitch"), -69, 69), Read(TEXT("Yaw"), -180, 180), 0));
    Lens = int32(Read(TEXT("Lens"), 0, 7));
    Exposure = int32(Read(TEXT("Exposure"), -8, 8));
    WhiteK = int32(Read(TEXT("WhiteK"), 0, 9500));
    FocusCm = int32(Read(TEXT("FocusCm"), 0, 2000));
    bLevelPhoto = FHomeformDocument::Boolean(Data, TEXT("Level"));
    ApplyPhoto();
    Notice.Reset();
}

void AB09Walker::OpenPhotos()
{
    const FString Folder = PhotoDirectory();
    if (IFileManager::Get().MakeDirectory(*Folder, true)) FPlatformProcess::ExploreFolder(*Folder);
    else Notice = TEXT("無法開啟照片資料夾。");
}

void AB09Walker::ShootPhoto()
{
    if (!bPhoto || Warmup || !PendingPhoto.IsEmpty()) return;
    bHidePhotoUI = false;
    Warmup = 12;
    Notice = TEXT("正在渲染照片，請稍候…");
}

void AB09Walker::TickPhoto()
{
    if (!PendingPhoto.IsEmpty())
    {
        if (GIsHighResScreenshot) return;
        GetHighResScreenshotConfig().SetFilename(PriorFilename);
        const bool bSaved = IFileManager::Get().FileSize(*PendingPhoto) > 0;
        if (!bSaved && FPlatformTime::Seconds() < PhotoDeadline) return;
        Notice = bSaved ? TEXT("已輸出  ") + PendingPhoto : FString(TEXT("照片輸出失敗，請檢查磁碟空間與寫入權限。"));
        PendingPhoto.Reset();
        return;
    }
    if (!Warmup || --Warmup) return;
    auto* Client = GetWorld()->GetGameViewport();
    const int32 Width = PhotoWidths[PhotoSize];
    auto& Config = GetHighResScreenshotConfig();
    if (!Client || !Client->Viewport || GIsHighResScreenshot || FScreenshotRequest::IsScreenshotRequested()
        || !IFileManager::Get().MakeDirectory(*PhotoDirectory(), true) || !Config.SetResolution(Width, Width * 9 / 16))
    {
        Notice = TEXT("無法開始輸出，請確認照片資料夾或稍後再試。");
        return;
    }
    PriorFilename = Config.FilenameOverride;
    PendingPhoto = PhotoDirectory() / (FDateTime::Now().ToString(TEXT("Homeform-%Y%m%d-%H%M%S-%s")) + TEXT(".png"));
    Config.SetFilename(PendingPhoto);
    PhotoDeadline = FPlatformTime::Seconds() + 30;
    if (!Client->Viewport->TakeHighResScreenShot())
    {
        Config.SetFilename(PriorFilename);
        PendingPhoto.Reset();
        Notice = TEXT("無法渲染，請降低輸出解析度。");
    }
}
