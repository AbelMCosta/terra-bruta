#include "TerraTheme.h"
#include "Soil/SoilModel.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/TerraGameData.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "TerraTheme"

namespace TerraTheme
{
FSlateFontInfo Font(int32 Size, bool bBold)
{
    return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
}

const FSlateBrush* White()
{
    static const FSlateColorBrush Brush(FLinearColor::White);
    return &Brush;
}
const FSlateBrush* PanelBrush()
{
    static const FSlateRoundedBoxBrush Brush(Panel, 4.f, Edge, 1.f);
    return &Brush;
}
const FSlateBrush* CardBrush()
{
    static const FSlateRoundedBoxBrush Brush(Card, 3.f, Edge, 1.f);
    return &Brush;
}
const FSlateBrush* ScrimBrush()
{
    static const FSlateColorBrush Brush(FLinearColor(0.f, 0.f, 0.f, 0.55f));
    return &Brush;
}
const FSlateBrush* FocusBrush()
{
    static const FSlateRoundedBoxBrush Brush(FLinearColor(0.f, 0.f, 0.f, 0.001f), 4.f, Accent, 3.f);
    return &Brush;
}
const FSlateBrush* NoFocusBrush()
{
    static const FSlateRoundedBoxBrush Brush(FLinearColor::Transparent, 4.f, FLinearColor::Transparent, 3.f);
    return &Brush;
}

const FButtonStyle& ButtonStyle()
{
    static const FButtonStyle Style = FButtonStyle()
        .SetNormal(FSlateRoundedBoxBrush(Card, 3.f, Edge, 1.f))
        .SetHovered(FSlateRoundedBoxBrush(CardHover, 3.f, Dim, 1.f))
        .SetPressed(FSlateRoundedBoxBrush(Edge, 3.f, Accent, 1.f))
        .SetDisabled(FSlateRoundedBoxBrush(Ink, 3.f, Edge, 1.f))
        .SetNormalPadding(FMargin(0.f))
        .SetPressedPadding(FMargin(0.f, 1.f, 0.f, -1.f));
    return Style;
}

FText Money(int32 Amount)
{
    return FText::Format(LOCTEXT("Money", "{0} €"), FText::AsNumber(Amount));
}
FText Speed(float MetresPerSecond, bool bImperial)
{
    return FText::AsNumber(FMath::RoundToInt(FMath::Abs(MetresPerSecond) * (bImperial ? 2.23694f : 3.6f)));
}
FText SpeedUnit(bool bImperial)
{
    return bImperial ? LOCTEXT("Mph", "mph") : LOCTEXT("Kmh", "km/h");
}
FText Mass(float Kg, bool bImperial)
{
    FNumberFormattingOptions One;
    One.SetMaximumFractionalDigits(1).SetMinimumFractionalDigits(1);
    return bImperial ? FText::Format(LOCTEXT("ShortTons", "{0} ton (EUA)"), FText::AsNumber(Kg / 907.185f, &One))
                     : FText::Format(LOCTEXT("Tonnes", "{0} t"), FText::AsNumber(Kg / 1000.f, &One));
}
FText Distance(float Metres, bool bImperial)
{
    return bImperial ? FText::Format(LOCTEXT("Feet", "{0} pés"), FText::AsNumber(FMath::RoundToInt(Metres * 3.28084f)))
                     : FText::Format(LOCTEXT("Metres", "{0} m"), FText::AsNumber(FMath::RoundToInt(Metres)));
}
// The names are parodies and live in Data/game.json. Never use a real maker's name, logo or model number.
FText VehicleName(ETerraVehicle Type)
{
    const FTerraShopItem* Item = FTerraGameData::Get().Find(Type);
    return Item ? Item->Name : FText::GetEmpty();
}
FText SoilName(terra::ESoil Soil)
{
    switch (Soil)
    {
    case terra::ESoil::Topsoil: return LOCTEXT("Topsoil", "Terra vegetal");
    case terra::ESoil::Sand: return LOCTEXT("Sand", "Areia");
    case terra::ESoil::Clay: return LOCTEXT("Clay", "Argila");
    case terra::ESoil::Gravel: return LOCTEXT("Gravel", "Cascalho");
    case terra::ESoil::Mud: return LOCTEXT("Mud", "Lama");
    case terra::ESoil::Bedrock: return LOCTEXT("Bedrock", "Rocha");
    case terra::ESoil::CoalOre: return LOCTEXT("Coal", "Carvão");
    case terra::ESoil::IronOre: return LOCTEXT("Iron", "Minério de ferro");
    case terra::ESoil::CopperOre: return LOCTEXT("Copper", "Minério de cobre");
    case terra::ESoil::GoldOre: return LOCTEXT("Gold", "Minério de ouro");
    case terra::ESoil::Rubble: return LOCTEXT("Rubble", "Rocha fragmentada");
    default: return FText::GetEmpty();
    }
}
FText GroundName(const terra::TerrainSample& Ground)
{
    terra::ESoilCondition C;
    if (terra::SoilConditionOf(Ground.soil, Ground.moisture, Ground.compaction, C))
    {
        switch (C)
        {
        case terra::ESoilCondition::DryEarth: return LOCTEXT("DryEarth", "Terra seca");
        case terra::ESoilCondition::WetEarth: return LOCTEXT("WetEarth", "Terra húmida");
        case terra::ESoilCondition::PackedEarth: return LOCTEXT("PackedEarth", "Terra compactada");
        default: break;
        }
    }
    return SoilName(Ground.soil);
}
FLinearColor SoilColor(terra::ESoil Soil)
{
    switch (Soil)
    {
    case terra::ESoil::Topsoil: return FLinearColor(0.11f, 0.065f, 0.030f);
    case terra::ESoil::Sand: return FLinearColor(0.55f, 0.40f, 0.18f);
    case terra::ESoil::Clay: return FLinearColor(0.34f, 0.12f, 0.045f);
    case terra::ESoil::Gravel: return FLinearColor(0.23f, 0.22f, 0.20f);
    case terra::ESoil::Mud: return FLinearColor(0.055f, 0.033f, 0.018f);
    case terra::ESoil::Bedrock: return FLinearColor(0.13f, 0.14f, 0.15f);
    case terra::ESoil::CoalOre: return FLinearColor(0.012f, 0.012f, 0.015f);
    case terra::ESoil::IronOre: return FLinearColor(0.22f, 0.045f, 0.025f);
    case terra::ESoil::CopperOre: return FLinearColor(0.04f, 0.30f, 0.22f);
    case terra::ESoil::GoldOre: return FLinearColor(0.75f, 0.50f, 0.03f);
    case terra::ESoil::Rubble: return FLinearColor(0.17f, 0.17f, 0.17f);
    default: return FLinearColor::Gray;
    }
}
}

void FTerraPainter::Box(const FVector2f& Pos, const FVector2f& Size, const FLinearColor& Color, const FSlateBrush* Brush)
{
    const FSlateBrush* Used = Brush ? Brush : TerraTheme::White();
    FSlateDrawElement::MakeBox(Out, ++Layer, Geo.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), Used, ESlateDrawEffect::None,
        Color * Used->TintColor.GetSpecifiedColor()); // MakeBox does not apply the brush tint itself
}

FVector2f FTerraPainter::Text(const FVector2f& Pos, const FString& Source, int32 Size, const FLinearColor& Color, bool bBold, float Align)
{
    // French numbers use a narrow space that this font draws far too wide.
    const FString String = Source.Replace(TEXT("\u202f"), TEXT("\u00a0"));
    const FSlateFontInfo FontInfo = TerraTheme::Font(Size, bBold);
    const FVector2f Extent(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(String, FontInfo));
    const FVector2f At(Pos.X - Extent.X * Align, Pos.Y);
    // Drop shadow keeps text legible over bright scenes.
    FSlateDrawElement::MakeText(Out, ++Layer, Geo.ToPaintGeometry(Extent, FSlateLayoutTransform(At + FVector2f(1.5f, 1.5f))),
        String, FontInfo, ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, 0.85f * Color.A));
    FSlateDrawElement::MakeText(Out, ++Layer, Geo.ToPaintGeometry(Extent, FSlateLayoutTransform(At)),
        String, FontInfo, ESlateDrawEffect::None, Color);
    return Extent;
}

void FTerraPainter::Poly(const TArray<FVector2f>& Points, const FLinearColor& Color, float Thickness)
{
    FSlateDrawElement::MakeLines(Out, ++Layer, Geo.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, Thickness);
}

void FTerraPainter::Line(const FVector2f& A, const FVector2f& B, const FLinearColor& Color, float Thickness)
{
    TArray<FVector2f> Points;
    Points.Add(A);
    Points.Add(B);
    Poly(Points, Color, Thickness);
}

void FTerraPainter::Arc(const FVector2f& Centre, float Radius, float FromDeg, float ToDeg, const FLinearColor& Color, float Thickness)
{
    const int32 Steps = FMath::Max(2, FMath::CeilToInt(FMath::Abs(ToDeg - FromDeg) / 6.f));
    TArray<FVector2f> Points;
    Points.Reserve(Steps + 1);
    for (int32 i = 0; i <= Steps; ++i)
    {
        const float A = FMath::DegreesToRadians(FMath::Lerp(FromDeg, ToDeg, float(i) / Steps));
        Points.Add(Centre + FVector2f(FMath::Cos(A), FMath::Sin(A)) * Radius);
    }
    Poly(Points, Color, Thickness);
}

void FTerraPainter::Bar(const FVector2f& Pos, const FVector2f& Size, float Fraction, const FLinearColor& Fill)
{
    Box(Pos, Size, TerraTheme::Edge);
    Box(Pos, FVector2f(Size.X * FMath::Clamp(Fraction, 0.f, 1.f), Size.Y), Fill);
}

#undef LOCTEXT_NAMESPACE
