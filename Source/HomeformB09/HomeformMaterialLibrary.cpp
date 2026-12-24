#include "HomeformPanel.h"
#include "HomeformPanelStyle.h"
#include "HomeformWorld.h"
#include "B09GameMode.h"
#include "Engine/Texture2D.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Slate/DeferredCleanupSlateBrush.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

namespace
{
struct FFinishCard
{
    FString Key, Id, Version, Name, Pack, Category, Tone, Search, File;
    explicit FFinishCard(const FHomeformSurface& S)
        : Key(S.Key), Name(S.Name), Pack(S.PackName), Category(S.Category), Tone(S.Tone), File(S.Color)
    {
        FString Folder, Item, Base;
        Key.Split(TEXT("/"), &Folder, &Item);
        if (!Folder.Split(TEXT("@"), &Base, &Version)) Base = Folder;
        Id = Base / Item;
        if (Pack.IsEmpty()) Pack = Base;
        FString Label = Name;
        Label.RemoveFromStart(TEXT("磚石 · "));
        const FString Hints = Label + TEXT(" ") + Item;
        auto Has = [&](const TCHAR* Terms)
        {
            TArray<FString> Words;
            FString(Terms).ParseIntoArrayWS(Words);
            for (const FString& Word : Words) if (Hints.Contains(Word)) return true;
            return false;
        };
        if (Category.IsEmpty())
        {
            if (Has(TEXT("水泥 混凝土 concrete cement"))) Category = TEXT("水泥");
            else if (Has(TEXT("磚 馬賽克 tile mosaic"))) Category = TEXT("磁磚");
            else if (Has(TEXT("木 人字拼 plywood parquet oak walnut"))) Category = TEXT("木材");
            else if (Has(TEXT("石紋 大理石 水磨石 石托盤 marble terrazzo"))) Category = TEXT("石材");
            else if (Has(TEXT("漆 塗 灰泥 粉刷 plaster paint"))) Category = TEXT("塗料");
            else if (Has(TEXT("布 地毯 織 fabric linen rug"))) Category = TEXT("布料");
            else if (Has(TEXT("鋁 金屬 拉絲 steel metal chrome"))) Category = TEXT("金屬");
            else if (Has(TEXT("皮革 leather"))) Category = TEXT("皮革");
            else if (Has(TEXT("玻璃 glass"))) Category = TEXT("玻璃");
            else Category = TEXT("其他");
        }
        if (Tone.IsEmpty())
        {
            if (Has(TEXT("綠 green"))) Tone = TEXT("綠");
            else if (Has(TEXT("藍 blue"))) Tone = TEXT("藍");
            else if (Has(TEXT("米 beige marble_01 interior_tiles"))) Tone = TEXT("米");
            else if (Has(TEXT("黑 black"))) Tone = TEXT("黑");
            else if (Has(TEXT("灰白 白 white"))) Tone = TEXT("白");
            else if (Has(TEXT("灰泥")) && !Has(TEXT("藍"))) Tone = TEXT("白");
            else if (Has(TEXT("灰 水泥 混凝土 gray grey"))) Tone = TEXT("灰");
            else if (Has(TEXT("焦糖 橘"))) Tone = TEXT("橘");
            else if (Has(TEXT("香檳 黃"))) Tone = TEXT("黃");
            else if (Has(TEXT("marble_tiles marble_mosaic_tiles stone_tiles 胡桃 棕 深色 玫瑰木 櫻桃木 walnut"))) Tone = TEXT("棕");
            else if (Category == TEXT("木材")) Tone = TEXT("米");
            else Tone = TEXT("其他");
        }
        Search = Name + TEXT(" ") + Id + TEXT(" ") + Pack + TEXT(" ") + Category + TEXT(" ") + Tone + TEXT("色 ") + S.Keywords;
        if (Has(TEXT("胡桃 walnut"))) Search += TEXT(" walnut 胡桃木 深色");
        if (Has(TEXT("橡木 oak"))) Search += TEXT(" oak 橡木");
        if (Has(TEXT("霧黑 霧灰 matte"))) Search += TEXT(" 霧面");
        if (Category == TEXT("磁磚")) Search += TEXT(" 瓷磚 tile");
        if (Category == TEXT("木材")) Search += TEXT(" 木作 wood");
        if (Has(TEXT("淺")) || Tone == TEXT("米") || Tone == TEXT("白")) Search += TEXT(" 淺色");
    }
    bool Matches(const TArray<FString>& Words) const
    {
        for (const auto& Word : Words) if (!Search.Contains(Word)) return false;
        return true;
    }
};

void GatherFinishes(const TSharedPtr<FJsonObject>& Object, TSet<FString>& Used)
{
    if (!Object) return;
    for (const auto& Field : Object->Values)
    {
        const auto& Value = Field.Value;
        if (!Value) continue;
        if (Field.Key == TEXT("Material") && Value->Type == EJson::String) Used.Add(Value->AsString());
        else if (Value->Type == EJson::Object) GatherFinishes(Value->AsObject(),Used);
        else if (Value->Type == EJson::Array)
            for (const auto& Entry : Value->AsArray())
                if (Entry && Entry->Type == EJson::Object) GatherFinishes(Entry->AsObject(),Used);
    }
}

TSharedRef<SWidget> FinishImage(const FString& File)
{
    if (File.StartsWith(TEXT("/Game/")))
    {
        if (auto* Texture = LoadObject<UTexture2D>(nullptr,*File))
        {
            FSlateBrush Image;
            Image.DrawAs = ESlateBrushDrawType::Image;
            Image.SetResourceObject(Texture);
            Image.SetImageSize(FVector2D(100,100));
            auto Brush = FDeferredCleanupSlateBrush::CreateBrush(Image);
            return SNew(SImage).Image_Lambda([Brush](){ return Brush->GetSlateBrush(); });
        }
    }
    else if (!File.IsEmpty())
    {
        static TMap<FString,TWeakPtr<FSlateDynamicImageBrush>> Cache;
        auto Brush = Cache.FindRef(File).Pin();
        if (!Brush)
        {
            TArray<uint8> Pixels;
            if (FFileHelper::LoadFileToArray(Pixels,*(File + TEXT(".thumb")),FILEREAD_Silent) && Pixels.Num()==64*64*4)
            {
                Brush = FSlateDynamicImageBrush::CreateWithImageData(FName(*File),FVector2D(64,64),Pixels);
                Cache.Add(File,Brush);
            }
        }
        if (Brush) return SNew(SImage).Image_Lambda([Brush](){ return Brush.Get(); });
    }
    return Note(TEXT("無預覽圖"));
}


class SFinishLibrary final : public SCompoundWidget
{
    friend class ::SHomeformPanel;
public:
    SLATE_BEGIN_ARGS(SFinishLibrary) {}
        SLATE_EVENT(FSimpleDelegate, OnClose)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args, AB09Walker* Walker, FString Title, FString Target);
private:
    FSimpleDelegate Close;
    TWeakObjectPtr<AB09Walker> Owner;
    FString Path, Selection, Query;
    FString SettingsDir;
    void ToggleStar(const FString& Id);
    TArray<FFinishCard> Cards;
    TMap<FString,int32> Latest;
    TSet<FString> Used;
    TArray<FString> Stars, Recent;
    FString Filters[4];
    TArray<FString> Choices[4];
    int32 Tab = 0, Count = 0;
    TSharedPtr<SScrollBox> Grid;
    TSharedPtr<SEditableTextBox> SearchBox;
    TSharedRef<SWidget> FilterMenu(int32 Index);
    TSharedRef<SWidget> Card(const FFinishCard& C);
    void Refresh(bool ResetScroll = true);
    void Apply(const FString& Key, const FString& Id);
};

void SFinishLibrary::Apply(const FString& Key, const FString& Id)
{
    auto* W = Owner.Get();
    if (!W || W->SelectedId()!=Selection || !W->bDesign) return;
    W->ChooseSurface(Path,Key);
    if (!Id.IsEmpty() && W->SelectedText(Path + TEXT(".Material")) == Key)
    {
        Recent.Remove(Id);
        Recent.Insert(Id,0);
        if (Recent.Num()>20) Recent.SetNum(20);
        if (!FFileHelper::SaveStringArrayToFile(Recent, *(SettingsDir / TEXT("Recent.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            UE_LOG(LogTemp, Warning, TEXT("Could not save recent materials"));
    }
    Close.ExecuteIfBound();
}

TSharedRef<SWidget> SFinishLibrary::FilterMenu(int32 Index)
{
    auto Menu = SNew(SScrollBox);
    auto Combo = SNew(SComboButton)
        .ButtonContent()[ SNew(STextBlock).Font(PanelFont(10)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
            .Text_Lambda([this,Index](){ return FText::FromString(Filters[Index].IsEmpty()?Choices[Index][0]:Filters[Index]); }) ]
        .MenuContent()[ SNew(SBox).MaxDesiredHeight(245)[ Menu ] ];
    TWeakPtr<SComboButton> Weak = Combo;
    for (const FString& Value : Choices[Index])
        Menu->AddSlot()[ SNew(SButton).Text(FText::FromString(Value)).TextStyle(&FCoreStyle::Get().GetWidgetStyle<FTextBlockStyle>("NormalText"))
            .OnClicked_Lambda([this,Weak,Value,Index](){
                Filters[Index] = Value==Choices[Index][0]?FString():Value;
                if (auto P=Weak.Pin()) P->SetIsOpen(false);
                Refresh();
                return FReply::Handled();
            }) ];
    return Combo;
}

void SFinishLibrary::Construct(const FArguments& Args, AB09Walker* Walker, FString Title, FString Target)
{
    Owner = Walker;
    Close = Args._OnClose;
    Selection = Walker->SelectedId();
    SettingsDir = FPaths::ProjectSavedDir() / (FParse::Param(FCommandLine::Get(),TEXT("HomeformLibrarySmoke"))
        ? TEXT("Tests/MaterialLibrary") : TEXT("MaterialLibrary"));
    IFileManager::Get().MakeDirectory(*SettingsDir,true);
    Path = Target;
    if (FPaths::FileExists(SettingsDir / TEXT("Favorites.txt"))) FFileHelper::LoadFileToStringArray(Stars, *(SettingsDir / TEXT("Favorites.txt")));
    if (FPaths::FileExists(SettingsDir / TEXT("Recent.txt"))) FFileHelper::LoadFileToStringArray(Recent, *(SettingsDir / TEXT("Recent.txt")));
    GatherFinishes(Walker->World->Document.Root,Used);
    Choices[0].Add(TEXT("全部分類"));
    Choices[1].Add(TEXT("材質包"));
    Choices[2].Add(TEXT("色系"));
    Choices[3] = {TEXT("預設排序"), TEXT("名稱升冪"), TEXT("名稱降冪")};
    for (const auto& Surface : Walker->World->Surfaces)
    {
        int32 I = Cards.Emplace(Surface);
        const auto& C = Cards[I];
        auto* Existing = Latest.Find(C.Id);
        if (!Existing || FHomeformPackStore::CompareVersions(C.Version,Cards[*Existing].Version)>0)
            Latest.Add(C.Id,I);
        Choices[0].AddUnique(C.Category);
        Choices[1].AddUnique(C.Pack);
        Choices[2].AddUnique(C.Tone);
    }
    auto Tabs = SNew(SHorizontalBox);
    for (const FString& Label : TArray<FString>{TEXT("全部"),TEXT("收藏"),TEXT("最近使用"),TEXT("專案使用中")})
    {
        int32 I = Tabs->NumSlots();
        Tabs->AddSlot().FillWidth(1).Padding(1)
        [ SNew(SButton).HAlign(HAlign_Center).IsFocusable(false)
            .ButtonColorAndOpacity_Lambda([this,I](){ return Tab==I ? PanelAccent : FLinearColor(.38f,.44f,.49f); })
            .OnClicked_Lambda([this,I](){ Tab=I; Refresh(); return FReply::Handled(); })
            [ SNew(STextBlock).Font(PanelFont(10)).Text(FText::FromString(Label)) ] ];
    }
    auto Bar = SNew(SHorizontalBox);
    for (int32 I=0; I<4; ++I)
        Bar->AddSlot().FillWidth(I==1?1.35f:I==2?.75f:1.f).Padding(1)[ FilterMenu(I) ];
    ChildSlot
    [ SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()
        [ SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[ Caption(TEXT("材質庫  /  ")+Title) ]
            + SHorizontalBox::Slot().AutoWidth()[ SNew(SButton).Text(FText::FromString(TEXT("關閉")))
                .OnClicked_Lambda([this](){ Close.ExecuteIfBound(); return FReply::Handled(); }) ] ]
        + SVerticalBox::Slot().AutoHeight().Padding(0,5)[ Note(TEXT("目前使用  ·  ")+Walker->SurfaceLabel(Path)) ]
        + SVerticalBox::Slot().AutoHeight().Padding(0,2)
        [ SAssignNew(SearchBox,SEditableTextBox).Font(PanelFont()).HintText(FText::FromString(TEXT("搜尋名稱、色系、關鍵字，例如「淺色 木」")))
            .OnTextChanged_Lambda([this](const FText& Text){ Query=Text.ToString(); Refresh(); }) ]
        + SVerticalBox::Slot().AutoHeight().Padding(0,4)[ Tabs ]
        + SVerticalBox::Slot().AutoHeight()[ Bar ]
        + SVerticalBox::Slot().AutoHeight().Padding(0,6)
        [ SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
            [ SNew(STextBlock).Font(PanelFont(10)).ColorAndOpacity(PanelMuted)
                .Text_Lambda([this](){ return FText::FromString(FString::Printf(TEXT("共 %d 項"),Count)); }) ]
            + SHorizontalBox::Slot().AutoWidth()
            [ SNew(SButton).Text(FText::FromString(TEXT("清除篩選"))).OnClicked_Lambda([this](){
                for (auto& Filter : Filters) Filter.Reset();
                SearchBox->SetText(FText::GetEmpty()); Refresh(); return FReply::Handled();
            }) ] ]
        + SVerticalBox::Slot().FillHeight(1)[ SAssignNew(Grid,SScrollBox) ]
        + SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)
        [ SNew(SButton).HAlign(HAlign_Center).Text(FText::FromString(Path.StartsWith(TEXT("PartFinishes."))?TEXT("還原原始材質"):TEXT("純色")))
            .OnClicked_Lambda([this](){ Apply(FString(),FString()); return FReply::Handled(); }) ]
    ];
    Refresh();
}

TSharedRef<SWidget> SFinishLibrary::Card(const FFinishCard& C)
{
    const FString Id = C.Id, Key = C.Key;
    const bool Favorite = Stars.Contains(Id);
    const bool Current = Owner->SelectedText(Path+TEXT(".Material"))==Key;
    FString Display = C.Name;
    for (const TCHAR* Prefix : {TEXT("磚石 · "), TEXT("木作 · "), TEXT("B03 · "), TEXT("暖居 · "), TEXT("牆面 · ")})
        Display.RemoveFromStart(Prefix);
    const FString Tip = C.Name+TEXT("\n")+C.Pack+TEXT("  ")+C.Version+TEXT("  ·  ")+C.Category+TEXT("  ·  ")+C.Tone;
    return SNew(SOverlay)
        + SOverlay::Slot()
        [ SNew(SButton).IsFocusable(false).ContentPadding(4).ToolTipText(FText::FromString(Tip))
            .ButtonColorAndOpacity(Current?PanelAccent:FLinearColor(.28f,.33f,.38f))
            .OnClicked_Lambda([this,Key,Id](){ Apply(Key,Id); return FReply::Handled(); })
            [ SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                [ SNew(SBox).WidthOverride(84).HeightOverride(84)[ FinishImage(C.File) ] ]
                + SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)
                [ SNew(STextBlock).Font(PanelFont(10)).Text(FText::FromString(Display)).OverflowPolicy(ETextOverflowPolicy::Ellipsis) ]
                + SVerticalBox::Slot().AutoHeight()
                [ SNew(STextBlock).Font(PanelFont(9)).Text(FText::FromString(Tab==3?C.Version:C.Category+TEXT(" · ")+C.Tone))
                    .OverflowPolicy(ETextOverflowPolicy::Ellipsis) ] ] ]
        + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(4)
        [ SNew(SButton).IsFocusable(false).ContentPadding(FMargin(2,1))
            .ToolTipText(FText::FromString(Favorite?TEXT("取消收藏"):TEXT("加入收藏")))
            .OnClicked_Lambda([this,Id](){
                ToggleStar(Id); return FReply::Handled();
            })
            [ SNew(STextBlock).Font(PanelFont(13)).Text(FText::FromString(Favorite?TEXT("★"):TEXT("☆")))
                .ColorAndOpacity(Favorite?FLinearColor(1,.7f,.14f):PanelInk) ] ];
}

void SFinishLibrary::ToggleStar(const FString& Id)
{
    if (!Stars.Remove(Id)) Stars.Add(Id);
    if (!FFileHelper::SaveStringArrayToFile(Stars, *(SettingsDir / TEXT("Favorites.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        UE_LOG(LogTemp, Warning, TEXT("Could not save favorite materials"));
    Refresh(false);
}

void SFinishLibrary::Refresh(bool ResetScroll)
{
    if (!Grid || !Owner.IsValid()) return;
    TArray<FString> Words;
    Query.ParseIntoArrayWS(Words);
    TArray<int32> Results;
    for (int32 I=0; I<Cards.Num(); ++I)
    {
        const auto& C = Cards[I];
        if (Tab==3 ? !Used.Contains(C.Key) : Latest.FindRef(C.Id)!=I) continue;
        if (Tab==1 && !Stars.Contains(C.Id)) continue;
        if (Tab==2 && !Recent.Contains(C.Id)) continue;
        if ((!Filters[0].IsEmpty() && Filters[0]!=C.Category) || (!Filters[1].IsEmpty() && Filters[1]!=C.Pack)
            || (!Filters[2].IsEmpty() && Filters[2]!=C.Tone) || !C.Matches(Words)) continue;
        Results.Add(I);
    }
    if (!Filters[3].IsEmpty())
        Results.StableSort([this](int32 A,int32 B){ return Filters[3]==Choices[3][1]?Cards[A].Name<Cards[B].Name:Cards[B].Name<Cards[A].Name; });
    else if (Tab==2)
        Results.StableSort([this](int32 A,int32 B){ return Recent.Find(Cards[A].Id)<Recent.Find(Cards[B].Id); });
    Count = Results.Num();
    Grid->ClearChildren();
    if (!Count) Grid->AddSlot().Padding(6,18)[ Note(TEXT("沒有符合的材質。請切換到「全部」或清除篩選。")) ];
    for (int32 I=0; I<Count; I+=3)
    {
        auto Row = SNew(SHorizontalBox);
        for (int32 J=I; J<I+3; ++J)
            Row->AddSlot().FillWidth(1).Padding(2)[ J<Count ? Card(Cards[Results[J]]) : SNullWidget::NullWidget ];
        Grid->AddSlot()[ Row ];
    }
    if (ResetScroll) Grid->ScrollToStart();
}
}

void SHomeformPanel::OpenMaterials(const FString& Title,const FString& Path)
{
    auto* W = Owner.Get();
    if (!W || !W->World || !MaterialHost) return;
    // Both open beside the inspector, so only one shows at a time.
    W->bAiMenu = false;
    MaterialSelection = W->SelectedId();
    MaterialTarget = Path;
    MaterialRevision = W->World->CatalogRevision;
    MaterialProject = W->World->Document.Root;
    MaterialHost->SetContent(SNew(SFinishLibrary,W,Title,Path).OnClose(this,&SHomeformPanel::CloseMaterials));
}
void SHomeformPanel::CloseMaterials()
{
    MaterialTarget.Reset();
    MaterialHost->SetContent(SNullWidget::NullWidget);
}

bool SHomeformPanel::TestMaterialLibrary(int32 Step)
{
    if (Step==0 || Step==5) OpenMaterials(TEXT("牆面材質"),TEXT("Room.WallSurface"));
    if (!MaterialHost || MaterialTarget.IsEmpty()) return false;
    auto Library = StaticCastSharedRef<SFinishLibrary>(MaterialHost->GetChildren()->GetChildAt(0));
    if (Step==0) return Library->Count == Library->Latest.Num() && Library->Count < Library->Cards.Num();
    if (Step==1)
    {
        Library->SearchBox->SetText(FText::FromString(TEXT("WALNUT C-0")));
        Library->Filters[0]=TEXT("木材");
        Library->Filters[2]=TEXT("棕");
        Library->Refresh();
        const int32* Index = Library->Latest.Find(TEXT("homeform-wood/walnut-c0"));
        return Library->Count==1 && Index && Library->Cards[*Index].Version==TEXT("1.1.1");
    }

    const FString Id = TEXT("homeform-wood/walnut-c0");
    if (Step==2)
    {
        if (!Library->Stars.Contains(Id)) Library->ToggleStar(Id);
        Library->Tab=1;
        Library->Refresh();
        return Library->Count==1;
    }
    if (Step==3)
    {
        Library->Tab=3;
        Library->Refresh();
        return Library->Count==1 && Library->Used.Contains(TEXT("homeform-wood@1.0.0/walnut-c0"));
    }
    const FString NewKey = TEXT("homeform-wood@1.1.1/walnut-c0");
    if (Step==4)
    {
        Library->Apply(NewKey,Id);
        return MaterialTarget.IsEmpty() && Owner->SelectedText(TEXT("Room.WallSurface.Material"))==NewKey;
    }
    Library->Tab=2;
    Library->Refresh();
    return Library->Stars.Contains(Id) && Library->Recent.Find(Id)==0 && Library->Count==1 && Library->Used.Contains(NewKey);
}
