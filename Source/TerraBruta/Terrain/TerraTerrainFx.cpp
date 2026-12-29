// Dust and tread prints. Both are visual only.
#include "Terrain/TerraTerrainActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "TerraWorldSubsystem.h"
#include "Vehicles/TerraVehicleActor.h"

namespace
{
constexpr int32 kMaxPuffs = 512;
constexpr int32 kPrintSections = 8, kQuadsPerSection = 512;
constexpr float kPrintLift = 0.012f;   // m above the soil
static_assert(kMaxPuffs <= kQuadsPerSection, "dust shares the quad index buffer");

// Dry colour per soil, linear. The same values are the base colours in MATERIALS.md.
FLinearColor DustTint(uint8 Soil)
{
    switch (static_cast<terra::ESoil>(Soil))
    {
    case terra::ESoil::Sand: return FLinearColor(0.52f, 0.42f, 0.28f);
    case terra::ESoil::Clay: return FLinearColor(0.46f, 0.35f, 0.24f);
    case terra::ESoil::Gravel:
    case terra::ESoil::Rubble:
    case terra::ESoil::Bedrock: return FLinearColor(0.40f, 0.38f, 0.35f);
    case terra::ESoil::CoalOre: return FLinearColor(0.05f, 0.05f, 0.05f);
    case terra::ESoil::IronOre: return FLinearColor(0.35f, 0.15f, 0.09f);
    case terra::ESoil::CopperOre: return FLinearColor(0.20f, 0.30f, 0.24f);
    case terra::ESoil::GoldOre: return FLinearColor(0.42f, 0.36f, 0.24f);
    case terra::ESoil::Mud: return FLinearColor(0.16f, 0.11f, 0.07f);
    default: return FLinearColor(0.45f, 0.36f, 0.25f); // only dry earth raises dust, and that is pale
    }
}
// Pressed soil in a tread print, linear: the soils of Tools/Editor/palette.py with its tone for worked soil,
// so that a print is the ground around it, only darker in the pattern.
FLinearColor PrintTint(uint8 Soil, float Moisture)
{
    const auto Base = [Soil]
    {
        switch (static_cast<terra::ESoil>(Soil))
        {
        case terra::ESoil::Sand: return FLinearColor(0.195f, 0.132f, 0.080f);
        case terra::ESoil::Clay: return FLinearColor(0.150f, 0.090f, 0.058f);
        case terra::ESoil::Gravel: return FLinearColor(0.240f, 0.200f, 0.155f);
        case terra::ESoil::Rubble:
        case terra::ESoil::Bedrock: return FLinearColor(0.320f, 0.262f, 0.198f);
        case terra::ESoil::CoalOre: return FLinearColor(0.030f, 0.028f, 0.028f);
        case terra::ESoil::IronOre: return FLinearColor(0.280f, 0.100f, 0.050f);
        case terra::ESoil::CopperOre: return FLinearColor(0.140f, 0.230f, 0.180f);
        case terra::ESoil::GoldOre: return FLinearColor(0.340f, 0.270f, 0.160f);
        case terra::ESoil::Mud: return FLinearColor(0.070f, 0.042f, 0.024f);
        default: return FLinearColor(0.072f, 0.042f, 0.024f);
        }
    };
    return Base() * FMath::Lerp(0.80f, 0.40f, FMath::SmoothStep(0.15f, 0.75f, Moisture));
}
// A print lies on ground a wheel can stand on: no longer when an edge of it has been cut away.
bool LiesFlat(const FVector* P)
{
    for (int32 K = 0; K < 4; ++K)
    {
        for (int32 M = K + 1; M < 4; ++M) { if (FMath::Abs(P[K].Z - P[M].Z) > 0.6 * FVector::Dist2D(P[K], P[M])) { return false; } }
    }
    return true;
}
bool IsDusty(const terra::TerrainSample& S)
{
    return S.moisture < 0.3f && S.grass < 0.3f && S.waterDepth < 0.002f && S.soil != terra::ESoil::Mud;
}
float ContactWidth(terra::EVehicle Type, terra::EPart Part) // m
{
    if (Part == terra::EPart::Drum) { return 2.1f; }
    switch (Type)
    {
    case terra::EVehicle::DirtBike: return 0.11f;
    case terra::EVehicle::Trailer: return 0.30f;
    case terra::EVehicle::ArticulatedTruck: return 0.68f;
    case terra::EVehicle::WheelLoader: return 0.62f;
    default: return 0.56f;
    }
}
}

void ATerraTerrainActor::SetupFx()
{
    DustMesh = NewMesh(TEXT("Dust"), DustMaterial, false);
    PrintMesh = NewMesh(TEXT("Prints"), PrintMaterial, false);
    for (int32 S = 1; S < kPrintSections; ++S) { PrintMesh->SetMaterial(S, PrintMaterial); }
    DustMesh->SetVisibility(false);
    DustMesh->SetTranslucentSortPriority(1); // the lake behind a fall was drawn over its mist

    for (int32 Q = 0; Q < kQuadsPerSection; ++Q)
    {
        const int32 B = Q * 4;
        QuadTriangles.Append({B, B + 2, B + 1, B + 1, B + 2, B + 3});
    }
    PrintQuads.SetNum(kPrintSections * kQuadsPerSection);
    PrintData.SetNum(kPrintSections);
    PrintDirty.Init(false, kPrintSections);
    for (FTerraMeshData& D : PrintData)
    {
        D.SetNum(kQuadsPerSection * 4);
        for (int32 I = 0; I < D.Position.Num(); ++I)
        {
            D.Position[I] = FVector::ZeroVector;
            D.Normal[I] = FVector::UpVector;
            D.UV0[I] = D.UV1[I] = D.UV2[I] = D.UV3[I] = FVector2D::ZeroVector;
            D.Color[I] = FColor(0, 0, 0, 0);
        }
    }
}

void ATerraTerrainActor::AddPuff(const FVector& Pos, const FVector& Vel, float Size, float Alpha, uint8 Soil, bool bWisp)
{
    if (Puffs.Num() >= kMaxPuffs) { return; }
    FDustPuff P;
    P.Pos = Pos;
    P.Vel = Vel + FVector(Fx.FRandRange(-30.f, 30.f), Fx.FRandRange(-30.f, 30.f), Fx.FRandRange(10.f, 60.f));
    P.Tint = DustTint(Soil);
    P.Age = 0.f;
    P.Life = Fx.FRandRange(1.5f, 4.f);
    P.Size = Size;
    P.Alpha = Alpha;
    // A wisp is a thin torn streak instead of a ball, short lived, and does not rise by itself.
    P.Stretch = bWisp ? Fx.FRandRange(1.8f, 3.6f) : 1.f;
    P.Lean = bWisp ? Fx.FRandRange(-0.5f, 0.5f) : 0.f;
    if (bWisp) { P.Vel.Z -= Fx.FRandRange(10.f, 60.f); P.Life = Fx.FRandRange(0.8f, 2.2f); P.Size *= Fx.FRandRange(0.6f, 1.3f); }
    Puffs.Add(P);
}

// Drops and mist where the stream falls: thrown up with the flow, falling back within a second.
void ATerraTerrainActor::EmitSpray(float Dt, const FVector& View)
{
    constexpr double kSprayFar = 6500.0; // cm
    constexpr int32 kMaxSpray = 220;
    int32 Live = 0;
    for (const FDustPuff& P : Puffs) { Live += P.bWater; }
    // What is near gets most of the drops: a flood that pours down a hillside would use them all up out of sight.
    const auto Share = [&View](const FChunk& C) { return C.Spray.Num() == 0 ? 0.f : FMath::Min(C.Spray.Num(), 16) * FMath::Square(float(FMath::Clamp(1.0 - (FVector::Dist(C.Spray[0].Pos, View) - 1000.0) / kSprayFar, 0.0, 1.0))) * (FVector::DistSquared(C.Spray[0].Pos, View) < FMath::Square(2500.0) ? 4.f : 1.f); };
    float All = 0.f;
    for (const FChunk& C : Chunks) { All += Share(C); }
    if (All <= 0.f) { return; }
    for (const FChunk& C : Chunks)
    {
        const float Mine = Share(C);
        if (Mine <= 0.f) { continue; }
        SprayCarry += FMath::Min(Mine / All * 210.f, C.Spray.Num() * 14.f) * Dt;
        for (; SprayCarry >= 1.f; SprayCarry -= 1.f)
        {
            const FSpray& S1 = C.Spray[Fx.RandHelper(C.Spray.Num())];
            const FSpray& S2 = C.Spray[Fx.RandHelper(C.Spray.Num())];
            const FSpray& S = S1.Power > S2.Power ? S1 : S2; // more where it falls hardest
            if (Live >= kMaxSpray || Puffs.Num() >= kMaxPuffs || FVector::DistSquared(S.Pos, View) > FMath::Square(kSprayFar)) { continue; }
            // A quad of drops shows a whole burst of them, torn along its way; mist hangs over the place and drifts off.
            const bool bMist = Fx.FRand() < 0.28f;
            FDustPuff P;
            P.bWater = true;
            P.Pos = S.Pos + FVector(Fx.FRandRange(-20.f, 20.f), Fx.FRandRange(-20.f, 20.f), bMist ? 22.f : 10.f);
            P.Vel = S.Flow * (bMist ? Fx.FRandRange(0.15f, 0.45f) : Fx.FRandRange(0.4f, 0.95f)) + FVector(Fx.FRandRange(-45.f, 45.f), Fx.FRandRange(-45.f, 45.f), (bMist ? Fx.FRandRange(50.f, 130.f) : Fx.FRandRange(130.f, 330.f)) * (0.45f + 0.55f * S.Power));
            P.Tint = FMath::Lerp(FLinearColor(0.96f, 0.94f, 0.89f), S.Tint * 5.f, bMist ? 0.22f : 0.38f);
            P.Age = 0.f;
            P.Life = bMist ? Fx.FRandRange(1.0f, 1.9f) : Fx.FRandRange(0.45f, 0.8f);
            P.Size = (bMist ? Fx.FRandRange(26.f, 50.f) : Fx.FRandRange(18.f, 34.f)) * (0.6f + 0.4f * S.Power) * float(1.0 + FVector::Dist(S.Pos, View) / 5000.0); // fewer and larger far away
            P.Alpha = bMist ? 0.24f : 1.f;
            P.Stretch = bMist ? 1.f : Fx.FRandRange(1.3f, 1.9f);
            P.Lean = Fx.FRandRange(-0.3f, 0.3f);
            Puffs.Add(P);
            ++Live;
            ++Cost.Drops;
        }
    }
}

void ATerraTerrainActor::UpdateDust(float Dt, const FVector& View)
{
    const FVector Wind(70.0, 35.0, 0.0);
    EmitSpray(Dt, View);
    const terra::ITerrain& T = World->Terrain();
    for (const TWeakObjectPtr<ATerraVehicleActor>& Weak : World->Vehicles())
    {
        const ATerraVehicleActor* Vehicle = Weak.Get();
        const terra::IVehicle* Core = Vehicle ? Vehicle->Core() : nullptr;
        if (!Core) { continue; }
        const terra::Transform Model = Core->ModelTransform();
        if (FVector::DistSquared(TerraUnits::ToUE(Model.pos), View) > FMath::Square(15000.0)) { continue; }
        const terra::VehicleTelemetry Tm = Core->Telemetry();
        const float Drive = FMath::Abs(Tm.speed) + 3.f * FMath::Abs(Tm.slip);
        if (Drive < 1.5f) { continue; }
        // Rolling raises dust in proportion to distance and speed; spinning adds it through EmitGrains.
        const std::vector<terra::PartPose>& Parts = Core->Parts();
        float& Travelled = RoadDust.FindOrAdd(Vehicle->GetUniqueID());
        for (const terra::PartPose& Part : Parts)
        {
            if (Part.part != terra::EPart::Wheel && Part.part != terra::EPart::TrackLeft && Part.part != terra::EPart::TrackRight) { continue; }
            const terra::Vec3 P = Model.ToWorld(terra::Vec3(Part.local.pos.x - 0.5f, Part.local.pos.y, 0.f));
            const terra::TerrainSample S = T.Sample(P.x, P.y);
            if (!IsDusty(S) || FMath::Abs(P.z - S.height) > 0.5f) { continue; }
            const float Dry = 1.f - S.moisture / 0.3f;
            Travelled += Drive * Dt * Dry * FMath::Min(Drive / 4.f, 2.f);
            if (Travelled < 1.6f) { continue; }
            Travelled = 0.f;
            AddPuff(TerraUnits::ToUE(terra::Vec3(P.x, P.y, S.height + 0.15f)), FVector::ZeroVector, 35.f + 5.f * Drive,
                FMath::Clamp(Dry * 0.04f * Drive, 0.03f, 0.45f), static_cast<uint8>(S.soil));
        }
    }
    for (int32 I = Puffs.Num() - 1; I >= 0; --I)
    {
        FDustPuff& P = Puffs[I];
        P.Age += Dt;
        if (P.Age >= P.Life) { Puffs.RemoveAtSwap(I); continue; }
        if (P.bWater)
        {
            if (P.Stretch > 1.f) { P.Vel.Z -= 900.f * Dt; } else { P.Vel = FMath::VInterpTo(P.Vel, Wind * 0.6, Dt, 1.5f); }
            P.Pos += P.Vel * Dt;
            P.Size += (P.Stretch > 1.f ? 22.f : 38.f) * Dt;
            continue;
        }
        P.Vel = FMath::VInterpTo(P.Vel, Wind, Dt, 1.6f); // drag towards the wind
        P.Pos += P.Vel * Dt;
        P.Size += (P.Stretch > 1.f ? 22.f : 45.f) * Dt;
    }
    if (Puffs.Num() == 0) { DustMesh->SetVisibility(false); return; }

    // Camera-facing quads, far ones first so that they blend correctly.
    Puffs.Sort([&View](const FDustPuff& A, const FDustPuff& B) { return FVector::DistSquared(A.Pos, View) > FVector::DistSquared(B.Pos, View); });
    Data.SetNum(kQuadsPerSection * 4);
    for (int32 Q = 0; Q < kQuadsPerSection; ++Q)
    {
        const FDustPuff& P = Puffs[FMath::Min(Q, Puffs.Num() - 1)];
        const FVector To = (View - P.Pos).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
        const FVector Right = FVector::CrossProduct(FVector::UpVector, To).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
        const FVector Up = FVector::CrossProduct(To, Right);
        // Streaks lie along their way across the picture.
        FVector Long = Up, Wide = Right;
        if (P.Stretch > 1.f)
        {
            const double Angle = FMath::Atan2(FVector::DotProduct(P.Vel, Right), FVector::DotProduct(P.Vel, Up)) + P.Lean;
            Long = Up * FMath::Cos(Angle) + Right * FMath::Sin(Angle);
            Wide = Right * FMath::Cos(Angle) - Up * FMath::Sin(Angle);
        }
        const double Size = Q < Puffs.Num() ? P.Size : 0.0;
        const float Gone = P.Age / P.Life, Fade = P.bWater ? FMath::Min(P.Age * 25.f, 1.f) * (1.f - Gone * Gone) : FMath::Min(P.Age * 6.f, 1.f) * FMath::Square(1.f - Gone);
        FColor Color = P.Tint.ToFColor(false);
        Color.A = uint8(FMath::Clamp(P.Alpha * Fade, 0.f, 1.f) * 255.f);
        for (int32 K = 0; K < 4; ++K)
        {
            const int32 I = Q * 4 + K;
            const double U = K & 1, V = K >> 1;
            Data.Position[I] = P.Pos + Wide * ((U * 2.0 - 1.0) * Size) + Long * ((1.0 - V * 2.0) * Size * P.Stretch);
            Data.Normal[I] = To;
            Data.UV0[I] = FVector2D(U, V);
            Data.UV1[I] = FVector2D(P.Age / P.Life, P.Life); // Life is a stable random number per puff
            Data.UV2[I] = FVector2D(P.bWater ? 1.0 : 0.0, P.Stretch > 1.f ? 0.0 : 1.0); // spray; mist or drops
            Data.UV3[I] = FVector2D::ZeroVector;
            Data.Color[I] = Color;
        }
    }
    Data.Upload(DustMesh, 0, QuadTriangles);
    DustMesh->SetVisibility(true);
}

void ATerraTerrainActor::LayPrint(uint64 Key, const FVector& Centre, float Width, float Kind)
{
    // Centre is in core metres. A quad is laid each 25 cm of travel and follows the soil.
    const terra::ITerrain& T = World->Terrain();
    FPrintTrail& Trail = Trails.FindOrAdd(Key);
    if (!Trail.bValid || FVector::DistSquared2D(Trail.Centre, Centre) > 4.0)
    {
        Trail.Centre = Trail.Left = Trail.Right = Centre;
        Trail.bValid = true;
        Trail.Along = -1.f; // no edge yet
        return;
    }
    FVector Dir = Centre - Trail.Centre;
    Dir.Z = 0.0;
    const double Length = Dir.Size();
    if (Length < 0.25) { return; }
    Dir /= Length;
    const auto Ground = [&T](FVector P) { P.Z = T.HeightAt(float(P.X), float(P.Y)) + kPrintLift; return P; };
    const FVector Side(-Dir.Y, Dir.X, 0.0);
    const FVector Left = Ground(Centre - Side * (Width * 0.5)), Right = Ground(Centre + Side * (Width * 0.5));
    const bool bEdge = Trail.Along >= 0.f;
    const FVector OldLeft = bEdge ? Trail.Left : Ground(Trail.Centre - Side * (Width * 0.5));
    const FVector OldRight = bEdge ? Trail.Right : Ground(Trail.Centre + Side * (Width * 0.5));
    const FVector Middle = (Trail.Centre + Centre) * 0.5;
    const float From = FMath::Max(Trail.Along, 0.f), To = From + float(Length);
    Trail.Centre = Centre;
    Trail.Left = Left;
    Trail.Right = Right;
    Trail.Along = To > 1000.f ? 0.f : To;

    const terra::TerrainSample S = T.Sample(float(Centre.X), float(Centre.Y));
    if (S.grass > 0.05f) { FlattenGrass(Middle, Dir, Width); }
    if (S.soil == terra::ESoil::Bedrock || S.waterDepth > 0.02f) { return; }
    // Damp fine soil takes the clearest print; dry gravel hardly any.
    const float Fine = S.soil == terra::ESoil::Gravel ? 0.3f : 1.f;
    const float Strength = Fine * FMath::Clamp(0.35f + 1.2f * S.moisture + 2.f * S.looseDepth, 0.f, 1.f) * (1.f - 0.7f * S.grass);

    // Vertex order: 0 old left, 1 new left, 2 old right, 3 new right; the triangles face up.
    const FVector Corner[4] = {OldLeft, Left, OldRight, Right};
    if (!LiesFlat(Corner)) { return; }
    FColor Tint = PrintTint(static_cast<uint8>(S.soil), S.moisture).ToFColor(false);
    Tint.A = uint8(FMath::Clamp(Strength, 0.f, 1.f) * 255.f);
    const int32 Q = PrintHead;
    PrintHead = (PrintHead + 1) % PrintQuads.Num();
    FPrintQuad& Quad = PrintQuads[Q];
    Quad.CoreX = float(Middle.X);
    Quad.CoreY = float(Middle.Y);
    Quad.Height = T.HeightAt(Quad.CoreX, Quad.CoreY);
    Quad.bLive = true;
    const int32 Section = Q / kQuadsPerSection, B = (Q % kQuadsPerSection) * 4;
    FTerraMeshData& D = PrintData[Section];
    const FVector Normal = TerraUnits::DirToUE(S.normal);
    for (int32 K = 0; K < 4; ++K)
    {
        D.Position[B + K] = Corner[K] * 100.0;
        D.Normal[B + K] = Normal;
        D.UV0[B + K] = FVector2D(K < 2 ? 0.0 : 1.0, (K & 1) ? To : From);
        D.UV1[B + K] = FVector2D(Kind, Width);
        D.UV2[B + K] = FVector2D(Dir.X, Dir.Y);
        D.UV3[B + K] = FVector2D(S.moisture, 0.0);
        D.Color[B + K] = Tint;
    }
    PrintDirty[Section] = true;
}

void ATerraTerrainActor::UpdatePrints()
{
    const terra::ITerrain& T = World->Terrain();
    for (const TWeakObjectPtr<ATerraVehicleActor>& Weak : World->Vehicles())
    {
        const ATerraVehicleActor* Vehicle = Weak.Get();
        const terra::IVehicle* Core = Vehicle ? Vehicle->Core() : nullptr;
        if (!Core) { continue; }
        const terra::Transform Model = Core->ModelTransform();
        for (const terra::PartPose& Part : Core->Parts())
        {
            const bool bTrack = Part.part == terra::EPart::TrackLeft || Part.part == terra::EPart::TrackRight;
            if (!bTrack && Part.part != terra::EPart::Wheel && Part.part != terra::EPart::Drum) { continue; }
            terra::Vec3 Local(Part.local.pos.x, Part.local.pos.y, 0.f);
            if (bTrack && FMath::Abs(Local.y) < 0.1f) { Local.y = Part.part == terra::EPart::TrackLeft ? -1.f : 1.f; }
            const terra::Vec3 P = Model.ToWorld(Local);
            const uint64 Key = (uint64(Vehicle->GetUniqueID()) << 16) | (uint64(Part.part) << 8) | uint64(Part.index);
            if (FMath::Abs(P.z - T.HeightAt(P.x, P.y)) > 0.35f) // in the air
            {
                if (FPrintTrail* Trail = Trails.Find(Key)) { Trail->bValid = false; }
                continue;
            }
            LayPrint(Key, FVector(P.x, P.y, 0.0), ContactWidth(Core->Type(), Part.part), bTrack ? 1.f : (Part.part == terra::EPart::Drum ? 2.f : 0.f));
        }
    }
    // Prints follow small settlements of the soil and disappear when it is dug or buried.
    for (int32 K = 0; K < 192; ++K)
    {
        const int32 Q = PrintCheck;
        PrintCheck = (PrintCheck + 1) % PrintQuads.Num();
        FPrintQuad& P = PrintQuads[Q];
        if (!P.bLive) { continue; }
        const float H = T.HeightAt(P.CoreX, P.CoreY), Off = H - P.Height;
        const int32 Section = Q / kQuadsPerSection, B = (Q % kQuadsPerSection) * 4;
        FTerraMeshData& D = PrintData[Section];
        // The corners too: a cut may pass beside the middle.
        FVector Now[4];
        double Most = FMath::Abs(Off);
        for (int32 V = 0; V < 4; ++V)
        {
            Now[V] = D.Position[B + V];
            const double Was = Now[V].Z;
            Now[V].Z = (T.HeightAt(float(Now[V].X * 0.01), float(Now[V].Y * 0.01)) + kPrintLift) * 100.0;
            Most = FMath::Max(Most, FMath::Abs(Now[V].Z - Was) * 0.01);
        }
        if (Most < 0.004) { continue; }
        P.bLive = Most < 0.07 && LiesFlat(Now);
        P.Height = H;
        for (int32 V = 0; V < 4; ++V) { D.Position[B + V] = P.bLive ? Now[V] : Now[0]; }
        PrintDirty[Section] = true;
    }
    for (int32 S = 0; S < kPrintSections; ++S)
    {
        if (!PrintDirty[S]) { continue; }
        PrintDirty[S] = false;
        PrintData[S].Upload(PrintMesh, S, QuadTriangles);
        break; // one section per frame
    }
}
