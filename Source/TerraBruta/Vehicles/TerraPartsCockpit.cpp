// What the driver works with, laid out from the hips so that every control is within reach of the arms and legs.
// Each lever, wheel and pedal is a mesh of its own that turns about its pivot; the grip points of the hands and feet are given
// in the space of the same lever, so the pose of the driver cannot drift away from what is drawn.
#include "Vehicles/TerraVehicleParts.h"

namespace TerraParts
{
namespace
{
constexpr float ConsoleY = 0.315f, EyeX = 0.07f, EyeZ = 0.69f; // from the hips; the eyes of a seated adult

FTerraLever& NewLever(FTerraVehicleModel& V, EPart Frame, const V3& Pivot, const FRotator3f& Rest, const TArray<FTerraLever::FTurn>& Turns)
{
    TUniquePtr<FTerraLever>& L = V.Levers.Add_GetRef(MakeUnique<FTerraLever>());
    L->Frame = Frame;
    L->Pivot = Pivot;
    L->Rest = Rest;
    L->Turns = Turns;
    L->Mesh.GroundZ = 2.2f; // inside the cab: little dirt
    return *L;
}

// Pistol grip on a short shaft with a rubber boot. Side: which hand holds it.
void StickMesh(FTerraMesh& M, float Side)
{
    M.Mat = ETerraMat::Rubber;
    for (int32 I = 0; I < 4; ++I) { const float R = 0.036f - 0.0065f * float(I); M.Cylinder(V3(0.f, 0.f, -0.004f + 0.012f * float(I)), V3(0.f, 0.f, 0.010f + 0.012f * float(I)), R, 18, 0.004f); }
    M.Mat = ETerraMat::Chrome;
    M.Cylinder(V3(0.f, 0.f, 0.03f), V3(0.f, 0.f, 0.078f), 0.0075f, 12);
    M.Mat = ETerraMat::Interior;
    M.Cylinder(V3(0.f, 0.f, 0.070f), V3(0.001f, 0.f, 0.080f), 0.024f, 18, 0.004f);
    M.Tube({ V3(0.f, 0.f, 0.076f), V3(0.f, 0.f, 0.100f), V3(0.003f, 0.f, 0.130f), V3(0.008f, 0.f, 0.160f), V3(0.016f, 0.f, 0.186f) }, 0.0175f, 14);
    M.Mat = ETerraMat::Rubber;
    for (int32 I = 0; I < 5; ++I) { const float Z = 0.100f + 0.013f * float(I); M.Tube({ V3(0.0205f + 0.003f * float(I) * 0.6f, -0.008f, Z), V3(0.0225f + 0.003f * float(I) * 0.6f, 0.f, Z), V3(0.0205f + 0.003f * float(I) * 0.6f, 0.008f, Z) }, 0.0022f, 5); }
    M.Mat = ETerraMat::Interior;
    {
        const FTerraMesh::FScope S(M, V3(0.022f, 0.f, 0.200f), FRotator3f(-24.f, 0.f, 0.f)); // head, tipped towards the driver's thumb
        M.Box(V3::ZeroVector, V3(0.027f, 0.024f, 0.017f), 0.009f);
        M.Mat = ETerraMat::Rubber;
        M.Cylinder(V3(-0.006f, -Side * 0.010f, 0.015f), V3(-0.006f, -Side * 0.010f, 0.022f), 0.0075f, 14, 0.002f);
        M.Mat = ETerraMat::BrakeLamp;
        M.Cylinder(V3(0.010f, Side * 0.008f, 0.015f), V3(0.010f, Side * 0.008f, 0.020f), 0.0055f, 12, 0.001f);
        M.Mat = ETerraMat::Accent;
        M.Cylinder(V3(0.010f, -Side * 0.012f, 0.015f), V3(0.010f, -Side * 0.012f, 0.020f), 0.0045f, 12, 0.001f);
    }
    M.Mat = ETerraMat::Rubber;
    M.Box(V3(0.034f, 0.f, 0.168f), V3(0.005f, 0.008f, 0.012f), 0.003f); // trigger
}

FTerraGrip StickGrip(int32 Lever, float Side)
{
    FTerraGrip G;
    G.bUsed = true;
    G.Lever = Lever;
    G.Pos = V3(0.003f, 0.f, 0.130f);
    G.Along = V3(0.95f, -Side * 0.30f, 0.06f);
    G.Palm = V3(-0.10f, -Side, 0.f);
    return G;
}

// Side console under the armrest, with the boot plate of its lever, switches and a dial.
void Console(FTerraMesh& M, FTerraMesh& D, const V3& H, float S)
{
    const float Y = H.Y + S * ConsoleY;
    M.Mat = ETerraMat::Interior;
    M.Prism({ V2(H.X - 0.16f, H.Z - 0.05f), V2(H.X + 0.38f, H.Z - 0.02f), V2(H.X + 0.45f, H.Z + 0.03f), V2(H.X + 0.445f, H.Z + 0.066f), V2(H.X + 0.40f, H.Z + 0.080f), V2(H.X + 0.22f, H.Z + 0.080f), V2(H.X + 0.19f, H.Z + 0.066f), V2(H.X - 0.16f, H.Z + 0.066f) }, Y - 0.062f, Y + 0.062f, 0.012f);
    M.Mat = ETerraMat::Frame;
    M.Strut(V3(H.X, Y, H.Z - 0.05f), V3(H.X - 0.03f, H.Y + S * 0.18f, H.Z - 0.23f), V3(0.f, S, 0.6f), 0.05f, 0.014f, 0.005f); // carried by the seat frame
    M.Box(V3(H.X + 0.31f, Y, H.Z + 0.0815f), V3(0.052f, 0.050f, 0.003f), 0.002f);
    D.Mat = ETerraMat::Rubber;
    for (int32 I = 0; I < 3; ++I)
    {
        const V3 At(H.X + 0.405f, Y + S * (0.030f - 0.030f * float(I)), H.Z + 0.080f);
        const FTerraMesh::FScope Sc(D, At, FRotator3f(-17.f, 0.f, 0.f));
        D.Mat = ETerraMat::Rubber;
        D.Box(V3::ZeroVector, V3(0.015f, 0.011f, 0.006f), 0.002f);
        D.Mat = I == 1 ? ETerraMat::BrakeLamp : ETerraMat::Accent;
        D.Box(V3(0.006f, 0.f, 0.0063f), V3(0.002f, 0.006f, 0.0006f), 0.f);
    }
    D.Mat = ETerraMat::Chrome;
    for (float X : { -0.043f, 0.043f }) { for (float W : { -0.041f, 0.041f }) { D.Cylinder(V3(H.X + 0.31f + X, Y + W, H.Z + 0.084f), V3(H.X + 0.31f + X, Y + W, H.Z + 0.0865f), 0.0035f, 8, 0.0008f); } }
}

// Hinged at the heel; the grip is where the sole rests.
void Pedal(FTerraVehicleModel& V, FTerraMesh& M, const FCockpit& C, float X, float S, ETerraGive Give, float Angle)
{
    const V3 Heel(C.Hips.X + X, C.Hips.Y + S * C.FeetWide, C.Floor + 0.012f);
    const int32 I = V.Levers.Num();
    constexpr float Rise = 32.f;
    FTerraLever& L = NewLever(V, C.Frame, Heel, FRotator3f(Rise, 0.f, 0.f), { { Give, V3(0.f, 1.f, 0.f), Angle } });
    FTerraMesh& P = L.Mesh;
    P.Mat = ETerraMat::Steel;
    P.Box(V3(0.135f, 0.f, 0.f), V3(0.125f, 0.044f, 0.005f), 0.003f);
    P.Cylinder(V3(0.f, -0.048f, 0.f), V3(0.f, 0.048f, 0.f), 0.009f, 12);
    P.Mat = ETerraMat::Rubber;
    P.Box(V3(0.145f, 0.f, 0.008f), V3(0.105f, 0.040f, 0.004f), 0.002f);
    for (int32 K = 0; K < 7; ++K) { P.Box(V3(0.060f + 0.028f * float(K), 0.f, 0.0135f), V3(0.005f, 0.036f, 0.0022f), 0.001f); }
    M.Mat = ETerraMat::Frame; // hinge and linkage on the floor
    for (float W : { -0.056f, 0.056f }) { M.Box(Heel + V3(0.f, W, -0.004f), V3(0.018f, 0.006f, 0.014f), 0.003f); }
    if (Give == ETerraGive::None) { M.Prism({ V2(Heel.X, Heel.Z - 0.010f), V2(Heel.X + 0.21f, Heel.Z - 0.010f), V2(Heel.X + 0.21f, Heel.Z + 0.120f) }, Heel.Y - 0.040f, Heel.Y + 0.040f, 0.004f); }
    else { M.Tube({ V3(Heel.X + 0.17f, Heel.Y, Heel.Z - 0.010f), V3(Heel.X + 0.165f, Heel.Y, Heel.Z + 0.07f) }, 0.007f, 8); }
    FTerraGrip& G = V.Feet[S < 0.f ? 0 : 1];
    G.bUsed = true;
    G.Lever = I;
    G.Pos = V3(0.035f, 0.f, 0.015f);
    G.Along = V3(1.f, S * 0.08f, 0.f);
    G.Palm = V3(0.f, 0.f, -1.f);
}
}

void Cockpit(FTerraVehicleModel& V, FTerraMesh& M, FTerraMesh& D, const FCockpit& C)
{
    const V3 H = C.Hips;
    // ---- hands ----
    for (float S : { -1.f, 1.f }) { Console(M, D, H + C.Lever, S); }
    const V3 Boot = C.Lever + V3(0.31f, 0.f, 0.086f);
    for (int32 Side = C.bWheel ? 1 : 0; Side < 2; ++Side)
    {
        const float S = Side == 0 ? -1.f : 1.f;
        const int32 I = V.Levers.Num();
        StickMesh(NewLever(V, C.Frame, H + Boot + V3(0.f, S * ConsoleY, 0.f), FRotator3f::ZeroRotator, Side == 0 ? C.Left : C.Right).Mesh, S);
        V.Hands[Side] = StickGrip(I, S);
    }
    if (C.bWheel)
    {
        // Local Z is the column, towards the driver; the rim lies in the XY plane.
        constexpr float R = 0.178f, Rise = 32.f;
        const V3 Hub = H + V3(0.385f, 0.f, C.WheelZ);
        const int32 I = V.Levers.Num();
        FTerraMesh& W = NewLever(V, C.Frame, Hub, FRotator3f(Rise, 0.f, 0.f), { { ETerraGive::Steer, V3(0.f, 0.f, 1.f), 32.f } }).Mesh;
        TArray<V3> Ring;
        for (int32 K = 0; K <= 40; ++K) { const float A = 2.f * UE_PI * float(K) / 40.f; Ring.Add(V3(FMath::Cos(A) * R, FMath::Sin(A) * R, 0.f)); }
        W.Mat = ETerraMat::Rubber;
        W.Tube(Ring, 0.0145f, 12);
        W.Mat = ETerraMat::Interior;
        for (float Deg : { -90.f, 90.f, 180.f })
        {
            const V3 Dir(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg)), 0.f);
            W.Strut(Dir * 0.035f - V3(0.f, 0.f, 0.022f), Dir * (R - 0.006f), V3(0.f, 0.f, 1.f), 0.015f, 0.005f, 0.003f);
        }
        W.Cylinder(V3(0.f, 0.f, -0.034f), V3(0.f, 0.f, -0.006f), 0.052f, 26, 0.008f);
        W.Mat = ETerraMat::Accent;
        W.Cylinder(V3(0.f, 0.f, -0.007f), V3(0.f, 0.f, -0.0045f), 0.024f, 22, 0.001f);
        FTerraGrip& G = V.Hands[0];
        G.bUsed = true;
        G.Lever = I;
        G.Pos = V3(0.30f * R, -0.954f * R, 0.f); // above the spoke, so that the fingers are free to close
        G.Along = V3(0.42f, 0.16f, -0.89f); // across the rim, as far as the wrist bends: the fingers close round it
        G.Palm = V3(-0.28f, 0.96f, 0.f);
        G.Follow = 0.75f;
        // Column with its shroud, two stalks and a boot at the floor.
        const FQuat4f Turn = FRotator3f(Rise, 0.f, 0.f).Quaternion();
        const V3 Down = Turn.RotateVector(V3(0.f, 0.f, -1.f)), Foot = Hub + Down * ((Hub.Z - C.Floor) / -Down.Z);
        M.Mat = ETerraMat::Interior;
        M.Cylinder(Hub + Down * 0.036f, Hub + Down * 0.20f, 0.042f, 22, 0.010f);
        M.Mat = ETerraMat::Frame;
        M.Cylinder(Hub + Down * 0.18f, Foot, 0.026f, 16);
        M.Mat = ETerraMat::Rubber;
        for (int32 K = 0; K < 4; ++K) { const V3 At = Foot - Down * (0.012f + 0.020f * float(K)); M.Cylinder(At, At - Down * 0.016f, 0.062f - 0.007f * float(K), 18, 0.006f); }
        for (float S : { -1.f, 1.f })
        {
            const V3 A = Hub + Down * 0.085f + V3(0.f, S * 0.035f, 0.f);
            M.Mat = ETerraMat::Interior;
            M.Tube({ A, A + V3(0.012f, S * 0.05f, 0.014f), A + V3(0.020f, S * 0.105f, 0.026f) }, 0.0055f, 8);
            M.Mat = ETerraMat::Rubber;
            M.Cylinder(A + V3(0.018f, S * 0.095f, 0.024f), A + V3(0.024f, S * 0.128f, 0.032f), 0.009f, 12, 0.003f);
        }
    }
    // ---- feet ----
    const float Px = C.FeetAt > 0.f ? C.FeetAt : FMath::Clamp(C.Front - 0.25f, 0.44f, 0.55f);
    if (C.bTravel)
    {
        Pedal(V, M, C, Px, -1.f, ETerraGive::LeftTrack, 12.f);
        Pedal(V, M, C, Px, 1.f, ETerraGive::RightTrack, 12.f);
        for (float S : { -1.f, 1.f }) // the travel levers stand on the same shafts
        {
            const int32 I = V.Levers.Num() - (S < 0.f ? 2 : 1);
            FTerraMesh& P = V.Levers[I]->Mesh;
            const FTerraMesh::FScope Back(P, V3::ZeroVector, FRotator3f(-32.f, 0.f, 0.f));
            P.Mat = ETerraMat::Steel;
            P.Tube({ V3(0.04f, -S * 0.052f, 0.03f), V3(0.10f, -S * 0.050f, 0.22f), V3(0.09f, -S * 0.040f, 0.70f) }, 0.0090f, 10);
            P.Mat = ETerraMat::Rubber;
            P.Cylinder(V3(0.09f, -S * 0.066f, 0.70f), V3(0.09f, S * 0.070f, 0.70f), 0.0165f, 14, 0.006f); // cross grips: one hand can take both
        }
    }
    else
    {
        const bool bGas = C.bWheel && C.Right[0].Give != ETerraGive::Throttle;
        Pedal(V, M, C, Px, -1.f, bGas ? ETerraGive::Brake : ETerraGive::None, 14.f);
        Pedal(V, M, C, Px, 1.f, bGas ? ETerraGive::Gas : ETerraGive::Brake, 14.f);
    }

    // ---- instruments and display, both facing the eyes ----
    const V3 Eye = H + V3(EyeX, 0.f, EyeZ);
    auto Screen = [&](int32 Page, const V3& At, const FVector2f& Half)
    {
        const V3 To = Eye - At;
        FTerraScreen& S = V.Screens.AddDefaulted_GetRef();
        S.Frame = C.Frame;
        S.Page = Page;
        S.Centre = At;
        S.Half = Half;
        S.Roll = Page == 3 ? C.TabletRoll : 0.f;
        S.Yaw = FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X));
        S.Tilt = FMath::RadiansToDegrees(FMath::Atan2(To.Z, To.Size2D()));
        const FTerraMesh::FScope Sm(M, At, FRotator3f(S.Tilt, S.Yaw, S.Roll)), Sd(D, At, FRotator3f(S.Tilt, S.Yaw, S.Roll));
        M.Mat = ETerraMat::Interior;
        M.Box(V3(-0.024f, 0.f, 0.f), V3(0.020f, Half.X + 0.020f, Half.Y + 0.018f), 0.010f);
        for (float K : { -1.f, 1.f }) // raised rim round the glass
        {
            M.Box(V3(-0.002f, 0.f, K * (Half.Y + 0.010f)), V3(0.006f, Half.X + 0.018f, 0.008f), 0.003f);
            M.Box(V3(-0.002f, K * (Half.X + 0.010f), 0.f), V3(0.006f, 0.008f, Half.Y + 0.010f), 0.003f);
        }
        M.Box(V3(0.016f, 0.f, Half.Y + 0.024f), V3(0.034f, Half.X + 0.024f, 0.005f), 0.004f); // hood against glare
        M.Mat = ETerraMat::Rubber;
        M.Box(V3(-0.005f, 0.f, 0.f), V3(0.002f, Half.X + 0.002f, Half.Y + 0.002f), 0.f);
        if (Page == 0) { for (int32 K = 0; K < 5; ++K) { D.Mat = K == 0 ? ETerraMat::BrakeLamp : ETerraMat::Accent; D.Box(V3(0.0045f, Half.X * (0.8f - 0.4f * float(K)), -Half.Y - 0.010f), V3(0.0012f, 0.009f, 0.0032f), 0.f); } }
    };
    if (C.bGauges)
    {
        // Above the rim of the wheel; without one lower down, clear of the blade.
        const V3 At = H + V3(FMath::Min(0.62f, C.Front - 0.14f), -0.045f, C.bWheel ? C.WheelZ + 0.145f : 0.265f); // a little to the left: the display begins beside it
        Screen(1, At, FVector2f(0.128f, 0.053f));
        M.Mat = ETerraMat::Interior; // stands on the dash
        M.Prism({ V2(At.X + 0.005f, At.Z - 0.02f), V2(At.X + 0.055f, At.Z - 0.02f), V2(H.X + C.Front - 0.02f, H.Z + 0.05f), V2(H.X + C.Front - 0.10f, H.Z + 0.05f) }, At.Y - 0.075f, At.Y + 0.075f, 0.012f);
    }
    if (C.bTablet)
    {
        // The windscreen is raked and the display leans with the line of sight: its upper corner reaches furthest. It comes
        // towards the eyes and gets smaller by the same share, which looks the same from the seat, until all of it is inside.
        const V3 Far = H + C.Tablet - Eye, Out = Far.GetSafeNormal();
        const FVector2f Full(0.095f, 0.1457f);
        const FQuat4f Face = FRotator3f(FMath::RadiansToDegrees(FMath::Atan2(-Far.Z, Far.Size2D())), FMath::RadiansToDegrees(FMath::Atan2(-Far.Y, -Far.X)), C.TabletRoll).Quaternion();
        constexpr float Clear = 0.025f;
        float Share = 1.f;
        const auto Fits = [&]
        {
            for (int32 K = 0; K < 8; ++K)
            {
                const V3 Q = Eye + Far * Share + Face.RotateVector(V3(K & 1 ? 0.050f : -0.044f, (K & 2 ? 1.f : -1.f) * (Full.X * Share + 0.024f), K & 4 ? Full.Y * Share + 0.029f : -Full.Y * Share - 0.018f));
                const V2 In = C.Room(Q.Z);
                if (Q.X > In.X - Clear || FMath::Abs(Q.Y - H.Y) > In.Y - Clear) { return false; }
            }
            return true;
        };
        if (C.Room) { while (Share > 0.55f && !Fits()) { Share -= 0.01f; } }
        UE_LOG(LogTerra, Display, TEXT("Cab display at %.0f %% of its distance, %s"), Share * 100.f, !C.Room || Fits() ? TEXT("inside the glass") : TEXT("STILL THROUGH THE GLASS"));
        const V3 At = Eye + Far * Share;
        Screen(3, At, Full * Share);
        M.Mat = ETerraMat::Frame; // arm to the pillar or the sill
        M.Cylinder(At + Out * 0.036f, At + Out * 0.060f, 0.026f, 18, 0.005f);
        M.Tube({ At + Out * 0.055f, At + Out * 0.095f + V3(0.f, 0.02f, 0.f), H + C.Mount }, 0.013f, 10);
        return;
    }
    const float Fall = FMath::DegreesToRadians(C.ScreenFall), Round = FMath::DegreesToRadians(C.ScreenYaw);
    const V3 At = Eye + V3(FMath::Cos(Fall) * FMath::Cos(Round), FMath::Cos(Fall) * FMath::Sin(Round), -FMath::Sin(Fall)) * C.ScreenFar;
    Screen(0, At, FVector2f(0.142f, 0.0832f));
    // Arm of the display: ball joint behind it, down to the dash or the right console.
    const V3 Out = (At - Eye).GetSafeNormal(), Joint = At + Out * 0.055f, Root = V3(FMath::Min(Joint.X + 0.06f, H.X + C.Front - 0.06f), Joint.Y + 0.03f, H.Z + 0.02f);
    M.Mat = ETerraMat::Frame;
    M.Cylinder(At + Out * 0.040f, Joint, 0.030f, 18, 0.006f);
    M.Tube({ Joint, Joint + V3(0.02f, 0.01f, -0.06f), V3(Root.X, Root.Y, FMath::Lerp(Root.Z, Joint.Z, 0.45f)), Root }, 0.013f, 10);
}
}
