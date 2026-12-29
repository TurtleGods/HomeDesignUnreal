#include "HomeformPanel.h"
#include "B09GameMode.h"
#include "HomeformPanelStyle.h"
#include "HomeformWorld.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

// The half of the assistant's window that builds furniture: a form, the progress, and the finished piece.
namespace
{
const FLinearColor MakeLavender(.70f,.60f,1.f);
const FLinearColor MakeAlarm(1.f,.62f,.5f);
TSharedRef<SWidget> MakeWords(const FString& Text, const FLinearColor& Color = PanelInk, int32 Size = 11)
{ return SNew(STextBlock).Font(PanelFont(Size)).ColorAndOpacity(Color).AutoWrapText(true).Text(FText::FromString(Text)); }
}

TSharedPtr<FSlateDynamicImageBrush> SHomeformPanel::MakePicture(const FString& Path)
{
    auto& Brush = MakeBrushes.FindOrAdd(Path);
    if (Brush) return Brush;
    TArray<uint8> Data, Raw;
    auto& Images = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
    if (!FFileHelper::LoadFileToArray(Data, *Path, FILEREAD_Silent)) return nullptr;
    const auto Image = Images.CreateImageWrapper(Images.DetectImageFormat(Data.GetData(), Data.Num()));
    if (Image && Image->SetCompressed(Data.GetData(), Data.Num()) && Image->GetWidth() <= 2048 && Image->GetHeight() <= 2048 && Image->GetRaw(ERGBFormat::BGRA, 8, Raw))
        Brush = FSlateDynamicImageBrush::CreateWithImageData(FName(*Path), FVector2D(Image->GetWidth(), Image->GetHeight()), Raw);
    return Brush;
}

// A picture that opens large when it is pressed.
TSharedRef<SWidget> SHomeformPanel::MakeThumb(const FString& Path, float Width, float Height)
{
    const auto Brush = MakePicture(Path);
    if (!Brush) return SNew(SBox).WidthOverride(Width).HeightOverride(Height)[Note(TEXT("圖片遺失"))];
    return SNew(SBox).WidthOverride(Width).HeightOverride(Height)
    [
        SNew(SButton).ContentPadding(2).ToolTipText(FText::FromString(TEXT("放大圖片")))
        .OnClicked_Lambda([this, Path, Brush]() {
            AiZoomed = Path;
            AiZoom->SetContent(SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(Brush.Get())]);
            return FReply::Handled();
        })
        [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(Brush.Get())]]
    ];
}

TSharedRef<SWidget> SHomeformPanel::MakeChips(const TArray<TPair<FString, FString>>& Options, TFunction<bool(const FString&)> On, TFunction<void(FHomeformMaker&, const FString&)> Press)
{
    auto Wrap = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
    // A choice shows in the chips as they are drawn: nothing is built again, so nothing flickers.
    for (const auto& Option : Options)
    {
        const auto IsOn = [this, On, Key = Option.Key]() { return Owner.IsValid() && On(Key); };
        Wrap->AddSlot()
        [
            SNew(SButton).IsFocusable(false).ContentPadding(FMargin(9, 3)).ButtonStyle(&PanelChip())
            .ButtonColorAndOpacity_Lambda([IsOn]() { return IsOn() ? MakeLavender : PanelChipOff; })
            .OnClicked_Lambda([this, Press, Key = Option.Key]() { if (Owner.IsValid()) Press(Owner->Maker, Key); return FReply::Handled(); })
            [SNew(STextBlock).Font(PanelFont(11)).ColorAndOpacity_Lambda([IsOn]() { return FSlateColor(IsOn() ? FLinearColor::Black : PanelInk); }).Text(FText::FromString(Option.Value))]
        ];
    }
    return Wrap;
}

TSharedRef<SWidget> SHomeformPanel::MakeSizes(const TArray<FMakeField>& Fields)
{
    // Every field the form can have is here; which show, and under what name, follows the shape and the functions.
    auto Row = SNew(SHorizontalBox);
    for (const FMakeField& Field : Fields)
    {
        const auto Now = [this, Id = Field.Id]() -> TOptional<FMakeField>
        {
            if (!Owner.IsValid()) return {};
            for (const auto& List : {Owner->Maker.Fields(), Owner->Maker.FunctionFields()})
                if (const auto* Found = List.FindByPredicate([&](const FMakeField& Other) { return Other.Id == Id; })) return *Found;
            return {};
        };
        Row->AddSlot().FillWidth(1).Padding(0, 0, 6, 0)
        [
            SNew(SVerticalBox).Visibility_Lambda([Now]() { return Now() ? EVisibility::Visible : EVisibility::Collapsed; })
            + SVerticalBox::Slot().AutoHeight()
            [SNew(STextBlock).Font(PanelFont(10)).ColorAndOpacity(PanelMuted).Text_Lambda([Now]() { const auto Field = Now(); return FText::FromString(Field ? Field->Label : FString()); })]
            + SVerticalBox::Slot().AutoHeight()
            [
                SNew(SEditableTextBox).Font(PanelFont(12)).Text(FText::FromString(Owner->Maker.Sizes.FindRef(Field.Id)))
                .HintText(FText::FromString(Field.bOptional ? TEXT("選填") : TEXT("公分")))
                .OnTextChanged_Lambda([this, Id = Field.Id](const FText& Text) { if (Owner.IsValid()) { Owner->Maker.Sizes.Add(Id, Text.ToString()); Owner->Maker.Touch(); } })
            ]
        ];
    }
    return Row;
}

void SHomeformPanel::RefreshMake(AB09Walker& W)
{
    auto& M = W.Maker;
    MakeSeen = M.Revision;
    MakeList->ClearChildren();
    if (MakeShown != M.Id)
    {
        MakeShown = M.Id;
        AiZoomed.Reset(); AiZoom->SetContent(SNullWidget::NullWidget);
        MakeBrushes.Reset(); MakeFeedback.Reset(); bMakeDelete = false;
        MakeScroll->ScrollToStart();
    }
    if (!M.IsOpen()) return;
    if (bMakePast) { BuildMakePast(M); return; }
    if (M.Busy()) BuildMakeProgress(M);
    else if (M.Run.bOk && M.Built && !M.bEditing) BuildMakeResult(M);
    else BuildMakeForm(M);
}

void SHomeformPanel::BuildMakePast(FHomeformMaker& M)
{
    auto Add = [this](float Top, TSharedRef<SWidget> Widget) { MakeList->AddSlot().AutoHeight().Padding(0, Top, 6, 0)[Widget]; };
    Add(4, Caption(TEXT("我建立過的家具")));
    if (M.Past.IsEmpty()) Add(8, Note(TEXT("還沒有紀錄。")));
    for (const auto& Old : M.Past)
        Add(5, Button(Old.Name + (Old.bBuilt ? TEXT("") : TEXT("（未完成）")), [this, Id = Old.Id](AB09Walker& Target) { bMakePast = false; Target.Maker.Load(Id); ++Target.Maker.Revision; }));
}

void SHomeformPanel::BuildMakeQuality(FHomeformMaker& M)
{
    auto Add = [this](float Top, TSharedRef<SWidget> Widget) { MakeList->AddSlot().AutoHeight().Padding(0, Top, 6, 0)[Widget]; };
    Add(12, Caption(TEXT("品質檢查")));
    auto Row = SNew(SHorizontalBox);
    const TCHAR* Modes[] = { TEXT("快速"), TEXT("標準"), TEXT("精緻") };
    for (int32 Index = 0; Index < 3; ++Index)
    {
        const FString Label = FString(M.Quality == Index ? TEXT("✓ ") : TEXT("")) + Modes[Index];
        Row->AddSlot().FillWidth(1).Padding(0, 0, 4, 0)
        [Button(Label, [Index](AB09Walker& T)
        {
            T.Maker.Quality = Index;
            T.Maker.Touch();
            ++T.Maker.Revision;
        })];
    }
    Add(5, Row);
    Add(4, Note(M.Quality == 0 ? TEXT("本機檢查與建模自檢，不另做 AI 審查。") :
        M.Quality == 1 ? TEXT("額外比對照片一次，完成後可依建議繼續修改。") :
        TEXT("最多比對照片三次，依建議自動修正，保留較佳版本。")));
#if !UE_BUILD_SHIPPING
    // Illustrative Luna usage, 12k input + 1.5k output per modelling step,
    // 20k input + 1k output per review. Actual usage comes from the run ledger.
    const int32 Reviews = M.Quality == 2 ? 3 : M.Quality;
    const double Estimate = (12 + FMath::Max(0, Reviews - 1) * 3) * .00195 + Reviews * .0025;
    Add(3, Note(FString::Printf(TEXT("開發版預估 US$%.3f（以 12 步起算），每次上限 US$%.2f，含審查與修正。"), Estimate, FHomeformMaker::Limit)));
#endif
}

void SHomeformPanel::BuildMakeForm(FHomeformMaker& M)
{
    auto Add = [this](float Top, TSharedRef<SWidget> Widget) { MakeList->AddSlot().AutoHeight().Padding(0, Top, 6, 0)[Widget]; };
    // What went wrong last time stays above the form, which still holds everything that was filled in.
    if (M.Run.bDone && !M.Run.bOk && !M.Run.Text.IsEmpty())
    {
        Add(4, MakeWords(M.Run.Text, MakeAlarm));
        if (M.Built) Add(6, Button(TEXT("回到上一個完成的版本"), [](AB09Walker& T) { const FString Id = T.Maker.Id; T.Maker.Load(Id); }));
    }
    Add(6, Caption(TEXT("1. 照片")));
    Add(2, Note(TEXT("最多 4 張。正面、側面和細節各一張最準；可以直接 Ctrl+V 貼上複製的圖片，或把檔案拖進來。")));
    if (!M.Photos.IsEmpty())
    {
        auto Row = SNew(SHorizontalBox);
        for (const FString& File : M.Photos)
            Row->AddSlot().AutoWidth().Padding(0, 4, 6, 0)
            [
                SNew(SOverlay)
                + SOverlay::Slot()[MakeThumb(M.Folder() / File, 84, 84)]
                + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top)[Button(TEXT("×"), [File](AB09Walker& T) { T.RemoveMakePhoto(File); })]
            ];
        Add(0, Row);
    }
    if (M.Photos.Num() < 4) Add(4, Button(TEXT("＋ 加入照片"), [](AB09Walker& T) { T.PickImages(); }));

    Add(14, Caption(TEXT("2. 名稱")));
    Add(4, SNew(SEditableTextBox).Font(PanelFont(12)).Text(FText::FromString(M.Name)).HintText(FText::FromString(TEXT("例如 白色圓桌")))
        .OnTextChanged_Lambda([this](const FText& Text) { if (Owner.IsValid()) { Owner->Maker.Name = Text.ToString(); Owner->Maker.Touch(); } }));

    Add(14, Caption(TEXT("3. 尺寸（公分）")));
    Add(2, Note(TEXT("填整體最外圍的大小。形狀由 AI 從照片判斷；深度量不到可以留空。")));
    Add(4, MakeSizes({{TEXT("w")}, {TEXT("d"), {}, true}, {TEXT("h")}}));

    Add(14, Caption(TEXT("4. 需要的功能")));
    Add(2, Note(TEXT("可以複選；都不選就是純擺設。")));
    Add(4, MakeChips(FHomeformMaker::AllFunctions(), [this](const FString& Key) { return Owner->Maker.Functions.Contains(Key); }, [](FHomeformMaker& T, const FString& Key) { T.Toggle(Key); }));
    Add(0, SNew(SBox).Padding(FMargin(0, 8, 0, 0)).Visibility_Lambda([this]() { return Owner.IsValid() && !Owner->Maker.FunctionFields().IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
        [MakeSizes({{TEXT("seatHeight"), {}, true}, {TEXT("seatDepth"), {}, true}, {TEXT("seatWidth"), {}, true}, {TEXT("railHeight"), {}, true}})]);

    Add(14, Caption(TEXT("5. 補充說明（選填）")));
    Add(4, SNew(SBox).MinDesiredHeight(60).MaxDesiredHeight(120)
    [
        SNew(SMultiLineEditableTextBox).Font(PanelFont(11)).AutoWrapText(true).Text(FText::FromString(M.Details))
        .HintText(FText::FromString(TEXT("照片看不出來的地方，例如材質、背面、門怎麼開")))
        .OnTextChanged_Lambda([this](const FText& Text) { if (Owner.IsValid()) { Owner->Maker.Details = Text.ToString(); Owner->Maker.Touch(); } })
    ]);

    BuildMakeQuality(M);
    // Follows what is typed without the form being drawn again.
    MakeList->AddSlot().AutoHeight().Padding(0, 14, 6, 0)
    [SNew(STextBlock).Font(PanelFont(10)).ColorAndOpacity(PanelAccent).AutoWrapText(true)
        .Text_Lambda([this]() { return Owner.IsValid() ? FText::FromString(Owner->Maker.Missing()) : FText::GetEmpty(); })];
    Add(6, SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(14, 7)).ButtonStyle(&PanelChip()).ButtonColorAndOpacity(MakeLavender)
        .IsEnabled_Lambda([this]() { return Owner.IsValid() && !Owner->Maker.Busy() && Owner->Maker.Missing().IsEmpty(); })
        .OnClicked_Lambda([this]() { if (Owner.IsValid()) Owner->MakeFurniture({}); return FReply::Handled(); })
        [SNew(STextBlock).Font(PanelFont(12)).ColorAndOpacity(FLinearColor::Black).Text(FText::FromString(M.Built ? TEXT("用這些資料重新建立") : TEXT("開始建立")))]);
    if (M.bEditing) Add(5, Button(TEXT("返回成品"), [](AB09Walker& T) { T.Maker.bEditing = false; ++T.Maker.Revision; }));
    Add(8, Note(TEXT("照片和說明會傳給 OpenAI，模型在這台電腦上計算。通常約 1 到 3 分鐘。")));
#if !UE_BUILD_SHIPPING // What a run costs us is not the customer's price, so only development builds show it.
    Add(2, Note(FString::Printf(TEXT("開發版：這台電腦累計 US$%.3f"), M.Total)));
#endif
    Add(10, SNew(SBox));
}

void SHomeformPanel::BuildMakeProgress(FHomeformMaker& M)
{
    auto Add = [this](float Top, TSharedRef<SWidget> Widget) { MakeList->AddSlot().AutoHeight().Padding(0, Top, 6, 0)[Widget]; };
    Add(8, MakeWords(M.Run.Feedback.IsEmpty() ? TEXT("正在建立「") + M.Name + TEXT("」") : TEXT("正在修改「") + M.Name + TEXT("」"), PanelInk, 15));
    MakeList->AddSlot().AutoHeight().Padding(0, 10, 6, 0)
    [SNew(STextBlock).Font(PanelFont(12)).ColorAndOpacity(MakeLavender).AutoWrapText(true)
        .Text_Lambda([this]() { return Owner.IsValid() ? FText::FromString(Owner->Maker.Run.Text + TEXT("…")) : FText::GetEmpty(); })];
    MakeList->AddSlot().AutoHeight().Padding(0, 8, 6, 0)
    [SNew(SBox).HeightOverride(6)[SNew(SProgressBar).FillColorAndOpacity(MakeLavender)
        // The number of steps is not known beforehand, so this only shows that it moves on.
        .Percent_Lambda([this]() -> TOptional<float> { return Owner.IsValid() ? 1.f - FMath::Exp(-Owner->Maker.Run.Step / 8.f) : 0.f; })]];
    MakeList->AddSlot().AutoHeight().Padding(0, 6, 6, 0)
    [SNew(STextBlock).Font(PanelFont(10)).ColorAndOpacity(PanelMuted)
        .Text_Lambda([this]() {
            if (!Owner.IsValid()) return FText::GetEmpty();
            const auto& Now = Owner->Maker.Run;
            const int32 Seconds = Now.Seconds;
#if UE_BUILD_SHIPPING
            return FText::FromString(FString::Printf(TEXT("第 %d 步 · %d:%02d"), Now.Step, Seconds / 60, Seconds % 60));
#else
            return FText::FromString(FString::Printf(TEXT("第 %d 步 · %d:%02d · 已花 US$%.3f"), Now.Step, Seconds / 60, Seconds % 60, Now.Cost));
#endif
        })];
    if (!M.Run.Preview.IsEmpty())
    {
        Add(12, Note(TEXT("目前的模型（還會繼續修正）")));
        Add(4, MakeThumb(M.RunFolder(M.Run.Number) / M.Run.Preview, 380, 300));
    }
    Add(12, Note(TEXT("可以收起這個視窗繼續佈置，完成時右下角的圓球會亮點。")));
    Add(8, Button(TEXT("取消建立"), [](AB09Walker& T) { T.Maker.Cancel(); }));
}

void SHomeformPanel::BuildMakeResult(FHomeformMaker& M)
{
    auto Add = [this](float Top, TSharedRef<SWidget> Widget) { MakeList->AddSlot().AutoHeight().Padding(0, Top, 6, 0)[Widget]; };
    const FString Dir = M.RunFolder(M.Built);
    Add(6, MakeWords(M.Name, PanelInk, 15));
    auto Pair = SNew(SHorizontalBox);
    auto Side = [&](const FString& Label, const FString& Path)
    {
        Pair->AddSlot().AutoWidth().Padding(0, 0, 8, 0)
        [SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Note(Label)] + SVerticalBox::Slot().AutoHeight().Padding(0, 3)[MakeThumb(Path, 184, 184)]];
    };
    if (!M.Photos.IsEmpty()) Side(TEXT("你的照片"), M.Folder() / M.Photos[0]);
    if (!M.Run.Views.IsEmpty()) Side(TEXT("建立的模型"), Dir / M.Run.Views[0]);
    Add(8, Pair);
    if (M.Run.Views.Num() > 1)
    {
        auto Row = SNew(SHorizontalBox);
        for (int32 Index = 1; Index < M.Run.Views.Num(); ++Index) Row->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[MakeThumb(Dir / M.Run.Views[Index], 120, 120)];
        Add(4, Note(TEXT("打開時")));
        Add(3, Row);
    }
    if (!M.Run.QualityReport.IsEmpty()) Add(8, MakeWords(M.Run.QualityReport, PanelInk, 11));
    if (!M.Run.Warning.IsEmpty()) Add(8, MakeWords(M.Run.Warning, MakeAlarm, 10));
    if (!M.Run.Summary.IsEmpty()) Add(8, MakeWords(M.Run.Summary, PanelInk, 11));
    Add(4, Note(FString::Printf(TEXT("第 %d 版 · 已加入目錄的「我的家具」"), M.Built)));
#if !UE_BUILD_SHIPPING
    Add(2, Note(FString::Printf(TEXT("開發版：這次花 US$%.3f"), M.Run.Cost)));
#endif
    Add(10, SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(14, 7)).ButtonStyle(&PanelChip()).ButtonColorAndOpacity(MakeLavender)
        .OnClicked_Lambda([this]() { if (Owner.IsValid()) Owner->PlaceMade(); return FReply::Handled(); })
        [SNew(STextBlock).Font(PanelFont(12)).ColorAndOpacity(FLinearColor::Black).Text(FText::FromString(TEXT("放進房間")))]);

    BuildMakeQuality(M);
    if (!M.Run.Suggestion.IsEmpty())
    {
        Add(6, Button(TEXT("將審查建議填入修改內容"), [this](AB09Walker& T)
        {
            if (!MakeFeedback.Contains(T.Maker.Run.Suggestion))
            {
                if (!MakeFeedback.IsEmpty()) MakeFeedback += TEXT("\n");
                MakeFeedback += T.Maker.Run.Suggestion;
                ++T.Maker.Revision;
            }
        }));
    }
    Add(16, Caption(TEXT("想修改哪裡？")));
    Add(4, SNew(SBox).MinDesiredHeight(60).MaxDesiredHeight(120)
    [
        SNew(SMultiLineEditableTextBox).Font(PanelFont(11)).AutoWrapText(true).Text(FText::FromString(MakeFeedback))
        .HintText(FText::FromString(TEXT("例如 桌腳再粗一點、布料顏色深一點")))
        .OnTextChanged_Lambda([this](const FText& Text) { MakeFeedback = Text.ToString(); })
    ]);
    Add(6, SNew(SBox).IsEnabled_Lambda([this]() { return !MakeFeedback.TrimStartAndEnd().IsEmpty() && Owner.IsValid() && Owner->Maker.Missing().IsEmpty(); })
        [Button(TEXT("送出修改"), [this](AB09Walker& T) { if (T.MakeFurniture(MakeFeedback)) MakeFeedback.Reset(); })]);
    Add(3, Note(TEXT("房間裡已放的這件家具會一起更新。")));
    Add(14, SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 5, 0)[Button(TEXT("更改尺寸或功能"), [](AB09Walker& T) { T.Maker.bEditing = true; ++T.Maker.Revision; })]
        + SHorizontalBox::Slot().FillWidth(1)[Button([this](AB09Walker&) { return FString(bMakeDelete ? TEXT("確定刪除") : TEXT("刪除這件家具")); },
            [this](AB09Walker& T) { if (bMakeDelete) T.DeleteMade(); else T.MakeStatus = TEXT("會刪除模型、照片和紀錄，無法復原。再按一次確定。"); bMakeDelete = !bMakeDelete; })]);
    Add(10, SNew(SBox));
}

TSharedRef<SWidget> SHomeformPanel::MakePanel()
{
    return SNew(SVerticalBox)
        .Visibility_Lambda([this]() { return Owner.IsValid() && Owner->bAiMake ? EVisibility::Visible : EVisibility::Collapsed; })
        + SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 6)
        [
            SNew(SHorizontalBox).IsEnabled_Lambda([this]() { return Owner.IsValid() && !Owner->Maker.Busy(); })
            + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 5, 0)[Button(TEXT("＋ 新家具"), [this](AB09Walker& W) { bMakePast = false; W.Maker.New(); })]
            + SHorizontalBox::Slot().FillWidth(1)[Button([this](AB09Walker& W) { return bMakePast ? FString(TEXT("返回")) : FString::Printf(TEXT("我建立過的（%d）"), W.Maker.Past.Num()); },
                [this](AB09Walker& W) { bMakePast = !bMakePast; ++W.Maker.Revision; })]
        ]
        + SVerticalBox::Slot().AutoHeight()
        [SNew(STextBlock).Font(PanelFont(10)).ColorAndOpacity(PanelAccent).AutoWrapText(true)
            .Visibility_Lambda([this]() { return Owner.IsValid() && !Owner->MakeStatus.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
            .Text_Lambda([this]() { return Owner.IsValid() ? FText::FromString(Owner->MakeStatus) : FText::GetEmpty(); })]
        + SVerticalBox::Slot().FillHeight(1)
        [SAssignNew(MakeScroll, SScrollBox) + SScrollBox::Slot()[SAssignNew(MakeList, SVerticalBox)]];
}
