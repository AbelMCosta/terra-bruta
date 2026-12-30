// Reusable big pieces for site machines: earthmover wheel and closed wide cab.
#include "Vehicles/TerraVehicleParts.h"

namespace TerraParts
{
void EarthWheel(FTerraMesh& M, FTerraMesh& D, float R, float W, float Out, float Dish)
{
    const float H = 0.5f * W, Rim = 0.47f * R, LugH = 0.048f, Rc = R - LugH;
    auto Up = [&](float T) { return FMath::Lerp(Rim, Rc, T); };
    // Half profile from the bead to the crown (y, radius).
    const TArray<V2> Half = { V2(H * 0.66f, Rim - 0.02f), V2(H * 0.82f, Rim + 0.020f), V2(H * 0.94f, Up(0.16f)), V2(H * 0.965f, Up(0.18f)), V2(H * 0.985f, Up(0.30f)), V2(H, Up(0.46f)),
                              V2(H * 0.985f, Up(0.62f)), V2(H * 0.94f, Up(0.77f)), V2(H * 0.86f, Up(0.885f)), V2(H * 0.73f, Up(0.955f)), V2(H * 0.50f, Up(0.99f)), V2(0.f, Rc) };
    TArray<V2> P;
    for (const V2& Q : Half) { P.Add(V2(-Q.X, Q.Y)); }
    for (int32 I = Half.Num() - 2; I >= 0; --I) { P.Add(Half[I]); }
    M.Mat = ETerraMat::Rubber;
    M.Lathe(P, 36);

    // Bars: thin at the crown, broad at the shoulder, running down the side wall.
    struct FStep { float Y, Rad, Turn, Wide; };
    const FStep Path[] = { { 0.05f, R, 0.f, 0.034f }, { 0.34f, R, 0.075f, 0.044f }, { 0.66f, R - 0.008f, 0.135f, 0.056f }, { 0.89f, R - 0.040f, 0.160f, 0.062f }, { 0.995f, Up(0.80f), 0.168f, 0.060f }, { 1.020f, Up(0.60f), 0.170f, 0.044f } };
    constexpr int32 Steps = UE_ARRAY_COUNT(Path), Bars = 20;
    for (int32 I = 0; I < Bars; ++I)
    {
        for (float S : { -1.f, 1.f })
        {
            const float A0 = 2.f * UE_PI * (float(I) + (S > 0.f ? 0.5f : 0.f)) / float(Bars);
            TArray<V3> G;
            for (int32 K = 0; K < Steps; ++K)
            {
                const FStep& F = Path[K];
                const FStep &F0 = Path[FMath::Max(0, K - 1)], &F1 = Path[FMath::Min(Steps - 1, K + 1)];
                const V2 T = V2((F1.Y - F0.Y) * H, F1.Rad - F0.Rad).GetSafeNormal(), Nrm(-T.Y, T.X); // (y, radial) outwards
                const V2 Top(F.Y * H, F.Rad), Low = Top - V2(Nrm.X, Nrm.Y) * (LugH * 1.35f);
                auto At = [&](const V2& Q, float Arc) { const float A = A0 + F.Turn + Arc / R; return V3(FMath::Cos(A) * Q.Y, S * Q.X, FMath::Sin(A) * Q.Y); };
                G.Append({ At(Low, -F.Wide * 1.25f), At(Top, -F.Wide), At(Top, F.Wide), At(Low, F.Wide * 1.25f) });
            }
            const float Am = A0 + 0.12f;
            const V3 In(FMath::Cos(Am) * R * 0.7f, S * H * 0.45f, FMath::Sin(Am) * R * 0.7f);
            M.Skin(G, 4, In);
            for (int32 E : { 0, Steps - 1 }) // ends of the bar
            {
                const V3 C = 0.25f * (G[E * 4] + G[E * 4 + 1] + G[E * 4 + 2] + G[E * 4 + 3]);
                M.Skin({ G[E * 4], G[E * 4 + 1], G[E * 4 + 3], G[E * 4 + 2] }, 2, E == 0 ? C + V3(0.f, S * 0.1f, 0.f) : C + V3(FMath::Cos(Am), 0.f, FMath::Sin(Am)) * 0.1f);
            }
        }
    }

    // Rim: flange, lock ring, drop centre and dished disc on both faces.
    auto Face = [&](float S, const TArray<V2>& Q, int32 Seg) // profile given for the +Y face, from the flange inwards
    {
        TArray<V2> F;
        if (S > 0.f) { F = Q; } else { for (int32 I = Q.Num() - 1; I >= 0; --I) { F.Add(V2(-Q[I].X, Q[I].Y)); } }
        M.Lathe(F, Seg);
    };
    for (float S : { -1.f, 1.f })
    {
        const float Y = S == Out ? H * (0.78f - Dish) : H * 0.10f;
        M.Mat = ETerraMat::Paint;
        if (S != Out) // faces the frame: only the outline shows
        {
            Face(S, { V2(H * 0.74f, Rim + 0.01f), V2(H * 0.86f, Rim + 0.045f), V2(H * 0.82f, Rim - 0.018f), V2(Y, Rim - 0.07f), V2(Y + 0.03f, 0.f) }, 24);
            continue;
        }
        Face(S, { V2(H * 0.74f, Rim + 0.01f), V2(H * 0.82f, Rim + 0.045f), V2(H * 0.87f, Rim + 0.045f), V2(H * 0.88f, Rim + 0.02f), V2(H * 0.86f, Rim - 0.012f), V2(H * 0.80f, Rim - 0.018f), V2(H * 0.785f, Rim - 0.040f),
                  V2(FMath::Min(Y + 0.05f, H * 0.7f), Rim - 0.060f), V2(Y, Rim - 0.10f), V2(Y + 0.012f, Rim * 0.62f), V2(Y + 0.035f, Rim * 0.52f), V2(Y + 0.035f, Rim * 0.40f) }, 32);
        M.Mat = ETerraMat::Frame;
        Face(S, { V2(Y + 0.030f, Rim * 0.50f), V2(Y + 0.060f, Rim * 0.50f), V2(Y + 0.070f, Rim * 0.46f), V2(Y + 0.13f, Rim * 0.43f), V2(Y + 0.150f, Rim * 0.38f), V2(Y + 0.155f, Rim * 0.16f), V2(Y + 0.175f, Rim * 0.13f), V2(Y + 0.175f, 0.f) }, 20);
        D.Mat = ETerraMat::Steel;
        for (int32 I = 0; I < 18; ++I) // wheel nuts, hub bolts
        {
            const bool bNut = I < 12;
            const float A = 2.f * UE_PI * float(I) / (bNut ? 12.f : 6.f), Ring = Rim * (bNut ? 0.68f : 0.29f), Size = bNut ? 0.021f : 0.015f;
            const V3 B(FMath::Cos(A) * Ring, S * (Y + (bNut ? 0.010f : 0.150f)), FMath::Sin(A) * Ring);
            D.Cylinder(B, B + V3(0.f, S * Size, 0.f), Size, 6, 0.f);
        }
        D.Cylinder(V3(Rim - 0.13f, S * Y, 0.f), V3(Rim - 0.12f, S * (Y + 0.07f), 0.02f), 0.007f, 6, 0.f); // valve
    }

    // Mud: packed between the bars, splashed on the side walls and in the dish.
    M.Mud([&](float U, float T, V3& Q, V3& N, float& B)
    {
        const float A = 2.f * UE_PI * U, Y = FMath::Lerp(-0.86f, 0.86f, T) * H;
        const V3 Rad(FMath::Cos(A), 0.f, FMath::Sin(A));
        Q = Rad * (Rc - 0.012f * FMath::Square(Y / H) - 0.004f) + V3(0.f, Y, 0.f); N = Rad; B = 0.12f;
    }, 44, 4, 0.030f);
    for (float S : { -1.f, 1.f })
    {
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B)
        {
            const float A = 2.f * UE_PI * U, F = FMath::Lerp(1.f, 7.f, T);
            const int32 K = FMath::Min(6, FMath::FloorToInt32(F)) + 1;
            const V2 C = FMath::Lerp(Half[K - 1], Half[K], F - float(K - 1));
            const V3 Rad(FMath::Cos(A), 0.f, FMath::Sin(A));
            Q = Rad * C.Y + V3(0.f, S * C.X, 0.f); N = V3(0.f, S, 0.f) + Rad * (T * 0.8f - 0.2f); N.Normalize(); B = 0.55f * T - 0.22f;
        }, S == Out ? 36 : 20, S == Out ? 5 : 3, 0.014f);
    }
    M.Mud([&](float U, float T, V3& Q, V3& N, float& B)
    {
        const float A = 2.f * UE_PI * U, Y = H * (0.78f - Dish);
        const V3 Rad(FMath::Cos(A), 0.f, FMath::Sin(A));
        Q = Rad * FMath::Lerp(Rim * 0.56f, Rim - 0.07f, T) + V3(0.f, Out * (Y + 0.008f + 0.02f * T * T), 0.f); N = V3(0.f, Out, 0.f); B = 0.8f * T - 0.55f;
    }, 30, 3, 0.012f);
}

FTerraMesh& HingedDoor(FTerraVehicleModel& V, EPart Frame, const V3& Pivot, float Angle)
{
    FTerraLever& L = *V.Levers.Add_GetRef(MakeUnique<FTerraLever>());
    L.Frame = Frame;
    L.Pivot = Pivot;
    L.Turns = { { ETerraGive::Door, V3(0.f, 0.f, 1.f), Angle } };
    L.Mesh.GroundZ = Pivot.Z;
    return L.Mesh;
}

TArray<V3> WideCab(FTerraVehicleModel& V, FTerraMesh& M, FTerraMesh& D, const FWideCab& C)
{
    // The door slides back along the cab, clear of the ladder's hand rails: a turn about a point 50 m to the side is, over
    // its 75 cm of travel, a straight line that moves 3 cm outwards.
    const V3 Hinge(0.5f * (C.Rear + C.Front - 0.31f) + 2.f, -C.Half - 50.f, C.Floor);
    FTerraMesh& Door = HingedDoor(V, EPart::Chassis, Hinge, 0.859f);
    const FTerraMesh::FScope Hung(Door, -Hinge);
    TArray<V3> Holds;
    V.Roof = FBox3f(V3(C.Rear - 0.07f, -C.Half, C.Floor), V3(C.Front, C.Half, C.Top + 0.17f));
    const float Rise = C.Top - C.Waist, Xq = C.Front - 0.44f; // front edge of the door
    // Side surface: leans in above the waist, tapers towards the screen.
    auto Side = [&](float X, float Z, float S)
    {
        const float T = FMath::Clamp((Z - C.Waist) / Rise, 0.f, 1.f), F = FMath::Clamp((X - Xq) / 0.44f, 0.f, 1.f);
        return V3(X, S * (C.Half - 0.09f * T - 0.09f * F), Z);
    };
    auto Front = [&](float Z) { return C.Front - 0.26f * FMath::Clamp((Z - C.Screen) / (C.Top - C.Screen), 0.f, 1.f); };
    const float Xr = C.Rear, Zs = C.Waist + 0.16f, Zt = C.Top - 0.10f, Xd = Xr + 0.13f; // window sill, window top, rear edge of the door
    const float Xt = Front(C.Top), Notch = C.Guard + 0.05f;
    M.Mat = ETerraMat::Frame;
    M.Box(V3(0.5f * (Xr + C.Front), 0.f, C.Floor), V3(0.5f * (C.Front - Xr), 0.74f, 0.05f), 0.015f);
    for (float S : { -1.f, 1.f })
    {
        const V3 Off(0.f, S, 0.f);
        FTerraMesh& Dm = S < 0.f ? Door : M;
        FTerraMesh& Dd = S < 0.f ? Door : D;
        M.Mat = Dm.Mat = ETerraMat::Paint;
        // Pillars of the protective frame, broad and well rounded.
        M.Strut(Side(Xr + 0.05f, C.Floor, S), Side(Xr + 0.05f, C.Waist, S), Off, 0.065f, 0.05f, 0.022f);
        M.Strut(Side(Xr + 0.05f, C.Waist - 0.02f, S), Side(Xr + 0.09f, C.Top, S), Off, 0.065f, 0.05f, 0.022f);
        M.Strut(Side(C.Front - 0.05f, C.Guard + 0.02f, S), Side(C.Front - 0.05f, C.Screen, S), V3(0.6f, S, 0.f), 0.055f, 0.05f, 0.022f);
        M.Strut(Side(C.Front - 0.05f, C.Screen - 0.03f, S), Side(Xt - 0.05f, C.Top, S), V3(0.6f, S, 0.f), 0.050f, 0.05f, 0.022f);
        M.Strut(Side(Xr + 0.04f, C.Top - 0.04f, S), Side(Xt - 0.02f, C.Top - 0.04f, S), Off, 0.055f, 0.05f, 0.020f);
        // Fixed panel under the quarter light.
        M.Slab({ Side(Xq + 0.01f, C.Guard + 0.02f, S), Side(C.Front - 0.08f, C.Guard + 0.02f, S), Side(C.Front - 0.08f, C.Screen - 0.02f, S), Side(Xq + 0.01f, C.Screen - 0.02f, S) }, Off, 0.05f, 0.012f);
        // Door with a corner cut out for the mudguard, standing a little proud of its frame.
        const float Yd = C.Half + 0.004f;
        Dm.Prism({ V2(Xd, C.Floor + 0.03f), V2(Xd + 0.33f, C.Floor + 0.03f), V2(Xd + 0.50f, Notch), V2(Xq - 0.01f, Notch), V2(Xq - 0.01f, Zs), V2(Xd, Zs) }, S * (Yd - 0.05f), S * (Yd + 0.012f), 0.014f);
        const V3 Dr[4] = { Side(Xd + 0.03f, Zs - 0.02f, S), Side(Xq - 0.04f, Zs - 0.02f, S), Side(Xq - 0.04f, Zt, S), Side(Xd + 0.05f, Zt, S) };
        for (const FIntPoint& E : { FIntPoint(1, 2), FIntPoint(2, 3), FIntPoint(3, 0) }) { Dm.Strut(Dr[E.X] + Off * 0.012f, Dr[E.Y] + Off * 0.012f, Off, 0.034f, 0.028f, 0.012f); }
        // Panes, each in a rubber seal.
        auto Pane = [&](FTerraMesh& G, const TArray<V3>& Q)
        {
            G.Mat = ETerraMat::Glass;
            G.Quad(Q[0], Q[1], Q[2], Q[3]);
            const V3 In = -Off * 0.012f; // laminated: the second sheet makes the side windows darker than the screen
            G.Quad(Q[0] + In, Q[1] + In, Q[2] + In, Q[3] + In);
            G.Mat = ETerraMat::Rubber;
            G.Tube({ Q[0], Q[1], Q[2], Q[3], Q[0] }, 0.016f, 6);
        };
        Pane(Dm, { Side(Xd + 0.06f, Zs, S), Side(Xq - 0.07f, Zs, S), Side(Xq - 0.07f, Zt - 0.03f, S), Side(Xd + 0.08f, Zt - 0.03f, S) });
        Pane(M, { Side(Xq + 0.01f, C.Screen - 0.02f, S), Side(Front(C.Screen) - 0.11f, C.Screen - 0.02f, S), Side(Front(Zt) - 0.11f, Zt + 0.02f, S), Side(Xq + 0.01f, Zt + 0.02f, S) });
        // Hinges, handle and lock.
        Dd.Mat = ETerraMat::Frame;
        for (float Z : { C.Guard + 0.12f, Zs + 0.32f, Zt - 0.15f }) { const V3 Q = Side(Xq - 0.012f, Z, S) + Off * 0.045f; Dd.Cylinder(Q - V3(0.f, 0.f, 0.055f), Q + V3(0.f, 0.f, 0.055f), 0.018f, 10); }
        Dd.Box(V3(Xd + 0.16f, S * (Yd + 0.018f), Zs - 0.13f), V3(0.10f, 0.012f, 0.045f), 0.008f);
        Dd.Mat = ETerraMat::Chrome;
        Dd.Tube({ V3(Xd + 0.09f, S * (Yd + 0.02f), Zs - 0.13f), V3(Xd + 0.09f, S * (Yd + 0.055f), Zs - 0.13f), V3(Xd + 0.23f, S * (Yd + 0.055f), Zs - 0.13f), V3(Xd + 0.23f, S * (Yd + 0.02f), Zs - 0.13f) }, 0.011f, 8);
        // Grab rail beside the door.
        M.Mat = ETerraMat::Frame;
        const V3 Ra = Side(Xr + 0.04f, C.Floor + 0.15f, S) + Off * 0.13f, Rb = Side(Xr + 0.06f, Zt - 0.45f, S) + Off * 0.15f;
        Rail(M, { Side(Xr + 0.04f, C.Floor + 0.12f, S) + Off * 0.05f, Ra, Rb, Side(Xr + 0.06f, Zt - 0.42f, S) + Off * 0.05f }, 0.016f);
        if (S < 0.f) { Holds = { FMath::Lerp(Ra, Rb, 0.25f), FMath::Lerp(Ra, Rb, 0.85f), Side(C.Front - 0.16f, C.Screen + 0.29f, S) - Off * 0.095f }; } // the last: handle inside the front pillar
        Mirror(D, Side(Xt + 0.02f, C.Top - 0.10f, S) + Off * 0.04f, S);
    }
    M.Mat = ETerraMat::Paint;
    const float Yb = C.Half - 0.10f, Yf = C.Half - 0.17f, Yu = Yf - 0.09f;
    M.Slab({ V3(Xr, -Yb, C.Floor), V3(Xr, Yb, C.Floor), V3(Xr, Yb, Zs), V3(Xr, -Yb, Zs) }, V3(-1.f, 0.f, 0.f), 0.05f, 0.014f);
    M.Slab({ V3(C.Front, -Yf, C.Floor + 0.3f), V3(C.Front, Yf, C.Floor + 0.3f), V3(C.Front, Yf, C.Screen), V3(C.Front, -Yf, C.Screen) }, V3(1.f, 0.f, 0.f), 0.05f, 0.012f);
    for (float X : { Xr + 0.09f, Xt - 0.05f }) { M.Box(V3(X, 0.f, C.Top - 0.045f), V3(0.045f, C.Half - 0.17f, 0.055f), 0.018f); }
    auto Wide = [&](const V3& A, const V3& B, const V3& E, const V3& F)
    {
        M.Mat = ETerraMat::Glass;
        M.Quad(A, B, E, F);
        M.Mat = ETerraMat::Rubber;
        M.Tube({ A, B, E, F, A }, 0.018f, 6);
    };
    const float X0 = Front(C.Screen) - 0.005f, X1 = Front(Zt) - 0.005f;
    Wide(V3(X0, -Yf, C.Screen + 0.01f), V3(X0, Yf, C.Screen + 0.01f), V3(X1, Yu, Zt), V3(X1, -Yu, Zt));
    Wide(V3(Xr + 0.01f, -Yb + 0.07f, Zs + 0.02f), V3(Xr + 0.01f, Yb - 0.07f, Zs + 0.02f), V3(Xr + 0.05f, Yb - 0.13f, Zt), V3(Xr + 0.05f, -Yb + 0.13f, Zt));
    // Wipers on the raked glass.
    const V3 Rake = (V3(X1, 0.f, Zt) - V3(X0, 0.f, C.Screen)).GetSafeNormal();
    D.Mat = ETerraMat::Frame;
    for (float Y : { -0.42f, 0.34f })
    {
        // Parked along the lower edge, out of the driver's view.
        const V3 A(X0 + 0.03f, Y, C.Screen + 0.02f), E = A + Rake * 0.075f + V3(0.f, 0.30f, 0.f);
        D.Cylinder(A - V3(0.03f, 0.f, 0.f), A + V3(0.02f, 0.f, 0.f), 0.022f, 10);
        D.Tube({ A, E }, 0.009f, 6);
        D.Tube({ E - V3(0.f, 0.30f, 0.f), E + V3(0.f, 0.26f, 0.f) }, 0.010f, 5);
    }

    // Roof: one pressed shell with a drip edge, a raised pad for the air conditioning and work lights in the brow.
    M.Mat = ETerraMat::Paint;
    const float Xa = Xr - 0.07f, Xb = Xt + 0.13f, Yo = C.Half - 0.02f, Z = C.Top;
    TArray<V3> G;
    struct FRow { float In, Up; };
    const FRow Rows[] = { { 0.03f, -0.015f }, { 0.f, 0.f }, { 0.f, 0.055f }, { 0.035f, 0.10f }, { 0.13f, 0.145f }, { 0.30f, 0.170f } };
    constexpr int32 Ring = 8;
    for (const FRow& R : Rows)
    {
        const float Cut = 0.17f; // cropped corners
        const float Ax = Xa + R.In, Bx = Xb - R.In, Y = Yo - R.In, K = FMath::Max(0.03f, Cut - R.In * 0.4f);
        const V2 Q[Ring] = { V2(Ax, -Y + K), V2(Ax + K, -Y), V2(Bx - K * 1.3f, -Y), V2(Bx, -Y + K * 1.6f), V2(Bx, Y - K * 1.6f), V2(Bx - K * 1.3f, Y), V2(Ax + K, Y), V2(Ax, Y - K) };
        for (int32 I = 0; I <= Ring; ++I) { G.Add(V3(Q[I % Ring].X, Q[I % Ring].Y, Z + R.Up)); }
    }
    M.Skin(G, Ring + 1, V3(0.5f * (Xa + Xb), 0.f, Z + 0.02f));
    TArray<V3> Lid, Under;
    for (int32 I = 0; I < Ring; ++I) { Lid.Add(G[5 * (Ring + 1) + I]); Under.Add(G[I]); }
    M.Slab(Lid, V3(0.f, 0.f, 1.f), 0.02f, 0.002f);
    M.Mat = ETerraMat::Interior;
    M.Slab(Under, V3(0.f, 0.f, -1.f), 0.02f, 0.002f);
    M.Mat = ETerraMat::Paint;
    M.Box(V3(Xa + 0.52f, 0.f, Z + 0.185f), V3(0.30f, 0.48f, 0.035f), 0.025f);
    M.Mat = ETerraMat::Frame;
    D.Mat = ETerraMat::Frame;
    D.Grille(V3(Xa + 0.225f, 0.f, Z + 0.185f), V2(0.40f, 0.022f), 3, 0.014f);
    for (float Y : { -0.62f, -0.40f, 0.40f, 0.62f }) { Lamp(D, V3(Xb - 0.05f, Y, Z + 0.155f), 0.f, 0.062f, false); }
    for (float Y : { -0.62f, 0.62f }) { Lamp(D, V3(Xa + 0.06f, Y, Z + 0.155f), 180.f, 0.062f, false); }
    M.Mat = ETerraMat::Frame;
    M.Cylinder(V3(Xa + 0.28f, 0.70f, Z + 0.14f), V3(Xa + 0.28f, 0.70f, Z + 0.20f), 0.062f, 16);
    M.Mat = ETerraMat::BrakeLamp;
    M.Cylinder(V3(Xa + 0.28f, 0.70f, Z + 0.20f), V3(Xa + 0.28f, 0.70f, Z + 0.31f), 0.052f, 18, 0.022f);

    FCab In;
    In.Centre = V3(0.5f * (Xr + C.Front), 0.f, 0.5f * (C.Floor + C.Top)); In.Half = V3(0.5f * (C.Front - Xr) - 0.04f, 0.76f, 0.5f * (C.Top - C.Floor) - 0.03f);
    In.Seat = C.Hips.X; In.SeatY = C.Hips.Y; In.SeatZ = C.Hips.Z;
    CabInterior(M, In);
    M.Mat = ETerraMat::Interior;
    M.Box(V3(C.Hips.X - 0.02f, C.Hips.Y, 0.5f * (C.Floor + C.Hips.Z - 0.42f)), V3(0.22f, 0.24f, 0.5f * (C.Hips.Z - 0.42f - C.Floor)), 0.03f);
    LineWideCab(M, D, Door, C, Side, Front);
    M.Mat = ETerraMat::Interior;
    // Dash: rolled top, vents and switches. The instruments and the display belong to Cockpit.
    const float Fx = C.Front, Zd = C.Screen;
    M.Prism({ V2(Fx - 0.17f, Zd - 0.24f), V2(Fx - 0.06f, Zd - 0.26f), V2(Fx - 0.05f, Zd - 0.015f), V2(Fx - 0.09f, Zd - 0.005f), V2(Fx - 0.125f, Zd - 0.015f), V2(Fx - 0.145f, Zd - 0.045f) }, -Yf, Yf, 0.015f);
    {
        const FTerraMesh::FScope Sm(M, V3(Fx - 0.158f, C.Hips.Y, Zd - 0.135f), FRotator3f(8.f, 180.f, 0.f)); // X towards the driver, Y to his left
        const FTerraMesh::FScope Sd(D, V3(Fx - 0.158f, C.Hips.Y, Zd - 0.135f), FRotator3f(8.f, 180.f, 0.f));
        for (float Y : { 0.40f, -0.76f + 0.36f, -0.70f }) // air vents
        {
            M.Mat = ETerraMat::Rubber;
            M.Box(V3(0.006f, Y, 0.045f), V3(0.012f, 0.075f, 0.040f), 0.006f);
            D.Mat = ETerraMat::Interior;
            for (int32 I = 0; I < 4; ++I) { D.Box(V3(0.020f, Y, 0.020f + 0.017f * float(I)), V3(0.004f, 0.066f, 0.0045f), 0.f); }
        }
        for (int32 I = 0; I < 12; ++I) // two rows of rocker switches, some with a white mark
        {
            const V3 At(0.012f, -0.335f - 0.042f * float(I % 6), -0.030f - 0.046f * float(I / 6));
            D.Mat = ETerraMat::Rubber;
            D.Box(At, V3(0.008f, 0.017f, 0.019f), 0.f);
            D.Mat = (I % 5) == 2 ? ETerraMat::BrakeLamp : ETerraMat::Accent;
            D.Box(At + V3(0.0085f, 0.f, 0.009f), V3(0.0008f, 0.006f, 0.002f), 0.f);
        }
    }
    return Holds;
}
}

float TerraTruckRise(float X) { return 0.45f * FMath::Clamp((0.05f - X) / 0.9f, 0.f, 1.f); }

namespace TerraTruckShape { static const FVector2f Table[4] = { FVector2f(0.55f, 0.10f), FVector2f(0.73f, 0.48f), FVector2f(1.42f, 0.92f), FVector2f(1.46f, 1.70f) }; }

float TerraTruckHalf(float Z)
{
    using TerraTruckShape::Table;
    if (Z <= Table[0].Y) { return Table[0].X; }
    for (int32 I = 0; I < 3; ++I) { if (Z < Table[I + 1].Y) { return FMath::Lerp(Table[I].X, Table[I + 1].X, (Z - Table[I].Y) / (Table[I + 1].Y - Table[I].Y)); } }
    return Table[3].X;
}

float TerraTruckFill(float Depth, float Rise)
{
    using TerraTruckShape::Table;
    if (Depth <= 0.f) { return 0.f; }
    float Area = Depth * 2.592f, Z = TerraTruckFloor + Rise; // width of the core's section
    for (int32 I = 0; I < 3; ++I)
    {
        const float Zt = Table[I + 1].Y;
        if (Z >= Zt) { continue; }
        const float W0 = 2.f * TerraTruckHalf(Z), W1 = 2.f * Table[I + 1].X, L = Zt - Z, A = 0.5f * (W0 + W1) * L;
        if (Area < A)
        {
            const float K = (W1 - W0) / L; // W0 d + K d2 / 2 = Area
            return Z - TerraTruckFloor - Rise + (K > 1.e-3f ? (FMath::Sqrt(W0 * W0 + 2.f * K * Area) - W0) / K : Area / W0);
        }
        Area -= A;
        Z = Zt;
    }
    return Z - TerraTruckFloor - Rise + Area / (2.f * Table[3].X);
}