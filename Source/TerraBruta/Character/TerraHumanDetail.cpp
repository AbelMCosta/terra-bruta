// Crisp material boundaries, strands, nails, unwrapping, tangents and painted vertex channels.
#include "TerraHumanShape.h"

namespace TerraHuman
{
namespace
{
int32 CopyVertex(FPart& To, const FPart& From, int32 I)
{
    // CopyTemp: From may be To, and Add must not take a reference into its own array.
    To.Pos.Add(CopyTemp(From.Pos[I])); To.Nrm.Add(CopyTemp(From.Nrm[I])); To.UV.Add(CopyTemp(From.UV[I])); To.UV1.Add(CopyTemp(From.UV1[I]));
    To.UV2.Add(CopyTemp(From.UV2[I])); To.Col.Add(CopyTemp(From.Col[I])); To.Tan.Add(CopyTemp(From.Tan[I])); To.Flip.Add(CopyTemp(From.Flip[I]));
    To.B0.Add(CopyTemp(From.B0[I])); To.B1.Add(CopyTemp(From.B1[I])); To.W0.Add(CopyTemp(From.W0[I]));
    return To.Pos.Num() - 1;
}

// Vertex between A and B; skin weights come from the nearer end.
int32 MixVertex(FPart& To, const FPart& From, int32 A, int32 B, float T)
{
    const int32 I = CopyVertex(To, From, T < 0.5f ? A : B);
    To.Pos[I] = FMath::Lerp(From.Pos[A], From.Pos[B], T);
    To.Nrm[I] = FMath::Lerp(From.Nrm[A], From.Nrm[B], T).GetSafeNormal(1e-8f, From.Nrm[A]);
    To.Col[I].B = uint8(FMath::Lerp(float(From.Col[A].B), float(From.Col[B].B), T));
    return I;
}

// Groups of bones that are unwrapped around one axis.
struct FChart { FVector3f Origin, Axis, Side; float Radius; };

FChart ChartOf(const FModel& M, int32 Bone)
{
    const FVector3f Up(0.f, 0.f, 1.f), Fwd(1.f, 0.f, 0.f);
    auto Make = [](const FVector3f& Origin, const FVector3f& Axis, const FVector3f& Seam, float Radius)
    {
        FChart C;
        C.Origin = Origin;
        C.Axis = Axis.GetSafeNormal();
        // Side is where U = 0; the seam sits opposite, at -Side.
        C.Side = (-Seam - C.Axis * FVector3f::DotProduct(-Seam, C.Axis)).GetSafeNormal(1e-8f, FVector3f(0.f, 1.f, 0.f));
        C.Radius = Radius;
        return C;
    };
    if (Bone <= Chest || Bone == ClavL || Bone == ClavR) { return Make(FVector3f::ZeroVector, Up, -Fwd, 0.15f); }
    if (Bone == Neck || Bone == Head || Bone >= EyeL) { return Make(M.Bones[Head].Pos * FVector3f(1.f, 1.f, 0.f), Up, -Fwd, 0.085f); }
    for (int32 S = 0; S < 2; ++S)
    {
        const int32 O = S * ArmStride, L = S * LegStride;
        const FVector3f Inward(0.f, S == 0 ? 1.f : -1.f, 0.f);
        if (Bone == UpperArmL + O || Bone == ForeArmL + O)
        {
            return Make(M.Bones[UpperArmL + O].Pos, M.Bones[HandL + O].Pos - M.Bones[UpperArmL + O].Pos, Inward, 0.045f);
        }
        if (Bone >= HandL + O && Bone <= ThumbL + O)
        {
            return Make(M.Bones[HandL + O].Pos, M.Bones[Fing1L + O].Pos - M.Bones[HandL + O].Pos, Inward, 0.032f);
        }
        if (Bone == ThighL + L || Bone == ShinL + L)
        {
            return Make(M.Bones[ThighL + L].Pos * FVector3f(1.f, 1.f, 0.f), Up, Inward, 0.07f);
        }
        if (Bone == FootL + L) { return Make(M.Bones[FootL + L].Pos, Fwd, -Up, 0.052f); }
    }
    return Make(FVector3f::ZeroVector, Up, -Fwd, 0.15f);
}

// Bones that share a chart share their vertices.
int32 ChartBone(int32 Bone)
{
    if (Bone <= Chest || Bone == ClavL || Bone == ClavR) { return Pelvis; }
    if (Bone == Neck || Bone == Head || Bone == LidL || Bone == LidR) { return Head; }
    if (Bone >= EyeL) { return Bone; }
    for (int32 S = 0; S < 2; ++S)
    {
        const int32 O = S * ArmStride, L = S * LegStride;
        if (Bone == ForeArmL + O) { return UpperArmL + O; }
        if (Bone >= Fing1L + O && Bone <= ThumbL + O) { return HandL + O; }
        if (Bone == ShinL + L) { return ThighL + L; }
    }
    return Bone;
}

float Gauss(const FVector3f& P, const FVector3f& C, float R) { return FMath::Exp(-(P - C).SizeSquared() / (R * R)); }
} // namespace

void CutSection(FModel& M, ESection From, ESection To, TFunctionRef<float(const FVector3f&)> F)
{
    FPart& Src = M.Parts[From];
    FPart& Dst = M.Parts[To];
    TArray<float> D;
    TArray<int32> Moved;
    D.SetNumUninitialized(Src.Pos.Num());
    Moved.Init(INDEX_NONE, Src.Pos.Num());
    for (int32 I = 0; I < Src.Pos.Num(); ++I) { D[I] = F(Src.Pos[I]); }
    auto Move = [&](int32 I)
    {
        if (Moved[I] == INDEX_NONE) { Moved[I] = CopyVertex(Dst, Src, I); }
        return Moved[I];
    };

    const TArray<int32> Old = Src.Tri;
    Src.Tri.Reset();
    for (int32 T = 0; T + 2 < Old.Num(); T += 3)
    {
        const int32 V[3] = { Old[T], Old[T + 1], Old[T + 2] };
        const int32 Inside = (D[V[0]] < 0.f) + (D[V[1]] < 0.f) + (D[V[2]] < 0.f);
        if (Inside == 0) { Src.Tri.Add(V[0]); Src.Tri.Add(V[1]); Src.Tri.Add(V[2]); continue; }
        if (Inside == 3) { const int32 A = Move(V[0]), B = Move(V[1]), C = Move(V[2]); Dst.Tri.Add(A); Dst.Tri.Add(B); Dst.Tri.Add(C); continue; }
        // Rotate so that A is the vertex alone on its side.
        int32 K = 0;
        while ((D[V[K]] < 0.f) != (Inside == 1)) { ++K; }
        const int32 A = V[K], B = V[(K + 1) % 3], C = V[(K + 2) % 3];
        const float Tab = D[A] / (D[A] - D[B]), Tac = D[A] / (D[A] - D[C]);
        FPart& Alone = Inside == 1 ? Dst : Src;
        FPart& Pair = Inside == 1 ? Src : Dst;
        const int32 A1 = Inside == 1 ? Move(A) : A;
        const int32 Ab1 = MixVertex(Alone, Src, A, B, Tab), Ac1 = MixVertex(Alone, Src, A, C, Tac);
        Alone.Tri.Add(A1); Alone.Tri.Add(Ab1); Alone.Tri.Add(Ac1);
        const int32 B2 = Inside == 1 ? B : Move(B), C2 = Inside == 1 ? C : Move(C);
        const int32 Ab2 = MixVertex(Pair, Src, A, B, Tab), Ac2 = MixVertex(Pair, Src, A, C, Tac);
        Pair.Tri.Add(Ab2); Pair.Tri.Add(B2); Pair.Tri.Add(C2);
        Pair.Tri.Add(Ab2); Pair.Tri.Add(C2); Pair.Tri.Add(Ac2);
    }
}

void AddLock(FModel& M, ESection Section, const TArray<FVector3f>& Path, float R0, float R1, float R2, const FVector3f& Out,
             float Flat, int32 Bone, float Tag)
{
    if (Path.Num() < 2) { return; }
    // Catmull-Rom through the control points.
    TArray<FVector3f> Line;
    constexpr int32 Sub = 4, Sides = 7;
    for (int32 I = 0; I + 1 < Path.Num(); ++I)
    {
        const FVector3f P0 = Path[FMath::Max(I - 1, 0)], P1 = Path[I], P2 = Path[I + 1], P3 = Path[FMath::Min(I + 2, Path.Num() - 1)];
        for (int32 K = 0; K < Sub; ++K)
        {
            const float T = float(K) / Sub, T2 = T * T, T3 = T2 * T;
            Line.Add((P1 * 2.f + (P2 - P0) * T + (P0 * 2.f - P1 * 5.f + P2 * 4.f - P3) * T2 + (P1 * 3.f - P0 - P2 * 3.f + P3) * T3) * 0.5f);
        }
    }
    Line.Add(Path.Last());

    FPart& Part = M.Parts[Section];
    const int32 First = Part.Pos.Num(), N = Line.Num();
    float Along = 0.f;
    for (int32 I = 0; I < N; ++I)
    {
        if (I > 0) { Along += (Line[I] - Line[I - 1]).Size(); }
        const FVector3f T = (Line[FMath::Min(I + 1, N - 1)] - Line[FMath::Max(I - 1, 0)]).GetSafeNormal(1e-8f, FVector3f::ForwardVector);
        const FVector3f Up = (Out - T * FVector3f::DotProduct(Out, T)).GetSafeNormal(1e-8f, FVector3f::UpVector);
        const FVector3f Side = FVector3f::CrossProduct(T, Up).GetSafeNormal(1e-8f, FVector3f::RightVector);
        const float U = float(I) / float(N - 1);
        const float R = U < 0.5f ? FMath::Lerp(R0, R1, FMath::Sin(U * UE_PI)) : FMath::Lerp(R2, R1, FMath::Sin(U * UE_PI));
        for (int32 S = 0; S < Sides; ++S)
        {
            const float A = 2.f * UE_PI * float(S) / Sides;
            const FVector3f P = Line[I] + Side * (FMath::Cos(A) * R) + Up * (FMath::Sin(A) * R * Flat);
            const FVector3f Nrm = (Side * FMath::Cos(A) * Flat + Up * FMath::Sin(A)).GetSafeNormal(1e-8f, Up);
            const int32 V = AddVertex(Part, P, Nrm, uint8(Bone), uint8(Bone), 1.f);
            Part.UV[V] = FVector2f(float(S) * R * 0.9f, Along);
            Part.UV2[V].X = Tag;
        }
    }
    for (int32 I = 0; I + 1 < N; ++I)
    {
        for (int32 S = 0; S < Sides; ++S)
        {
            const int32 A = First + I * Sides + S, B = First + I * Sides + (S + 1) % Sides;
            AddTri(Part, A, B, B + Sides);
            AddTri(Part, A, B + Sides, A + Sides);
        }
    }
}

void AddNail(FModel& M, const FVector3f& Centre, const FVector3f& Dir, const FVector3f& Up, float Along, float Across, int32 Bone)
{
    FPart& Part = M.Parts[SecSkin];
    constexpr int32 NL = 5, NW = 6;
    const FVector3f Side = FVector3f::CrossProduct(Up, Dir).GetSafeNormal();
    const int32 First = Part.Pos.Num();
    for (int32 I = 0; I <= NL; ++I)
    {
        const float U = FMath::Lerp(-1.f, 1.f, float(I) / NL);
        for (int32 J = 0; J <= NW; ++J)
        {
            const float W = FMath::Lerp(-1.f, 1.f, float(J) / NW);
            const float Width = Across * FMath::Sqrt(FMath::Max(0.15f, 1.f - 0.6f * U * U));
            const FVector3f P = Centre + Dir * (Along * U) + Side * (Width * W) + Up * (0.0012f * (1.f - W * W) - 0.0003f * U * U);
            const FVector3f N = (Up + Side * (0.7f * W) + Dir * (0.15f * U)).GetSafeNormal();
            const int32 V = AddVertex(Part, P, N, uint8(Bone), uint8(Bone), 1.f);
            Part.UV1[V].Y = 1.f;
        }
    }
    for (int32 I = 0; I < NL; ++I)
    {
        for (int32 J = 0; J < NW; ++J)
        {
            const int32 A = First + I * (NW + 1) + J;
            AddTri(Part, A, A + 1, A + NW + 2);
            AddTri(Part, A, A + NW + 2, A + NW + 1);
        }
    }
}

void Finalize(FModel& M)
{
    for (int32 S = 0; S < SectionCount; ++S)
    {
        const FPart Src = M.Parts[S];
        if (Src.Tri.Num() == 0) { continue; }
        FPart Out;
        const bool bEye = S == SecSclera || S == SecIris || S == SecPupil;
        TArray<int32> Remap; // vertex x chart x seam side
        Remap.Init(INDEX_NONE, Src.Pos.Num() * BoneCount * 2);
        for (int32 T = 0; T + 2 < Src.Tri.Num(); T += 3)
        {
            const int32 Bone = ChartBone(Src.B0[Src.Tri[T]]);
            const FChart C = ChartOf(M, Bone);
            const FVector3f Third = FVector3f::CrossProduct(C.Axis, C.Side);
            const float Around = 2.f * UE_PI * C.Radius;
            FVector2f UV[3];
            float Low = 1e9f, High = -1e9f;
            for (int32 K = 0; K < 3; ++K)
            {
                const int32 I = Src.Tri[T + K];
                const FVector3f Q = Src.Pos[I] - C.Origin;
                if (Src.UV2[I].X > 1.5f) { UV[K] = Src.UV[I]; }
                else if (bEye)
                {
                    const FVector3f E = Src.Pos[I] - M.Bones[Bone].Pos;
                    UV[K] = FVector2f(0.5f + E.Y / 0.025f, 0.5f - E.Z / 0.025f);
                }
                else
                {
                    UV[K] = FVector2f(FMath::Atan2(FVector3f::DotProduct(Q, Third), FVector3f::DotProduct(Q, C.Side)) * C.Radius,
                                      FVector3f::DotProduct(Q, C.Axis));
                    Low = FMath::Min(Low, UV[K].X);
                    High = FMath::Max(High, UV[K].X);
                }
            }
            const bool bSeam = High - Low > Around * 0.5f;
            for (int32 K = 0; K < 3; ++K)
            {
                const int32 I = Src.Tri[T + K];
                const bool bWrap = bSeam && Src.UV2[I].X <= 1.5f && UV[K].X < 0.f;
                if (bWrap) { UV[K].X += Around; }
                int32& R = Remap[(I * BoneCount + Bone) * 2 + (bWrap ? 1 : 0)];
                if (R == INDEX_NONE)
                {
                    R = CopyVertex(Out, Src, I);
                    Out.UV[R] = UV[K];
                }
                Out.Tri.Add(R);
            }
        }

        // Tangents from the unwrap.
        TArray<FVector3f> Tu, Tv;
        Tu.Init(FVector3f::ZeroVector, Out.Pos.Num());
        Tv.Init(FVector3f::ZeroVector, Out.Pos.Num());
        for (int32 T = 0; T + 2 < Out.Tri.Num(); T += 3)
        {
            const int32 A = Out.Tri[T], B = Out.Tri[T + 1], C = Out.Tri[T + 2];
            const FVector3f E1 = Out.Pos[B] - Out.Pos[A], E2 = Out.Pos[C] - Out.Pos[A];
            const FVector2f D1 = Out.UV[B] - Out.UV[A], D2 = Out.UV[C] - Out.UV[A];
            const float Det = D1.X * D2.Y - D2.X * D1.Y;
            if (FMath::Abs(Det) < 1e-12f) { continue; }
            const float Sign = Det > 0.f ? 1.f : -1.f;
            const FVector3f U = (E1 * D2.Y - E2 * D1.Y) * Sign, V = (E2 * D1.X - E1 * D2.X) * Sign;
            for (const int32 I : { A, B, C })
            {
                Tu[I] += U.GetSafeNormal();
                Tv[I] += V.GetSafeNormal();
            }
        }
        for (int32 I = 0; I < Out.Pos.Num(); ++I)
        {
            const FVector3f N = Out.Nrm[I];
            const FVector3f Fallback = FVector3f::CrossProduct(N, FMath::Abs(N.X) < 0.9f ? FVector3f::ForwardVector : FVector3f::UpVector)
                                           .GetSafeNormal();
            Out.Tan[I] = (Tu[I] - N * FVector3f::DotProduct(Tu[I], N)).GetSafeNormal(1e-8f, Fallback);
            Out.Flip[I] = FVector3f::DotProduct(FVector3f::CrossProduct(N, Out.Tan[I]), Tv[I]) < 0.f ? 1 : 0;
        }

        // Painted zones.
        const bool bSkin = S == SecSkin || S == SecLips || S == SecStubble;
        const bool bCloth = S == SecTop || S == SecTrousers || S == SecUnder || S == SecGloves || S == SecBoots ||
                            S == SecDark || S == SecReflective;
        for (int32 I = 0; I < Out.Pos.Num(); ++I)
        {
            const FVector3f P = Out.Pos[I];
            if (bSkin)
            {
                const float AbsY = FMath::Abs(P.Y);
                const FVector3f Half(P.X, AbsY, P.Z);
                float Red = 0.34f * Gauss(Half, FVector3f(0.072f, 0.042f, 1.652f), 0.028f); // blush
                Red += 0.22f * Gauss(P, FVector3f(0.114f, 0.f, 1.650f), 0.018f);             // nose tip
                Red += 0.08f * Gauss(Half, FVector3f(0.000f, 0.084f, 1.668f), 0.028f);       // ears
                for (int32 Side = 0; Side < 2; ++Side)
                {
                    Red += 0.45f * Gauss(P, M.Bones[Fing1L + Side * ArmStride].Pos, 0.035f); // knuckles
                    Red += 0.35f * Gauss(P, M.Bones[ForeArmL + Side * ArmStride].Pos, 0.05f);
                }
                Out.Col[I].A = uint8(FMath::Clamp(Red, 0.f, 1.f) * 255.f);
                if (S == SecLips && Out.UV1[I].X == 0.f) { Out.UV1[I].X = 1.f; }
                // The face stays clean: its creases are drawn by light, not painted.
                if (P.Z > 1.55f)
                {
                    Out.Col[I].B = uint8(255 - (255 - int32(Out.Col[I].B)) / 3);
                    Out.Col[I].R = 0; // no mud on the face
                }
                // Beard shadow on the lower face.
                Out.UV2[I].Y = P.X > 0.02f ? FMath::Clamp((1.640f - P.Z) / 0.02f, 0.f, 1.f) * FMath::Clamp((P.Z - 1.555f) / 0.02f, 0.f, 1.f) : 0.f;
            }
            else if (bCloth)
            {
                float Wear = 0.f;
                for (int32 Side = 0; Side < 2; ++Side)
                {
                    const int32 O = Side * ArmStride, L = Side * LegStride;
                    Wear += Gauss(P, M.Bones[ShinL + L].Pos + FVector3f(0.05f, 0.f, 0.f), 0.085f);   // knees
                    Wear += Gauss(P, M.Bones[ForeArmL + O].Pos, 0.07f);                              // elbows
                    Wear += 0.7f * Gauss(P, M.Bones[HandL + O].Pos, 0.05f);                          // cuffs
                    Wear += 0.5f * Gauss(P, M.Bones[UpperArmL + O].Pos + FVector3f(0, 0, .03f), 0.07f);
                    Wear += 0.6f * Gauss(P, M.Bones[Fing1L + O].Pos, 0.04f);                         // palms
                    Wear += 0.8f * Gauss(P, M.Bones[FootL + L].Pos + FVector3f(0.15f, 0.f, -0.04f), 0.06f); // toes
                    Wear += 0.4f * Gauss(P, M.Bones[ThighL + L].Pos + FVector3f(-0.09f, 0.f, 0.f), 0.1f);   // seat
                }
                // Raised edges and fold crests wear first.
                Wear += FMath::Clamp((float(Out.Col[I].B) / 255.f - 0.9f) * 2.f, 0.f, 0.2f);
                Out.Col[I].A = uint8(FMath::Clamp(Wear, 0.f, 1.f) * 255.f);
            }
        }
        M.Parts[S] = MoveTemp(Out);
    }
}
} // namespace TerraHuman
