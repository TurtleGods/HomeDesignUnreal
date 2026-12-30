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
#include "HomeDesignItem.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#if WITH_EDITOR
#include "TextureCompiler.h"
#endif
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
// Repair mounting and small boundary errors on the proposal, so the displayed
// measurements, the trial and the user's applied document agree.
auto ModelMap(const AHomeformWorld& W)
{
    TMap<FString,const FHomeformCatalogEntry*> Models;
    for (const auto& E:W.Installed) if (!AHomeformWorld::IsVariant(E))
        Models.Add(FString::Printf(TEXT("M%d"),Models.Num()+1),&E);
    return Models;
}

void Prepare(const AHomeformWorld& W,const Json& Plan)
{
    const auto Models=ModelMap(W);
    const auto Areas=Zones(W);
    for (const auto& V:Plan->GetArrayField(TEXT("actions")))
    {
        const auto A=V->AsObject();
        const auto* E=Models.FindRef(Doc::String(A,TEXT("source")));
        const Values* Raw=nullptr;
        if (!E || Doc::String(A,TEXT("op"))!=TEXT("add") || !A->TryGetArrayField(TEXT("changes"),Raw)) continue;
        Values Changes=*Raw;
        TMap<FString,Json> Fields;
        for (const auto& C:Changes) Fields.Add(Doc::String(C->AsObject(),TEXT("field")),C->AsObject());
        if (Fields.Num()!=Changes.Num() || !Fields.Contains(TEXT("X")) || !Fields.Contains(TEXT("Z"))) continue;
        auto Get=[&](const FString& Key,double Fallback=0.)
        {
            if (!Fields.Contains(Key)) return Fallback;
            double Value=0;
            const auto S=Doc::String(Fields[Key],TEXT("value"));
            return S.IsNumeric() && LexTryParseString(Value,*S) && FMath::IsFinite(Value)?Value:Fallback;
        };
        bool Valid=true;
        for (const TCHAR* K:{TEXT("X"),TEXT("Z"),TEXT("Y"),TEXT("Width"),TEXT("Height"),TEXT("Depth"),TEXT("Rotation")})
            if (Fields.Contains(K) && FMath::Abs(Get(K,1.e10))>1.e6) Valid=false;
        if (!Valid) continue;
        auto Put=[&](const FString& Key,double Value)
        {
            if (!Fields.Contains(Key))
            {
                auto C=MakeShared<FJsonObject>();
                C->SetStringField(TEXT("field"),Key);
                Changes.Add(MakeShared<FJsonValueObject>(C));
                Fields.Add(Key,C);
            }
            Fields[Key]->SetStringField(TEXT("value"),FString::SanitizeFloat(Value));
        };
        const double Ceiling=W.RoomHeight()*100;
        const auto Hanging=Doc::Child(E->Properties,TEXT("hanging"));
        if (Hanging && (Fields.Contains(TEXT("Y")) || Fields.Contains(TEXT("Height"))))
        {
            const double Mount=Get(TEXT("Mount"),Ceiling);
            const double Height=Get(TEXT("Height"),Mount-Get(TEXT("Y"),Mount-E->Size.Z));
            const double Shade=Get(TEXT("ShadeDiameter"),E->Size.X)*Doc::Number(Hanging,TEXT("shade_height_m"))
                / FMath::Max(.01,Doc::Number(Hanging,TEXT("shade_diameter_m"),1));
            if (Height>=Shade+6 && Height<=Mount)
            {
                Changes.RemoveAll([](const auto& C){
                    const FString Key=Doc::String(C->AsObject(),TEXT("field"));
                    return Key==TEXT("Y") || Key==TEXT("Height");
                });
                if (!Fields.Contains(TEXT("Cord")) && !FMath::IsNearlyEqual(Height,double(E->Size.Z),.1)) Put(TEXT("Cord"),Height-Shade);
                Put(TEXT("Mount"),Mount);
            }
        }
        const bool Curtain=E->Id.Contains(TEXT("curtain"));
        const bool Screen=E->Id.Contains(TEXT("wall-tv")) || E->Name.Contains(TEXT("壁掛電視"));
        const bool Rug=Doc::String(E->Properties,TEXT("type"))==TEXT("rug");
        if (Curtain && !Fields.Contains(TEXT("Height")))
        {
            Put(TEXT("Y"),1);
            Put(TEXT("Height"),Ceiling-2);
        }
        if (Screen || Curtain || Rug)
        {
            FVector2D P(Get(TEXT("X")),Get(TEXT("Z")));
            double Angle=Get(TEXT("Rotation"));
            const double Width=Get(TEXT("Width"),E->Size.X),Depth=Get(TEXT("Depth"),E->Size.Y);
            auto Ext=Foot(0,0,Width,Depth,Angle).GetExtent();
            if (Screen)
            {
                // Use the nearest solid wall with enough room for the full screen.
                double Best=35;
                FVector2D Snap=P;
                for (const auto& J:W.Document.Items())
                {
                    const auto Wall=J->AsObject();
                    if (Doc::String(Wall,TEXT("Kind"))!=TEXT("wall")) continue;
                    const auto B=Bounds(Wall);
                    const bool Across=B.GetSize().X>B.GetSize().Y;
                    if (Across!=(Ext.X>Ext.Y)) continue;
                    const int Axis=Across?1:0, Along=1-Axis;
                    if (P[Along]-Ext[Along]<B.Min[Along] || P[Along]+Ext[Along]>B.Max[Along]) continue;
                    const double Facing=Across?FMath::Cos(FMath::DegreesToRadians(Angle)):FMath::Sin(FMath::DegreesToRadians(Angle));
                    if (FMath::Abs(Facing)<.999) continue;
                    const double At=Facing>0?B.Max[Axis]+Ext[Axis]+.5:B.Min[Axis]-Ext[Axis]-.5;
                    const double Distance=FMath::Abs(At-P[Axis]);
                    if (Distance<Best) { Best=Distance; Snap[Axis]=At; }
                }
                P=Snap;
            }
            for (const auto& B:Areas)
            {
                if (!B.IsInsideOrOn(P)) continue;
                if (Rug && (Ext.X>B.GetExtent().X || Ext.Y>B.GetExtent().Y) && Ext.X<=B.GetExtent().Y && Ext.Y<=B.GetExtent().X)
                { Swap(Ext.X,Ext.Y); Put(TEXT("Rotation"),Angle+90); }
                if (Ext.X<=B.GetExtent().X && Ext.Y<=B.GetExtent().Y)
                {
                    const FVector2D Fit(FMath::Clamp(P.X,B.Min.X+Ext.X,B.Max.X-Ext.X),FMath::Clamp(P.Y,B.Min.Y+Ext.Y,B.Max.Y-Ext.Y));
                    if ((Fit-P).Size()<=40) P=Fit;
                }
                break;
            }
            Put(TEXT("X"),P.X); Put(TEXT("Z"),P.Y);
        }
        A->SetArrayField(TEXT("changes"),Changes);
    }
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
    const auto Models=ModelMap(W);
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

void Adjust(const AHomeformWorld& W,const Json& Plan,const FString& Result)
{
    const auto Answer=Parse(Result);
    const FString Status=Doc::String(Answer,TEXT("status"));
    FString Message;
    if (Status==TEXT("ok"))
    {
        const auto& Actions=Plan->GetArrayField(TEXT("actions"));
        const auto& Moves=Answer->GetArrayField(TEXT("moves"));
        const auto Models=ModelMap(W);
        auto Fields=[](const Json& Action) {
            TMap<FString,Json> Map;
            const Values* Changes=nullptr;
            if (Action->TryGetArrayField(TEXT("changes"),Changes))
                for (const auto& C:*Changes) Map.Add(Doc::String(C->AsObject(),TEXT("field")),C->AsObject());
            return Map;
        };
        for (const auto& Move:Moves)
        {
            const auto Row=Move->AsObject();
            const int32 Index=Doc::Number(Row,TEXT("index"),-1);
            if (!Actions.IsValidIndex(Index)) continue;
            const auto Base=Actions[Index]->AsObject();
            const auto* Model=Models.FindRef(Doc::String(Base,TEXT("source")));
            const FString Target=Doc::String(Base,TEXT("target"));
            const auto Parent=Fields(Base);
            if (!Model || Target.IsEmpty()) continue;
            const bool Stand=Doc::String(Model->Properties,TEXT("type"))==TEXT("tvstand") || Model->Name.Contains(TEXT("電視櫃"));
            for (const TCHAR* Key:{TEXT("X"),TEXT("Z")})
            {
                if (!Parent.Contains(Key)) continue;
                const double Old=FCString::Atod(*Doc::String(Parent[Key],TEXT("value")));
                const double Next=Doc::Number(Row,FString(Key).ToLower(),Old);
                if (FMath::IsNearlyEqual(Next,Old)) continue;
                Parent[Key]->SetStringField(TEXT("value"),FString::SanitizeFloat(Next));
                for (const auto& V:Actions)
                {
                    const auto Child=V->AsObject();
                    if (Doc::String(Child,TEXT("op"))!=TEXT("add")) continue;
                    const auto Map=Fields(Child);
                    if (!Map.Contains(Key)) continue;
                    auto Value=[&](const FString& K){return Doc::String(Map.FindRef(K),TEXT("value"));};
                    double At=0;
                    if (!LexTryParseString(At,*Value(Key)) || !FMath::IsFinite(At)) continue;
                    bool Follow=Value(TEXT("Support"))==Target || Value(TEXT("SeatId"))==Target;
                    // Keep a previously centered wall screen aligned along the stand, never into the wall.
                    const auto* E=Models.FindRef(Doc::String(Child,TEXT("source")));
                    if (Stand && E && E->Name.Contains(TEXT("壁掛電視")) && FMath::Abs(At-Old)<1.)
                    {
                        const bool Across=FMath::Abs(FMath::Cos(FMath::DegreesToRadians(FCString::Atod(*Value(TEXT("Rotation"))))))>.999;
                        const FString Other=Across?TEXT("Z"):TEXT("X");
                        if (Other!=Key && Parent.Contains(Other) && Map.Contains(Other) &&
                            FMath::Abs(FCString::Atod(*Value(Other))-FCString::Atod(*Doc::String(Parent[Other],TEXT("value"))))<55.) Follow=true;
                    }
                    if (Follow) Map[Key]->SetStringField(TEXT("value"),FString::SanitizeFloat(At+Next-Old));
                }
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
    Values Materials;
    for (const auto& S:W.Surfaces)
    {
        auto Material=MakeShared<FJsonObject>();
        Material->SetStringField(TEXT("ref"),FString::Printf(TEXT("T%d"),Materials.Num()+1));
        Material->SetStringField(TEXT("name"),S.Name);
        Material->SetStringField(TEXT("label"),S.Name+TEXT(" ")+S.Category+TEXT(" ")+S.Tone+TEXT(" ")+S.Keywords);
        Materials.Add(MakeShared<FJsonValueObject>(Material));
    }
    Job->SetArrayField(TEXT("materials"),Materials);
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
    auto Job=MakeShared<FJsonObject>();
    Job->SetStringField(TEXT("prompt"),Text.Left(2000));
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
    AiStatus=TEXT("正在本機比對設計需求、家具與材質…");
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
            Brief+=FString::Printf(TEXT("\nImage %d is a contact sheet, not a reference or a render. Labels are exact catalogue IDs and dimensions in cm. Use the shortlist and suggestedFinishes as hints only. Choose better alternatives from the full installed catalogue when needed."),Pictures.Num()-Views+1);
        }
        const int32 References=Pictures.Num()-Views;
        Brief+=References?FString::Printf(TEXT("\nThe first %d images are user references."),References):
            FString(TEXT("\nTEXT-ONLY BRIEF: no reference photo was provided or needed. Use the requested style and available furniture and finishes. Do not ask for an image."));
        if (Views) Brief+=FString::Printf(TEXT("\nVISUAL REVIEW: last %d images are trial views of PENDING. Compare with the user's written request and any actual references. Check each requested zone, silhouettes, finish choices, illumination, clearances and failed placements. Fix omissions. Return the COMPLETE corrected list relative to the ORIGINAL design, even if unchanged. Explain corrections and remaining issues."),Views);
        AiStatus=Views?TEXT("AI 正在比對渲染結果與設計需求…"):TEXT("AI 正在規劃配置…");
        AskLocalRoom(FurnishBody(Text,Brief,Previous,InputPictures),[this,Stamp,Done,Missing=Measurements.IsEmpty(),NoBoard=Board.IsEmpty()](int32 Code,FString Data)
        {
            const auto Reply=Parse(Data);
            const auto Plan=Doc::Child(Reply,TEXT("room"));
            if (Code!=200 || Stamp!=AiSceneStamp() || !Plan || !Plan->HasTypedField<EJson::Array>(TEXT("actions")))
            { Done(Code,Data); return; }
            if (Missing) Plan->SetStringField(TEXT("note"),Doc::String(Plan,TEXT("note"))+TEXT("\n未取得 OpenCV 影像分析。"));
            if (NoBoard) Plan->SetStringField(TEXT("note"),Doc::String(Plan,TEXT("note"))+TEXT("\n未取得候選縮圖，本次使用文字目錄。"));
            AiStatus=TEXT("正在檢查家具位置及門前淨空…");
            Prepare(*World,Plan);
            Run(this,Layout(*World,Plan),[this,Stamp,Reply,Plan,Done](FString Result)
            {
                if (Stamp!=AiSceneStamp()) { Done(409,{}); return; }
                Adjust(*World,Plan,Result);
                Plan->SetStringField(TEXT("_scene"),Stamp);
                if (!Plan->GetArrayField(TEXT("actions")).IsEmpty() && !bDragging && !IsPlacing())
                {
                    Doc Backup;
                    Backup.Root=Doc::Clone(World->Document.Root);
                    Swap(Backup,World->Document);
                    const FString Trial=ApplyActions(Plan,true);
                    Swap(Backup,World->Document);
                    const int32 Failed=Trial.Find(TEXT("未套用的項目"));
                    if (Failed!=INDEX_NONE) Plan->SetStringField(TEXT("note"),Doc::String(Plan,TEXT("note"))+TEXT("\n試擺仍有衝突，套用時會略過。\n")+Trial.Mid(Failed));
                }
                Done(200,Doc::ToString(Reply));
            });
        });
    });
}

namespace RoomReview
{
// Use PCG point density bounds to reject camera positions inside solids.
// Prefer opposite corners of the most edited zone, below the ceiling.
TArray<TPair<FVector,FVector>> Cameras(const AHomeformWorld& W,const FHomeformDocument& Original)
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
    TArray<TPair<double,FBox2D>> Ranked;
    for (const auto& Area:Areas)
    {
        if (Area.GetSize().GetMin()<100) continue;
        int32 Hits=0;
        for (const auto& P:Changed) if (Area.IsInsideOrOn(P)) ++Hits;
        Ranked.Emplace(Hits+FMath::Min(.99,Area.GetArea()/1.e6),Area);
    }
    Ranked.Sort([](const auto& A,const auto& B){ return A.Key>B.Key; });
    TArray<TPair<FVector,FVector>> Shots;
    for (const auto& Candidate:Ranked)
    {
        if (Shots.Num()>=4 || (!Shots.IsEmpty() && Candidate.Key<1)) break;
        const auto& Room=Candidate.Value;
        const FVector Look(Room.GetCenter(),FMath::Min(155.,W.RoomHeight()*50));
        TArray<FPCGPoint> Points;
        for (int32 X=-3;X<=3;++X) for (int32 Y=-3;Y<=3;++Y)
        {
            if (FMath::Max(FMath::Abs(X),FMath::Abs(Y))!=3) continue;
            // The editable shell only draws the back and left walls. Avoid looking out of the open sides.
            if (W.HasShell() && (X+Y<2 || X<0 || Y<0)) continue;
            FVector Pos(Room.GetCenter()+Room.GetExtent()*FVector2D(X,Y)*.29,FMath::Min(170.,W.RoomHeight()*100-30));
            FPCGPoint Point(FTransform(Pos),float(FVector::Dist2D(Pos,Look)),Points.Num());
            Point.Steepness=1;
            Point.SetExtents(FVector(12));
            const auto B=Point.GetDensityBounds().GetBox();
            const FBox2D Footprint(FVector2D(B.Min),FVector2D(B.Max));
            if (!Blocks.ContainsByPredicate([&](const FBox2D& Block){return Block.Intersect(Footprint);})) Points.Add(Point);
        }
        if (Points.IsEmpty()) continue;
        Points.Sort([](const FPCGPoint& A,const FPCGPoint& B){return A.Density>B.Density;});
        TArray<FVector> Out{Points[0].Transform.GetLocation()};
        double Far=0;
        FVector Other=Out[0];
        for (const auto& P:Points)
        {
            const double Dist=FVector::Dist2D(Out[0],P.Transform.GetLocation());
            if (Dist>Far) { Far=Dist; Other=P.Transform.GetLocation(); }
        }
        Shots.Emplace(Out[0],Look);
        if (Far>100 && Shots.Num()==1) Shots.Emplace(Other,Look);
    }
    return Shots;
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
        World->SetCeilingsVisible(!bDesign);
        Changed();
        World->ApplyPanorama();
        World->ApplyLights();
        ApplyLighting();
    };
    Report=ApplyActions(Plan).Replace(TEXT("，可一次復原"),TEXT("（僅預覽）"));
    // Even if all placements failed, show the original room together with the failure report.
    World->SetWorkspace(true,WorkspaceGlow(),false,false,bDay);
    const auto Positions=Cameras(*World,Trial);
    if (Positions.IsEmpty()) return Shots;
    World->SetCeilingsVisible(true);
#if WITH_EDITOR
    // Wait only for materials in the preview. Newly loaded pack meshes can
    // otherwise render with the default grid in a same-frame scene capture.
    TSet<UMaterialInterface*> UsedMaterials;
    for (const auto& Item:World->Document.Items())
        if (auto* Actor=World->FindActor(Doc::String(Item->AsObject(),TEXT("Id"))))
            for (auto* PartMesh:TInlineComponentArray<UStaticMeshComponent*>(Actor))
                for (auto* Mat:PartMesh->GetMaterials()) if (Mat) UsedMaterials.Add(Mat);
    TSet<UTexture*> Textures;
    for (auto* Mat:UsedMaterials)
    {
        Mat->EnsureIsComplete();
        TArray<UTexture*> Used;
        Mat->GetUsedTextures(Used);
        for (auto* Texture:Used) if (Texture) Textures.Add(Texture);
    }
    const auto PreviewTextures=Textures.Array();
    FTextureCompilingManager::Get().FinishCompilation(PreviewTextures);
#endif
    auto* Target=NewObject<UTextureRenderTarget2D>(this);
    Target->InitCustomFormat(960,720,PF_B8G8R8A8,false);
    Target->UpdateResourceImmediate(true);
    auto* Capture=NewObject<USceneCaptureComponent2D>(this);
    Capture->bAlwaysPersistRenderingState=true;
    Capture->bCaptureEveryFrame=false;
    Capture->bCaptureOnMovement=false;
    Capture->TextureTarget=Target;
    Capture->CaptureSource=SCS_FinalColorLDR;
    Capture->FOVAngle=99;
    if (auto* Camera=FindComponentByClass<UCameraComponent>()) Capture->PostProcessSettings=Camera->PostProcessSettings;
    auto& PP=Capture->PostProcessSettings;
    PP.bOverride_DynamicGlobalIlluminationMethod=true;
    PP.DynamicGlobalIlluminationMethod=EDynamicGlobalIlluminationMethod::Lumen;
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
    for (const auto& Position:Positions)
    {
        const FVector& Pos=Position.Key;
        const FVector& Look=Position.Value;
        Capture->SetWorldLocationAndRotation(Pos,(Look-Pos).Rotation());
        TArray<FColor> Pixels;
        // A still capture has no eye-adaptation history. Meter a sparse set of pixels
        // and bracket only when the room is clipped or too dark for visual inspection.
        PP.AutoExposureBias=DesignExposureBias();
        Capture->bCameraCutThisFrame=true;
        Capture->CaptureScene();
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
    return AiRoom.Contains(TEXT("\"actions\""));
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
        // Do not attach photos from unrelated, older prompts.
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
    if (Shots.IsEmpty() || AiSceneStamp()!=Stamp)
    {
        AiStatus=TEXT("無法產生預覽，未送出審查。")+Report;
        AiLines.Add(FAiLine{false,AiStatus,{}});
        ++AiRevision; SaveChat(); return;
    }
    AiLines.Add(FAiLine{false,FString::Printf(TEXT("已渲染 %d 個視角，正在審查。試擺結果：%s"),Shots.Num(),*Report),{}});
    ++AiRevision; SaveChat();
    Pictures.Append(Shots);
    Plan->RemoveField(TEXT("_scene"));
    RequestDesign(Prompt.Right(6000)+TEXT("\nPreview execution report (temporary only): ")+Report,
        Doc::ToString(Plan),Pictures,[this,Stamp](int32 Code,FString Data){AcceptDesign(Stamp,Code,Data,true);},Shots.Num());
}

namespace RoomReview
{
bool NordicSmoke(AB09Walker& Walker)
{
    auto& W=*Walker.World;
    auto& D=W.Document;
    const auto Plan=MakeShared<FJsonObject>();
    Values Actions;
    TMap<FString,FString> ModelIds;
    for (const auto& M:W.Installed) if (!AHomeformWorld::IsVariant(M))
        ModelIds.Add(M.Id,FString::Printf(TEXT("M%d"),ModelIds.Num()+1));
    auto Add=[&](const FString& Model,int X,int Z,int Angle=0,int Y=-1,bool Pillow=false)
    {
        auto A=MakeShared<FJsonObject>();
        A->SetStringField(TEXT("op"),TEXT("add"));
        A->SetStringField(TEXT("target"),FString::Printf(TEXT("N%d"),Actions.Num()+1));
        A->SetStringField(TEXT("source"),ModelIds.FindRef(Model));
        Values Changes;
        auto Field=[&](const FString& Key,FString Value){
            auto C=MakeShared<FJsonObject>();
            C->SetStringField(TEXT("field"),Key); C->SetStringField(TEXT("value"),Value);
            Changes.Add(MakeShared<FJsonValueObject>(C));
        };
        Field(TEXT("X"),FString::FromInt(X)); Field(TEXT("Z"),FString::FromInt(Z));
        if (Angle) Field(TEXT("Rotation"),FString::FromInt(Angle));
        if (Y>=0) Field(TEXT("Y"),FString::FromInt(Y));
        if (Pillow) Field(TEXT("Support"),TEXT("N4"));
        A->SetArrayField(TEXT("changes"),Changes);
        Actions.Add(MakeShared<FJsonValueObject>(A));
    };
    Add(TEXT("homeform-b03/b03-rug"),-205,289);
    Add(TEXT("homeform-lounge/warm-wood-tv-console-280"),-205,170);
    Add(TEXT("homeform-appliances/reference-wall-tv-65"),-205,146,0,80);
    Add(TEXT("homeform-b03/sofa-woven"),-205,390,180);
    Add(TEXT("homeform-lounge/reference-coffee-table-oak-110"),-205,293);
    Add(TEXT("homeform-lounge/ivory-wave-curtain-275"),-358,294,90,66);
    Add(TEXT("homeform-lounge/paper-globe-pendant-45"),-205,285,0,245);
    Add(TEXT("homeform-lounge/reference-indoor-tree-150"),-28,245);
    Add(TEXT("homeform-lounge/reference-cushion-olive-45"),-240,390,0,43,true);
    Add(TEXT("homeform-lounge/reference-cushion-ivory-45"),-180,390,0,43,true);
    Plan->SetStringField(TEXT("_scene"),Walker.AiSceneStamp());
    Plan->SetArrayField(TEXT("actions"),Actions);
    Prepare(W,Plan);
    const FString Result=Work(Doc::ToString(Layout(W,Plan)));
    Adjust(W,Plan,Result);
    const int32 Before=D.Items().Num();
    FString Report;
    const auto Shots=Walker.RenderProposal(Plan,Report);
    for (int32 I=0;I<Shots.Num();++I)
    {
        TArray<uint8> Bytes;
        if (FBase64::Decode(Shots[I],Bytes))
            FFileHelper::SaveArrayToFile(Bytes,*(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Tests/nordic-%d.jpg"),I)));
    }
    const FString Applied=Walker.ApplyActions(Plan);
    const int32 Count=D.Items().Num()-Before;
    UE_LOG(LogTemp,Display,TEXT("HOMEFORM_NORDIC count=%d views=%d %s %s"),Count,Shots.Num(),*Result,*Applied);
    bool Good=Count==10 && Shots.Num()>=2;
    if (Good)
    {
        const auto Screen=D.Items()[Before+2]->AsObject(),Curtain=D.Items()[Before+5]->AsObject(),Lamp=D.Items()[Before+6]->AsObject();
        Good=FMath::Abs(Doc::Number(Screen,TEXT("X"))-Doc::Number(D.Items()[Before+1]->AsObject(),TEXT("X")))<.01 &&
            FMath::Abs(Doc::Number(D.Items()[Before+8]->AsObject(),TEXT("X"))-Doc::Number(D.Items()[Before+3]->AsObject(),TEXT("X"))+.35)<.01 &&
            Doc::Number(Screen,TEXT("Z"))>=1.525 && Doc::Number(Curtain,TEXT("Y"))<.02 &&
            Doc::Number(Curtain,TEXT("Height"))>3.2 && FMath::Abs(Doc::Number(Lamp,TEXT("Y"))-2.45)<.01;
    }
    if (Count) { Good=D.Undo() && Good; W.Sync(); }
    return Good && D.Items().Num()==Before;
}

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
    Adjust(*Walker.World,Plan,Solution);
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
