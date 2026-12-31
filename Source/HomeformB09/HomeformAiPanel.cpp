#include "HomeformPanel.h"
#include "HomeformDocument.h"
#include "B09GameMode.h"
#include "HomeformPanelStyle.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/Paths.h"
#include "Styling/SlateTypes.h"
#include "Input/DragAndDrop.h"
#include "IImageWrapperModule.h"
#include "IImageWrapper.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

namespace
{
const FLinearColor Lavender(.70f,.60f,1.f);
const FLinearColor Card(.054f,.058f,.08f);
const FSlateBrush* Paper() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }
}

FReply SHomeformPanel::OnDragOver(const FGeometry&,const FDragDropEvent& Event)
{
    auto Op=Event.GetOperationAs<FExternalDragOperation>();
    auto* W=Owner.Get();
    return W && W->AiShown() && (W->bAiMake || !bAiHistory) && Op && Op->HasFiles() ? FReply::Handled() : FReply::Unhandled();
}

FReply SHomeformPanel::OnDrop(const FGeometry& G,const FDragDropEvent& Event)
{
    if (!OnDragOver(G,Event).IsEventHandled()) return FReply::Unhandled();
    Owner->AttachFiles(Event.GetOperationAs<FExternalDragOperation>()->GetFiles());
    if (Owner->bAiMake) return FReply::Handled();
    return FReply::Handled().SetUserFocus(AiInput.ToSharedRef());
}

FReply SHomeformPanel::OnPreviewKeyDown(const FGeometry&,const FKeyEvent& Key)
{
    auto* W=Owner.Get();
    if (!W || !W->AiShown()) return FReply::Unhandled();
    if (Key.GetKey()==EKeys::Escape && !AiZoomed.IsEmpty()) { AiZoomed.Reset(); return FReply::Handled(); }
    if (Key.GetKey()==EKeys::Escape && AiHost && AiHost->HasFocusedDescendants()) { W->bAiMenu=false; return FReply::Handled(); }
    if (W->bAiMake) return Key.IsControlDown() && Key.GetKey()==EKeys::V && W->PasteImages() ? FReply::Handled() : FReply::Unhandled();
    if (bAiHistory || !AiZoomed.IsEmpty() || !AiInput || !(AiInput->HasKeyboardFocus() || AiInput->HasFocusedDescendants())) return FReply::Unhandled();
    if (Key.IsControlDown() && Key.GetKey()==EKeys::V && W->PasteImages()) return FReply::Handled();
    if (Key.IsControlDown() && Key.GetKey()==EKeys::Enter) { SendAi(); return FReply::Handled(); }
    return FReply::Unhandled();
}

TSharedRef<SWidget> SHomeformPanel::AiPhotos(const TArray<FString>& Names,bool Editable)
{
    auto Row=SNew(SHorizontalBox);
    for (const FString& Name:Names)
    {
        const FString Path=Owner->AiFolder/Name;
        auto& Brush=AiBrushes.FindOrAdd(Path);
        if (!Brush)
        {
            TArray<uint8> Data, Raw;
            auto Image=FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper")).CreateImageWrapper(EImageFormat::JPEG);
            if (Image && FFileHelper::LoadFileToArray(Data,*Path) && Image->SetCompressed(Data.GetData(),Data.Num())
                && Image->GetWidth()<=1024 && Image->GetHeight()<=1024 && Image->GetRaw(ERGBFormat::BGRA,8,Raw))
                Brush=FSlateDynamicImageBrush::CreateWithImageData(FName(*Path),FVector2D(Image->GetWidth(),Image->GetHeight()),Raw);
        }
        auto Tile=SNew(SOverlay);
        if (Brush)
        {
            Tile->AddSlot()[
                SNew(SButton).ContentPadding(2).ToolTipText(FText::FromString(TEXT("放大圖片")))
                .OnClicked_Lambda([this,Path](){
                    AiZoomed=Path;
                    AiZoom->SetContent(SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(AiBrushes.FindRef(Path).Get())]);
                    return FReply::Handled();
                })
                [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(Brush.Get())]]
            ];
        }
        else Tile->AddSlot()[Note(TEXT("圖片遺失"))];
        if (Editable) Tile->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top)
            [Button(TEXT("×"),[Name](AB09Walker& W){
                if (!W.bAiBusy && W.AiAttachments.Remove(Name))
                {
                    if (W.SaveChat()) IFileManager::Get().Delete(*(W.AiFolder/Name));
                    ++W.AiRevision;
                }
            })];
        Row->AddSlot().AutoWidth().Padding(0,4,6,4)[SNew(SBox).WidthOverride(66).HeightOverride(66)[Tile]];
    }
    return Row;
}

void SHomeformPanel::HistoryAi()
{
    AiHistory->ClearChildren();
    if (!Owner.IsValid()) return;
    for (const auto& Pair:Owner->AiThreads)
    {
        if (!Pair.Value.Contains(AiSearch)) continue;
        AiHistory->AddSlot().AutoHeight().Padding(0,3)
        [
            SNew(SButton).HAlign(HAlign_Left).ContentPadding(10)
            .OnClicked_Lambda([this,Id=Pair.Key](){
                if (Owner.IsValid() && !Owner->bAiBusy)
                {
                    Owner->SelectChat(Id);
                    bAiHistory=false;
                }
                return FReply::Handled();
            })
            [ SNew(STextBlock).Font(PanelFont()).ColorAndOpacity(Pair.Key==Owner->AiChat ? Lavender : PanelInk)
                .Text(FText::FromString(Pair.Value)).AutoWrapText(true) ]
        ];
    }
}

void SHomeformPanel::RefreshAi(AB09Walker& W)
{
    AiSeen=W.AiRevision;
    AiList->ClearChildren();
    AiTray->ClearChildren();
    AiZoomed.Reset();
    AiZoom->SetContent(SNullWidget::NullWidget);
    if (W.AiChat.IsEmpty()) { AiSearch.Reset(); AiHistory->ClearChildren(); }
    if (AiSelected!=W.AiChat)
    {
        AiSelected=W.AiChat;
        AiBrushes.Reset();
        bConfirmDelete=false;
        bAiHistory=false;

        AiInput->SetText(FText::FromString(W.AiDraft));
        AiDraftDue=0;
    }
    AiRename->SetText(FText::FromString(W.AiTitle));
    if (W.AiLines.IsEmpty())
    {
        AiList->AddSlot().AutoHeight().Padding(6,38,0,8)
        [ SNew(STextBlock).Font(PanelFont(17)).ColorAndOpacity(PanelInk).Text(FText::FromString(TEXT("今天想設計什麼？"))) ];
        AiList->AddSlot().AutoHeight().Padding(6,0,6,18)[Note(W.AiDesigns()?TEXT("Design Agent 會依格局挑選現有家具及材質，自動試擺、渲染並比較版本。可直接輸入需求或附圖。"):TEXT("描述空間的尺寸與用途，或加入參考照，讓 AI 提出房間配置。"))];
        const TArray<FString> Examples = W.AiDesigns() ? TArray<FString>{TEXT("北歐風設計客餐廳、玄關和廚房"),TEXT("依照參考照規劃客廳牆面、燈光與軟裝"),TEXT("保留家具，只調整材質與照明，列出缺件")} : TArray<FString>{TEXT("規劃一間採光明亮的小客廳"),TEXT("依照參考圖片配置臥室")};
        for (const FString& Prompt:Examples)
            AiList->AddSlot().AutoHeight().Padding(4,3)
            [Button(Prompt,[this,Prompt](AB09Walker&){
                AiInput->SetText(FText::FromString(Prompt));
            })];
    }
    for (const auto& Line:W.AiLines)
    {
        auto Body=SNew(SVerticalBox);
        if (!Line.User) Body->AddSlot().AutoHeight().Padding(0,0,0,6)
            [SNew(STextBlock).Font(PanelFont(10)).ColorAndOpacity(Lavender).Text(FText::FromString(TEXT("Homeform AI")))];
        if (!Line.Images.IsEmpty()) Body->AddSlot().AutoHeight()[AiPhotos(Line.Images,false)];
        Body->AddSlot().AutoHeight()[SNew(STextBlock).Font(PanelFont(11)).ColorAndOpacity(PanelInk).AutoWrapText(true).Text(FText::FromString(Line.Text))];
        AiList->AddSlot().AutoHeight().Padding(Line.User?32:0,8,6,8)
            [SNew(SBorder).BorderImage(Paper()).BorderBackgroundColor(Line.User?Card:FLinearColor::Transparent).Padding(Line.User?12:5)[Body]];
        if (!Line.User && !Line.Needs.IsEmpty())
        {
            using D=FHomeformDocument;
            for (const auto& Value:Line.Needs)
            {
                const auto Need=Value->AsObject();
                const FString Name=D::String(Need,TEXT("name")).TrimStartAndEnd();
                if (Name.IsEmpty() || D::Number(Need,TEXT("heightCm"))<=0 || D::Number(Need,TEXT("widthCm"))<=0) continue;
                AiList->AddSlot().AutoHeight().Padding(3,2)
                [Button(FString(TEXT("建立家具草稿 · "))+Name.Left(28),[Name,Need](AB09Walker& Walker){
                    if (Walker.bAiBusy || Walker.Maker.Busy()) {Walker.AiStatus=TEXT("請等待目前工作完成。");return;}
                    auto& Maker=Walker.Maker;
                    if (Maker.IsOpen() && Maker.Name.IsEmpty() && Maker.Photos.IsEmpty() &&
                        (!Maker.Details.IsEmpty() || Maker.Sizes.Num() || Maker.Functions.Num()))
                    {Walker.AiStatus=TEXT("請先為目前的家具草稿命名。");return;}
                    Walker.ShowMake(true);
                    Maker.New();
                    Maker.Name=Name;
                    Maker.Details=D::String(Need,TEXT("reason"));
                    Maker.Sizes.Add(TEXT("w"),FString::SanitizeFloat(D::Number(Need,TEXT("widthCm"))));
                    Maker.Sizes.Add(TEXT("h"),FString::SanitizeFloat(D::Number(Need,TEXT("heightCm"))));
                    if (D::Number(Need,TEXT("depthCm"))>0)
                        Maker.Sizes.Add(TEXT("d"),FString::SanitizeFloat(D::Number(Need,TEXT("depthCm"))));
                    Maker.Save();
                    Walker.MakeStatus=TEXT("已帶入建議尺寸，請核對並加入家具照片。");
                })];
            }
        }
    }
    for (auto It=AiBrushes.CreateIterator();It;++It)
    {
        const FString Name=FPaths::GetCleanFilename(It.Key());
        if (!W.AiAttachments.Contains(Name) && !W.AiLines.ContainsByPredicate([&](const auto& Line){return Line.Images.Contains(Name);}))
            It.RemoveCurrent();
    }
    if (!W.AiAttachments.IsEmpty()) AiTray->AddSlot().AutoHeight()[AiPhotos(W.AiAttachments,true)];
    if (bAiHistory) HistoryAi();
    AiScroll->ScrollToEnd();
}

bool SHomeformPanel::AiCoversInspector() const
{
    return GetCachedGeometry().GetLocalSize().X < 1200;
}

void SHomeformPanel::TickAi(AB09Walker& W)
{
    const bool bShown=W.AiShown();
    if (bShown) W.bAiUnread=false;
    // A press anywhere else folds the window back into its ball, as a chat window does. The ball is left out: it toggles on its own.
    auto& Slate=FSlateApplication::Get();
    const bool bPressed=Slate.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton);
    if (bShown && bAiWasShown && bPressed && !bAiPressed && !Slate.AnyMenusVisible())
    {
        const FVector2D At=Slate.GetCursorPos();
        const auto Over=[&At](const TSharedPtr<SWidget>& Widget){return Widget && Widget->GetTickSpaceGeometry().IsUnderLocation(At);};
        if (!Over(AiHost) && !Over(AiBall)) W.bAiMenu=false;
    }
    bAiPressed=bPressed;
    if (bShown!=bAiWasShown)
    {
        bAiWasShown=bShown;
        bAiFocus=bShown;
        if (bShown)
        {
            bAiHistory=false;
            if (!MaterialTarget.IsEmpty()) CloseMaterials();
        }
        // Hand the keyboard back, so the shortcuts work at once.
        else if (AiHost && AiHost->HasFocusedDescendants()) FSlateApplication::Get().SetAllUserFocusToGameViewport();
    }
    // Focused a frame after opening, once the input is laid out and the I that opened it has been spent.
    else if (bAiFocus)
    {
        bAiFocus=false;
        if (!W.bAiMake) FSlateApplication::Get().SetKeyboardFocus(AiInput,EFocusCause::SetDirectly);
    }
}

TSharedRef<SWidget> SHomeformPanel::AiOrb()
{
    static const FSlateVectorImageBrush Logo(FPaths::ProjectContentDir()/TEXT("Homeform/UI/PigeonWhite.svg"),FVector2D(43,36));
    static const FSlateRoundedBoxBrush Halo(FLinearColor::White,36.f);
    static const FSlateRoundedBoxBrush Dot(PanelAccent,8.f,FLinearColor(.021f,.023f,.032f),2.f);
    static const FButtonStyle Style=FButtonStyle()
        .SetNormal(FSlateRoundedBoxBrush(FLinearColor(.10f,.06f,.24f),30.f,Lavender,1.5f))
        .SetHovered(FSlateRoundedBoxBrush(FLinearColor(.18f,.11f,.40f),30.f,FLinearColor::White,1.5f))
        .SetPressed(FSlateRoundedBoxBrush(FLinearColor(.06f,.035f,.15f),30.f,Lavender,1.5f))
        .SetNormalPadding(0).SetPressedPadding(0);
    return SAssignNew(AiBall,SBox).WidthOverride(72).HeightOverride(72)
        .Visibility_Lambda([this](){return Owner.IsValid() && !Owner->bPhoto && MaterialTarget.IsEmpty()?EVisibility::SelfHitTestInvisible:EVisibility::Collapsed;})
        [
            SNew(SOverlay)
            // Breathes while the assistant is designing.
            + SOverlay::Slot()
            [
                SNew(SImage).Image(&Halo)
                .Visibility_Lambda([this](){return Owner.IsValid() && (Owner->bAiBusy || Owner->Maker.Busy())?EVisibility::HitTestInvisible:EVisibility::Collapsed;})
                .ColorAndOpacity_Lambda([](){return FSlateColor(Lavender.CopyWithNewOpacity(.65f+.25f*FMath::Sin(FPlatformTime::Seconds()*4)));})
            ]
            + SOverlay::Slot().Padding(6)
            [
                SNew(SButton).ButtonStyle(&Style).IsFocusable(false).ContentPadding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)
                .ToolTipText_Lambda([this](){
                    const auto* W=Owner.Get();
                    return FText::FromString(!W?TEXT(""):W->bAiMenu?TEXT("收起 AI 助理 (Esc)"):W->Maker.Busy()?TEXT("AI 正在建立家具… (I)"):W->bAiBusy?TEXT("AI 正在設計… (I)")
                        :W->bAiUnread?TEXT("AI 有新回覆 (I)"):TEXT("AI 助理 (I)"));
                })
                .OnClicked_Lambda([this](){if (Owner.IsValid()) Owner->ToggleAi();return FReply::Handled();})
                [SNew(SImage).Image(&Logo)]
            ]
            + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0,8,8,0)
            [
                SNew(SBox).WidthOverride(16).HeightOverride(16)
                .Visibility_Lambda([this](){return Owner.IsValid() && Owner->bAiUnread?EVisibility::HitTestInvisible:EVisibility::Collapsed;})
                [SNew(SImage).Image(&Dot)]
            ]
        ];
}

TSharedRef<SWidget> SHomeformPanel::AiPanel()
{
    auto Rooms=SNew(SHorizontalBox);
    for (const FString Zone : {FString(TEXT("客廳")),FString(TEXT("餐廳")),FString(TEXT("廚房")),FString(TEXT("全屋"))})
        Rooms->AddSlot().FillWidth(1).Padding(1,0)
        [Button(FString(TEXT("＋"))+Zone,[this,Zone](AB09Walker& W){
            if (W.bAiBusy || !AiInput) return;
            FString Prompt=AiInput->GetText().ToString().TrimEnd();
            if (Prompt.IsEmpty()) Prompt=TEXT("使用現有家具與材質設計");
            AiInput->SetText(FText::FromString(Prompt+TEXT(" ")+Zone));
        })];
    auto Chat=SNew(SVerticalBox)
        .Visibility_Lambda([this](){return bAiHistory?EVisibility::Collapsed:EVisibility::Visible;})
        + SVerticalBox::Slot().FillHeight(1)
        [SAssignNew(AiScroll,SScrollBox) + SScrollBox::Slot()[SAssignNew(AiList,SVerticalBox)]]
        + SVerticalBox::Slot().AutoHeight().Padding(0,4)
        [
            SNew(SBox).Visibility_Lambda([this](){return Owner.IsValid() && !Owner->bAgentRunning && !Owner->AiRoom.IsEmpty()?EVisibility::Visible:EVisibility::Collapsed;})
            [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1)
            [Button([](AB09Walker& W){return FString(AB09Walker::IsFurnish(W.AiRoom)?TEXT("套用到目前的設計稿"):TEXT("使用提案建立新設計稿"));},[](AB09Walker& W){W.BuildAiRoom();})]
            + SHorizontalBox::Slot().AutoWidth()
            [SNew(SBox).Visibility_Lambda([this](){return Owner.IsValid() && Owner->AiRoom.Contains(TEXT("actions"))?EVisibility::Visible:EVisibility::Collapsed;})
                [Button(TEXT("另存提案"),[](AB09Walker& W){W.SaveAgentCopy();})]]
            ]
        ]
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(SBox).Visibility_Lambda([this](){return Owner.IsValid() && Owner->bAgentRunning?EVisibility::Visible:EVisibility::Collapsed;})
            [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1)
            [SNew(SBox).Visibility_Lambda([this](){return Owner.IsValid() && !Owner->AiPause.IsEmpty()?EVisibility::Visible:EVisibility::Collapsed;})
                [Button(TEXT("繼續設計"),[](AB09Walker& W){W.ContinueDesignAgent({});})]]
            + SHorizontalBox::Slot().FillWidth(1)
            [Button([](AB09Walker& W){return FString(W.AiPause.IsEmpty()?TEXT("停止設計"):TEXT("停止，保留已完成的部分"));},[](AB09Walker& W){W.StopDesignAgent(true);})]
            ]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0,4)
        [SNew(STextBlock).Font(PanelFont(10)).ColorAndOpacity(PanelAccent).AutoWrapText(true)
            .Text_Lambda([this](){return Owner.IsValid()?FText::FromString(Owner->AiStatus):FText::GetEmpty();})]
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(SBorder).BorderImage(Paper()).BorderBackgroundColor(Card).Padding(10)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,4)
                [SNew(SBox).Visibility_Lambda([this](){
                    return Owner.IsValid() && Owner->AiDesigns() && !Owner->bAiBusy?EVisibility::Visible:EVisibility::Collapsed;
                })[Rooms]]
                + SVerticalBox::Slot().AutoHeight()[SAssignNew(AiTray,SVerticalBox)]
                + SVerticalBox::Slot().AutoHeight()
                [
                    SNew(SBox).MinDesiredHeight(78).MaxDesiredHeight(148)
                    [
                        SAssignNew(AiInput,SMultiLineEditableTextBox).Font(PanelFont(11)).AutoWrapText(true)
                        .HintText(FText::FromString(TEXT("描述設計想法，或拖曳、貼上圖片…")))
                        .IsReadOnly_Lambda([this](){return !Owner.IsValid() || (Owner->bAiBusy && Owner->AiPause.IsEmpty());})
                        .OnTextChanged_Lambda([this](const FText& Value){
                            if (Owner.IsValid() && AiSelected==Owner->AiChat)
                            {
                                Owner->AiDraft=Value.ToString();
                                AiDraftDue=FPlatformTime::Seconds()+.45;
                            }
                        })
                    ]
                ]
                + SVerticalBox::Slot().AutoHeight().Padding(0,5,0,0)
                [SNew(SBox).Visibility_Lambda([this](){return Owner.IsValid() && Owner->AiDesigns()?EVisibility::Visible:EVisibility::Collapsed;})
                    [SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,4)
                    [SNew(SBox).Visibility_Lambda([this](){return Owner.IsValid() && !Owner->bAiBusy?EVisibility::Visible:EVisibility::Collapsed;})
                    [SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().FillWidth(1).Padding(0,0,2,0)
                    [Button([](AB09Walker& W){return FString::Printf(TEXT("預算 US$%.2f"),W.AiBudgetUsd);},[](AB09Walker& W){
                        // One design never spends more than this. Each press moves to the next step.
                        const double Steps[]={.10,.25,.50,1.};
                        int32 Next=0;
                        for (int32 I=0;I<4;++I) if (W.AiBudgetUsd>=Steps[I]-.001) Next=(I+1)%4;
                        W.AiBudgetUsd=Steps[Next];
                        W.SaveAgentOptions();
                    })]
                    + SHorizontalBox::Slot().FillWidth(1).Padding(2,0)
                    [Button([](AB09Walker& W){return FString(W.bAiConfirmBrief?TEXT("✓ 先確認摘要"):TEXT("先確認摘要"));},[](AB09Walker& W){
                        W.bAiConfirmBrief=!W.bAiConfirmBrief; W.SaveAgentOptions(); })]
                    + SHorizontalBox::Slot().FillWidth(1).Padding(2,0,0,0)
                    [Button([](AB09Walker& W){return FString(W.bAiConfirmZones?TEXT("✓ 逐區確認"):TEXT("逐區確認"));},[](AB09Walker& W){
                        W.bAiConfirmZones=!W.bAiConfirmZones; W.SaveAgentOptions(); })]
                    ]]
                    + SVerticalBox::Slot().AutoHeight()
                    [Note(TEXT("送出後會先整理設計摘要，再逐區試擺、渲染與修正，每區最多 4 次 OpenAI 請求，總花費不超過上方預算，按用量計費。每區看過渲染圖後的修改交給較強的模型，一區約 US$0.10；預算不夠時改由一般模型修改。確認套用前不改原稿。"))]
                    ]]
                + SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth()[Button(TEXT("＋ 圖片"),[](AB09Walker& W){W.PickImages();})]
                    + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(10,0)[Note(TEXT("Ctrl + Enter 送出"))]
                    + SHorizontalBox::Slot().AutoWidth()
                    [
                        SNew(SButton).ContentPadding(FMargin(14,5)).ButtonStyle(&PanelChip()).ButtonColorAndOpacity(Lavender)
                        .IsEnabled_Lambda([this](){return Owner.IsValid() && (!Owner->bAiBusy || !Owner->AiPause.IsEmpty()) && (!Owner->AiAttachments.IsEmpty() || !Owner->AiDraft.TrimStartAndEnd().IsEmpty());})
                        .OnClicked_Lambda([this](){SendAi();return FReply::Handled();})
                        [SNew(STextBlock).Font(PanelFont(11)).ColorAndOpacity(FLinearColor::Black).Text(FText::FromString(TEXT("送出 ↑")))]
                    ]
                ]
            ]
        ]
#if !UE_BUILD_SHIPPING
        + SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)
        [SNew(SBox).IsEnabled_Lambda([this](){return Owner.IsValid() && !Owner->bAiBusy;})
            [Button(TEXT("建立／更新本機家具視覺庫"),[](AB09Walker& W){ W.IndexFurniture(); })]]
#endif
        + SVerticalBox::Slot().AutoHeight().Padding(0,8,0,2)
        [Note(TEXT("對話存於本機。送出會傳送文字、附件與提案。本機直連也會傳送設計稿摘要、素材清單及候選家具縮圖給 OpenAI。"))]
        + SVerticalBox::Slot().AutoHeight()
        [SNew(STextBlock).Font(PanelFont(9)).ColorAndOpacity(PanelMuted)
            .Text_Lambda([this](){return Owner.IsValid()?FText::FromString(Owner->AiQuota):FText::GetEmpty();})];

    auto History=SNew(SVerticalBox).Visibility_Lambda([this](){return bAiHistory?EVisibility::Visible:EVisibility::Collapsed;})
        + SVerticalBox::Slot().AutoHeight().Padding(0,12)[Caption(TEXT("本機對話"))]
        + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,10)
        [SNew(SEditableTextBox).HintText(FText::FromString(TEXT("搜尋對話標題")))
            .OnTextChanged_Lambda([this](const FText& Value){AiSearch=Value.ToString();HistoryAi();})]
        + SVerticalBox::Slot().FillHeight(1)[SNew(SScrollBox)+SScrollBox::Slot()[SAssignNew(AiHistory,SVerticalBox)]]
        + SVerticalBox::Slot().AutoHeight().Padding(0,10)[Note(TEXT("目前對話名稱"))]
        + SVerticalBox::Slot().AutoHeight()[SAssignNew(AiRename,SEditableTextBox)]
        + SVerticalBox::Slot().AutoHeight().Padding(0,8)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1)[Button(TEXT("重新命名"),[this](AB09Walker& W){
                const FString Name=AiRename->GetText().ToString().TrimStartAndEnd().Left(60);
                if (!Name.IsEmpty()) { W.AiTitle=Name; W.SaveChat(); ++W.AiRevision; }
                bConfirmDelete=false;
            })]
            + SHorizontalBox::Slot().FillWidth(1).Padding(5,0,0,0)
            [Button([this](AB09Walker&){return FString(bConfirmDelete?TEXT("確認刪除對話與圖片"):TEXT("刪除目前對話"));},[this](AB09Walker& W){
                if (bConfirmDelete) { W.DeleteChat(); bConfirmDelete=false; }
                else bConfirmDelete=true;
            })]
        ];

    const auto ForRooms=[this](){return Owner.IsValid() && !Owner->bAiMake?EVisibility::SelfHitTestInvisible:EVisibility::Collapsed;};
    auto Mode=[this](const TCHAR* Label,bool bMake) -> TSharedRef<SWidget>
    {
        return SNew(SButton).IsFocusable(false).HAlign(HAlign_Center).ContentPadding(FMargin(6,5)).ButtonStyle(&PanelChip())
            .ButtonColorAndOpacity_Lambda([this,bMake](){return Owner.IsValid() && Owner->bAiMake==bMake?Lavender:PanelChipOff;})
            .OnClicked_Lambda([this,bMake](){
                AiZoomed.Reset();
                if (Owner.IsValid()) Owner->ShowMake(bMake);
                return FReply::Handled();
            })
            [SNew(STextBlock).Font(PanelFont(12)).Text(FText::FromString(Label))
                .ColorAndOpacity_Lambda([this,bMake](){return FSlateColor(Owner.IsValid() && Owner->bAiMake==bMake?FLinearColor::Black:PanelInk);})];
    };
    return SAssignNew(AiHost,SBox).WidthOverride(420)
        .HeightOverride_Lambda([this](){return FOptionalSize(FMath::Clamp(GetCachedGeometry().GetLocalSize().Y-190,300.,760.));})
        .Visibility_Lambda([this](){return Owner.IsValid() && Owner->AiShown()?EVisibility::Visible:EVisibility::Collapsed;})
        [
            SNew(SHomeformPanelBorder).BorderImage(Paper()).BorderBackgroundColor(FLinearColor(.021f,.023f,.032f)).Padding(14)
            [
                SNew(SOverlay)
                + SOverlay::Slot()
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,10)
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
                        [SNew(STextBlock).Font(PanelFont(14)).ColorAndOpacity(Lavender).Text(FText::FromString(TEXT("Homeform AI")))]
                        + SHorizontalBox::Slot().AutoWidth().Padding(2,0)
                        [SNew(SBox).Visibility_Lambda(ForRooms)[Button(TEXT("＋ 新對話"),[this](AB09Walker& W){ if (!W.bAiBusy) { W.SelectChat({}); bAiHistory=false; } })]]
                        + SHorizontalBox::Slot().AutoWidth().Padding(2,0)
                        [SNew(SBox).Visibility_Lambda(ForRooms)[Button([this](AB09Walker&){return FString(bAiHistory?TEXT("返回"):TEXT("紀錄"));},[this](AB09Walker& W){
                            if (W.bAiBusy) return;
                            bAiHistory=!bAiHistory;
                            bConfirmDelete=false;
                            HistoryAi();
                        })]]
                        + SHorizontalBox::Slot().AutoWidth()[Button(TEXT("×"),[](AB09Walker& W){W.bAiMenu=false;})]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,8)
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(1).Padding(0,0,4,0)[Mode(TEXT("規劃房間"),false)]
                        + SHorizontalBox::Slot().FillWidth(1)[Mode(TEXT("建立家具"),true)]
                    ]
                    + SVerticalBox::Slot().AutoHeight()
                    [SNew(STextBlock).Font(PanelFont(10)).ColorAndOpacity(PanelMuted).OverflowPolicy(ETextOverflowPolicy::Ellipsis).Visibility_Lambda(ForRooms)
                        .Text_Lambda([this](){return Owner.IsValid()?FText::FromString(Owner->AiTitle):FText::GetEmpty();})]
                    + SVerticalBox::Slot().FillHeight(1)[SNew(SOverlay)
                        +SOverlay::Slot()[SNew(SOverlay).Visibility_Lambda(ForRooms)+SOverlay::Slot()[Chat]+SOverlay::Slot()[History]]
                        +SOverlay::Slot()[MakePanel()]]
                ]
                + SOverlay::Slot()
                [
                    SNew(SBorder).BorderImage(Paper()).BorderBackgroundColor(Card)
                    .Visibility_Lambda([this](){return AiZoomed.IsEmpty()?EVisibility::Collapsed:EVisibility::Visible;})
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight()[Button(TEXT("返回"),[this](AB09Walker&){AiZoomed.Reset();})]
                        + SVerticalBox::Slot().FillHeight(1)[SAssignNew(AiZoom,SBox)]
                    ]
                ]
            ]
        ];
}
