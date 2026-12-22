#pragma once
#include "HomeformDocument.h"

namespace HomeHanging
{
    using FItem = TSharedPtr<FJsonObject>;
    bool CanHang(const FItem& Item);
    bool IsRail(const FItem& Item);
    void Detach(const FItem& Item);
    bool Apply(const FItem& Item, const FItem& Rail);
    FVector Contact(const FItem& Rail, double Offset);
    double Dimension(const FItem& Item, const FString& Key);
}
