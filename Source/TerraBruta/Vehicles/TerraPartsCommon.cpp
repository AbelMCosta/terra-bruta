// Pieces shared by several machines.
#include "Vehicles/TerraVehicleParts.h"

const FTerraMesh& TerraTrackShoe(ETerraVehicle Type)
{
    static TUniquePtr<FTerraMesh> Cache[int32(ETerraVehicle::Count)];
    static FCriticalSection Guard;
    const FTerraVehicleModel& V = TerraVehicleModel(Type);
    FScopeLock Lock(&Guard);
    TUniquePtr<FTerraMesh>& Shoe = Cache[int32(Type)];
    if (!Shoe)
    {
        Shoe = MakeUnique<FTerraMesh>();
        TerraParts::TrackShoe(*Shoe, V.Track);
        Shoe->Finish();
    }
    return *Shoe;
}

static void TakeSide(FTerraPartMesh& P)
{
    constexpr int32 Slices = 48;
    FBox Box(ForceInit);
    for (const FTerraVehSection& S : P.Mesh.Sections) { for (const FVector& Q : S.Pos) { Box += Q; } }
    if (!Box.IsValid) { return; }
    P.SideFrom = float(Box.Min.X) * 0.01f;
    P.SideStep = FMath::Max(float(Box.GetSize().X) * 0.01f / float(Slices), 0.002f);
    P.Side.Init(FVector2f(1.e9f, -1.e9f), Slices);
    for (const FTerraVehSection& S : P.Mesh.Sections)
    {
        for (int32 I = 0; I + 2 < S.Tri.Num(); I += 3) // whole triangles, or long plates would leave gaps
        {
            FBox T(ForceInit);
            for (int32 K = 0; K < 3; ++K) { T += S.Pos[S.Tri[I + K]] * 0.01; }
            const int32 A = FMath::Clamp(int32((float(T.Min.X) - P.SideFrom) / P.SideStep), 0, Slices - 1), B = FMath::Clamp(int32((float(T.Max.X) - P.SideFrom) / P.SideStep), 0, Slices - 1);
            for (int32 K = A; K <= B; ++K)
            {
                // Height of the triangle inside the slice.
                const double X0 = P.SideFrom + P.SideStep * float(K), X1 = X0 + P.SideStep;
                for (int32 E = 0; E < 3; ++E)
                {
                    const FVector U = S.Pos[S.Tri[I + E]] * 0.01, W = S.Pos[S.Tri[I + (E + 1) % 3]] * 0.01;
                    if (FMath::Max(U.X, W.X) < X0 || FMath::Min(U.X, W.X) > X1) { continue; }
                    for (double X : { X0, X1 })
                    {
                        const double Way = W.X - U.X, F = FMath::Abs(Way) < 1.e-6 ? (X == X0 ? 0.0 : 1.0) : FMath::Clamp((X - U.X) / Way, 0.0, 1.0);
                        const float Z = float(FMath::Lerp(U.Z, W.Z, F));
                        P.Side[K].X = FMath::Min(P.Side[K].X, Z);
                        P.Side[K].Y = FMath::Max(P.Side[K].Y, Z);
                    }
                }
            }
        }
    }
}

const FTerraVehicleModel& TerraVehicleModel(ETerraVehicle Type)
{
    static TUniquePtr<FTerraVehicleModel> Cache[int32(ETerraVehicle::Count)];
    static FCriticalSection Guards[int32(ETerraVehicle::Count)];
    const int32 I = FMath::Clamp(int32(Type), 0, int32(ETerraVehicle::Count) - 1);
    FScopeLock Lock(&Guards[I]);
    if (!Cache[I])
    {
        Cache[I] = MakeUnique<FTerraVehicleModel>();
        FTerraVehicleModel& V = *Cache[I];
        switch (ETerraVehicle(I))
        {
        case ETerraVehicle::Dozer: TerraParts::BuildDozer(V); break;
        case ETerraVehicle::WheelLoader: TerraParts::BuildLoader(V); break;
        case ETerraVehicle::Excavator: TerraParts::BuildExcavator(V); break;
        case ETerraVehicle::ArticulatedTruck: TerraParts::BuildTruck(V); break;
        case ETerraVehicle::Compactor: TerraParts::BuildCompactor(V); break;
        case ETerraVehicle::DirtBike: TerraParts::BuildBike(V); break;
        default: TerraParts::BuildTrailer(V); break;
        }
        int32 Triangles = 0;
        for (const TUniquePtr<FTerraLever>& L : V.Levers) { L->Mesh.Finish(); }
        for (const TUniquePtr<FTerraPartMesh>& P : V.Parts)
        {
            P->Mesh.Finish();
            P->Detail.Finish();
            TakeSide(*P);
            Triangles += P->Mesh.NumTriangles() + P->Detail.NumTriangles();
            UE_LOG(LogTerra, Log, TEXT("  part %d.%d: %d + %d detail triangles, mud %d, paint %d, frame %d"), int32(P->Part), P->Index, P->Mesh.NumTriangles(), P->Detail.NumTriangles(),
                P->Mesh.Sections[int32(ETerraMat::Mud)].Tri.Num() / 3, P->Mesh.Sections[int32(ETerraMat::Paint)].Tri.Num() / 3, P->Mesh.Sections[int32(ETerraMat::Frame)].Tri.Num() / 3);
        }
        UE_LOG(LogTerra, Log, TEXT("Vehicle model %d: %d parts, %d triangles."), I, V.Parts.Num(), Triangles);
    }
    return *Cache[I];
}

namespace TerraParts
{
// Box-section arm along X: two side plates, top and bottom flanges with weld beads along the seams.
void BoxArm(FTerraMesh& M, const TArray<V2>& Top, const TArray<V2>& Bottom, float Y, float Half)
{
    TArray<V2> Outline = Top;
    for (int32 I = Bottom.Num() - 1; I >= 0; --I) { Outline.Add(Bottom[I]); }
    M.Mat = ETerraMat::Paint;
    M.Prism(Outline, Y - Half + 0.018f, Y + Half - 0.018f, 0.004f);
    for (const TArray<V2>* Edge : { &Top, &Bottom })
    {
        for (int32 I = 0; I + 1 < Edge->Num(); ++I)
        {
            const V2 A = (*Edge)[I], B = (*Edge)[I + 1];
            const FTerraMesh::FScope S(M, V3(0.5f * (A.X + B.X), Y, 0.5f * (A.Y + B.Y)), FRotator3f(FMath::RadiansToDegrees(FMath::Atan2(B.Y - A.Y, B.X - A.X)), 0.f, 0.f));
            M.Box(V3::ZeroVector, V3((B - A).Size() * 0.5f + 0.004f, Half, 0.012f), 0.004f);
        }
        for (int32 I = 0; I + 1 < Edge->Num(); ++I)
        {
            const float Dz = Edge == &Top ? -0.014f : 0.014f;
            for (float S : { -1.f, 1.f })
            {
                M.Weld(V3((*Edge)[I].X, Y + S * (Half - 0.016f), (*Edge)[I].Y + Dz), V3((*Edge)[I + 1].X, Y + S * (Half - 0.016f), (*Edge)[I + 1].Y + Dz), 0.006f);
            }
        }
    }
}

void Plate(FTerraMesh& M, const TArray<V2>& Outline, float Y, float Thickness, float Bevel)
{
    M.Prism(Outline, Y - 0.5f * Thickness, Y + 0.5f * Thickness, Bevel);
}

void Wheel(FTerraMesh& M, ETyre Kind, float R, float W, float OutDir)
{
    const float H = 0.5f * W;
    const bool bBike = Kind == ETyre::Knobbly;
    const float Rim = R * (bBike ? 0.70f : (Kind == ETyre::Trailer ? 0.52f : 0.56f));
    const float LugH = bBike ? 0.016f : (Kind == ETyre::Trailer ? 0.014f : 0.045f);
    const float Rc = R - LugH;       // carcass
    const float Crown = bBike ? 0.45f : 0.12f;
    const int32 Seg = bBike ? 56 : 48;

    // Carcass with bead, bulging side wall and rounded shoulder; two moulded ribs on the wall.
    M.Mat = ETerraMat::Rubber;
    TArray<V2> P;
    for (float S : { -1.f, 1.f })
    {
        TArray<V2> Half = { V2(H * 0.70f, Rim - 0.015f), V2(H * 0.80f, Rim + 0.012f), V2(H * 0.93f, FMath::Lerp(Rim, Rc, 0.22f)), V2(H * 0.955f, FMath::Lerp(Rim, Rc, 0.24f)),
                            V2(H * 0.955f, FMath::Lerp(Rim, Rc, 0.29f)), V2(H * 0.965f, FMath::Lerp(Rim, Rc, 0.31f)), V2(H, FMath::Lerp(Rim, Rc, 0.52f)),
                            V2(H * 0.985f, FMath::Lerp(Rim, Rc, 0.74f)), V2(H * 0.93f, FMath::Lerp(Rim, Rc, 0.88f)), V2(H * 0.80f, Rc - Crown * W * 0.10f), V2(H * 0.45f, Rc - Crown * W * 0.03f) };
        if (S < 0.f) { for (const V2& Q : Half) { P.Add(V2(-Q.X, Q.Y)); } P.Add(V2(0.f, Rc)); }
        else { for (int32 I = Half.Num() - 1; I >= 0; --I) { P.Add(Half[I]); } }
    }
    M.Lathe(P, Seg);

    // Tread.
    if (bBike)
    {
        const int32 N = 34;
        for (int32 I = 0; I < N; ++I)
        {
            const float A = 2.f * UE_PI * (float(I) + 0.5f) / float(N);
            const FQuat4f Around(V3(0, 1, 0), -A); // turns Z towards X
            const bool bOdd = (I & 1) != 0;
            for (int32 K = -2; K <= 2; ++K)
            {
                if (bOdd != ((K & 1) != 0)) { continue; }
                const float Y = float(K) * H * 0.44f, Tilt = -float(K) * 0.30f;
                const float Rk = Rc - Crown * W * 0.10f * float(K * K) * 0.35f;
                M.Lug(Around.RotateVector(V3(0.f, Y, Rk + LugH * 0.3f)), V3(0.011f, H * 0.19f, LugH * 0.8f), Around * FQuat4f(V3(1, 0, 0), Tilt), 0.8f);
            }
        }
    }
    else if (Kind == ETyre::Trailer)
    {
        const int32 N = 40;
        for (int32 I = 0; I < N; ++I)
        {
            for (int32 K = 0; K < 4; ++K)
            {
                const float A = 2.f * UE_PI * (float(I) + 0.5f * float(K & 1)) / float(N);
                const FQuat4f Around(V3(0, 1, 0), -A);
                const float Y = (float(K) - 1.5f) * H * 0.45f;
                M.Lug(Around.RotateVector(V3(0.f, Y, Rc)), V3(R * 0.062f, H * 0.19f, LugH), Around * FQuat4f(V3(0, 0, 1), 0.3f), 0.9f);
            }
        }
    }
    else
    {
        // Deep directional bars; the loader has wide rock blocks, the truck and roller open chevrons.
        const bool bRock = Kind == ETyre::Loader;
        const int32 N = bRock ? 22 : 24;
        const float Skew = bRock ? 0.35f : 0.62f;
        for (int32 I = 0; I < N; ++I)
        {
            for (float S : { -1.f, 1.f })
            {
                const float A = 2.f * UE_PI * (float(I) + (S > 0.f ? 0.5f : 0.f)) / float(N);
                const FQuat4f Around(V3(0, 1, 0), -A);
                const FQuat4f Bar = Around * FQuat4f(V3(0, 0, 1), S * Skew);
                M.Lug(Around.RotateVector(V3(0.f, S * H * 0.47f, Rc + 0.004f)), V3(R * (bRock ? 0.095f : 0.055f), H * 0.52f, LugH), Bar, 0.78f);
                // Shoulder block running down the side wall.
                const FQuat4f Down = Around * FQuat4f(V3(1, 0, 0), -S * 1.05f);
                M.Lug(Around.RotateVector(V3(S * 0.04f * R, S * H * 0.93f, Rc - 0.055f)), V3(R * 0.06f, 0.055f, 0.030f), Down, 0.8f);
            }
        }
    }

    // Rim, disc and hub.
    const float Face = OutDir * H;
    if (bBike)
    {
        M.Mat = ETerraMat::Chrome;
        M.Lathe({ V2(-H * 0.62f, Rim - 0.030f), V2(-H * 0.72f, Rim + 0.004f), V2(-H * 0.40f, Rim - 0.004f), V2(0.f, Rim - 0.018f), V2(H * 0.40f, Rim - 0.004f), V2(H * 0.72f, Rim + 0.004f), V2(H * 0.62f, Rim - 0.030f), V2(-H * 0.62f, Rim - 0.030f) }, 56);
        M.Mat = ETerraMat::Frame;
        M.Lathe({ V2(-0.055f, 0.f), V2(-0.055f, 0.034f), V2(-0.030f, 0.036f), V2(-0.024f, 0.022f), V2(0.024f, 0.022f), V2(0.030f, 0.036f), V2(0.055f, 0.034f), V2(0.055f, 0.f) }, 20);
        M.Mat = ETerraMat::Steel;
        for (int32 I = 0; I < 36; ++I) // crossed spokes
        {
            const float A = 2.f * UE_PI * float(I) / 36.f, B = A + ((I & 2) ? 0.55f : -0.55f), Y = (I & 1) ? 0.030f : -0.030f;
            M.Cylinder(V3(FMath::Cos(B) * 0.033f, Y, FMath::Sin(B) * 0.033f), V3(FMath::Cos(A) * (Rim - 0.022f), Y * 0.25f, FMath::Sin(A) * (Rim - 0.022f)), 0.0021f, 5, 0.f);
        }
        const float Yd = -0.062f;
        M.Lathe({ V2(Yd, 0.072f), V2(Yd, 0.118f), V2(Yd + 0.004f, 0.118f), V2(Yd + 0.004f, 0.072f), V2(Yd, 0.072f) }, 40); // brake disc
        M.Bolts(V3(0.f, Yd, 0.f), 0.055f, 6, 0.005f, -1.f);
        for (int32 I = 0; I < 6; ++I)
        {
            const float A = 2.f * UE_PI * float(I) / 6.f;
            M.Cylinder(V3(FMath::Cos(A) * 0.03f, Yd + 0.002f, FMath::Sin(A) * 0.03f), V3(FMath::Cos(A + 0.4f) * 0.08f, Yd + 0.002f, FMath::Sin(A + 0.4f) * 0.08f), 0.005f, 6, 0.f);
        }
        return;
    }
    M.Mat = ETerraMat::Accent;
    const float Disc = Face - OutDir * W * 0.26f;
    for (float S : { -1.f, 1.f }) // rim flanges and drop centre
    {
        M.Lathe({ V2(S * H * 0.30f - 0.01f, Rim - 0.07f), V2(S * H * 0.30f + 0.01f, Rim - 0.07f) }, 40);
        TArray<V2> F = { V2(S * H * 0.28f, Rim - 0.060f), V2(S * H * 0.60f, Rim - 0.045f), V2(S * H * 0.72f, Rim - 0.012f), V2(S * H * 0.80f, Rim + 0.018f), V2(S * H * 0.835f, Rim + 0.020f), V2(S * H * 0.835f, Rim - 0.004f), V2(S * H * 0.74f, Rim - 0.040f), V2(S * H * 0.62f, Rim - 0.075f), V2(S * H * 0.28f, Rim - 0.085f) };
        // The lathe wants a profile whose left side is the outside: reverse it on the +Y rim.
        if (S > 0.f) { M.Lathe(F, 40); }
        else { TArray<V2> G; for (int32 I = F.Num() - 1; I >= 0; --I) { G.Add(F[I]); } M.Lathe(G, 40); }
    }
    {
        // Dished centre, both faces.
        const float D0 = FMath::Min(Disc, Disc - OutDir * 0.03f), D1 = FMath::Max(Disc, Disc - OutDir * 0.03f);
        M.Lathe({ V2(D0, 0.f), V2(D0, Rim * 0.55f), V2(D0 + 0.02f * OutDir, Rim * 0.70f), V2(D0, Rim - 0.05f), V2(D1, Rim - 0.05f), V2(D1 + 0.02f * OutDir, Rim * 0.70f), V2(D1, Rim * 0.55f), V2(D1, 0.f) }, 40);
        M.Mat = ETerraMat::Frame;
        const float Hub = Rim * 0.34f, Y0 = FMath::Min(Disc, Disc + OutDir * 0.11f), Y1 = FMath::Max(Disc, Disc + OutDir * 0.11f);
        M.Lathe({ V2(Y0, 0.f), V2(Y0, Hub), V2(FMath::Lerp(Y0, Y1, 0.25f), Hub * 1.03f), V2(FMath::Lerp(Y0, Y1, 0.75f), Hub * 0.92f), V2(Y1, Hub * 0.78f), V2(Y1, 0.f) }, 28);
        M.Mat = ETerraMat::Steel;
        M.Bolts(V3(0.f, Disc, 0.f), Rim * 0.47f, Kind == ETyre::Trailer ? 8 : 12, Kind == ETyre::Trailer ? 0.013f : 0.018f, OutDir);
        M.Bolts(V3(0.f, Disc + OutDir * 0.11f, 0.f), Hub * 0.55f, 6, 0.010f, OutDir);
        M.Cylinder(V3(Rim - 0.10f, Disc, 0.f), V3(Rim - 0.10f, Disc + OutDir * 0.05f, 0.02f), 0.006f, 6, 0.f); // valve
    }
}

// Rolled edge along the outer side of a fender.
void FenderLip(FTerraMesh& M, const TArray<FVector3f>& Grid, int32 Columns)
{
    TArray<V3> Edge;
    for (int32 I = Columns - 1; I < Grid.Num(); I += Columns) { Edge.Add(Grid[I]); }
    M.Tube(Edge, 0.017f, 8);
}

void Axle(FTerraMesh& M, float X, float Z, float HalfWidth, float R)
{
    M.Mat = ETerraMat::Frame;
    M.Cylinder(V3(X, -HalfWidth, Z), V3(X, HalfWidth, Z), R, 24);
    M.Cylinder(V3(X - R * 1.6f, 0.f, Z), V3(X + R * 1.6f, 0.f, Z), R * 1.7f, 26, R * 0.5f);
    M.Mat = ETerraMat::Steel;
    for (int32 I = 0; I < 10; ++I)
    {
        const float A = 2.f * UE_PI * float(I) / 10.f;
        const V3 P(X + R * 1.6f, FMath::Cos(A) * R * 1.0f, Z + FMath::Sin(A) * R * 1.0f);
        M.Cylinder(P, P + V3(0.012f, 0.f, 0.f), 0.012f, 6, 0.002f);
    }
}

void Seat(FTerraMesh& M, const V3& P)
{
    const FTerraMesh::FScope S(M, P);
    M.Mat = ETerraMat::Interior;
    M.Box(V3(0.02f, 0.f, -0.13f), V3(0.25f, 0.25f, 0.05f), 0.035f);
    for (float Y : { -0.215f, 0.215f }) { M.Box(V3(0.02f, Y, -0.10f), V3(0.24f, 0.045f, 0.045f), 0.03f); } // bolsters
    {
        const FTerraMesh::FScope B(M, V3(-0.21f, 0.f, 0.20f), FRotator3f(12.f, 0.f, 0.f));
        M.Box(V3::ZeroVector, V3(0.05f, 0.23f, 0.30f), 0.035f);
        for (float Y : { -0.20f, 0.20f }) { M.Box(V3(0.035f, Y, -0.02f), V3(0.04f, 0.04f, 0.26f), 0.028f); }
        M.Box(V3(0.f, 0.f, 0.40f), V3(0.04f, 0.13f, 0.08f), 0.03f); // headrest
        M.Mat = ETerraMat::Steel;
        for (float Y : { -0.06f, 0.06f }) { M.Cylinder(V3(0.f, Y, 0.28f), V3(0.f, Y, 0.35f), 0.007f, 8, 0.f); }
    }
    M.Mat = ETerraMat::Frame;
    M.Box(V3(0.f, 0.f, -0.23f), V3(0.20f, 0.19f, 0.045f), 0.01f);
    M.Mat = ETerraMat::Rubber; // suspension bellows
    for (int32 I = 0; I < 4; ++I) { M.Box(V3(0.f, 0.f, -0.30f - 0.035f * float(I)), V3((I & 1) ? 0.15f : 0.17f, (I & 1) ? 0.14f : 0.16f, 0.017f), 0.012f); }
    M.Mat = ETerraMat::Interior;
    for (float Y : { -0.31f, 0.31f }) // armrests
    {
        M.Box(V3(0.04f, Y, 0.098f), V3(0.17f, 0.045f, 0.020f), 0.015f);
        M.Mat = ETerraMat::Frame;
        M.Box(V3(-0.08f, Y, -0.02f), V3(0.03f, 0.02f, 0.10f), 0.006f);
        M.Mat = ETerraMat::Interior;
    }
    M.Tube({ V3(-0.14f, 0.25f, 0.42f), V3(-0.12f, 0.15f, 0.20f), V3(-0.12f, -0.10f, -0.04f), V3(-0.12f, -0.25f, -0.10f) }, 0.007f, 4); // belt
}

void CabInterior(FTerraMesh& M, const FCab& Cb)
{
    const V3 &C = Cb.Centre, &H = Cb.Half;
    const float Z0 = C.Z - H.Z, Z1 = C.Z + H.Z;
    Seat(M, V3(Cb.Seat, C.Y + Cb.SeatY, Cb.SeatZ));
    M.Mat = ETerraMat::Rubber;
    M.Box(V3(C.X, C.Y, Z0 + 0.068f), V3(H.X - 0.10f, H.Y - 0.09f, 0.008f), 0.003f);                // floor mat
    for (int32 I = 0; I < 8; ++I) { M.Box(V3(C.X + 0.25f * H.X + 0.045f * float(I), C.Y, Z0 + 0.079f), V3(0.008f, H.Y - 0.14f, 0.004f), 0.001f); }
    M.Mat = ETerraMat::Interior;
    M.Box(V3(C.X - 0.05f, C.Y, Z1 - 0.012f), V3(H.X - 0.10f, H.Y - 0.08f, 0.012f), 0.004f);         // head lining
}

void Lamp(FTerraMesh& M, const V3& Pos, float Yaw, float Size, bool bFins)
{
    const FTerraMesh::FScope S(M, Pos, FRotator3f(0.f, Yaw - 90.f, 0.f)); // local Y points where the light goes
    M.Mat = ETerraMat::Frame;
    M.Lathe({ V2(-Size * 0.9f, 0.f), V2(-Size * 0.9f, Size * 0.45f), V2(-Size * 0.2f, Size * 0.95f), V2(Size * 0.12f, Size), V2(Size * 0.16f, Size * 0.94f), V2(Size * 0.10f, Size * 0.86f) }, 20);
    if (bFins)
    {
        for (int32 I = 0; I < 5; ++I) { M.Box(V3((float(I) - 2.f) * Size * 0.3f, -Size * 0.75f, 0.f), V3(Size * 0.05f, Size * 0.28f, Size * 0.55f), 0.002f); }
        M.Box(V3(0.f, -Size * 0.3f, -Size * 1.15f), V3(Size * 0.18f, Size * 0.3f, Size * 0.3f), 0.004f);
    }
    M.Mat = ETerraMat::Chrome;
    M.Lathe({ V2(-Size * 0.35f, 0.f), V2(-Size * 0.25f, Size * 0.45f), V2(Size * 0.08f, Size * 0.86f) }, 20);
    M.Mat = ETerraMat::Lamp;
    for (int32 I = 0; I < 4; ++I)
    {
        const float A = UE_PI * (0.25f + 0.5f * float(I));
        M.Cylinder(V3(FMath::Cos(A) * Size * 0.38f, -Size * 0.28f, FMath::Sin(A) * Size * 0.38f), V3(FMath::Cos(A) * Size * 0.38f, Size * 0.02f, FMath::Sin(A) * Size * 0.38f), Size * 0.27f, 12, Size * 0.06f);
    }
    M.Mat = ETerraMat::Glass;
    M.Lathe({ V2(Size * 0.10f, Size * 0.87f), V2(Size * 0.14f, Size * 0.5f), V2(Size * 0.15f, 0.f) }, 20);
}

void TailLamp(FTerraMesh& M, const V3& P)
{
    M.Mat = ETerraMat::Frame;
    M.Box(P, V3(0.02f, 0.085f, 0.05f), 0.008f);
    M.Mat = ETerraMat::BrakeLamp;
    M.Box(P + V3(-0.022f, 0.f, 0.f), V3(0.010f, 0.072f, 0.038f), 0.006f);
    M.Mat = ETerraMat::Steel;
    for (float S : { -1.f, 1.f }) { M.Cylinder(P + V3(-0.02f, S * 0.079f, 0.f), P + V3(-0.026f, S * 0.079f, 0.f), 0.005f, 6, 0.001f); }
}

void Exhaust(FTerraMesh& M, const V3& B, float H)
{
    M.Mat = ETerraMat::Steel;
    M.Cylinder(B - V3(0.f, 0.f, 0.02f), B + V3(0.f, 0.f, 0.02f), 0.085f, 18, 0.006f); // flange
    M.Cylinder(B, B + V3(0.f, 0.f, H * 0.55f), 0.062f, 18, 0.012f);                    // heat shield
    for (int32 I = 0; I < 3; ++I) { const float Z = H * (0.08f + 0.19f * float(I)); M.Cylinder(B + V3(0.f, 0.f, Z), B + V3(0.f, 0.f, Z + 0.018f), 0.067f, 18, 0.003f); }
    M.Mat = ETerraMat::Chrome;
    TArray<V3> P = { B + V3(0.f, 0.f, H * 0.5f), B + V3(0.f, 0.f, H * 0.82f), B + V3(-0.01f, 0.f, H * 0.89f), B + V3(-0.035f, 0.f, H * 0.95f), B + V3(-0.08f, 0.f, H) };
    M.Tube(P, 0.043f, 16);
    M.Mat = ETerraMat::Interior; // sooty mouth
    M.Cylinder(P[4] + V3(0.012f, 0.f, -0.013f), P[4] + V3(-0.004f, 0.f, 0.004f), 0.037f, 14, 0.f);
}

void Rail(FTerraMesh& M, const TArray<V3>& Path, float R)
{
    R *= 1.25f;
    // Rounded corners: every inner point becomes a short arc.
    TArray<V3> P;
    P.Add(Path[0]);
    for (int32 I = 1; I + 1 < Path.Num(); ++I)
    {
        const V3 A = Path[I - 1] - Path[I], B = Path[I + 1] - Path[I];
        const float L = FMath::Min3(4.f * R, 0.45f * A.Size(), 0.45f * B.Size());
        const V3 S = Path[I] + A.GetSafeNormal() * L, E = Path[I] + B.GetSafeNormal() * L;
        for (int32 K = 0; K <= 4; ++K)
        {
            const float T = float(K) / 4.f;
            P.Add(FMath::Lerp(FMath::Lerp(S, Path[I], T), FMath::Lerp(Path[I], E, T), T));
        }
    }
    P.Add(Path.Last());
    M.Tube(P, R, 10);
    for (int32 I : { 0, P.Num() - 1 }) // welded feet
    {
        const V3 D = (I == 0 ? P[1] - P[0] : P[I - 1] - P[I]).GetSafeNormal();
        M.Cylinder(P[I] - D * 0.004f, P[I] + D * 0.008f, R * 1.9f, 12, 0.002f);
    }
}

void Ladder(FTerraMesh& M, const V3& Bottom, const V3& Top, float Hw, int32 Steps)
{
    M.Mat = ETerraMat::Frame;
    for (float S : { -1.f, 1.f }) { M.Tube({ Bottom + V3(S * Hw, 0.f, 0.f), Top + V3(S * Hw, 0.f, 0.f) }, 0.014f, 8); }
    for (int32 I = 0; I < Steps; ++I)
    {
        const V3 C = FMath::Lerp(Bottom, Top, (float(I) + 0.3f) / float(Steps));
        M.Box(C, V3(Hw, 0.045f, 0.010f), 0.004f);
        for (int32 K = -2; K <= 2; ++K) { M.Cylinder(C + V3(float(K) * Hw * 0.38f, 0.f, 0.008f), C + V3(float(K) * Hw * 0.38f, 0.f, 0.016f), 0.011f, 8, 0.003f); } // anti-slip studs
    }
}

void Mirror(FTerraMesh& M, const V3& Root, float Side)
{
    M.Mat = ETerraMat::Frame;
    const V3 E = Root + V3(0.12f, Side * 0.24f, -0.02f);
    M.Tube({ Root, Root + V3(0.06f, Side * 0.08f, 0.02f), E }, 0.010f, 8);
    const FTerraMesh::FScope S(M, E - V3(0.f, 0.f, 0.12f), FRotator3f(0.f, Side * 14.f, 0.f));
    M.Mat = ETerraMat::Interior;
    M.Box(V3::ZeroVector, V3(0.022f, 0.085f, 0.14f), 0.018f);
    M.Mat = ETerraMat::Chrome;
    M.Box(V3(-0.023f, 0.f, 0.f), V3(0.002f, 0.074f, 0.128f), 0.0015f);
}

void Hood(FTerraMesh& M, const V3& C, const V3& H, int32 Doors)
{
    // Dark inner body: only visible through the gaps between the panels.
    M.Mat = ETerraMat::Interior;
    M.Box(C, H - V3(0.030f, 0.030f, 0.030f), 0.01f);
    M.Mat = ETerraMat::Paint;
    const float X0 = C.X - H.X, Z0 = C.Z - H.Z, Z1 = C.Z + H.Z, W = 2.f * H.X / float(Doors);
    M.Prism({ V2(X0, Z1 - 0.045f), V2(X0 + 2.f * H.X, Z1 - 0.045f), V2(X0 + 2.f * H.X - 0.03f, Z1), V2(X0 + 0.04f, Z1 + 0.015f) }, C.Y - H.Y, C.Y + H.Y, 0.02f);
    for (float S : { -1.f, 1.f })
    {
        const float Y = C.Y + S * (H.Y - 0.014f);
        for (int32 I = 0; I < Doors; ++I)
        {
            const float Xc = X0 + W * (float(I) + 0.5f), Hz = H.Z - 0.030f;
            M.Mat = ETerraMat::Paint;
            M.Box(V3(Xc, Y, C.Z - 0.026f), V3(0.5f * W - 0.005f, 0.014f, Hz), 0.007f);
            // Pressed stiffening rib, louvres, hinges and latch.
            M.Box(V3(Xc, Y + S * 0.013f, C.Z - 0.026f - Hz * 0.62f), V3(0.5f * W - 0.07f, 0.007f, 0.030f), 0.006f);
            M.Mat = ETerraMat::Frame;
            if (I % 2 == 0)
            {
                M.Box(V3(Xc, Y + S * 0.010f, C.Z + Hz * 0.30f), V3(0.5f * W - 0.075f, 0.006f, Hz * 0.42f), 0.004f);
                M.GrilleSide(V3(Xc, Y + S * 0.020f, C.Z + Hz * 0.30f), V2(0.5f * W - 0.09f, Hz * 0.37f), 9, S);
            }
            for (float Zh : { -0.55f, 0.45f }) { M.Cylinder(V3(Xc - 0.5f * W + 0.012f, Y + S * 0.018f, C.Z + Zh * Hz - 0.035f), V3(Xc - 0.5f * W + 0.012f, Y + S * 0.018f, C.Z + Zh * Hz + 0.035f), 0.010f, 8, 0.002f); }
            M.Mat = ETerraMat::Steel;
            M.Box(V3(Xc + 0.5f * W - 0.055f, Y + S * 0.017f, C.Z - 0.15f * Hz), V3(0.014f, 0.006f, 0.040f), 0.003f);
            M.Cylinder(V3(Xc + 0.5f * W - 0.055f, Y + S * 0.018f, C.Z - 0.15f * Hz + 0.012f), V3(Xc + 0.5f * W - 0.055f, Y + S * 0.028f, C.Z - 0.15f * Hz + 0.012f), 0.007f, 8, 0.001f);
        }
    }
    M.Mat = ETerraMat::Paint;
    for (float S : { -1.f, 1.f }) { M.Box(V3(C.X + S * (H.X - 0.014f), C.Y, C.Z - 0.026f), V3(0.014f, H.Y - 0.034f, H.Z - 0.030f), 0.007f); }
    M.Mat = ETerraMat::Frame;
    M.Box(V3(C.X, C.Y, Z0 - 0.02f), V3(H.X - 0.02f, H.Y - 0.03f, 0.02f), 0.005f);
    M.Mat = ETerraMat::Steel; // lifting eyes and roof bolts
    for (float S : { -1.f, 1.f })
    {
        for (int32 I = 0; I <= Doors; ++I)
        {
            const V3 P(X0 + FMath::Clamp(W * float(I), 0.06f, 2.f * H.X - 0.06f), C.Y + S * (H.Y - 0.05f), Z1 - 0.004f);
            M.Cylinder(P, P + V3(0.f, 0.f, 0.016f), 0.010f, 6, 0.002f);
        }
    }
}

void Tank(FTerraMesh& M, const V3& C, const V3& H, float Side)
{
    M.Mat = ETerraMat::Paint;
    M.Box(C, H, 0.035f);
    M.Mat = ETerraMat::Frame;
    for (float X : { -0.6f, 0.6f }) // straps
    {
        M.Box(C + V3(X * H.X, 0.f, 0.f), V3(0.022f, H.Y + 0.006f, H.Z + 0.006f), 0.003f);
    }
    M.Cylinder(C + V3(H.X * 0.2f, Side * H.Y * 0.4f, H.Z), C + V3(H.X * 0.2f, Side * H.Y * 0.4f, H.Z + 0.045f), 0.045f, 16);
    M.Mat = ETerraMat::Steel;
    M.Cylinder(C + V3(0.f, 0.f, -H.Z - 0.02f), C + V3(0.f, 0.f, -H.Z), 0.018f, 6, 0.003f); // drain plug
}

void Shell(FTerraMesh& M, const TArray<V2>& Sc, float Width, float Th)
{
    // Wrapper: rounded between the given points, split across the width.
    TArray<V2> Line;
    for (int32 I = 0; I + 1 < Sc.Num(); ++I)
    {
        const V2 P0 = Sc[FMath::Max(I - 1, 0)], P1 = Sc[I], P2 = Sc[I + 1], P3 = Sc[FMath::Min(I + 2, Sc.Num() - 1)];
        for (int32 K = 0; K < 4; ++K)
        {
            const float T = float(K) / 4.f, T2 = T * T, T3 = T2 * T;
            Line.Add((P1 * 2.f + (P2 - P0) * T + (P0 * 2.f - P1 * 5.f + P2 * 4.f - P3) * T2 + (P1 * 3.f - P0 - P2 * 3.f + P3) * T3) * 0.5f);
        }
    }
    Line.Add(Sc.Last());
    constexpr int32 Cols = 9;
    TArray<V3> Grid;
    for (const V2& P : Line) { for (int32 C = 0; C < Cols; ++C) { Grid.Add(V3(P.X, Width * (float(C) / float(Cols - 1) - 0.5f), P.Y)); } }
    M.Mat = ETerraMat::Steel;
    M.bWorn = true; // polished by the soil
    M.Sheet(Grid, Cols, Th);
    M.bWorn = false;
    V2 Mid = V2::ZeroVector;
    for (const V2& P : Line) { Mid += P / float(Line.Num()); }
    TArray<V3> Back; // the outside keeps its paint, except along the lip
    for (int32 I = 4; I < Line.Num(); ++I)
    {
        const V2 T = Line[FMath::Min(I + 1, Line.Num() - 1)] - Line[I - 1];
        V2 N = V2(-T.Y, T.X).GetSafeNormal();
        if (N.Dot(Line[I] - Mid) < 0.f) { N = -N; }
        for (int32 C = 0; C < Cols; ++C) { Back.Add(V3(Line[I].X + N.X * (0.5f * Th + 0.003f), Width * (float(C) / float(Cols - 1) - 0.5f), Line[I].Y + N.Y * (0.5f * Th + 0.003f))); }
    }
    M.Mat = ETerraMat::Paint;
    M.Skin(Back, Cols, V3(Mid.X, 0.f, Mid.Y));
    for (float S : { -1.f, 1.f })
    {
        const float Y = S * 0.5f * Width;
        M.Mat = ETerraMat::Paint;
        Plate(M, Line, Y, Th * 1.4f, 0.005f);
        M.Mat = ETerraMat::Steel; // wear plate along the leading edge of the side, and seam weld
        const V2 A = Sc[0], B = Sc.Last(), D = (B - A).GetSafeNormal(), N = (Mid - A) - D * (Mid - A).Dot(D);
        const V2 In = N.GetSafeNormal() * 0.09f;
        Plate(M, { A + D * 0.02f, A + D * 0.5f * (B - A).Size(), A + D * 0.5f * (B - A).Size() + In, A + D * 0.06f + In }, Y + S * Th * 0.9f, Th * 0.8f, 0.004f);
        for (int32 I = 0; I + 3 < Line.Num(); I += 3)
        {
            const V2 Oa = Line[I] + (Line[I] - Mid).GetSafeNormal() * Th * 0.4f, Ob = Line[I + 3] + (Line[I + 3] - Mid).GetSafeNormal() * Th * 0.4f;
            M.Weld(V3(Oa.X, Y + S * Th * 0.5f, Oa.Y), V3(Ob.X, Y + S * Th * 0.5f, Ob.Y), 0.006f);
        }
    }
    // Wear strips on the outside of the wrapper.
    for (int32 K = 0; K < 4; ++K)
    {
        const float Y = Width * ((float(K) + 0.5f) / 4.f - 0.5f);
        for (int32 I = 2; I + 2 < Line.Num() / 2 + 3; I += 2)
        {
            const V2 A = Line[I], B = Line[I + 2], C = (A + B) * 0.5f + ((A + B) * 0.5f - Mid).GetSafeNormal() * Th;
            const FTerraMesh::FScope Sx(M, V3(C.X, Y, C.Y), FRotator3f(FMath::RadiansToDegrees(FMath::Atan2(B.Y - A.Y, B.X - A.X)), 0.f, 0.f));
            M.Box(V3::ZeroVector, V3((B - A).Size() * 0.5f + 0.004f, 0.045f, Th * 0.4f), 0.003f);
        }
    }
}

void Tooth(FTerraMesh& M, const V3& Tip, float Pitch, float K)
{
    // Adapter welded to the lip, replaceable point held by a pin.
    const FTerraMesh::FScope S(M, Tip, FRotator3f(Pitch, 0.f, 0.f), V3(K, K, K));
    M.Mat = ETerraMat::Steel;
    M.Prism({ V2(0.f, -0.006f), V2(0.f, 0.006f), V2(-0.07f, 0.028f), V2(-0.17f, 0.045f), V2(-0.17f, -0.045f), V2(-0.07f, -0.028f) }, -0.042f, 0.042f, 0.007f);
    M.Mat = ETerraMat::Frame;
    M.Prism({ V2(-0.155f, -0.034f), V2(-0.155f, 0.034f), V2(-0.21f, 0.052f), V2(-0.38f, 0.040f), V2(-0.38f, 0.012f), V2(-0.25f, 0.010f), V2(-0.25f, -0.022f), V2(-0.36f, -0.024f), V2(-0.36f, -0.040f), V2(-0.21f, -0.052f) }, -0.036f, 0.036f, 0.006f);
    M.Mat = ETerraMat::Steel;
    M.Cylinder(V3(-0.165f, -0.046f, 0.f), V3(-0.165f, 0.046f, 0.f), 0.012f, 10, 0.002f);
}

void TrackFrame(FTerraMesh& M, FTerraMesh& D, const FTerraTrack& T, float Side)
{
    const float Y = Side * T.Side, R = T.Radius, Zc = R + T.Grouser, L = T.HalfLength;
    const FTerraMesh::FScope Sc(M, V3(0.f, Y, 0.f)), Sd(D, V3(0.f, Y, 0.f));
    D.Mat = ETerraMat::Steel;
    // Roller frame: box section with sloped top so that mud slides off.
    M.Mat = ETerraMat::Frame;
    const float Hw = T.Width * 0.27f;
    M.Prism({ V2(-L * 0.78f, Zc - 0.16f), V2(L * 0.74f, Zc - 0.16f), V2(L * 0.86f, Zc - 0.05f), V2(L * 0.86f, Zc + 0.05f), V2(L * 0.70f, Zc + 0.13f), V2(-L * 0.74f, Zc + 0.13f), V2(-L * 0.84f, Zc + 0.02f) }, -Hw, Hw, 0.02f);
    for (float X : { -0.45f, 0.f, 0.45f }) { M.Box(V3(X * L, Side * (Hw + 0.006f), Zc), V3(0.16f, 0.008f, 0.075f), 0.004f); }
    M.Mat = ETerraMat::Steel;
    for (float X : { -0.45f, 0.f, 0.45f }) { D.Bolts(V3(X * L, Side * (Hw + 0.014f), Zc), 0.06f, 4, 0.011f, Side); }
    // Bottom rollers with flanges and caps, two carrier rollers.
    const int32 Rollers = FMath::RoundToInt32(2.f * L / 0.42f);
    for (int32 I = 0; I < Rollers; ++I)
    {
        const float X = FMath::Lerp(-L * 0.76f, L * 0.76f, (float(I) + 0.5f) / float(Rollers)), Rr = 0.098f;
        const FTerraMesh::FScope Rs(M, V3(X, 0.f, T.Grouser + 0.075f + Rr));
        M.Mat = ETerraMat::Steel;
        M.Lathe({ V2(-Hw, 0.f), V2(-Hw, Rr + 0.022f), V2(-Hw + 0.022f, Rr + 0.022f), V2(-Hw + 0.03f, Rr), V2(-0.03f, Rr * 0.96f), V2(0.03f, Rr * 0.96f), V2(Hw - 0.03f, Rr), V2(Hw - 0.022f, Rr + 0.022f), V2(Hw, Rr + 0.022f), V2(Hw, 0.f) }, 20);
        M.Mat = ETerraMat::Frame;
        for (float S : { -1.f, 1.f })
        {
            M.Cylinder(V3(0.f, S * Hw, 0.f), V3(0.f, S * (Hw + 0.035f), 0.f), 0.048f, 14);
            M.Box(V3(0.f, S * (Hw + 0.018f), 0.055f), V3(0.055f, 0.017f, 0.055f), 0.005f);
        }
    }
    for (float X : { -0.35f, 0.38f })
    {
        const V3 P(X * L, 0.f, Zc + R - 0.075f - 0.065f);
        M.Mat = ETerraMat::Steel;
        M.Cylinder(P - V3(0.f, 0.09f, 0.f), P + V3(0.f, 0.09f, 0.f), 0.065f, 18, 0.01f);
        M.Mat = ETerraMat::Frame;
        M.Box(P - V3(0.f, 0.f, 0.09f), V3(0.045f, 0.06f, 0.075f), 0.008f);
    }
    // Idler (front) with spoked web and tensioner yoke.
    const float Ri = R - 0.075f;
    {
        const FTerraMesh::FScope Is(M, V3(L, 0.f, Zc));
        M.Mat = ETerraMat::Steel;
        M.Lathe({ V2(-0.085f, Ri - 0.06f), V2(-0.085f, Ri), V2(-0.032f, Ri), V2(-0.026f, Ri + 0.028f), V2(0.026f, Ri + 0.028f), V2(0.032f, Ri), V2(0.085f, Ri), V2(0.085f, Ri - 0.06f), V2(0.03f, Ri - 0.08f), V2(0.02f, 0.11f), V2(0.07f, 0.09f), V2(0.07f, 0.f) }, 40);
        M.Lathe({ V2(-0.07f, 0.f), V2(-0.07f, 0.09f), V2(-0.02f, 0.11f), V2(-0.03f, Ri - 0.08f), V2(-0.085f, Ri - 0.06f) }, 40);
        M.Mat = ETerraMat::Frame;
        for (float S : { -1.f, 1.f }) { M.Box(V3(-0.13f, S * 0.12f, 0.f), V3(0.22f, 0.022f, 0.05f), 0.008f); M.Cylinder(V3(0.f, S * 0.10f, 0.f), V3(0.f, S * 0.155f, 0.f), 0.06f, 14); }
    }
    // Sprocket (rear): toothed rim segments bolted to the final drive.
    {
        const FTerraMesh::FScope Ss(M, V3(-L, 0.f, Zc)), Sb(D, V3(-L, 0.f, Zc));
        TArray<V2> Rim;
        constexpr int32 Teeth = 13;
        for (int32 I = 0; I < Teeth; ++I)
        {
            for (int32 K = 0; K < 4; ++K)
            {
                const float A = 2.f * UE_PI * (float(I) + float(K) * 0.25f + 0.05f) / float(Teeth), Rr = (K == 1 || K == 2) ? Ri + 0.035f : Ri - 0.012f;
                Rim.Add(V2(FMath::Cos(A) * Rr, FMath::Sin(A) * Rr));
            }
        }
        M.Mat = ETerraMat::Steel;
        M.Prism(Rim, -0.028f, 0.028f, 0.006f);
        M.Mat = ETerraMat::Frame;
        const float Yo = Side * 0.03f;
        M.Cylinder(V3(0.f, Yo, 0.f), V3(0.f, Side * (Hw + 0.05f), 0.f), Ri * 0.62f, 32, 0.03f);
        M.Cylinder(V3(0.f, Side * (Hw + 0.05f), 0.f), V3(0.f, Side * (Hw + 0.085f), 0.f), Ri * 0.38f, 28, 0.015f);
        M.Cylinder(V3(0.f, -Yo, 0.f), V3(0.f, -Side * (Hw + 0.10f), 0.f), Ri * 0.55f, 28, 0.02f);
        M.Mat = ETerraMat::Steel;
        D.Bolts(V3(0.f, Side * 0.028f, 0.f), Ri * 0.76f, 13, 0.012f, Side);
        D.Bolts(V3(0.f, Side * (Hw + 0.05f), 0.f), Ri * 0.50f, 12, 0.011f, Side);
        D.Bolts(V3(0.f, Side * (Hw + 0.085f), 0.f), Ri * 0.22f, 3, 0.010f, Side);
    }
}

void TrackShoe(FTerraMesh& M, const FTerraTrack& T)
{
    // One link, pin line at the origin, Z pointing away from the wheels, X along the chain.
    const float P = 0.5f * T.Pitch, W = 0.5f * T.Width, G = T.Grouser;
    M.Mat = ETerraMat::Steel;
    M.Prism({ V2(-P + 0.006f, 0.030f), V2(P + 0.014f, 0.030f), V2(P + 0.014f, 0.041f), V2(P - 0.010f, 0.043f), V2(P - 0.016f, G), V2(P - 0.034f, G), V2(P - 0.042f, 0.043f), V2(-P + 0.004f, 0.042f) }, -W, W, 0.004f);
    for (float S : { -1.f, 1.f })
    {
        // Chain links either side of the sprocket teeth, bushing and two shoe bolts each.
        Plate(M, { V2(-P - 0.030f, -0.030f), V2(-P - 0.030f, 0.028f), V2(P + 0.020f, 0.028f), V2(P + 0.020f, -0.030f), V2(P * 0.4f, -0.042f), V2(-P * 0.4f, -0.042f) }, S * 0.062f, 0.028f, 0.005f);
        for (float X : { -0.35f, 0.18f })
        {
            const V3 B(X * T.Pitch, S * 0.115f, 0.042f);
            M.Cylinder(B, B + V3(0.f, 0.f, 0.012f), 0.013f, 6, 0.002f);
        }
    }
    M.Cylinder(V3(-P, -0.085f, 0.f), V3(-P, 0.085f, 0.f), 0.021f, 10, 0.003f);
}
}
