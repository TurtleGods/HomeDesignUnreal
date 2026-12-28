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

// The pictures go to the half of the window that is open.
TArray<FString>& PhotosOf(AB09Walker& W) { return W.bAiMake ? W.Maker.Photos : W.AiAttachments; }
FString& PhotoStatus(AB09Walker& W) { return W.bAiMake ? W.MakeStatus : W.AiStatus; }
bool PhotosBusy(const AB09Walker& W)
{ return W.bAiMake ? !W.Maker.IsOpen() || W.Maker.Busy() || (W.Maker.Run.bOk && !W.Maker.bEditing) : W.AiChat.IsEmpty() || W.bAiBusy; }

// How the camera was held, 1 to 8, from the photo's EXIF data. Phones store the picture unturned.
int32 Turned(const TArray64<uint8>& B)
{
    for (int64 At=2; At+10<B.Num() && B[At]==0xFF && B[At+1]!=0xDA;)
    {
        const int64 Size=B[At+2]*256+B[At+3], T=At+10;
        if (B[At+1]==0xE1 && Size>16 && At+2+Size<=B.Num() && !FMemory::Memcmp(&B[At+4],"Exif\0\0",6))
        {
            const bool bBig=B[T]=='M';
            const int64 End=At+2+Size;
            auto Read=[&](int64 P,int32 N){ int64 V=0; if (P<T || P+N>End) return int64(0); for (int32 I=0;I<N;++I) V|=int64(B[P+I])<<(8*(bBig?N-1-I:I)); return V; };
            const int64 Table=T+Read(T+4,4), Count=Read(Table,2);
            for (int64 I=0; I<Count && I<200; ++I)
                if (Read(Table+2+I*12,2)==0x0112) return FMath::Clamp<int64>(Read(Table+10+I*12,2),1,8);
            return 1;
        }
        At+=2+FMath::Max<int64>(2,Size);
    }
    return 1;
}
void TurnUpright(TArray64<uint8>& Raw,int32& W,int32& H,int32 Way)
{
    if (Way<2) return;
    const int32 X=Way>4?H:W, Y=Way>4?W:H;
    TArray64<uint8> Out; Out.SetNumUninitialized(Raw.Num());
    const uint32* From=reinterpret_cast<const uint32*>(Raw.GetData());
    uint32* To=reinterpret_cast<uint32*>(Out.GetData());
    for (int32 V=0; V<Y; ++V)
        for (int32 U=0; U<X; ++U)
        {
            const int32 A=Way>4?V:U, B=Way>4?U:V;
            const int32 Col=Way==2||Way==3||Way==7||Way==8?W-1-A:A, Row=Way==3||Way==4||Way==6||Way==7?H-1-B:B;
            To[int64(V)*X+U]=From[int64(Row)*W+Col];
        }
    Raw=MoveTemp(Out); W=X; H=Y;
}

void StorePhoto(AB09Walker& Walker, const TArray64<uint8>& Raw, int32 W, int32 H)
{
    const bool bMake = Walker.bAiMake;
    FString& Status = PhotoStatus(Walker);
    if (PhotosBusy(Walker)) return;
    if (PhotosOf(Walker).Num()>=4) { Status=TEXT("最多加入 4 張圖片。"); return; }
    // Furniture is copied from its photos, so those keep more detail.
    const double Scale = FMath::Min(1., (bMake ? 1600. : 1024.) / FMath::Max(W,H));
    const int32 X = FMath::Max(1,FMath::RoundToInt(W*Scale)), Y = FMath::Max(1,FMath::RoundToInt(H*Scale));
    TArray<uint8> Pixels;
    Pixels.SetNumUninitialized(X*Y*4);
    for (int32 Row=0; Row<Y; ++Row)
        for (int32 Col=0; Col<X; ++Col)
        {
            // The average of what each pixel covers, or fine weaves turn into false patterns.
            const int64 Top=int64(Row)*H/Y, Bottom=FMath::Max<int64>(Top+1,int64(Row+1)*H/Y), Left=int64(Col)*W/X, Right=FMath::Max<int64>(Left+1,int64(Col+1)*W/X);
            uint32 Sum[4]={0,0,0,0};
            for (int64 V=Top; V<Bottom; ++V)
                for (int64 U=Left; U<Right; ++U)
                    for (int32 C=0; C<4; ++C) Sum[C]+=Raw[(V*W+U)*4+C];
            for (int32 C=0; C<4; ++C) Pixels[(Row*X+Col)*4+C]=Sum[C]/((Bottom-Top)*(Right-Left));
        }
    auto Jpeg=FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper")).CreateImageWrapper(EImageFormat::JPEG);
    Status=TEXT("無法儲存參考圖片。");
    if (!Jpeg || !Jpeg->SetRaw(Pixels.GetData(),Pixels.Num(),X,Y,ERGBFormat::BGRA,8)) return;
    const auto Bytes=Jpeg->GetCompressed(82);
    const FString Name=FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".jpg");
    if (Bytes.IsEmpty() || (!bMake && Bytes.Num()>1050000)) return;
    if (!FFileHelper::SaveArrayToFile(Bytes,*((bMake?Walker.Maker.Folder():Walker.AiFolder)/Name))) return;
    PhotosOf(Walker).Add(Name);
    Status.Reset();
    if (bMake) { Walker.Maker.Save(); ++Walker.Maker.Revision; return; }
    Walker.SaveChat();
    ++Walker.AiRevision;
}
}

void AB09Walker::AddAiImage(const TArray64<uint8>& Bytes)
{
    PhotoStatus(*this)=TEXT("請使用有效的 PNG 或 JPEG，最長邊 8192 像素、最多 3200 萬像素。");
    if (Bytes.IsEmpty() || Bytes.Num()>MaxPhotoBytes) return;
    auto& Images=FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
    const auto Format=Images.DetectImageFormat(Bytes.GetData(),Bytes.Num());
    if (Format!=EImageFormat::PNG && Format!=EImageFormat::JPEG) return;
    const auto Image=Images.CreateImageWrapper(Format);
    TArray64<uint8> Raw;
    if (!Image || !Image->SetCompressed(Bytes.GetData(),Bytes.Num()) || !ValidPhotoSize(Image->GetWidth(),Image->GetHeight())
        || !Image->GetRaw(ERGBFormat::BGRA,8,Raw) || Raw.Num()!=Image->GetWidth()*Image->GetHeight()*4) return;
    int32 W=Image->GetWidth(), H=Image->GetHeight();
    if (Format==EImageFormat::JPEG) TurnUpright(Raw,W,H,Turned(Bytes));
    StorePhoto(*this,Raw,W,H);
}

void AB09Walker::AttachFiles(const TArray<FString>& Names)
{
    if (PhotosBusy(*this)) return;
    FString Error;
    for(const auto& Name:Names)
    {
        if (PhotosOf(*this).Num()>=4) { Error=TEXT("最多加入 4 張圖片。"); break; }
        TArray64<uint8> Data;
        const int64 Size=IFileManager::Get().FileSize(*Name);
        if (Size<=0 || Size>MaxPhotoBytes || !FFileHelper::LoadFileToArray(Data,*Name))
        { Error=TEXT("無法讀取檔案，單張上限 24 MB。"); continue; }
        AddAiImage(Data);
        if (!PhotoStatus(*this).IsEmpty()) Error=PhotoStatus(*this);
    }
    if (!Error.IsEmpty()) PhotoStatus(*this)=Error;
}

void AB09Walker::PickImages()
{
#if PLATFORM_WINDOWS
    if (PhotosBusy(*this)) return;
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
    if (PhotosBusy(*this) || !::OpenClipboard(nullptr)) return false;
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
