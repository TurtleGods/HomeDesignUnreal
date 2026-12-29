#pragma once
#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Widgets/SCompoundWidget.h"
#include "HomeformDocument.h"
#include "HomeformMaker.h"

class AB09Walker;
class AHomeformWorld;
class SVerticalBox;

// The interface over the scene: view tabs, the catalogue by category and the
// installed packs on the left, the selected item on the right, and a status
// line that stays visible while walking.
class SHomeformPanel : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SHomeformPanel) {}
    SLATE_END_ARGS()
    void Construct(const FArguments& Arguments, AB09Walker* InOwner);
    bool TestMaterialLibrary(int32 Step);
    bool TestPaint(int32 Step);
    static FString PaintLabel(const FString& Hex);
    virtual void Tick(const FGeometry& Geometry, const double Time, const float DeltaTime) override;
    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Elements,
        int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
private:
    TWeakObjectPtr<AB09Walker> Owner;
    TSharedPtr<SVerticalBox> CloudList;
    int32 CloudSeen = -1;
    TSharedPtr<SVerticalBox> AiList;
    TSharedPtr<class SScrollBox> AiScroll;
    TSharedPtr<class SMultiLineEditableTextBox> AiInput;
    int32 AiSeen = -1;
    void SendAi();
    TSharedRef<SWidget> AiPanel();
    TSharedRef<SWidget> AiOrb();
    void TickAi(AB09Walker& W);
    // Too little room beside the inspector: the conversation then takes its place.
    bool AiCoversInspector() const;
    TSharedPtr<SWidget> AiHost, AiBall;
    bool bAiPressed = false;
    bool bAiWasShown = false, bAiFocus = false;
    void RefreshAi(AB09Walker& W);
    void HistoryAi();
    TSharedRef<SWidget> AiPhotos(const TArray<FString>& Names, bool Editable);
    TSharedPtr<SVerticalBox> AiTray, AiHistory;
    TSharedPtr<class SBox> AiZoom;
    TSharedPtr<class SEditableTextBox> AiRename;
    TMap<FString,TSharedPtr<struct FSlateDynamicImageBrush>> AiBrushes;
    FString AiSelected, AiSearch, AiZoomed;
    bool bAiHistory=false, bConfirmDelete=false;
    double AiDraftDue=0;
    virtual FReply OnPreviewKeyDown(const FGeometry&, const FKeyEvent&) override;
    virtual FReply OnDrop(const FGeometry&, const FDragDropEvent&) override;
    virtual FReply OnDragOver(const FGeometry&, const FDragDropEvent&) override;
    // Building furniture, in the assistant's window.
    TSharedRef<SWidget> MakePanel();
    void RefreshMake(AB09Walker& W);
    void BuildMakeQuality(FHomeformMaker& M);
    void BuildMakeForm(FHomeformMaker& M);
    void BuildMakeProgress(FHomeformMaker& M);
    void BuildMakeResult(FHomeformMaker& M);
    void BuildMakePast(FHomeformMaker& M);
    TSharedPtr<struct FSlateDynamicImageBrush> MakePicture(const FString& Path);
    TSharedRef<SWidget> MakeThumb(const FString& Path, float Width, float Height);
    TSharedRef<SWidget> MakeChips(const TArray<TPair<FString, FString>>& Options, TFunction<bool(const FString&)> On, TFunction<void(FHomeformMaker&, const FString&)> Press);
    TSharedRef<SWidget> MakeSizes(const TArray<FMakeField>& Fields);
    TSharedPtr<SVerticalBox> MakeList;
    TSharedPtr<class SScrollBox> MakeScroll;
    TMap<FString, TSharedPtr<struct FSlateDynamicImageBrush>> MakeBrushes;
    FString MakeShown, MakeFeedback;
    int32 MakeSeen = -1;
    bool bMakePast = false, bMakeDelete = false;
    TSharedPtr<SVerticalBox> Catalog;
    TSharedPtr<SVerticalBox> CatalogFilters;
    void BuildPacks(AHomeformWorld& World);
    FString Query, RoomFilter, KindFilter;
    int32 CatalogPage = 0;
    TSharedPtr<class SScrollBox> CatalogScroll;
    TArray<FString> PreviewQueue;
    TMap<FString,TSharedPtr<struct FSlateDynamicImageBrush>> Previews;
    TFuture<TArray<uint8>> PreviewTask;
    FString LoadingPreview;
    void PumpPreviews();
    // Sections the user opened or closed by hand; the rest follow their size.
    TMap<FString, bool> Opened;
    int32 SeenRevision = -1;
    bool bStale = true, bNewMenu = false;
    void Rebuild();
    // The left panel shows the catalogue (0), the pieces by room (1) or the light switches (2).
    int32 LeftTab = 0;
    FString ListKey;
    FString ListState(const AB09Walker& Walker) const;
    void BuildObjects(AB09Walker& Walker);
    void BuildLights(AB09Walker& Walker);
    void Filter(const FText& Text);
    TSharedRef<SWidget> Field(const FString& Label, const FString& Name, const FString& Unit);
    // The arrow being held: its field, the signed step, and when it next repeats.
    FString HeldField;
    double HeldStep = 0, HeldNext = 0;
    FKey HeldKey;
    TWeakPtr<class SEditableTextBox> HeldInput;
    TFunction<void()> RefreshHeld;
    void StepHeld(double Wait, const FString& Typed = FString());
    void EndFieldHold();
    virtual FReply OnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event) override;
    // The right-hand panel shows the fields that suit what is selected; it is rebuilt when that changes.
    TSharedPtr<SVerticalBox> Inspector;
    FString InspectorKey;
    static FString InspectorState(const AB09Walker& Walker);
    void RebuildInspector();
    TSharedPtr<class SBox> MaterialHost;
    FString MaterialTarget, MaterialSelection;
    TWeakPtr<FJsonObject> MaterialProject;
    int32 MaterialRevision = -1;
    void OpenMaterials(const FString& Title, const FString& Path);
    void CloseMaterials();
    void OpenPaint(const FString& Title, const FString& Name);
    TSharedRef<SWidget> PaintRow(const FString& Label, const FString& Name);
    TSharedRef<SWidget> TextRow(const FString& Label, const FString& Name, const FString& Hint = FString());
    TSharedRef<SWidget> FlagRow(const FString& Label, const FString& Name, bool bDefault = false);
    TSharedRef<SWidget> Button(const FString& Label, TFunction<void(AB09Walker&)> Action);
    TSharedRef<SWidget> Button(TFunction<FString(AB09Walker&)> Label, TFunction<void(AB09Walker&)> Action);
    TSharedRef<SWidget> Tile(const FString& Label, const FString& Tip, TFunction<void(AB09Walker&)> Action);
};
