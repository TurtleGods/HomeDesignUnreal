#include "B09GameMode.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Framework/Application/SlateApplication.h"
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <commdlg.h>
#include <shellapi.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
constexpr int64 MaxPhotoBytes = 24 * 1024 * 1024;
bool ValidPhotoSize(int64 W,int64 H)
{
    return W>0 && H>0 && W<=8192 && H<=8192 && W*H<=32000000;
}

void StorePhoto(AB09Walker& Walker, const TArray64<uint8>& Raw, int32 W, int32 H)
{
    if (Walker.AiChat.IsEmpty() || Walker.bAiBusy) return;
    if (Walker.AiAttachments.Num()>=4) { Walker.AiStatus=TEXT("每次最多加入 4 張圖片。"); return; }
    const double Scale = FMath::Min(1., 1024. / FMath::Max(W,H));
    const int32 X = FMath::Max(1,FMath::RoundToInt(W*Scale)), Y = FMath::Max(1,FMath::RoundToInt(H*Scale));
    TArray<uint8> Pixels;
    Pixels.SetNumUninitialized(X*Y*4);
    for (int32 Row=0; Row<Y; ++Row)
        for (int32 Col=0; Col<X; ++Col)
            FMemory::Memcpy(&Pixels[(Row*X+Col)*4], &Raw[((Row*H/Y)*W+Col*W/X)*4],4);
    auto Jpeg=FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper")).CreateImageWrapper(EImageFormat::JPEG);
    Walker.AiStatus=TEXT("無法儲存參考圖片。");
    if (!Jpeg || !Jpeg->SetRaw(Pixels.GetData(),Pixels.Num(),X,Y,ERGBFormat::BGRA,8)) return;
    const auto Bytes=Jpeg->GetCompressed(82);
    const FString Name=FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".jpg");
    if (Bytes.IsEmpty() || Bytes.Num()>1050000 || !FFileHelper::SaveArrayToFile(Bytes,*(Walker.AiFolder/Name))) return;
    Walker.AiAttachments.Add(Name);
    Walker.AiStatus.Reset();
    Walker.SaveChat();
    ++Walker.AiRevision;
}
}

void AB09Walker::AddAiImage(const TArray64<uint8>& Bytes)
{
    AiStatus=TEXT("請使用有效的 PNG 或 JPEG，最長邊 8192 像素、最多 3200 萬像素。");
    if (Bytes.IsEmpty() || Bytes.Num()>MaxPhotoBytes) return;
    auto& Images=FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
    const auto Format=Images.DetectImageFormat(Bytes.GetData(),Bytes.Num());
    if (Format!=EImageFormat::PNG && Format!=EImageFormat::JPEG) return;
    const auto Image=Images.CreateImageWrapper(Format);
    TArray64<uint8> Raw;
    if (!Image || !Image->SetCompressed(Bytes.GetData(),Bytes.Num()) || !ValidPhotoSize(Image->GetWidth(),Image->GetHeight())
        || !Image->GetRaw(ERGBFormat::BGRA,8,Raw) || Raw.Num()!=Image->GetWidth()*Image->GetHeight()*4) return;
    StorePhoto(*this,Raw,Image->GetWidth(),Image->GetHeight());
}

void AB09Walker::AttachFiles(const TArray<FString>& Names)
{
    if (bAiBusy) return;
    FString Error;
    for(const auto& Name:Names)
    {
        if (AiAttachments.Num()>=4) { Error=TEXT("每次最多加入 4 張圖片。"); break; }
        TArray64<uint8> Data;
        const int64 Size=IFileManager::Get().FileSize(*Name);
        if (Size<=0 || Size>MaxPhotoBytes || !FFileHelper::LoadFileToArray(Data,*Name))
        { Error=TEXT("無法讀取檔案，單張上限 24 MB。"); continue; }
        AddAiImage(Data);
        if (!AiStatus.IsEmpty()) Error=AiStatus;
    }
    if (!Error.IsEmpty()) AiStatus=Error;
}

void AB09Walker::PickImages()
{
#if PLATFORM_WINDOWS
    if (bAiBusy) return;
    TArray<TCHAR> Buffer;
    Buffer.SetNumZeroed(32768);
    OPENFILENAMEW Dialog{};
    Dialog.lStructSize=sizeof(Dialog);
    Dialog.hwndOwner=static_cast<HWND>(const_cast<void*>(FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr)));
    Dialog.lpstrFilter=TEXT("圖片 (*.png;*.jpg;*.jpeg)\0*.png;*.jpg;*.jpeg\0");
    Dialog.lpstrFile=Buffer.GetData();
    Dialog.nMaxFile=Buffer.Num();
    Dialog.Flags=OFN_FILEMUSTEXIST|OFN_ALLOWMULTISELECT|OFN_EXPLORER|OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&Dialog)) return;
    const FString First(Buffer.GetData());
    TArray<FString> Paths;
    for (const TCHAR* P=Buffer.GetData()+First.Len()+1; *P; P+=FCString::Strlen(P)+1) Paths.Add(First/P);
    if (Paths.IsEmpty()) Paths.Add(First);
    AttachFiles(Paths);
#else
    AiStatus=TEXT("請拖曳 PNG 或 JPEG 至此。");
#endif
}

bool AB09Walker::PasteImages()
{
#if PLATFORM_WINDOWS
    if (bAiBusy || !::OpenClipboard(nullptr)) return false;
    TArray<FString> Paths;
    TArray64<uint8> Raw;
    BITMAP Bitmap{};
    if (HDROP Drop=static_cast<HDROP>(::GetClipboardData(CF_HDROP)))
    {
        const UINT Count=::DragQueryFileW(Drop,0xffffffff,nullptr,0);
        for (UINT I=0; I<Count && I<5; ++I)
        {
            TCHAR Name[4096];
            if (::DragQueryFileW(Drop,I,Name,UE_ARRAY_COUNT(Name))) Paths.Add(Name);
        }
    }
    else if (HBITMAP Handle=static_cast<HBITMAP>(::GetClipboardData(CF_BITMAP)))
    {
        if (::GetObjectW(Handle,sizeof(Bitmap),&Bitmap) && ValidPhotoSize(Bitmap.bmWidth,Bitmap.bmHeight))
        {
            BITMAPINFO Info{};
            Info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
            Info.bmiHeader.biWidth=Bitmap.bmWidth;
            Info.bmiHeader.biHeight=-Bitmap.bmHeight;
            Info.bmiHeader.biPlanes=1;
            Info.bmiHeader.biBitCount=32;
            HDC DC=::GetDC(nullptr);
            Raw.SetNumUninitialized(Bitmap.bmWidth*Bitmap.bmHeight*4);
            if (::GetDIBits(DC,Handle,0,Bitmap.bmHeight,Raw.GetData(),&Info,DIB_RGB_COLORS)!=Bitmap.bmHeight) Raw.Reset();
            ::ReleaseDC(nullptr,DC);
        }
    }
    ::CloseClipboard();
    if (!Paths.IsEmpty()) { AttachFiles(Paths); return true; }
    if (!Raw.IsEmpty()) { StorePhoto(*this,Raw,Bitmap.bmWidth,Bitmap.bmHeight); return true; }
#endif
    return false;
}
