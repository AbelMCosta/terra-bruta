// Look of the whole interface: palette, type scale, spacing, brushes, formatting and paint helpers.
#pragma once

#include "CoreMinimal.h"
#include "Layout/Geometry.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateTypes.h"
#include "TerraTypes.h"
#include "ITerrain.h"

namespace TerraTheme
{
// "Site office" palette: graphite panels, safety amber accent, bone text.
inline const FLinearColor Ink(0.010f, 0.011f, 0.012f, 0.96f);
inline const FLinearColor Panel(0.018f, 0.020f, 0.023f, 0.86f);
inline const FLinearColor Card(0.040f, 0.044f, 0.050f, 0.96f);
inline const FLinearColor CardHover(0.075f, 0.080f, 0.088f, 1.f);
inline const FLinearColor Edge(0.16f, 0.17f, 0.18f, 1.f);
inline const FLinearColor Text(0.83f, 0.81f, 0.74f, 1.f);
inline const FLinearColor Dim(0.36f, 0.37f, 0.36f, 1.f);
inline const FLinearColor Accent(1.0f, 0.47f, 0.015f, 1.f);
inline const FLinearColor Good(0.10f, 0.62f, 0.45f, 1.f);
inline const FLinearColor Bad(0.90f, 0.09f, 0.04f, 1.f);
inline const FLinearColor Water(0.02f, 0.16f, 0.35f, 1.f);

// Spacing and type scale, in units of a 1080p screen (the HUD root applies the scale).
inline constexpr float S1 = 4.f, S2 = 8.f, S3 = 16.f, S4 = 24.f, S5 = 40.f;
inline constexpr int32 Caption = 10, Body = 13, Head = 18, Title = 28, Display = 48;

FSlateFontInfo Font(int32 Size, bool bBold = false);

const FSlateBrush* White();
const FSlateBrush* PanelBrush();
const FSlateBrush* CardBrush();
const FSlateBrush* ScrimBrush();
const FSlateBrush* FocusBrush();   // thick accent frame: shape, not only colour
const FSlateBrush* NoFocusBrush();
const FButtonStyle& ButtonStyle();

FText Money(int32 Amount);
FText Speed(float MetresPerSecond, bool bImperial);
FText SpeedUnit(bool bImperial);
FText Mass(float Kg, bool bImperial);
FText Distance(float Metres, bool bImperial);
FText VehicleName(ETerraVehicle Type);
FText SoilName(terra::ESoil Soil);
FText GroundName(const terra::TerrainSample& Ground); // earth by its state: dry, wet or compacted
FLinearColor SoilColor(terra::ESoil Soil);
}

// Immediate-mode drawing inside OnPaint, in local units of the given geometry.
struct FTerraPainter
{
    const FGeometry& Geo;
    FSlateWindowElementList& Out;
    int32 Layer;

    FTerraPainter(const FGeometry& InGeo, FSlateWindowElementList& InOut, int32 InLayer) : Geo(InGeo), Out(InOut), Layer(InLayer) {}

    void Box(const FVector2f& Pos, const FVector2f& Size, const FLinearColor& Color, const FSlateBrush* Brush = nullptr);
    // Align: 0 left, 0.5 centre, 1 right, relative to Pos.X. Returns the text size.
    FVector2f Text(const FVector2f& Pos, const FString& String, int32 Size, const FLinearColor& Color, bool bBold = false, float Align = 0.f);
    void Line(const FVector2f& A, const FVector2f& B, const FLinearColor& Color, float Thickness = 2.f);
    void Poly(const TArray<FVector2f>& Points, const FLinearColor& Color, float Thickness = 2.f);
    void Arc(const FVector2f& Centre, float Radius, float FromDeg, float ToDeg, const FLinearColor& Color, float Thickness);
    void Bar(const FVector2f& Pos, const FVector2f& Size, float Fraction, const FLinearColor& Fill);
};
