#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "HomeformDocument.h"

class AB09Walker;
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
    virtual void Tick(const FGeometry& Geometry, const double Time, const float DeltaTime) override;
private:
    TWeakObjectPtr<AB09Walker> Owner;
    TSharedPtr<SVerticalBox> Catalog;
    FString Query;
    // Sections the user opened or closed by hand; the rest follow their size.
    TMap<FString, bool> Opened;
    int32 SeenRevision = -1;
    bool bStale = true;
    void Rebuild();
    void Filter(const FText& Text);
    TSharedRef<SWidget> Field(const FString& Label, const FString& Name, const FString& Unit);
    TSharedRef<SWidget> Button(const FString& Label, TFunction<void(AB09Walker&)> Action);
    TSharedRef<SWidget> Button(TFunction<FString(AB09Walker&)> Label, TFunction<void(AB09Walker&)> Action);
    TSharedRef<SWidget> Tile(const FString& Label, const FString& Tip, TFunction<void(AB09Walker&)> Action);
};
