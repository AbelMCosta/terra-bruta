#include "STerraMap.h"

#include "TerraHUD.h"
#include "TerraTheme.h"

#include "Game/TerraGameSubsystem.h"
#include "TerraWorldSubsystem.h"
#include "Vehicles/TerraVehicleActor.h"

#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/SBoxPanel.h"

#define LOCTEXT_NAMESPACE "TerraMap"

namespace
{
constexpr int32 MapRes = 1024;

UTerraWorldSubsystem* RunningSim(const ATerraHUD* Hud)
{
    UWorld* World = Hud ? Hud->GetWorld() : nullptr;
    UTerraWorldSubsystem* Sim = World ? World->GetSubsystem<UTerraWorldSubsystem>() : nullptr;
    return Sim && Sim->IsRunning() ? Sim : nullptr;
}

FText PoiName(terra::MapPoi::Type Type)
{
    switch (Type)
    {
    case terra::MapPoi::Depot: return LOCTEXT("Depot", "Estaleiro");
    case terra::MapPoi::Shop: return LOCTEXT("ShopPoi", "Loja");
    case terra::MapPoi::SellPoint: return LOCTEXT("Sell", "Venda");
    case terra::MapPoi::Crusher: return LOCTEXT("Crusher", "Britadeira");
    case terra::MapPoi::Cliff: return LOCTEXT("Cliff", "Falésia");
    case terra::MapPoi::Bog: return LOCTEXT("Bog", "Pântano");
    case terra::MapPoi::TrackSite: return LOCTEXT("Track", "Pista");
    case terra::MapPoi::OreDeposit: return LOCTEXT("Ore", "Jazida");
    case terra::MapPoi::WetGround: return LOCTEXT("WetGround", "Argila molhada");
    case terra::MapPoi::DryGround: return LOCTEXT("DryGround", "Terra seca");
    case terra::MapPoi::SandGround: return LOCTEXT("SandGround", "Areal");
    case terra::MapPoi::GravelPit: return LOCTEXT("GravelPit", "Cascalheira");
    case terra::MapPoi::StonyGround: return LOCTEXT("StonyGround", "Terreno pedregoso");
    default: return FText::GetEmpty();
    }
}
}

void STerraMapView::Construct(const FArguments& InArgs)
{
    Hud = InArgs._Hud;
    SetClipping(EWidgetClipping::ClipToBounds);
    ForceVolatile(true);

    Pixels.Init(FColor(22, 24, 26, 255), MapRes * MapRes);
    Texture.Reset(UTexture2D::CreateTransient(MapRes, MapRes, PF_B8G8R8A8));
    if (Texture.IsValid())
    {
        Texture->SRGB = true;
        Texture->UpdateResource();
        Upload(0, MapRes);
        Brush.SetResourceObject(Texture.Get());
        Brush.ImageSize = FVector2D(MapRes, MapRes);
    }
    CentreOnPlayer();
}

void STerraMapView::Upload(int32 FirstRow, int32 NumRows)
{
    if (!Texture.IsValid() || NumRows <= 0)
    {
        return;
    }
    // The render thread reads these later, so it gets its own copy.
    const SIZE_T Bytes = SIZE_T(NumRows) * MapRes * sizeof(FColor);
    uint8* Copy = static_cast<uint8*>(FMemory::Malloc(Bytes));
    FMemory::Memcpy(Copy, Pixels.GetData() + FirstRow * MapRes, Bytes);
    FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, FirstRow, 0, 0, MapRes, NumRows);
    Texture->UpdateTextureRegions(0, 1, Region, MapRes * sizeof(FColor), sizeof(FColor), Copy,
        [](uint8* Data, const FUpdateTextureRegion2D* Regions)
        {
            FMemory::Free(Data);
            delete Regions;
        });
}

void STerraMapView::RefreshTexture(double BudgetSeconds)
{
    UTerraWorldSubsystem* Sim = RunningSim(Hud.Get());
    if (!Sim)
    {
        return;
    }
    const terra::ITerrain& Terrain = Sim->Terrain();
    const terra::Vec3 Origin = Terrain.Origin();
    const float SizeX = (Terrain.CellsX() - 1) * Terrain.CellSize();
    const float SizeY = (Terrain.CellsY() - 1) * Terrain.CellSize();
    const terra::Vec3 Sun = terra::Normalize(terra::Vec3(0.5f, -0.6f, 0.62f));
    const double End = FPlatformTime::Seconds() + BudgetSeconds;
    const int32 First = NextRow;

    do
    {
        const float X = Origin.x + SizeX * (1.f - (NextRow + 0.5f) / MapRes);
        for (int32 Col = 0; Col < MapRes; ++Col)
        {
            const float Y = Origin.y + SizeY * (Col + 0.5f) / MapRes;
            const terra::TerrainSample S = Terrain.Sample(X, Y);
            FLinearColor Color = TerraTheme::SoilColor(S.soil);
            Color = FMath::Lerp(Color, FLinearColor(0.045f, 0.16f, 0.025f), S.grass * 0.85f);
            Color = FMath::Lerp(Color, FLinearColor(0.30f, 0.27f, 0.22f), S.compaction * 0.55f); // roads stand out
            Color *= 1.f - 0.3f * S.moisture;
            const float Shade = 0.35f + 1.0f * FMath::Max(0.f, terra::Dot(S.normal, Sun));
            Color *= Shade * FMath::Clamp(1.f + (S.height - Origin.z) * 0.01f, 0.7f, 1.35f);
            if (S.waterDepth > 0.02f)
            {
                Color = FMath::Lerp(Color, TerraTheme::Water, FMath::Clamp(0.5f + S.waterDepth, 0.f, 0.95f));
                if (((Col + NextRow) / 5) % 3 == 0) { Color *= 1.5f; } // hatching: water without relying on colour
            }
            Color.A = 1.f;
            Pixels[NextRow * MapRes + Col] = Color.ToFColor(true);
        }
        ++NextRow;
    } while (NextRow < MapRes && FPlatformTime::Seconds() < End);

    Upload(First, NextRow - First);
    if (NextRow >= MapRes)
    {
        NextRow = 0;
    }
}

FVector2f STerraMapView::ToImage(const FVector& World) const
{
    UTerraWorldSubsystem* Sim = RunningSim(Hud.Get());
    if (!Sim)
    {
        return FVector2f(0.5f, 0.5f);
    }
    const terra::ITerrain& Terrain = Sim->Terrain();
    const terra::Vec3 Origin = Terrain.Origin();
    const float SizeX = (Terrain.CellsX() - 1) * Terrain.CellSize();
    const float SizeY = (Terrain.CellsY() - 1) * Terrain.CellSize();
    return FVector2f((float(World.Y * 0.01) - Origin.y) / SizeY, 1.f - (float(World.X * 0.01) - Origin.x) / SizeX);
}

void STerraMapView::CentreOnPlayer()
{
    const APlayerController* PC = Hud.IsValid() ? Hud->GetOwningPlayerController() : nullptr;
    if (PC && PC->GetPawn())
    {
        Centre = ToImage(PC->GetPawn()->GetActorLocation());
    }
}

void STerraMapView::ZoomBy(float Factor)
{
    Zoom = FMath::Clamp(Zoom * Factor, 1.f, 8.f);
}

void STerraMapView::Tick(const FGeometry& Geo, const double CurrentTime, const float DeltaTime)
{
    RefreshTexture(0.003);
}

int32 STerraMapView::OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Culling, FSlateWindowElementList& Out,
    int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
    FTerraPainter P(Geo, Out, LayerId);
    const FVector2f Size = Geo.GetLocalSize();
    P.Box(FVector2f::ZeroVector, Size, TerraTheme::Ink);

    const float Side = FMath::Min(Size.X, Size.Y) * Zoom;
    const FVector2f Corner = Size * 0.5f - Centre * Side;
    if (Texture.IsValid())
    {
        P.Box(Corner, FVector2f(Side, Side), FLinearColor::White, &Brush);
    }

    ATerraHUD* Owner = Hud.Get();
    UTerraWorldSubsystem* Sim = RunningSim(Owner);
    if (Sim)
    {
        const auto Place = [this, Corner, Side](const FVector& World) { return Corner + ToImage(World) * Side; };
        const auto Ring = [&P](const FVector2f& At, float Radius, int32 Sides, const FLinearColor& Color)
        {
            P.Arc(At, Radius, -90.f, 270.f, TerraTheme::Ink, 5.f);
            TArray<FVector2f> Points;
            for (int32 i = 0; i <= Sides; ++i)
            {
                const float A = (float(i) / Sides) * 2.f * PI - HALF_PI;
                Points.Add(At + FVector2f(FMath::Cos(A), FMath::Sin(A)) * Radius);
            }
            P.Poly(Points, Color, 2.5f);
        };

        // Digging areas: a dotted outline of their real size, each in the colour of its ground. Their edges are uneven on
        // purpose, so the ring only frames them.
        for (const terra::MapPoi& Poi : Sim->Pois())
        {
            if (Poi.type < terra::MapPoi::WetGround) { continue; }
            const FVector2f At = Place(TerraUnits::ToUE(Poi.pos));
            const float Radius = (Place(TerraUnits::ToUE(Poi.pos + terra::Vec3(0.f, Poi.radius, 0.f))) - At).Size();
            for (int32 I = 0; I < 18; ++I)
            {
                P.Arc(At, Radius, I * 20.f, I * 20.f + 11.f, TerraTheme::Ink, 4.f);
                P.Arc(At, Radius, I * 20.f, I * 20.f + 11.f, TerraTheme::Text, 1.8f);
            }
            P.Text(At - FVector2f(0.f, 8.f), PoiName(Poi.type).ToString(), TerraTheme::Caption, TerraTheme::Text, true, 0.5f);
        }
        // Points of interest: squares. Machines: triangles. Missions: stars of five sides. Stakes: small crosses.
        for (const terra::MapPoi& Poi : Sim->Pois())
        {
            if (Poi.type >= terra::MapPoi::WetGround) { continue; }
            const FVector2f At = Place(TerraUnits::ToUE(Poi.pos));
            Ring(At, 8.f, 4, TerraTheme::Text);
            const FText Name = Poi.type == terra::MapPoi::OreDeposit ? TerraTheme::SoilName(Poi.ore) : PoiName(Poi.type);
            P.Text(At + FVector2f(0.f, 9.f), Name.ToString(), TerraTheme::Caption, TerraTheme::Text, false, 0.5f);
        }
        for (const TWeakObjectPtr<ATerraVehicleActor>& Vehicle : Sim->Vehicles())
        {
            if (!Vehicle.IsValid()) { continue; }
            const FVector2f At = Place(Vehicle->GetActorLocation());
            Ring(At, 8.f, 3, TerraTheme::Accent);
            if (Zoom > 2.f)
            {
                P.Text(At + FVector2f(0.f, 9.f), TerraTheme::VehicleName(Vehicle->VehicleType).ToString(), TerraTheme::Caption, TerraTheme::Accent, false, 0.5f);
            }
        }
        if (const UTerraGameSubsystem* Game = Owner->Game())
        {
            for (const FTransform& Stake : Game->GradeStakes())
            {
                const FVector2f At = Place(Stake.GetLocation());
                P.Line(At + FVector2f(-4.f, -4.f), At + FVector2f(4.f, 4.f), TerraTheme::Text);
                P.Line(At + FVector2f(-4.f, 4.f), At + FVector2f(4.f, -4.f), TerraTheme::Text);
            }
            for (const FTerraMission& Mission : Game->Missions())
            {
                if (Mission.State != ETerraMissionState::Active || Mission.Location.IsZero()) { continue; }
                const FVector2f At = Place(Mission.Location);
                Ring(At, 14.f, 5, TerraTheme::Good);
                P.Text(At + FVector2f(0.f, -34.f), Mission.Title.ToString(), TerraTheme::Body, TerraTheme::Good, true, 0.5f);
            }
        }
        const APlayerController* PC = Owner->GetOwningPlayerController();
        if (PC && PC->GetPawn())
        {
            const FVector2f At = Place(PC->GetPawn()->GetActorLocation());
            const float Yaw = FMath::DegreesToRadians(float(PC->GetPawn()->GetActorRotation().Yaw));
            const FVector2f Fwd(FMath::Sin(Yaw), -FMath::Cos(Yaw));
            const FVector2f Right(-Fwd.Y, Fwd.X);
            TArray<FVector2f> Arrow = { At + Fwd * 18.f, At - Fwd * 10.f + Right * 11.f, At - Fwd * 4.f,
                At - Fwd * 10.f - Right * 11.f, At + Fwd * 18.f };
            P.Poly(Arrow, TerraTheme::Ink, 6.f);
            P.Poly(Arrow, FLinearColor::White, 3.f);
        }
    }
    else
    {
        P.Text(Size * 0.5f, LOCTEXT("NoMap", "Mapa indisponível").ToString(), TerraTheme::Head, TerraTheme::Text, true, 0.5f);
    }

    P.Text(FVector2f(14.f, 10.f), TEXT("N"), TerraTheme::Head, TerraTheme::Accent, true);
    P.Text(FVector2f(14.f, Size.Y - 28.f),
        LOCTEXT("Help", "Arrastar/setas: mover   |   Roda, +/-, LB/RB: zoom   |   C / X: centrar").ToString(),
        TerraTheme::Caption, TerraTheme::Text);
    if (HasKeyboardFocus())
    {
        P.Box(FVector2f::ZeroVector, Size, FLinearColor::White, TerraTheme::FocusBrush());
    }
    return P.Layer;
}

FReply STerraMapView::OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Event)
{
    bDragging = true;
    return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this), EFocusCause::Mouse);
}

FReply STerraMapView::OnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& Event)
{
    bDragging = false;
    return FReply::Handled().ReleaseMouseCapture();
}

FReply STerraMapView::OnMouseMove(const FGeometry& Geo, const FPointerEvent& Event)
{
    if (!bDragging || !HasMouseCapture())
    {
        return FReply::Unhandled();
    }
    const FVector2f Size = Geo.GetLocalSize();
    const float Side = FMath::Min(Size.X, Size.Y) * Zoom;
    const float Scale = FMath::Max(0.01f, Geo.GetAccumulatedLayoutTransform().GetScale());
    const FVector2f Delta(Event.GetCursorDelta());
    Centre = FVector2f(FMath::Clamp(Centre.X - Delta.X / (Scale * Side), 0.f, 1.f), FMath::Clamp(Centre.Y - Delta.Y / (Scale * Side), 0.f, 1.f));
    return FReply::Handled();
}

FReply STerraMapView::OnMouseWheel(const FGeometry& Geo, const FPointerEvent& Event)
{
    ZoomBy(Event.GetWheelDelta() > 0.f ? 1.25f : 0.8f);
    return FReply::Handled();
}

FReply STerraMapView::OnKeyDown(const FGeometry& Geo, const FKeyEvent& Event)
{
    const FKey Key = Event.GetKey();
    if (Key == EKeys::Add || Key == EKeys::Equals || Key == EKeys::Gamepad_RightShoulder) { ZoomBy(1.25f); return FReply::Handled(); }
    if (Key == EKeys::Subtract || Key == EKeys::Hyphen || Key == EKeys::Gamepad_LeftShoulder) { ZoomBy(0.8f); return FReply::Handled(); }
    if (Key == EKeys::C || Key == EKeys::Gamepad_FaceButton_Left) { CentreOnPlayer(); return FReply::Handled(); }
    return SLeafWidget::OnKeyDown(Geo, Event); // turns arrows into OnNavigation
}

FNavigationReply STerraMapView::OnNavigation(const FGeometry& Geo, const FNavigationEvent& Event)
{
    const float Step = 0.06f / Zoom;
    switch (Event.GetNavigationType())
    {
    case EUINavigation::Left: Centre.X -= Step; break;
    case EUINavigation::Right: Centre.X += Step; break;
    case EUINavigation::Up: Centre.Y -= Step; break;
    case EUINavigation::Down: Centre.Y += Step; break;
    default: return SLeafWidget::OnNavigation(Geo, Event);
    }
    Centre = FVector2f(FMath::Clamp(Centre.X, 0.f, 1.f), FMath::Clamp(Centre.Y, 0.f, 1.f));
    return FNavigationReply::Stop();
}

void STerraMap::Construct(const FArguments& InArgs, ATerraHUD* InHud)
{
    Hud = InHud;
    SAssignNew(View, STerraMapView).Hud(InHud);
    FirstFocus = View;
    BuildFrame(InHud, LOCTEXT("Title", "MAPA"), View.ToSharedRef(), FVector2D(1400.0, 960.0));
}

#undef LOCTEXT_NAMESPACE
