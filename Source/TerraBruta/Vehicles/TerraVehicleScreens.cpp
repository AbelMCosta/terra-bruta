// Live screens in the cab: the machine seen from the side with its real joint angles over the real ground, and the instruments.
// Everything shown is read from the core machine, the terrain and the staked grade at the moment of drawing.
// Drawn with the engine canvas into small textures, some times per second and only in the machine the local player drives.
#include "Vehicles/TerraVehicleActor.h"

#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "EngineFontServices.h"
#include "Fonts/FontCache.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/TerraGameSubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RHI.h"
#include "TerraWorldSubsystem.h"
#include "TextureResource.h"
#include "UI/TerraKeys.h"
#include "UI/TerraTheme.h"
#include "UI/TerraUiSettings.h"
#include "Vehicles/TerraVehicleParts.h"

#define LOCTEXT_NAMESPACE "TerraCab"

using terra::EPart;

namespace TerraCab
{
using V2 = FVector2f;
constexpr int32 PageSize[4][2] = { { 1024, 600 }, { 1024, 424 }, { 512, 288 }, { 600, 920 } };
constexpr float PageEvery[4] = { 0.1f, 0.066f, 0.1f, 0.25f }; // s between two drawings
const FLinearColor Glass(0.0065f, 0.0075f, 0.0085f), Cell(0.020f, 0.023f, 0.026f), Rule(0.075f, 0.080f, 0.085f), Soil(0.085f, 0.055f, 0.032f), Soft(0.33f, 0.34f, 0.33f);

// Same drawing words as FTerraPainter, on a canvas. Shapes are gathered into one triangle list between two texts.
struct FPen
{
    FCanvas& Canvas;
    TArray<FCanvasUVTri> Tris;

    explicit FPen(FCanvas& In) : Canvas(In) {}
    ~FPen() { Flush(); }

    void Flush()
    {
        if (Tris.Num() == 0) { return; }
        FCanvasTriangleItem Item(Tris, GWhiteTexture);
        Item.BlendMode = SE_BLEND_Translucent;
        Canvas.DrawItem(Item);
        Tris.Reset();
    }
    void Tri(const V2& A, const V2& B, const V2& C, const FLinearColor& Color)
    {
        FCanvasUVTri T;
        T.V0_Pos = FVector2D(A); T.V1_Pos = FVector2D(B); T.V2_Pos = FVector2D(C);
        T.V0_Color = T.V1_Color = T.V2_Color = Color;
        Tris.Add(T);
    }
    void Quad(const V2& A, const V2& B, const V2& C, const V2& D, const FLinearColor& Color) { Tri(A, B, C, Color); Tri(A, C, D, Color); }
    void Box(const V2& P, const V2& S, const FLinearColor& Color) { Quad(P, P + V2(S.X, 0.f), P + S, P + V2(0.f, S.Y), Color); }
    void Line(const V2& A, const V2& B, const FLinearColor& Color, float W)
    {
        const V2 D = (B - A).GetSafeNormal() * (0.5f * W), N(-D.Y, D.X);
        Quad(A + N - D * 0.3f, B + N + D * 0.3f, B - N + D * 0.3f, A - N - D * 0.3f, Color);
    }
    void Disc(const V2& C, float R, const FLinearColor& Color)
    {
        constexpr int32 N = 24;
        for (int32 I = 0; I < N; ++I) { Tri(C, C + Round(360.f * float(I) / N) * R, C + Round(360.f * float(I + 1) / N) * R, Color); }
    }
    static V2 Round(float Deg) { return V2(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg))); }
    void Arc(const V2& C, float R, float From, float To, const FLinearColor& Color, float W)
    {
        const int32 N = FMath::Max(1, FMath::CeilToInt(FMath::Abs(To - From) / 5.f));
        for (int32 I = 0; I < N; ++I)
        {
            const V2 A = Round(FMath::Lerp(From, To, float(I) / N)), B = Round(FMath::Lerp(From, To, float(I + 1) / N));
            Quad(C + A * (R + 0.5f * W), C + B * (R + 0.5f * W), C + B * (R - 0.5f * W), C + A * (R - 0.5f * W), Color);
        }
    }
    void Bar(const V2& P, const V2& S, float Share, const FLinearColor& Color) { Box(P, S, Rule); Box(P, V2(S.X * FMath::Clamp(Share, 0.f, 1.f), S.Y), Color); }
    // Shrinks to Room, so that a longer language stays inside its cell.
    void Text(const V2& P, const FString& Source, int32 Size, const FLinearColor& Color, float Align = 0.f, bool bBold = true, float Room = 0.f)
    {
        Flush();
        const FString String = Source.Replace(TEXT("\u202f"), TEXT("\u00a0"));
        const TSharedRef<FSlateFontMeasure> Ruler = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        FSlateFontInfo Font = TerraTheme::Font(Size, bBold);
        FVector2D Extent(Ruler->Measure(String, Font));
        const float Full = float(Extent.Y);
        if (Room > 0.f && Extent.X > Room) { Font = TerraTheme::Font(FMath::Max(8, FMath::FloorToInt(float(Size) * Room / float(Extent.X))), bBold); Extent = FVector2D(Ruler->Measure(String, Font)); }
        const TSharedPtr<FSlateFontCache> Glyphs = FEngineFontServices::Get().GetFontCache();
        if (!Glyphs) { return; }
        // The plain text item only draws fonts that are assets; the font of the interface is not one.
        FCanvasShapedTextItem Item(FVector2D(P.X - Extent.X * Align, P.Y + 0.5f * (Full - float(Extent.Y))), Glyphs->ShapeBidirectionalText(String, Font, 1.f, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::Auto), Color);
        Canvas.DrawItem(Item);
    }
};

FString Number(float Value, int32 Digits, bool bSign)
{
    FNumberFormattingOptions F;
    F.MinimumFractionalDigits = F.MaximumFractionalDigits = Digits;
    const float Unit = FMath::Pow(10.f, float(Digits)), Rounded = FMath::RoundToFloat(Value * Unit) / Unit + 0.f; // no "-0"
    return (bSign && Rounded > 0.f ? TEXT("+") : TEXT("")) + FText::AsNumber(Rounded, &F).ToString();
}
FString Height(float Metres, bool bImperial) { return bImperial ? Number(Metres * 3.28084f, 1, true) + TEXT(" ft") : Number(Metres, 2, true) + TEXT(" m"); }
FString Degrees(float Rad, int32 Digits = 0) { return Number(FMath::RadiansToDegrees(Rad), Digits, true) + TEXT("\u00B0"); }
FString Percent(float Share) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Share * 100.f)); }
FString Gear(int32 G) { return G < 0 ? TEXT("R") : G == 0 ? TEXT("N") : FString::FromInt(G); }

// What part of the plane along the machine the side view shows: x from, x to, lowest z, m.
struct FView { float X0, X1, Z0; };
FView ViewOf(ETerraVehicle Type)
{
    switch (Type)
    {
    case ETerraVehicle::Dozer: return { -4.4f, 5.4f, -1.4f };
    case ETerraVehicle::WheelLoader: return { -5.0f, 6.2f, -1.2f };
    case ETerraVehicle::Excavator: return { -4.4f, 11.2f, -4.2f };
    case ETerraVehicle::ArticulatedTruck: return { -8.0f, 6.0f, -1.3f };
    default: return { -4.0f, 4.0f, -1.0f };
    }
}
}
using namespace TerraCab;

void ATerraVehicleActor::BuildScreens()
{
    UStaticMesh* Plate = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Opaque.Widget3DPassThrough_Opaque"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    if (!Plate || !Base) { UE_LOG(LogTerra, Warning, TEXT("Screen material or plate of the engine is missing; the cab screens stay dark.")); }
    for (const FTerraScreen& S : Model->Screens)
    {
        UTextureRenderTarget2D* Image = NewObject<UTextureRenderTarget2D>(this, NAME_None, RF_Transient);
        Image->RenderTargetFormat = RTF_RGBA8_SRGB;
        Image->ClearColor = Glass;
        Image->TargetGamma = 1.f;
        Image->bAutoGenerateMips = true;
        Image->InitAutoFormat(PageSize[S.Page][0], PageSize[S.Page][1]);
        Image->UpdateResourceImmediate(true);
        ScreenImages.Add(Image);
        UMaterialInstanceDynamic* Mid = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
        if (Mid) { Mid->SetTextureParameterValue(TEXT("SlateUI"), Image); }
        ScreenMaterials.Add(Mid);

        const int32 F = PartIndex(S.Frame, 0);
        UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(this);
        M->SetupAttachment(PartMeshes.IsValidIndex(F) ? static_cast<USceneComponent*>(PartMeshes[F]) : Root.Get());
        M->SetMobility(EComponentMobility::Movable);
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetGenerateOverlapEvents(false);
        M->SetCastShadow(false);
        M->SetStaticMesh(Plate);
        if (Mid) { M->SetMaterial(0, Mid); }
        // The plate lies in XY with its image running along +X and down +Y; it must face along Z.
        const FQuat Face = FRotator(S.Tilt, S.Yaw, S.Roll).Quaternion();
        const FVector Out = Face.GetForwardVector(), Right = -Face.GetRightVector(), Down = -Face.GetUpVector();
        M->SetRelativeTransform(FTransform(FMatrix(Right, Down, Out, FVector::ZeroVector).ToQuat(), FVector(S.Centre) * 100.0 + Out * 0.25, FVector(S.Half.X * 2.0, S.Half.Y * 2.0, 1.0)));
        M->SetVisibility(false);
        M->RegisterComponent();
        AddInstanceComponent(M);
        ScreenMeshes.Add(M);
    }
}

void ATerraVehicleActor::UpdateScreens(float Dt)
{
    if (GUsingNullRHI || !Model || Model->Screens.Num() == 0) { return; }
    const terra::VehicleTelemetry T = Machine->Telemetry();
    const bool bOn = IsLocallyControlled() && Driver() && T.engineRunning;
    if (bOn && ScreenMeshes.Num() == 0) { BuildScreens(); }
    for (UStaticMeshComponent* M : ScreenMeshes) { if (M->IsVisible() != bOn) { M->SetVisibility(bOn); } }
    if (!bOn) { return; }

    const UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    const terra::ITerrain& Ground = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain();
    const bool bImperial = UTerraUiSettings::Get().bImperial;
    const FLinearColor Bone = TerraTheme::Text, Amber = TerraTheme::Accent, Good = TerraTheme::Good, Bad = TerraTheme::Bad;
    const bool bBlade = VehicleType == ETerraVehicle::Dozer, bExcavator = VehicleType == ETerraVehicle::Excavator, bLoader = VehicleType == ETerraVehicle::WheelLoader, bTruck = VehicleType == ETerraVehicle::ArticulatedTruck, bRoller = VehicleType == ETerraVehicle::Compactor;
    const float MaxRpm = VehicleType == ETerraVehicle::DirtBike ? 11000.f : 2400.f;

    for (int32 Index = 0; Index < Model->Screens.Num(); ++Index)
    {
        const int32 Page = Model->Screens[Index].Page;
        ScreenTimer[Index] -= Dt;
        if (ScreenTimer[Index] > 0.f) { continue; }
        ScreenTimer[Index] = PageEvery[Page] * (Index == 0 ? 1.f : 1.07f); // not both in one frame, most of the time
        FTextureRenderTargetResource* Target = ScreenImages[Index]->GameThread_GetRenderTargetResource();
        if (!Target) { continue; }
        const double Start = FPlatformTime::Seconds();
        // Bright by day, dimmed at night like a real display.
        const float Sun = Game ? FMath::SmoothStep(-0.1f, 0.25f, FMath::Sin((Game->TimeOfDay() - 6.f) / 12.f * UE_PI)) : 1.f;
        const float Shine = FMath::Lerp(0.045f, 1.1f, Sun);
        if (ScreenMaterials[Index]) { ScreenMaterials[Index]->SetVectorParameterValue(TEXT("TintColorAndOpacity"), FLinearColor(Shine, Shine, Shine, 1.f)); }

        FCanvas Canvas(Target, nullptr, FGameTime::GetTimeSinceAppStart(), GetWorld()->GetFeatureLevel());
        Canvas.Clear(Glass);
        {
            FPen P(Canvas);
            if (Page == 1)
            {
                // Two round instruments with the speed between them, and two bars.
                const auto Dial = [&](const V2& C, float Share, float Red, const FString& Value, const FString& Name)
                {
                    P.Arc(C, 128.f, 140.f, 400.f, Rule, 20.f);
                    if (Red < 1.f) { P.Arc(C, 144.f, 140.f + 260.f * Red, 400.f, Bad, 7.f); }
                    P.Arc(C, 128.f, 140.f, 140.f + 260.f * FMath::Clamp(Share, 0.004f, 1.f), Share > Red ? Bad : Amber, 20.f);
                    for (int32 I = 0; I <= 6; ++I) { const V2 D = FPen::Round(140.f + 260.f * float(I) / 6.f); P.Line(C + D * 98.f, C + D * 114.f, Bone, 5.f); }
                    P.Text(C + V2(0.f, -44.f), Value, 40, Bone, 0.5f, true, 170.f);
                    P.Text(C + V2(0.f, 26.f), Name, 17, Soft, 0.5f, true, 170.f);
                };
                Dial(V2(180.f, 196.f), T.rpm / MaxRpm, 0.88f, FString::FromInt(FMath::RoundToInt(T.rpm / 10.f) * 10), LOCTEXT("Rpm", "rpm").ToString());
                Dial(V2(844.f, 196.f), T.hydraulicPressure, 0.95f, Percent(T.hydraulicPressure), LOCTEXT("Hydraulics", "HIDRÁULICO").ToString());
                P.Text(V2(512.f, 52.f), TerraTheme::Speed(T.speed, bImperial).ToString(), 84, Bone, 0.5f);
                P.Text(V2(512.f, 190.f), TerraTheme::SpeedUnit(bImperial).ToString(), 20, Soft, 0.5f);
                P.Box(V2(462.f, 238.f), V2(100.f, 84.f), Cell);
                P.Text(V2(512.f, 242.f), Gear(T.gear), 46, Amber, 0.5f);
                const auto Row = [&](float X, const FText& Name, float Share, const FLinearColor& Color)
                {
                    P.Text(V2(X, 340.f), Name.ToString(), 18, Soft, 0.f, true, 300.f);
                    P.Text(V2(X + 430.f, 340.f), Percent(Share), 20, Bone, 1.f);
                    P.Bar(V2(X, 382.f), V2(430.f, 18.f), Share, Color);
                };
                Row(40.f, LOCTEXT("Fuel", "COMBUSTÍVEL"), T.fuel, T.fuel < 0.15f ? Bad : Good);
                Row(554.f, LOCTEXT("Engine", "CARGA DO MOTOR"), T.engineLoad, T.engineLoad > 0.95f ? Bad : Amber);
            }
            else if (Page == 2)
            {
                P.Bar(V2(16.f, 16.f), V2(480.f, 30.f), T.rpm / MaxRpm, T.rpm > 0.88f * MaxRpm ? Bad : Amber);
                P.Text(V2(300.f, 58.f), TerraTheme::Speed(T.speed, bImperial).ToString(), 84, Bone, 1.f);
                P.Text(V2(312.f, 150.f), TerraTheme::SpeedUnit(bImperial).ToString(), 18, Soft);
                P.Text(V2(440.f, 62.f), Gear(T.gear), 64, Amber, 0.5f);
                P.Text(V2(16.f, 218.f), LOCTEXT("Fuel", "COMBUSTÍVEL").ToString(), 14, Soft, 0.f, true, 190.f);
                P.Bar(V2(216.f, 224.f), V2(280.f, 26.f), T.fuel, T.fuel < 0.15f ? Bad : Good);
            }
            else
            {
                // ---- side view: the plane that stands on the heading of the machine (of the house, for an excavator) ----
                const bool bTall = Page == 3; // drawing between the numbers
                const float Left = bTall ? 0.f : 424.f, W = 600.f, H = bTall ? (bLoader ? 280.f : 340.f) : 420.f, Top = bTall ? 150.f : 44.f; // numbers on the left, nearest to the road ahead
                FView View = ViewOf(VehicleType);
                if (bTall && bLoader) { View = { -5.6f, 7.0f, -0.5f }; } // room for the raised bucket
                if (bTall && bExcavator) // more sky than ground, until the bucket digs deep
                {
                    const int32 B = PartIndex(EPart::Bucket, 0);
                    const float Low = B == INDEX_NONE ? 0.f : float(PartMeshes[B]->GetComponentTransform().TransformPosition(FVector(Model->Edge) * 100.0).Z - GetActorLocation().Z) * 0.01f;
                    View.Z0 = FMath::Min(-2.2f, Low - 0.7f);
                }
                const float Scale = W / (View.X1 - View.X0);
                const FVector Origin = GetActorLocation(), Ahead = SeatTransform().GetRotation().GetForwardVector().GetSafeNormal2D();
                const auto At = [&](const FVector& World) { return V2(Left + (float(FVector::DotProduct(World - Origin, Ahead)) * 0.01f - View.X0) * Scale, Top + H - (float(World.Z - Origin.Z) * 0.01f - View.Z0) * Scale); };
                const auto Inside = [&](V2 Q) { return V2(FMath::Clamp(Q.X, Left, Left + W), FMath::Clamp(Q.Y, Top, Top + H)); };
                const FLinearColor Body = FMath::Lerp(PaintColor, Bone, 0.12f);

                // Ground as it is now, and the staked grade over it.
                constexpr int32 Steps = 44;
                V2 Before = V2::ZeroVector, GradeBefore = V2::ZeroVector;
                bool bGradeBefore = false;
                for (int32 I = 0; I <= Steps; ++I)
                {
                    const FVector Q = Origin + Ahead * (100.0 * FMath::Lerp(View.X0, View.X1, float(I) / Steps));
                    terra::Vec3 K = TerraUnits::ToCore(Q), Point, Normal;
                    K.z = Ground.HeightAt(K.x, K.y);
                    const V2 Now = Inside(At(FVector(Q.X, Q.Y, K.z * 100.0)));
                    if (I > 0)
                    {
                        P.Quad(Before, Now, V2(Now.X, Top + H), V2(Before.X, Top + H), Soil);
                        P.Line(Before, Now, FLinearColor(0.42f, 0.29f, 0.17f), 5.f);
                    }
                    const bool bGrade = GradeAt(K, Point, Normal);
                    if (bGrade)
                    {
                        const float Z = Point.z - (Normal.x * (K.x - Point.x) + Normal.y * (K.y - Point.y)) / Normal.z;
                        const V2 G = Inside(At(FVector(Q.X, Q.Y, Z * 100.0)));
                        if (bGradeBefore) { P.Line(GradeBefore, G, Good, 5.f); }
                        GradeBefore = G;
                    }
                    bGradeBefore = bGrade;
                    Before = Now;
                }
                // Machine: the side outline of each part, where the part is drawn now.
                const auto Tracks = [&]
                {
                    if (!Model->Track.bUsed) { return; }
                    const FTerraTrack& K = Model->Track;
                    const FTransform& Base = GetActorTransform();
                    const float R = K.Radius + K.Grouser;
                    const V2 A = At(Base.TransformPosition(FVector(-K.HalfLength, 0.0, R) * 100.0)), B = At(Base.TransformPosition(FVector(K.HalfLength, 0.0, R) * 100.0));
                    for (int32 Pass = 0; Pass < 2; ++Pass)
                    {
                        const FLinearColor Tone = Pass == 0 ? FLinearColor(0.10f, 0.10f, 0.105f) : FLinearColor(0.030f, 0.032f, 0.034f);
                        const float Q = R * Scale * (Pass == 0 ? 1.f : 0.72f);
                        P.Disc(A, Q, Tone);
                        P.Disc(B, Q, Tone);
                        P.Line(A, B, Tone, 2.f * Q);
                    }
                };
                for (int32 Pass = 0; Pass < 3; ++Pass) // frame, then wheels, then what works
                {
                    for (int32 I = 0; I < Model->Parts.Num(); ++I)
                    {
                        if (Pass == 1 && I == 0) { Tracks(); }
                        const FTerraPartMesh& M = *Model->Parts[I];
                        const bool bRound = M.Part == EPart::Wheel || M.Part == EPart::Drum;
                        const bool bWork = M.Part == EPart::Blade || M.Part == EPart::Ripper || M.Part == EPart::Arm || M.Part == EPart::Bucket || M.Part == EPart::Boom || M.Part == EPart::Stick || M.Part == EPart::Bed;
                        if (M.Side.Num() == 0 || (bRound ? 1 : bWork ? 2 : 0) != Pass) { continue; }
                        const FTransform& Where = PartMeshes[I]->GetComponentTransform();
                        if (bRound)
                        {
                            float R = 0.f;
                            for (const FVector2f& S : M.Side) { if (S.Y > -1.e8f) { R = FMath::Max(R, S.Y); } }
                            const V2 C = At(Where.GetLocation());
                            P.Disc(C, R * Scale, FLinearColor(0.10f, 0.10f, 0.105f));
                            P.Disc(C, R * Scale * 0.52f, Body * 0.6f);
                            continue;
                        }
                        const bool bTip = M.Part == EPart::Bucket || M.Part == EPart::Blade || M.Part == EPart::Bed || M.Part == EPart::Ripper;
                        FLinearColor Tone = bTip ? Bone : bWork ? Amber : Body * (M.Part == EPart::Cab || M.Part == EPart::RearFrame ? 0.75f : 0.6f);
                        Tone.A = 1.f;
                        for (int32 K = 0; K < M.Side.Num(); ++K)
                        {
                            const FVector2f S = M.Side[K];
                            if (S.X > S.Y) { continue; }
                            const double X0 = M.SideFrom + M.SideStep * float(K), X1 = X0 + M.SideStep * 1.06;
                            P.Quad(At(Where.TransformPosition(FVector(X0, 0.0, S.X) * 100.0)), At(Where.TransformPosition(FVector(X0, 0.0, S.Y) * 100.0)),
                                   At(Where.TransformPosition(FVector(X1, 0.0, S.Y) * 100.0)), At(Where.TransformPosition(FVector(X1, 0.0, S.X) * 100.0)), Tone);
                        }
                    }
                }

                // ---- the cutting edge ----
                const int32 Tool = PartIndex(bBlade ? EPart::Blade : EPart::Bucket, 0);
                float Above = 0.f, Off = 0.f, Far = 0.f;
                bool bGrade = false;
                if (Tool != INDEX_NONE)
                {
                    const FVector Edge = PartMeshes[Tool]->GetComponentTransform().TransformPosition(FVector(Model->Edge) * 100.0);
                    const terra::Vec3 K = TerraUnits::ToCore(Edge);
                    const float Floor = Ground.HeightAt(K.x, K.y);
                    Above = K.z - Floor;
                    Far = float(FVector::DotProduct(Edge - Origin, Ahead)) * 0.01f;
                    terra::Vec3 Point, Normal;
                    bGrade = GradeAt(K, Point, Normal);
                    if (bGrade) { Off = K.z - (Point.z - (Normal.x * (K.x - Point.x) + Normal.y * (K.y - Point.y)) / Normal.z); }
                    const V2 A = Inside(At(Edge)), B = Inside(At(FVector(Edge.X, Edge.Y, Floor * 100.0)));
                    if ((A - B).Size() > 10.f) { P.Line(A, B, Amber, 4.f); P.Line(B - V2(12.f, 0.f), B + V2(12.f, 0.f), Amber, 4.f); }
                    P.Disc(A, 9.f, Amber);
                }

                if (bTall)
                {
                    // Three figures to read at a glance, the machine between them, and one quiet line.
                    constexpr float In = 28.f, End = 572.f;
                    const auto Figure = [&](float Y, const FText& Name, const FString& Value, const FLinearColor& Color)
                    {
                        P.Text(V2(In, Y + 40.f), Name.ToString(), 32, Soft, 0.f, true, 196.f);
                        P.Text(V2(End, Y), Value, 80, Color, 1.f, true, 316.f);
                    };
                    P.Box(V2(0.f, 0.f), V2(600.f, Top), Glass);
                    P.Box(V2(0.f, Top + H), V2(600.f, 920.f - Top - H), Glass);
                    P.Line(V2(0.f, Top), V2(600.f, Top), Rule, 3.f);
                    P.Line(V2(0.f, Top + H), V2(600.f, Top + H), Rule, 3.f);
                    P.Line(V2(In, bLoader ? 566.f : 632.f), V2(End, bLoader ? 566.f : 632.f), Rule, 2.f);
                    const auto Small = [&](int32 Place, const FText& Name, const FString& Value, const FLinearColor& Color)
                    {
                        const float X = Place == 0 ? In : Place == 1 ? 214.f : 402.f;
                        P.Text(V2(X, 800.f), Name.ToString(), 22, Soft, 0.f, true, 170.f);
                        P.Text(V2(X, 832.f), Value, 40, Color, 0.f, true, 170.f);
                    };
                    const FText OnWord = LOCTEXT("AutoOn", "LIGADO"), OffWord = LOCTEXT("AutoOff", "DESLIGADO");
                    const FString Pace = TerraTheme::Speed(T.speed, bImperial).ToString() + TEXT(" ") + TerraTheme::SpeedUnit(bImperial).ToString(), Weight = TerraTheme::Mass(T.loadMass, bImperial).ToString();
                    if (Tool != INDEX_NONE)
                    {
                        const bool bDeep = Above < -0.02f, bLevel = FMath::Abs(Off) < 0.05f;
                        const FLinearColor Tone = !bGrade ? Soft : bLevel ? Good : Amber;
                        const float GradeY = bLoader ? 574.f : 506.f;
                        if (bLoader) // the height of the edge is what the driver looks for
                        {
                            P.Text(V2(In, 58.f), (bDeep ? LOCTEXT("TabDepth", "PROFUNDIDADE") : LOCTEXT("TabHeight", "ALTURA")).ToString(), 32, Soft, 0.f, true, 160.f);
                            P.Text(V2(End, 4.f), Height(FMath::Abs(Above), bImperial).Replace(TEXT("+"), TEXT("")), 112, bDeep ? Amber : Bone, 1.f, true, 360.f);
                        }
                        else { Figure(14.f, bDeep ? LOCTEXT("TabDepth", "PROFUNDIDADE") : LOCTEXT("TabHeight", "ALTURA"), Height(FMath::Abs(Above), bImperial).Replace(TEXT("+"), TEXT("")), bDeep ? Amber : Bone); }
                        Figure(GradeY, LOCTEXT("TabGrade", "ATÉ À COTA"), bGrade ? Height(FMath::Abs(Off), bImperial).Replace(TEXT("+"), TEXT("")) : FString(TEXT("\u2013")), Tone);
                        if (bGrade && !bLevel) // which way the edge has to go
                        {
                            const float Way = Off > 0.f ? 1.f : -1.f;
                            const V2 C(In + 34.f, GradeY + 28.f);
                            P.Tri(C + V2(-24.f, -15.f * Way), C + V2(24.f, -15.f * Way), C + V2(0.f, 17.f * Way), Tone);
                        }
                    }
                    if (bBlade)
                    {
                        const FLinearColor Lamp = !IsAutoGrade() ? Soft : Grading.bWaiting || Grading.Ease > 0.02f ? Amber : Good;
                        P.Box(V2(0.f, 636.f), V2(14.f, 148.f), IsAutoGrade() ? Lamp : Rule);
                        Figure(640.f, FText::Format(LOCTEXT("TabLevel", "NÍVEL [{0}]"), TerraKeys::Label(ETerraKey::Grade)), GradingWord().ToString(), IsAutoGrade() ? Lamp : Bone);
                        P.Text(V2(In, 748.f), GradingNote().ToString(), 26, Lamp, 0.f, true, End - In);
                        Small(0, LOCTEXT("TabForce", "FORÇA"), FString::Printf(TEXT("%d kN"), FMath::RoundToInt(T.bladeForce / 1000.f)), Bone);
                        Small(2, LOCTEXT("TabSpeed", "VELOCIDADE"), Pace, Bone);
                    }
                    else if (bExcavator)
                    {
                        Figure(640.f, LOCTEXT("TabReach", "ALCANCE"), Height(Far, bImperial).Replace(TEXT("+"), TEXT("")), Bone);
                        P.Bar(V2(In, 764.f), V2(End - In, 14.f), Far / (View.X1 - 1.f), Amber);
                        Small(0, LOCTEXT("Load", "CARGA"), Weight, T.loadFraction > 1.f ? Bad : Bone);
                        Small(2, FText::Format(LOCTEXT("TabLevel", "NÍVEL [{0}]"), TerraKeys::Label(ETerraKey::Grade)), (Level.on ? OnWord : OffWord).ToString(), Level.on ? Good : Soft);
                    }
                    else if (bLoader)
                    {
                        const FLinearColor Tone = T.loadFraction > 1.f ? Bad : Bone;
                        Figure(434.f, LOCTEXT("Load", "CARGA"), Weight, Tone);
                        P.Bar(V2(In, 540.f), V2(End - In, 16.f), T.loadFraction, T.loadFraction > 1.f ? Bad : Amber);
                        P.Line(V2(In, 678.f), V2(End, 678.f), Rule, 2.f);
                        P.Box(V2(0.f, 684.f), V2(14.f, 100.f), Level.on ? Good : Rule);
                        Figure(684.f, FText::Format(LOCTEXT("TabLevel", "NÍVEL [{0}]"), TerraKeys::Label(ETerraKey::Grade)), (Level.on ? OnWord : OffWord).ToString(), Level.on ? Good : Bone);
                        Small(0, LOCTEXT("TabSpeed", "VELOCIDADE"), Pace, Bone);
                        Small(2, LOCTEXT("Roll", "LATERAL"), Degrees(-T.roll), FMath::Abs(T.roll) > 0.26f ? Bad : Bone);
                    }
                    else if (bRoller)
                    {
                        // Vibration first: whether it runs decides if a pass counts for much.
                        P.Box(V2(0.f, 0.f), V2(14.f, Top), bTool ? Good : Rule);
                        P.Text(V2(In, 6.f), FText::Format(LOCTEXT("TabVibration", "VIBRAÇÃO [{0}]"), TerraKeys::Label(ETerraKey::Tool)).ToString(), 32, Soft, 0.f, true, End - In);
                        P.Text(V2(In, 34.f), (bTool ? LOCTEXT("On", "LIGADA") : LOCTEXT("Off", "DESLIGADA")).ToString(), 84, bTool ? Good : Bone, 0.f, true, End - In);
                        constexpr float Least = 0.6f; // what a road mission asks of earth
                        const int32 Drum = PartIndex(EPart::Drum, 0);
                        const terra::Vec3 K = TerraUnits::ToCore(Drum == INDEX_NONE ? Origin : PartMeshes[Drum]->GetComponentLocation());
                        const float Dense = Ground.Sample(K.x, K.y).compaction, Mark = FMath::Lerp(In, End, Least);
                        const FLinearColor Tone = Dense >= Least ? Good : Amber;
                        Figure(506.f, LOCTEXT("TabCompaction", "COMPACTAÇÃO"), Percent(Dense), Tone);
                        P.Bar(V2(In, 666.f), V2(End - In, 34.f), Dense, Tone);
                        P.Box(V2(Mark - 4.f, 650.f), V2(8.f, 66.f), Bone);
                        P.Text(V2(Mark, 720.f), LOCTEXT("TabLeast", "MÍNIMO").ToString() + TEXT(" ") + Percent(Least), 40, Bone, 0.5f, true, 400.f);
                        Small(0, LOCTEXT("TabSpeed", "VELOCIDADE"), Pace, Bone);
                        Small(2, LOCTEXT("Roll", "LATERAL"), Degrees(-T.roll), FMath::Abs(T.roll) > 0.26f ? Bad : Bone);
                    }
                    Small(1, LOCTEXT("Fuel", "COMBUSTÍVEL"), Percent(T.fuel), T.fuel < 0.15f ? Bad : Bone);
                }
                else
                {
                // ---- frame, heading, numbers ----
                P.Box(V2(0.f, 0.f), V2(1024.f, Top), Cell);
                P.Box(V2(0.f, Top), V2(Left, H), Glass);
                P.Box(V2(0.f, Top + H), V2(1024.f, 600.f - Top - H), Glass);
                P.Text(V2(16.f, 5.f), TerraTheme::VehicleName(VehicleType).ToString(), 18, Soft, 0.f, true, Left - 24.f);
                P.Text(V2(1008.f, 0.f), TerraTheme::Speed(T.speed, bImperial).ToString() + TEXT(" ") + TerraTheme::SpeedUnit(bImperial).ToString() + TEXT("   ") + Gear(T.gear), 26, Bone, 1.f);
                P.Text(V2(690.f, 6.f), FString::Printf(TEXT("%d rpm"), FMath::RoundToInt(T.rpm / 10.f) * 10), 18, Soft, 1.f);
                // Two big figures to read at a glance, and a small one below.
                constexpr float X = 12.f, Wide = 400.f;
                const auto Panel = [&](int32 Row, const FText& Name, const FString& Value, const FLinearColor& Color, const FString& Note, const FLinearColor& NoteColor, float Bar = -1.f)
                {
                    const bool bBig = Row < 2;
                    const float Y = Top + 8.f + float(Row) * 162.f, Tall = bBig ? 156.f : 88.f;
                    P.Box(V2(X, Y), V2(Wide, Tall), Cell);
                    P.Text(V2(X + 12.f, Y + 3.f), Name.ToString(), 18, Soft, 0.f, true, bBig ? Wide - 24.f : 180.f);
                    if (!bBig)
                    {
                        P.Text(V2(X + Wide - 12.f, Y + 6.f), Value, 32, Color, 1.f, true, 180.f);
                        if (Bar >= 0.f) { P.Bar(V2(X + 12.f, Y + 64.f), V2(Wide - 24.f, 14.f), Bar, NoteColor); }
                        return;
                    }
                    P.Text(V2(X + 10.f, Y + 22.f), Value, 62, Color, 0.f, true, Wide - 20.f);
                    if (Bar >= 0.f) { P.Bar(V2(X + 12.f, Y + 126.f), V2(Wide - 24.f, 18.f), Bar, NoteColor); }
                    else { P.Text(V2(X + 12.f, Y + 116.f), Note, 22, NoteColor, 0.f, true, Wide - 24.f); }
                };
                if (Tool != INDEX_NONE)
                {
                    const FText State = FMath::Abs(Above) < 0.02f ? LOCTEXT("AtGround", "no solo") : Above > 0.f ? LOCTEXT("AboveGround", "acima do solo") : LOCTEXT("InGround", "dentro do solo");
                    Panel(0, bBlade ? LOCTEXT("BladeEdge", "GUME DA LÂMINA") : LOCTEXT("BucketEdge", "GUME DO BALDE"), Height(Above, bImperial), Above < -0.02f ? Amber : Bone, State.ToString(), Soft);
                    const bool bOn2 = FMath::Abs(Off) < 0.05f;
                    Panel(1, LOCTEXT("ToGrade", "EM RELAÇÃO À COTA"), bGrade ? Height(Off, bImperial) : FString(TEXT("\u2013")), bGrade ? (bOn2 ? Good : Bone) : Soft,
                          (!bGrade ? LOCTEXT("NoStakes", "sem estacas aqui") : bOn2 ? LOCTEXT("OnGrade", "na cota") : Off > 0.f ? LOCTEXT("OverGrade", "acima da cota") : LOCTEXT("UnderGrade", "abaixo da cota")).ToString(), bGrade && !bOn2 ? Amber : bGrade ? Good : Soft);
                }
                else if (bTruck)
                {
                    const int32 Bed = PartIndex(EPart::Bed, 0);
                    const float Angle = Bed == INDEX_NONE ? 0.f : FMath::DegreesToRadians(float(PartMeshes[Bed]->GetRelativeRotation().Pitch));
                    Panel(0, LOCTEXT("BedAngle", "ÂNGULO DA CAIXA"), Degrees(FMath::Abs(Angle)).Replace(TEXT("+"), TEXT("")), Bone, (FMath::Abs(Angle) < 0.03f ? LOCTEXT("BedDown", "caixa em baixo") : LOCTEXT("BedUp", "caixa levantada")).ToString(), FMath::Abs(Angle) < 0.03f ? Good : Amber);
                    Panel(1, LOCTEXT("Hydraulics", "HIDRÁULICO"), Percent(T.hydraulicPressure), Bone, FString(), Amber, T.hydraulicPressure);
                }
                else if (bRoller)
                {
                    const int32 Drum = PartIndex(EPart::Drum, 0);
                    const terra::Vec3 K = TerraUnits::ToCore(Drum == INDEX_NONE ? Origin : PartMeshes[Drum]->GetComponentLocation());
                    const float Dense = Ground.Sample(K.x, K.y).compaction;
                    Panel(0, LOCTEXT("Compaction", "COMPACTAÇÃO DO SOLO"), Percent(Dense), Bone, FString(), Good, Dense);
                    Panel(1, LOCTEXT("Vibration", "VIBRAÇÃO"), (bTool ? LOCTEXT("On", "LIGADA") : LOCTEXT("Off", "DESLIGADA")).ToString(), bTool ? Good : Soft, FText::Format(LOCTEXT("VibrationKey", "tecla {0}"), TerraKeys::Label(ETerraKey::Tool)).ToString(), Soft);
                }
                if (bBlade) { Panel(2, LOCTEXT("BladeForce", "FORÇA NA LÂMINA"), FString::Printf(TEXT("%d kN"), FMath::RoundToInt(T.bladeForce / 1000.f)), Bone, FString(), T.hydraulicPressure > 0.95f ? Bad : Amber, T.bladeForce / 250000.f); }
                else if (bRoller) { Panel(2, LOCTEXT("Engine", "CARGA DO MOTOR"), Percent(T.engineLoad), Bone, FString(), Amber, T.engineLoad); }
                else { Panel(2, LOCTEXT("Load", "CARGA"), TerraTheme::Mass(T.loadMass, bImperial).ToString(), Bone, FString(), T.loadFraction > 1.f ? Bad : Good, T.loadFraction); }

                // Bottom row: attitude, fuel, and the automatic help in big letters.
                constexpr float Y = 472.f, Low = 600.f - Y - 8.f, Each = 172.f, Gap = 6.f, Help = 1000.f - 3.f * Each - 2.f * Gap; // the help first: the right hand can cover the far corner
                const auto Tilt = [&](float Xx, const FText& Name, float Rad, float Limit)
                {
                    P.Box(V2(Xx, Y), V2(Each, Low), Cell);
                    P.Text(V2(Xx + 10.f, Y + 3.f), Name.ToString(), 16, Soft, 0.f, true, Each - 20.f);
                    P.Text(V2(Xx + 10.f, Y + 24.f), Degrees(Rad, 1), 34, FMath::Abs(Rad) > Limit ? Bad : Bone, 0.f, true, Each - 20.f);
                    const V2 C(Xx + 0.5f * Each, Y + 100.f), D(FMath::Cos(Rad) * 66.f, -FMath::Sin(Rad) * 66.f);
                    P.Line(C - V2(66.f, 0.f), C + V2(66.f, 0.f), Rule, 4.f);
                    P.Line(C - D, C + D, FMath::Abs(Rad) > Limit ? Bad : Amber, 7.f);
                };
                Tilt(12.f + Help, LOCTEXT("Pitch", "AO COMPRIDO"), T.pitch, 0.45f);
                Tilt(12.f + Help + Each + Gap, LOCTEXT("Roll", "LATERAL"), -T.roll, 0.35f);
                const float Xf = 12.f + Help + 2.f * (Each + Gap);
                P.Box(V2(Xf, Y), V2(Each, Low), Cell);
                P.Text(V2(Xf + 10.f, Y + 3.f), LOCTEXT("Fuel", "COMBUSTÍVEL").ToString(), 16, Soft, 0.f, true, Each - 20.f);
                P.Text(V2(Xf + 10.f, Y + 24.f), Percent(T.fuel), 34, T.fuel < 0.15f ? Bad : Bone, 0.f, true, Each - 20.f);
                P.Bar(V2(Xf + 10.f, Y + 92.f), V2(Each - 20.f, 16.f), T.fuel, T.fuel < 0.15f ? Bad : Good);
                constexpr float Xa = 12.f, Wa = Help - Gap;
                P.Box(V2(Xa, Y), V2(Wa, Low), Cell);
                if (bBlade || bExcavator)
                {
                    const bool bAuto = bBlade ? IsAutoGrade() : Level.on, bIdle = bBlade && (Grading.bWaiting || Grading.Ease > 0.02f);
                    const FLinearColor Lamp = !bAuto ? Soft : bIdle ? Amber : Good;
                    P.Box(V2(Xa, Y), V2(14.f, Low), bAuto ? Lamp : Rule);
                    P.Text(V2(Xa + 26.f, Y + 3.f), (bBlade ? LOCTEXT("AutoBlade", "NIVELAMENTO AUTOMÁTICO") : LOCTEXT("AutoBucket", "BALDE NIVELADO")).ToString(), 16, Soft, 0.f, true, Wa - 38.f);
                    P.Text(V2(Xa + 26.f, Y + 22.f), (bBlade ? GradingWord() : bAuto ? LOCTEXT("AutoOn", "LIGADO") : LOCTEXT("AutoOff", "DESLIGADO")).ToString(), 44, bAuto ? Lamp : Bone, 0.f, true, Wa - 38.f);
                    P.Text(V2(Xa + 26.f, Y + 90.f), (bBlade ? GradingNote() : FText::Format(LOCTEXT("AutoKey", "tecla {0}"), TerraKeys::Label(ETerraKey::Grade))).ToString(), 20, bAuto ? Lamp : Soft, 0.f, true, Wa - 38.f);
                }
                else
                {
                    P.Text(V2(Xa + 18.f, Y + 3.f), LOCTEXT("Slip", "PATINAGEM").ToString(), 16, Soft, 0.f, true, Wa - 30.f);
                    P.Text(V2(Xa + 18.f, Y + 18.f), Percent(FMath::Clamp(FMath::Abs(T.slip), 0.f, 1.f)), 44, FMath::Abs(T.slip) > 0.3f ? Bad : Bone);
                    P.Bar(V2(Xa + 18.f, Y + 92.f), V2(Wa - 30.f, 16.f), FMath::Abs(T.slip), FMath::Abs(T.slip) > 0.3f ? Bad : Amber);
                }
                P.Line(V2(Left, Top), V2(Left, Top + H), Rule, 3.f);
                P.Line(V2(Left, Top + H + 1.f), V2(1024.f, Top + H + 1.f), Rule, 3.f);
                }
            }
        }
        Canvas.Flush_GameThread(true);
        ScreenImages[Index]->UpdateResourceImmediate(false); // fills the smaller copies used from farther away
        ScreenSeconds += FPlatformTime::Seconds() - Start;
        ++ScreenCount;
    }
}

#undef LOCTEXT_NAMESPACE
