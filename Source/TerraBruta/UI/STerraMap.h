// Top-down live map: shaded relief drawn from the core heightfield, refreshed within a time budget.
#pragma once

#include "TerraWidgets.h"
#include "UObject/StrongObjectPtr.h"

class UTexture2D;

class STerraMapView : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(STerraMapView) : _Hud(nullptr) {}
        SLATE_ARGUMENT(ATerraHUD*, Hud)
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs);
    void CentreOnPlayer();
    void ZoomBy(float Factor);

    virtual bool SupportsKeyboardFocus() const override { return true; }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(900.0, 800.0); }
    virtual void Tick(const FGeometry& Geo, const double CurrentTime, const float DeltaTime) override;
    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Culling, FSlateWindowElementList& Out,
        int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override;
    virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Event) override;
    virtual FReply OnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& Event) override;
    virtual FReply OnMouseMove(const FGeometry& Geo, const FPointerEvent& Event) override;
    virtual FReply OnMouseWheel(const FGeometry& Geo, const FPointerEvent& Event) override;
    virtual FReply OnKeyDown(const FGeometry& Geo, const FKeyEvent& Event) override;
    virtual FNavigationReply OnNavigation(const FGeometry& Geo, const FNavigationEvent& Event) override;

private:
    void RefreshTexture(double BudgetSeconds);
    void Upload(int32 FirstRow, int32 NumRows);
    // World position in cm to 0..1 image coordinates (north, +X, up).
    FVector2f ToImage(const FVector& World) const;

    TWeakObjectPtr<ATerraHUD> Hud;
    TStrongObjectPtr<UTexture2D> Texture;
    FSlateBrush Brush;
    TArray<FColor> Pixels;
    int32 NextRow = 0;
    float Zoom = 1.f;
    FVector2f Centre = FVector2f(0.5f, 0.5f); // image coordinates at the middle of the view
    bool bDragging = false;
};

class STerraMap : public STerraScreen
{
public:
    SLATE_BEGIN_ARGS(STerraMap) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs, ATerraHUD* InHud);

private:
    TSharedPtr<STerraMapView> View;
};
