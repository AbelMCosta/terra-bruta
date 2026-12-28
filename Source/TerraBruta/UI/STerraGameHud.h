// The in-game overlay: money, mission, world markers, notices, on-foot prompt and machine instruments.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class ATerraHUD;
class ATerraVehicleActor;
struct FTerraPainter;

class STerraGameHud : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(STerraGameHud) : _Hud(nullptr) {}
        SLATE_ARGUMENT(ATerraHUD*, Hud)
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs);

    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920.0, 1080.0); }
    virtual void Tick(const FGeometry& Geo, const double CurrentTime, const float DeltaTime) override;
    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Culling, FSlateWindowElementList& Out,
        int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
    void PaintMachine(FTerraPainter& P, ATerraVehicleActor* Vehicle, const FVector2f& Size, float Left, float Right) const;
    void PaintMissions(FTerraPainter& P, const FVector2f& Size, float Left, float Right) const;
    void PaintNotices(FTerraPainter& P, float Centre) const;
    void PaintDelivery(FTerraPainter& P, const FVector2f& Size) const;   // where the machine just bought is standing

    TWeakObjectPtr<ATerraHUD> Hud;
    float RpmPeak = 0.f;
    int32 LastMoney = 0;
    int32 MoneyDelta = 0;
    double MoneyDeltaUntil = 0.0;
    bool bMoneySeen = false;
};
