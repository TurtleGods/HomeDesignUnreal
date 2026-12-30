// Local image measurements, placement constraints and optional visual review.
#include "B09GameMode.h"
#include "HomeformWorld.h"
#include "HomeformPacks.h"
#include "Async/Async.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GeometryScript/PolygonFunctions.h"
#include "HAL/PlatformProcess.h"
#include "IImageWrapperModule.h"
#include "IImageWrapper.h"
#include "Misc/Base64.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeExit.h"
#include "PCGPoint.h"
#include "Serialization/JsonSerializer.h"

namespace RoomReview
{
using Doc = FHomeformDocument;
using Json = TSharedPtr<FJsonObject>;
using Values = TArray<TSharedPtr<FJsonValue>>;

Json Parse(const FString& Text)
{
    Json Result;
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Result);
    return Result;
}

// Only the process input and output cross threads. A late answer cannot change a different design.
FString Work(const FString& Input, double Timeout=25)
{
    const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
    const FString Directory = Root / TEXT("Saved/RoomTools");
#if PLATFORM_WINDOWS
    const FString Python = Directory / TEXT("Scripts/python.exe");
#else
    const FString Python = Directory / TEXT("bin/python");
#endif
    const FString Script = Root / TEXT("Scripts/RoomTools/room_tools.py");
    if (!FPaths::FileExists(Python) || !FPaths::FileExists(Script)) return {};
    const FString Job = Directory / FGuid::NewGuid().ToString();
    const FString File = Job + TEXT(".json"), Output = Job + TEXT(".out");
    ON_SCOPE_EXIT { IFileManager::Get().Delete(*File); IFileManager::Get().Delete(*Output); };
    if (!FFileHelper::SaveStringToFile(Input,*File,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) return {};
    const FString Args = FString::Printf(TEXT("-I \"%s\" \"%s\""),*Script,*File);
    auto Proc = FPlatformProcess::CreateProc(*Python,*Args,false,true,true,nullptr,0,nullptr,nullptr);
    if (!Proc.IsValid()) return {};
    const double End = FPlatformTime::Seconds()+Timeout;
    while (FPlatformProcess::IsProcRunning(Proc) && FPlatformTime::Seconds()<End) FPlatformProcess::Sleep(.03f);
    if (FPlatformProcess::IsProcRunning(Proc)) FPlatformProcess::TerminateProc(Proc);
    FPlatformProcess::CloseProc(Proc);
    FString Result;
    FFileHelper::LoadFileToString(Result,*Output);
    return Result;
}

void Run(AB09Walker* W, const Json& Job, TFunction<void(FString)> Next)
{
    W->bAiBusy = true;
    TArray<FString> Missing;
    const Values* Catalog=nullptr;
    const bool Visual=Job->TryGetArrayField(TEXT("catalog"),Catalog);
    if (Visual)
        for (const auto& V:*Catalog)
        {
            const auto Row=V->AsObject();
            if (Doc::String(Row,TEXT("png")).IsEmpty()) continue;
            const FString Path=FPaths::ProjectSavedDir()/TEXT("CatalogThumbs/v1")/Doc::String(Row,TEXT("png"));
            if (!FPaths::FileExists(Path)) Missing.Add(Doc::String(Row,TEXT("glb")));
            Row->RemoveField(TEXT("glb"));
        }
    auto* Codec=Missing.IsEmpty()?nullptr:&FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
    Async(EAsyncExecution::ThreadPool,[Missing=MoveTemp(Missing),Codec,Visual,Weak=TWeakObjectPtr<AB09Walker>(W),Chat=W->AiChat,Owner=W->AiOwner,
        Input=Doc::ToString(Job),Next=MoveTemp(Next)]()
    {
        for (const auto& Filename:Missing) FHomeformGlb::Thumbnail(Filename,*Codec);
        FString Result=Work(Input,Visual?600:25);
        AsyncTask(ENamedThreads::GameThread,[Weak,Chat,Owner,Next,Result=MoveTemp(Result)]()
        {
            if (auto* Walker=Weak.Get())
            {
                Walker->bAiBusy=false;
                if (Walker->AiChat==Chat && Walker->AiOwner==Owner) Next(Result);
            }
        });
    });
}

// Project the four rotated corners instead of treating the catalogue width as world X.
FBox2D Foot(double X,double Z,double W,double D,double Degrees)
{
    using Poly = UGeometryScriptLibrary_SimplePolygonFunctions;
    TArray<FVector2D> Corners;
    for (const auto& V : {FVector2D(-W,-D),FVector2D(W,-D),FVector2D(W,D),FVector2D(-W,D)})
        Corners.Add(FVector2D(X,Z)+V.GetRotated(-Degrees)*.5);
    return Poly::GetPolygonBounds(Poly::Conv_ArrayOfVector2DToGeometryScriptSimplePolygon(Corners));
}
FBox2D Bounds(const Json& A,bool Shell=false)
{
    return Foot(100*Doc::Number(A,Shell?TEXT("CenterX"):TEXT("X")),100*Doc::Number(A,Shell?TEXT("CenterZ"):TEXT("Z")),
        100*Doc::Number(A,TEXT("Width")),100*Doc::Number(A,TEXT("Depth")),FMath::RadiansToDegrees(Doc::Number(A,TEXT("Rotation"))));
}
TArray<FBox2D> Zones(const AHomeformWorld& W)
{
    TArray<FBox2D> Areas;
    if (W.HasShell()) Areas.Add(Bounds(W.Document.Room(),true));
    for (const auto& V:W.Document.Items())
        if (Doc::String(V->AsObject(),TEXT("Kind"))==TEXT("floorzone") && !Doc::Boolean(V->AsObject(),TEXT("IsOutdoor")))
            Areas.Add(Bounds(V->AsObject()));
    return Areas;
}
Values Numbers(const FBox2D& Box)
{
    Values Result;
    for (double V : {Box.Min.X,Box.Min.Y,Box.Max.X,Box.Max.Y}) Result.Add(MakeShared<FJsonValueNumber>(V));
    return Result;
}
bool FloorObstacle(const Json& A)
{
    const FString Kind=Doc::String(A,TEXT("Kind"));
    return Kind!=TEXT("floorzone") && Kind!=TEXT("person") && Kind!=TEXT("light") && Kind!=TEXT("lightstrip")
        && Doc::Number(A,TEXT("Y"))<.3 && Doc::Number(A,TEXT("Height"))>.04
        && Doc::String(Doc::Child(A,TEXT("Properties")),TEXT("type"))!=TEXT("rug");
}
Json Layout(const AHomeformWorld& W,const Json& Plan)
{
    const auto Areas=Zones(W);
    Values Fixed,Pieces;
    const Values* Openings=nullptr;
    if (W.HasShell() && W.Document.Room()->TryGetArrayField(TEXT("Openings"),Openings))
    {
        const auto& Shell=Areas[0];
        for (const auto& O:*Openings)
        {
            const auto Door=O->AsObject();
            if (Doc::Boolean(Door,TEXT("IsWindow"))) continue;
            const bool Back=Doc::String(Door,TEXT("Wall"),TEXT("Back"))==TEXT("Back");
            const double Offset=Doc::Number(Door,TEXT("Center"))*100, Width=Doc::Number(Door,TEXT("Width"))*100;
            const auto Box=Back?Foot(Shell.GetCenter().X+Offset,Shell.Min.Y+40,Width,80,0)
                               :Foot(Shell.Min.X+40,Shell.GetCenter().Y+Offset,80,Width,0);
            Fixed.Add(MakeShared<FJsonValueArray>(Numbers(Box)));
        }
    }
    for (const auto& V:W.Document.Items())
    {
        const auto A=V->AsObject();
        if (!FloorObstacle(A)) continue;
        FBox2D Box=Bounds(A);
        const FString K=Doc::String(A,TEXT("Kind"));
        if (K==TEXT("doorway") || K==TEXT("slidingdoor"))
        {
            const FVector2D Margin=Box.GetSize().X>Box.GetSize().Y?FVector2D(0,80):FVector2D(80,0);
            Box.Min-=Margin; Box.Max+=Margin;
        }
        Fixed.Add(MakeShared<FJsonValueArray>(Numbers(Box)));
    }
    TMap<FString,const FHomeformCatalogEntry*> Models;
    for (const auto& Entry:W.Installed) if (!AHomeformWorld::IsVariant(Entry))
        Models.Add(FString::Printf(TEXT("M%d"),Models.Num()+1),&Entry);
    const auto& Actions=Plan->GetArrayField(TEXT("actions"));
    for (int32 I=0;I<Actions.Num();++I)
    {
        const auto A=Actions[I]->AsObject();
        if (Doc::String(A,TEXT("op"))!=TEXT("add")) continue;
        const auto* Entry=Models.FindRef(Doc::String(A,TEXT("source")));
        const Values* Changes=nullptr;
        if (!Entry || !A->TryGetArrayField(TEXT("changes"),Changes)) continue;
        const auto Props=Entry->Properties;
        const FString Type=Doc::String(Props,TEXT("type"));
        if (Type!=TEXT("sofa") && Type!=TEXT("bed") && Type!=TEXT("chair") && Type!=TEXT("table")
            && Type!=TEXT("cabinet") && Type!=TEXT("tvstand") && Type!=TEXT("storage")) continue;
        TMap<FString,double> Fields;
        for (const auto& C:*Changes)
        {
            const auto Change=C->AsObject();
            double N=0;
            if (LexTryParseString(N,*Doc::String(Change,TEXT("value"))) && FMath::IsFinite(N))
                Fields.Add(Doc::String(Change,TEXT("field")),N);
        }
        if (!Fields.Contains(TEXT("X")) || !Fields.Contains(TEXT("Z")) ||
            (Fields.Contains(TEXT("Y"))?Fields[TEXT("Y")]:100*Doc::Number(Props,TEXT("default_elevation_m")))>.1) continue;
        const FVector2D Centre(Fields[TEXT("X")],Fields[TEXT("Z")]);
        const auto* Area=Areas.FindByPredicate([&](const FBox2D& B){return B.IsInsideOrOn(Centre);});
        if (!Area) continue;
        const FVector2D Extent=Foot(0,0,Fields.Contains(TEXT("Width"))?Fields[TEXT("Width")]:Entry->Size.X,
            Fields.Contains(TEXT("Depth"))?Fields[TEXT("Depth")]:Entry->Size.Y,Fields.FindRef(TEXT("Rotation"))).GetSize();
        auto Row=MakeShared<FJsonObject>();
        Row->SetNumberField(TEXT("index"),I);
        Row->SetArrayField(TEXT("room"),Numbers(*Area));
        Values Box;
        for (double N:{Centre.X,Centre.Y,Extent.X,Extent.Y}) Box.Add(MakeShared<FJsonValueNumber>(N));
        Row->SetArrayField(TEXT("box"),Box);
        Pieces.Add(MakeShared<FJsonValueObject>(Row));
    }
    auto Job=MakeShared<FJsonObject>();
    Job->SetArrayField(TEXT("pieces"),Pieces);
    Job->SetArrayField(TEXT("fixed"),Fixed);
    return Job;
}

void Adjust(const Json& Plan,const FString& Result)
{
    const auto Answer=Parse(Result);
    const FString Status=Doc::String(Answer,TEXT("status"));
    FString Message;
    if (Status==TEXT("ok"))
    {
        const auto& Actions=Plan->GetArrayField(TEXT("actions"));
        const auto& Moves=Answer->GetArrayField(TEXT("moves"));
        for (const auto& Move:Moves)
        {
            const auto Row=Move->AsObject();
            const int32 Index=Doc::Number(Row,TEXT("index"),-1);
            if (!Actions.IsValidIndex(Index)) continue;
            for (const auto& C:Actions[Index]->AsObject()->GetArrayField(TEXT("changes")))
            {
                const auto Change=C->AsObject();
                const FString Key=Doc::String(Change,TEXT("field"));
                if (Key==TEXT("X") || Key==TEXT("Z"))
                    Change->SetStringField(TEXT("value"),FString::SanitizeFloat(Doc::Number(Row,Key.ToLower())));
            }
        }
        if (Moves.Num()) Message=FString::Printf(TEXT("已微調 %d 件落地家具以避開障礙，請核對相關擺飾位置。"),Moves.Num());
    }
    else if (Status!=TEXT("none")) Message=Status.IsEmpty()?TEXT("未能執行本機配置檢查。"):TEXT("在原位置附近無法確認淨空，請先檢視配置。");
    if (!Message.IsEmpty()) Plan->SetStringField(TEXT("note"),Doc::String(Plan,TEXT("note"))+TEXT("\n")+Message);
}
}

namespace RoomReview
{
void AddCatalog(const AHomeformWorld& W,const Json& Job)
{
    Values Catalog,Areas;
    for (const auto& Entry:W.Installed)
    {
        // Keep placeholders even if a pack file is missing: match DesignBrief's M numbering.
        if (AHomeformWorld::IsVariant(Entry)) continue;
        auto Row=MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("ref"),FString::Printf(TEXT("M%d"),Catalog.Num()+1));
        Row->SetStringField(TEXT("id"),Entry.Id);
        Row->SetStringField(TEXT("version"),Entry.Version);
        Row->SetStringField(TEXT("name"),Entry.Name);
        Row->SetStringField(TEXT("type"),Doc::String(Entry.Properties,TEXT("type")));
        Row->SetStringField(TEXT("glb"),Entry.GlbPath);
        Row->SetStringField(TEXT("png"),FPaths::GetCleanFilename(FHomeformGlb::ThumbnailPath(Entry.GlbPath)));
        Values Size;
        for (double V:{Entry.Size.X,Entry.Size.Y,Entry.Size.Z}) Size.Add(MakeShared<FJsonValueNumber>(V));
        Row->SetArrayField(TEXT("size"),Size);
        Catalog.Add(MakeShared<FJsonValueObject>(Row));
    }
    for (const auto& Zone:Zones(W))
    {
        Values Size{MakeShared<FJsonValueNumber>(Zone.GetSize().X),MakeShared<FJsonValueNumber>(Zone.GetSize().Y)};
        Areas.Add(MakeShared<FJsonValueArray>(Size));
    }
    Job->SetArrayField(TEXT("areas"),Areas);
    Job->SetNumberField(TEXT("height"),W.RoomHeight()*100);
    Job->SetArrayField(TEXT("catalog"),Catalog);
}
}

void AB09Walker::IndexFurniture()
{
    using namespace RoomReview;
    if (!World || bAiBusy) return;
    auto Job=MakeShared<FJsonObject>();
    AddCatalog(*World,Job);
    AiStatus=TEXT("正在本機更新家具縮圖索引，首次建立可能需要幾分鐘…");
    Run(this,Job,[this](FString Output)
    {
        const auto Stats=Doc::Child(Parse(Output),TEXT("stats"));
        AiStatus=Stats?FString::Printf(TEXT("本機素材庫共 %.0f 件，更新 %.0f、沿用 %.0f、移除 %.0f、略過 %.0f。"),
            Doc::Number(Stats,TEXT("indexed")),Doc::Number(Stats,TEXT("updated")),Doc::Number(Stats,TEXT("reused")),
            Doc::Number(Stats,TEXT("removed")),Doc::Number(Stats,TEXT("skipped")))
            :FString(TEXT("未能更新索引。請檢查 Scripts/RoomTools/setup.ps1 是否已執行及本機空間。"));
        ++AiRevision;
    });
}

void AB09Walker::RequestDesign(FString Text,FString Previous,TArray<FString> Pictures,TFunction<void(int32,FString)> Done,int32 Views)
{
    using namespace RoomReview;
    const FString Stamp=AiSceneStamp();
    if (Pictures.IsEmpty())
    {
        AskLocalRoom(FurnishBody(Text,DesignBrief(),Previous,Pictures),Done);
        return;
    }
    auto Job=MakeShared<FJsonObject>();
    Values Images;
    for (const auto& Picture:Pictures) Images.Add(MakeShared<FJsonValueString>(Picture));
    Job->SetArrayField(TEXT("images"),Images);
    AddCatalog(*World,Job);
    Job->SetNumberField(TEXT("references"),Pictures.Num()-Views);
    Values Used;
    const auto PreviousPlan=Parse(Previous);
    const Values* Actions=nullptr;
    if (Views && PreviousPlan && PreviousPlan->TryGetArrayField(TEXT("actions"),Actions))
        for (const auto& A:*Actions) Used.Add(MakeShared<FJsonValueString>(Doc::String(A->AsObject(),TEXT("source"))));
    Job->SetArrayField(TEXT("previousModels"),Used);
    AiStatus=TEXT("正在本機分析參考圖，更新索引並挑選相似家具…");
    Run(this,Job,[this,Stamp,Text,Previous,Pictures,Done,Views](FString Measurements)
    {
        if (Stamp!=AiSceneStamp() || !AiLocal()) { Done(409,{}); return; }
        FString Brief=DesignBrief();
        const auto Local=Parse(Measurements);
        const FString Board=Doc::String(Local,TEXT("board"));
        auto InputPictures=Pictures;
        if (Local)
        {
            Local->RemoveField(TEXT("board"));
            Local->RemoveField(TEXT("stats"));
            Local->RemoveField(TEXT("libraryError"));
            Brief+=TEXT("\nLocal OpenCV measurements in photo order; approximate model hints [id,kind,style,material,shape,colour]: ")+Doc::ToString(Local);
        }
        if (!Board.IsEmpty())
        {
            // References, then the catalogue, then optional trial views.
            InputPictures.Insert(Board,Pictures.Num()-Views);
            Brief+=FString::Printf(TEXT("\nImage %d is an asset contact sheet, NOT a reference or room render. Labels are exact catalogue IDs and width x depth x height in cm. Compare thumbnails against the furniture visible in the first %d reference images. Visual tags are estimates. Prefer shape and scale; change a finish only if supported and available. Search the full catalogue when needed. On review, replace unsuitable earlier choices with better matches. Report unresolved missing pieces in missing."),Pictures.Num()-Views+1,Pictures.Num()-Views);
        }
        if (Views) Brief+=FString::Printf(TEXT("\nVISUAL REVIEW: first %d images are references. Last %d are Unreal captures of PENDING, not the original. Compare the actual result against the references. Fix omissions, focal wall, orientation, material, lighting and clearances. Preserve good changes. Return the COMPLETE corrected action list relative to the ORIGINAL snapshot, even if unchanged. Explain visible differences, corrections and unknowns in note. Do not invent hidden details."),Pictures.Num()-Views,Views);
        AiStatus=Views?TEXT("AI 正在比對渲染結果與參考圖…"):TEXT("AI 正在規劃配置…");
        AskLocalRoom(FurnishBody(Text,Brief,Previous,InputPictures),[this,Stamp,Done,Missing=Measurements.IsEmpty(),NoBoard=Board.IsEmpty()](int32 Code,FString Data)
        {
            const auto Reply=Parse(Data);
            const auto Plan=Doc::Child(Reply,TEXT("room"));
            if (Code!=200 || Stamp!=AiSceneStamp() || !Plan || !Plan->HasTypedField<EJson::Array>(TEXT("actions")))
            { Done(Code,Data); return; }
            if (Missing) Plan->SetStringField(TEXT("note"),Doc::String(Plan,TEXT("note"))+TEXT("\n未取得 OpenCV 影像分析。"));
            if (NoBoard) Plan->SetStringField(TEXT("note"),Doc::String(Plan,TEXT("note"))+TEXT("\n未取得候選縮圖，本次使用文字目錄。"));
            AiStatus=TEXT("正在檢查家具位置及門前淨空…");
            Run(this,Layout(*World,Plan),[Reply,Plan,Done](FString Result)
            {
                Adjust(Plan,Result);
                Done(200,Doc::ToString(Reply));
            });
        });
    });
}

namespace RoomReview
{
// Use PCG point density bounds to reject camera positions inside solids.
// Prefer opposite corners of the most edited zone, below the ceiling.
TArray<FVector> Cameras(const AHomeformWorld& W,const FHomeformDocument& Original,FVector& Look)
{
    auto Areas=Zones(W);
    TArray<FVector2D> Changed;
    TArray<FBox2D> Blocks;
    for (const auto& V:W.Document.Items())
    {
        const auto A=V->AsObject();
        const auto Old=Original.Find(Doc::String(A,TEXT("Id")));
        if (!Old || Doc::ToString(Old)!=Doc::ToString(A)) Changed.Add(Bounds(A).GetCenter());
        if (Doc::Number(A,TEXT("Y"))+Doc::Number(A,TEXT("Height"))>1.55 && Doc::Number(A,TEXT("Y"))<2.4)
            Blocks.Add(Bounds(A));
    }
    if (Areas.IsEmpty()) return {};
    double Best=-1;
    FBox2D Room=Areas[0];
    for (const auto& Area:Areas)
    {
        int32 Hits=0;
        for (const auto& P:Changed) if (Area.IsInsideOrOn(P)) ++Hits;
        const double Score=Hits+FMath::Min(.99,Area.GetArea()/1.e6);
        if (Score>Best) { Room=Area; Best=Score; }
    }
    Look=FVector(Room.GetCenter(),85);
    TArray<FPCGPoint> Points;
    for (int32 X=-3;X<=3;++X) for (int32 Y=-3;Y<=3;++Y)
    {
        if (FMath::Max(FMath::Abs(X),FMath::Abs(Y))!=3) continue;
        // The editable shell only draws the back and left walls. Avoid looking out of the open sides.
        if (W.HasShell() && (X+Y<2 || X<0 || Y<0)) continue;
        FVector Pos(Room.GetCenter()+Room.GetExtent()*FVector2D(X,Y)*.29,FMath::Min(215.,W.RoomHeight()*100-30));
        FPCGPoint Point(FTransform(Pos),float(FVector::Dist2D(Pos,Look)),Points.Num());
        Point.Steepness=1;
        Point.SetExtents(FVector(12));
        const auto B=Point.GetDensityBounds().GetBox();
        const FBox2D Footprint(FVector2D(B.Min),FVector2D(B.Max));
        if (!Blocks.ContainsByPredicate([&](const FBox2D& Block){return Block.Intersect(Footprint);})) Points.Add(Point);
    }
    if (Points.IsEmpty()) return {};
    Points.Sort([](const FPCGPoint& A,const FPCGPoint& B){return A.Density>B.Density;});
    TArray<FVector> Out{Points[0].Transform.GetLocation()};
    double Far=0;
    FVector Other=Out[0];
    for (const auto& P:Points)
    {
        const double Dist=FVector::Dist2D(Out[0],P.Transform.GetLocation());
        if (Dist>Far) { Far=Dist; Other=P.Transform.GetLocation(); }
    }
    if (Far>100) Out.Add(Other);
    return Out;
}
}

TArray<FString> AB09Walker::RenderProposal(const TSharedPtr<FJsonObject>& Plan,FString& Report)
{
    using namespace RoomReview;
    TArray<FString> Shots;
    if (!World || !Plan || bDragging || IsPlacing() || bApplyingActions || !bDesign || !FApp::CanEverRender()
        || AiSceneStamp()!=Doc::String(Plan,TEXT("_scene"))) return Shots;
    Doc Trial;
    Trial.Root=Doc::Clone(World->Document.Root);
    Trial.SelectedId=World->Document.SelectedId;
    Trial.ExtraSelection=World->Document.ExtraSelection;
    Swap(Trial,World->Document);
    const auto PreviousView=View;
    View=EHomeView::Orbit;
    ON_SCOPE_EXIT
    {
        Swap(Trial,World->Document);
        View=PreviousView;
        Changed();
        World->ApplyPanorama();
        World->ApplyLights();
        ApplyLighting();
    };
    Report=ApplyActions(Plan);
    if (Trial.Serialize()==World->Document.Serialize()) return Shots;
    World->SetWorkspace(true,WorkspaceGlow(),false,false,bDay);
    FVector Look;
    const auto Positions=Cameras(*World,Trial,Look);
    if (Positions.IsEmpty()) return Shots;
    auto* Target=NewObject<UTextureRenderTarget2D>(this);
    Target->InitCustomFormat(960,720,PF_B8G8R8A8,false);
    Target->UpdateResourceImmediate(true);
    auto* Capture=NewObject<USceneCaptureComponent2D>(this);
    Capture->bCaptureEveryFrame=false;
    Capture->bCaptureOnMovement=false;
    Capture->TextureTarget=Target;
    Capture->CaptureSource=SCS_FinalColorLDR;
    Capture->FOVAngle=85;
    if (auto* Camera=FindComponentByClass<UCameraComponent>()) Capture->PostProcessSettings=Camera->PostProcessSettings;
    auto& PP=Capture->PostProcessSettings;
    PP.bOverride_AutoExposureMethod=true;
    PP.AutoExposureMethod=AEM_Manual;
    PP.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
    PP.AutoExposureApplyPhysicalCameraExposure=false;
    PP.bOverride_AutoExposureBias=true;
    PP.bOverride_WhiteTemp=true;
    PP.WhiteTemp=6500;
    Capture->PostProcessBlendWeight=1;
    Capture->RegisterComponent();
    ON_SCOPE_EXIT { Capture->DestroyComponent(); Target->ReleaseResource(); };
    auto& Codec=FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
    for (const FVector& Pos:Positions)
    {
        Capture->SetWorldLocationAndRotation(Pos,(Look-Pos).Rotation());
        TArray<FColor> Pixels;
        // A still capture has no eye-adaptation history. Meter a sparse set of pixels
        // and bracket only when the room is clipped or too dark for visual inspection.
        PP.AutoExposureBias=DesignExposureBias();
        for (int32 Pass=0;Pass<3;++Pass)
        {
            Capture->CaptureScene();
            if (!Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels) || Pixels.Num()!=960*720)
            { Pixels.Reset(); break; }
            int32 Total=0;
            for (int32 I=0;I<Pixels.Num();I+=64) Total+=Pixels[I].G;
            const double Mean=Total*64.0/Pixels.Num();
            if (Mean>210) PP.AutoExposureBias-=2;
            else if (Mean<48) PP.AutoExposureBias+=2;
            else break;
        }
        auto Jpeg=Codec.CreateImageWrapper(EImageFormat::JPEG);
        if (Pixels.IsEmpty() ||
            !Jpeg->SetRaw(Pixels.GetData(),Pixels.Num()*4,960,720,ERGBFormat::BGRA,8)) continue;
        const auto& Bytes=Jpeg->GetCompressed(88);
        if (Bytes.IsEmpty()) continue;
        if (bDesignSmoke) FFileHelper::SaveArrayToFile(Bytes,*(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Tests/room-review-%d.jpg"),Shots.Num())));
        Shots.Add(FBase64::Encode(Bytes.GetData(),int32(Bytes.Num())));
    }
    return Shots;
}

bool AB09Walker::CanReviewRoom() const
{
    if (AiRoom.IsEmpty() || !bDesign || bAiBusy || !AiLocal()) return false;
    for (int32 I=AiLines.Num()-1;I>=0;--I)
        if (AiLines[I].User && !AiLines[I].Images.IsEmpty()) return AiRoom.Contains(TEXT("\"actions\""));
    return false;
}

void AB09Walker::ReviewRoom()
{
    using namespace RoomReview;
    if (!CanReviewRoom()) return;
    const auto Plan=Parse(AiRoom);
    const FString Stamp=AiSceneStamp();
    if (Doc::String(Plan,TEXT("_scene"))!=Stamp) { AiStatus=TEXT("設計稿已變更，請重新規劃。"); return; }
    TArray<FString> Pictures;
    FString Prompt;
    for (int32 I=AiLines.Num()-1;I>=0;--I)
    {
        const auto& Line=AiLines[I];
        if (!Line.User) continue;
        Prompt=Line.Text+TEXT("\n")+Prompt;
        if (Line.Images.IsEmpty()) continue;
        for (const auto& File:Line.Images)
        {
            TArray<uint8> Data;
            if (File!=FPaths::GetCleanFilename(File) || !FFileHelper::LoadFileToArray(Data,*(AiFolder/File)) || Data.IsEmpty())
            { AiStatus=TEXT("參考照已遺失，請重新加入。"); return; }
            Pictures.Add(FBase64::Encode(Data));
        }
        break;
    }
    FString Report;
    auto Shots=RenderProposal(Plan,Report);
    if (Shots.IsEmpty() || AiSceneStamp()!=Stamp) { AiStatus=TEXT("無法產生預覽，未送出審查。")+Report; return; }
    Pictures.Append(Shots);
    Plan->RemoveField(TEXT("_scene"));
    RequestDesign(Prompt.Right(6000)+TEXT("\nPreview execution report (temporary only): ")+Report,
        Doc::ToString(Plan),Pictures,[this,Stamp](int32 Code,FString Data){AcceptDesign(Stamp,Code,Data,true);},Shots.Num());
}

namespace RoomReview
{
// Explicit opt-in integration check. No HTTP request or credential access.
bool Smoke(AB09Walker& Walker)
{
    int32 M=0;
    bool Found=false;
    for (const auto& Entry:Walker.World->Installed)
    {
        if (AHomeformWorld::IsVariant(Entry)) continue;
        ++M;
        if (Doc::String(Entry.Properties,TEXT("type"))==TEXT("chair") && Entry.Size.X<75 && Entry.Size.Y<75)
        { Found=true; break; }
    }
    if (!Found) return false;
    const auto Plan=Parse(FString::Printf(TEXT(R"json({"_scene":"%s","actions":[
        {"op":"add","target":"N1","source":"M%d","changes":[{"field":"X","value":"-10"},{"field":"Z","value":"0"}]},
        {"op":"add","target":"N2","source":"M%d","changes":[{"field":"X","value":"10"},{"field":"Z","value":"0"}]}
    ],"missing":[],"note":"test"})json"),*Walker.AiSceneStamp(),M,M));
    const FString Solution=Work(Doc::ToString(Layout(*Walker.World,Plan)));
    UE_LOG(LogTemp,Display,TEXT("HOMEFORM_REVIEW layout %s"),*Solution);
    if (Doc::String(Parse(Solution),TEXT("status"))!=TEXT("ok")) return false;
    Adjust(Plan,Solution);
    FString Report;
    const auto Shots=Walker.RenderProposal(Plan,Report);
    UE_LOG(LogTemp,Display,TEXT("HOMEFORM_REVIEW shots %d %s"),Shots.Num(),*Report);
    if (Shots.Num()!=2 || Report.Contains(TEXT("未套用"))) return false;
    auto Job=MakeShared<FJsonObject>();
    Values Images;
    for (const auto& Shot:Shots) Images.Add(MakeShared<FJsonValueString>(Shot));
    Job->SetArrayField(TEXT("images"),Images);
    const auto Result=Parse(Work(Doc::ToString(Job)));
    if (!Result) return false;
    UE_LOG(LogTemp,Display,TEXT("HOMEFORM_REVIEW %s"),*Doc::ToString(Result));
    for (const auto& V:Result->GetArrayField(TEXT("measurements")))
        if (Doc::Number(V->AsObject(),TEXT("contrast"))<3) return false;
    return true;
}
}
