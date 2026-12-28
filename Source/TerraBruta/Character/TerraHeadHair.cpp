#include "Character/TerraHeadHair.h"

#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "Rendering/SkeletalMeshRenderData.h"

bool FTerraSkull::Build(const USkeletalMesh* Head)
{
    const FSkeletalMeshRenderData* Data = Head ? Head->GetResourceForRendering() : nullptr;
    if (!Data || Data->LODRenderData.IsEmpty()) { return false; }
    const FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
    const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
    FVector3f Eye[2] = { FVector3f::ZeroVector, FVector3f::ZeroVector };
    const FSkelMeshRenderSection* Skin = nullptr;
    for (const FSkelMeshRenderSection& S : Lod.RenderSections)
    {
        const FString Slot = Head->GetMaterials()[S.MaterialIndex].MaterialSlotName.ToString();
        if (Slot.StartsWith(TEXT("head_shader"))) { Skin = &S; }
        const int32 Side = Slot.StartsWith(TEXT("eyeLeft")) ? 0 : Slot.StartsWith(TEXT("eyeRight")) ? 1 : -1;
        if (Side >= 0 && S.NumVertices > 0)
        {
            for (uint32 I = 0; I < S.NumVertices; ++I) { Eye[Side] += Positions.VertexPosition(S.BaseVertexIndex + I); }
            Eye[Side] /= float(S.NumVertices);
        }
    }
    if (!Skin) { return false; }
    EyeMid = (Eye[0] + Eye[1]) * 0.5f;
    Middle = EyeMid + FVector3f(0.f, -8.f, 2.f);

    for (float& R : Table) { R = 0.f; }
    for (uint32 I = 0; I < Skin->NumVertices; ++I)
    {
        const FVector3f P = Positions.VertexPosition(Skin->BaseVertexIndex + I) - Middle;
        const float R = P.Size();
        // The ears stick out of the skull; hair goes over the skull, not over them.
        if (R < 1.f || (FMath::Abs(P.X) > 7.6f && P.Z < 2.f)) { continue; }
        const int32 A = (FMath::FloorToInt((FMath::Atan2(P.X, P.Y) + PI) / (2.f * PI) * Around) % Around + Around) % Around;
        const int32 E = FMath::Clamp(FMath::FloorToInt((FMath::Asin(P.Z / R) + HALF_PI) / PI * Up), 0, Up - 1);
        Table[E * Around + A] = FMath::Max(Table[E * Around + A], R);
    }
    // Fill the holes and take the roughness off.
    for (int32 Pass = 0; Pass < 12; ++Pass)
    {
        float Next[Around * Up];
        for (int32 E = 0; E < Up; ++E)
        {
            for (int32 A = 0; A < Around; ++A)
            {
                float Sum = 0.f;
                int32 Num = 0;
                for (int32 De = -1; De <= 1; ++De)
                {
                    for (int32 Da = -1; Da <= 1; ++Da)
                    {
                        const float V = Table[FMath::Clamp(E + De, 0, Up - 1) * Around + (A + Da + Around) % Around];
                        if (V > 0.f) { Sum += V; ++Num; }
                    }
                }
                const float Mean = Num ? Sum / Num : 0.f, Own = Table[E * Around + A];
                Next[E * Around + A] = Pass < 4 && Own > 0.f ? Own : FMath::Max(Mean, Own - 0.15f);
            }
        }
        FMemory::Memcpy(Table, Next, sizeof(Table));
    }
    return true;
}

float FTerraSkull::Radius(const FVector3f& Dir) const
{
    const float A = (FMath::Atan2(Dir.X, Dir.Y) + PI) / (2.f * PI) * Around - 0.5f;
    const float E = FMath::Clamp((FMath::Asin(FMath::Clamp(Dir.Z, -1.f, 1.f)) + HALF_PI) / PI * Up - 0.5f, 0.f, Up - 1.001f);
    const int32 A0 = FMath::FloorToInt(A), E0 = FMath::FloorToInt(E);
    const float Fa = A - A0, Fe = E - E0;
    auto At = [this](int32 Ai, int32 Ei) { return Table[Ei * Around + (Ai % Around + Around) % Around]; };
    return FMath::Lerp(FMath::Lerp(At(A0, E0), At(A0 + 1, E0), Fa), FMath::Lerp(At(A0, E0 + 1), At(A0 + 1, E0 + 1), Fa), Fe);
}

namespace
{
struct FCut
{
    int32 Cards = 900, Segments = 4;
    float Length = 3.f, Width = 0.9f, Lift = 0.35f, Rise = 0.5f, Gravity = 0.25f, Curl = 0.f, Jitter = 0.2f;
};

// Lowest height, from the eyes, at which hair grows, by the angle away from straight ahead (degrees).
float Hairline(float Away)
{
    static const float Angle[] = { 0, 35, 55, 70, 82, 95, 112, 135, 180 };
    static const float Height[] = { 6.8f, 6.4f, 4.6f, 1.0f, 2.6f, 3.0f, -1.5f, -5.0f, -5.8f };
    for (int32 I = 1; I < UE_ARRAY_COUNT(Angle); ++I)
    {
        if (Away <= Angle[I]) { return FMath::Lerp(Height[I - 1], Height[I], (Away - Angle[I - 1]) / (Angle[I] - Angle[I - 1])); }
    }
    return Height[UE_ARRAY_COUNT(Height) - 1];
}
}

void TerraBuildHair(const FTerraSkull& Skull, ETerraHair Style, FTerraHairMesh& Out)
{
    Out = FTerraHairMesh();
    FCut Cut;
    switch (Style)
    {
    case ETerraHair::None: return;
    case ETerraHair::Buzz: Cut = { 2600, 2, 0.7f, 0.55f, 0.08f, 0.25f, 0.1f, 0.f, 0.5f }; break;
    case ETerraHair::Short: Cut = { 3200, 4, 3.4f, 0.55f, 0.12f, 0.5f, 0.35f, 0.f, 0.09f }; break;
    case ETerraHair::SidePart: Cut = { 3000, 6, 6.5f, 0.6f, 0.15f, 0.7f, 0.3f, 0.f, 0.06f }; break;
    case ETerraHair::Medium: Cut = { 2400, 9, 15.f, 0.85f, 0.2f, 0.9f, 0.6f, 0.6f, 0.06f }; break;
    case ETerraHair::Long: Cut = { 2600, 12, 31.f, 0.8f, 0.2f, 1.2f, 0.8f, 1.1f, 0.05f }; break;
    case ETerraHair::Curly: Cut = { 1500, 7, 6.f, 1.1f, 0.3f, 2.6f, 0.1f, 1.f, 0.6f }; break;
    }

    const FVector3f Centre = Skull.Centre(), Eyes = Skull.Eyes();
    FRandomStream Random(17 + int32(Style));
    const float Golden = PI * (3.f - FMath::Sqrt(5.f));
    const int32 Samples = Cut.Cards * 2; // spread over the sphere, keeping those above the hairline
    for (int32 I = 0; I < Samples; ++I)
    {
        const float Z = 1.f - 2.f * (I + 0.5f) / Samples;
        const float R = FMath::Sqrt(1.f - Z * Z), Phi = Golden * I;
        FVector3f Dir(R * FMath::Cos(Phi), R * FMath::Sin(Phi), Z);
        Dir = (Dir + FVector3f(Random.FRandRange(-1, 1), Random.FRandRange(-1, 1), Random.FRandRange(-1, 1)) * 0.02f).GetSafeNormal();
        const FVector3f Root = Skull.Surface(Dir, 0.02f);
        const FVector3f Local = Root - Centre;
        const float Away = FMath::RadiansToDegrees(FMath::Abs(FMath::Atan2(Local.X, Local.Y)));
        const float Height = Root.Z - Eyes.Z - Hairline(Away) + Random.FRandRange(-0.45f, 0.45f); // no ruled edge
        if (Height < (Cut.Length > 2.f ? 0.3f : 0.f)) { continue; } // lone short cards at the edge read as dots
        // Hair of one lock waves and takes the light together.
        FRandomStream Lock(FMath::FloorToInt(Dir.X * 6.f) * 73856093 ^ FMath::FloorToInt(Dir.Y * 6.f) * 19349663 ^ FMath::FloorToInt(Dir.Z * 4.f) * 83492791);
        const float LockShade = Lock.FRand(), LockPhase = Lock.FRandRange(0.f, 2.f * PI), LockLift = Lock.FRand();
        const float Edge = FMath::Clamp(Height / 1.6f, 0.f, 1.f); // shorter and thinner at the hairline

        // Which way the hair is combed, along the scalp.
        FVector3f Flow;
        const bool bFront = Local.Y > 1.f && Dir.Z > 0.45f;
        switch (Style)
        {
        case ETerraHair::Buzz:
        case ETerraHair::Short: Flow = bFront ? FVector3f(0.35f, 1.f, 0.f) : FVector3f(0.f, 0.25f, -1.f); break;
        case ETerraHair::Curly: Flow = FVector3f(Random.FRandRange(-1, 1), Random.FRandRange(-1, 1), Random.FRandRange(-1, 1)); break;
        default:
        {
            // A parting on one side; on top the hair crosses over, lower down it falls.
            const float Side = Root.X - Centre.X - 3.2f > 0.f ? 1.f : -1.f; // one clean line
            const float Top = FMath::SmoothStep(0.45f, 0.85f, Dir.Z);
            Flow = FVector3f(Side * (0.25f + Top), -0.45f - (1.f - Top) * 0.2f, -1.f + Top * 0.65f);
            if (Style == ETerraHair::SidePart && bFront) { Flow = FVector3f(Side * 1.f, -0.55f, 0.15f); }
            else if (bFront) { Flow = FVector3f(Side * 0.75f, -1.f, -0.05f); } // long hair is swept off the face
        }
        }
        Flow = (Flow - Dir * FVector3f::DotProduct(Flow, Dir)).GetSafeNormal();
        Flow = (Flow + FVector3f(Random.FRandRange(-1, 1), Random.FRandRange(-1, 1), Random.FRandRange(-1, 1)) * Cut.Jitter).GetSafeNormal();

        const float Length = Cut.Length * (0.6f + 0.6f * Random.FRand()) * (0.35f + 0.65f * Edge);
        const float Width = Cut.Width;
        const float Step = Length / Cut.Segments;
        const float Shade = 0.65f * LockShade + 0.35f * Random.FRand(), Variant = float(Random.RandHelper(4));
        const float Rise = Cut.Rise * (0.25f + 0.45f * LockLift + 0.3f * Random.FRand()) * Edge;
        const float Phase = LockPhase + Random.FRandRange(-0.4f, 0.4f);

        FVector3f Point = Root, Heading = (Flow + Dir * 0.35f).GetSafeNormal();
        const int32 First = Out.Position.Num();
        for (int32 K = 0; K <= Cut.Segments; ++K)
        {
            const float T = float(K) / Cut.Segments;
            const FVector3f Outward = (Point - Centre).GetSafeNormal();
            const FVector3f Across = FVector3f::CrossProduct(Heading, Outward).GetSafeNormal();
            const float Half = Width * 0.5f * (1.f - 0.35f * T);
            FVector3f Mid = Point;
            if (Cut.Curl > 0.f)
            {
                const float Turn = Phase + T * Length * (Style == ETerraHair::Curly ? 2.6f : 0.55f);
                Mid += (Across * FMath::Sin(Turn) + Outward * FMath::Cos(Turn)) * (Cut.Curl * 0.55f * T);
            }
            for (int32 S = 0; S < 2; ++S)
            {
                const FVector3f P = Mid + Across * (S ? Half : -Half);
                // The normal of the head under it, so that the hair is lit as one volume.
                const FVector3f N = (Outward + FVector3f(0, 0, 0.15f)).GetSafeNormal();
                Out.Position.Add(FVector(P));
                Out.Normal.Add(FVector(N));
                Out.Uv.Add(FVector2D((Variant + S) * 0.25, T));
                Out.Color.Add(FLinearColor(Shade, T, Edge, 1.f));
            }
            // Next point: follow the comb, hang more and more, stay outside the head (and the neck and shoulders).
            Heading = (Heading + FVector3f(0, 0, -1) * (Cut.Gravity * Step * 0.35f)).GetSafeNormal();
            Point += Heading * Step;
            const FVector3f From = Point - Centre;
            const float Far = From.Size();
            FVector3f To = From / FMath::Max(Far, 0.01f);
            const float Lift = Cut.Lift + Rise * FMath::Sin(FMath::Min(1.f, T * 1.6f) * PI * 0.5f);
            if (Point.Z - Eyes.Z > -7.f)
            {
                const float Min = Skull.Radius(To) + Lift;
                if (Far < Min || (Cut.Length < 8.f && Far > Min + Rise)) { Point = Centre + To * Min; }
                const FVector3f N = To;
                const float Into = FVector3f::DotProduct(Heading, N);
                if (Far < Min && Into < 0.f) { Heading = (Heading - N * Into).GetSafeNormal(); }
            }
            else
            {
                // Below the skull: round the neck, then over the back and shoulders.
                const float Drop = Eyes.Z - 7.f - Point.Z;
                const FVector2f Flat(Point.X - Centre.X, Point.Y - Centre.Y - 1.f);
                const float Keep = FMath::Lerp(7.f, 11.5f, FMath::Clamp((Drop - 4.f) / 8.f, 0.f, 1.f)) + Lift;
                const float Len = Flat.Size();
                if (Len < Keep && Len > 0.01f)
                {
                    Point.X = Centre.X + Flat.X * Keep / Len;
                    Point.Y = Centre.Y + 1.f + Flat.Y * Keep / Len;
                }
            }
            // Nothing over the face.
            if (Point.Y > Eyes.Y - 4.f && Point.Z < Eyes.Z + 6.f && Cut.Length > 3.f)
            {
                // Round the face, more the lower it hangs.
                const float Open = FMath::Lerp(5.5f, 7.6f, FMath::Clamp((Eyes.Z + 6.f - Point.Z) / 6.f, 0.f, 1.f));
                if (FMath::Abs(Point.X - Eyes.X) < Open) { Point.Y = FMath::Min(Point.Y, Eyes.Y - 4.f); }
            }
        }
        for (int32 K = 0; K < Cut.Segments; ++K)
        {
            const int32 A = First + K * 2;
            Out.Index.Append({ A, A + 2, A + 1, A + 1, A + 2, A + 3 });
        }
    }

    // Single fine hairs along the front hairline and the temples, each its own way (alpha 0 = solid strand).
    if (Cut.Length < 2.f || Style == ETerraHair::Curly) { return; }
    for (int32 I = 0, Made = 0; I < 6000 && Made < 420; ++I)
    {
        const float Turn = Random.FRandRange(-1.9f, 1.9f), Rise = Random.FRandRange(-0.1f, 0.95f), Flat = FMath::Sqrt(1.f - Rise * Rise);
        const FVector3f Dir(FMath::Sin(Turn) * Flat, FMath::Cos(Turn) * Flat, Rise);
        FVector3f Point = Skull.Surface(Dir, 0.04f);
        const FVector3f Local = Point - Centre;
        const float Away = FMath::RadiansToDegrees(FMath::Abs(FMath::Atan2(Local.X, Local.Y)));
        const float Height = Point.Z - Eyes.Z - Hairline(Away);
        if (Height < -0.45f || Height > 0.8f) { continue; }
        ++Made;
        const float Side = Point.X - Centre.X - 3.2f > 0.f ? 1.f : -1.f;
        FVector3f Heading(Side * Random.FRandRange(0.3f, 1.f), Random.FRandRange(-0.6f, 0.3f), Random.FRandRange(-0.2f, 0.9f));
        const float Length = Random.FRandRange(0.5f, 1.8f), Shade = Random.FRand(), Bend = Random.FRandRange(-0.6f, 0.6f);
        const int32 First = Out.Position.Num();
        constexpr int32 Segments = 3;
        for (int32 K = 0; K <= Segments; ++K)
        {
            const float T = float(K) / Segments;
            const FVector3f Outward = (Point - Centre).GetSafeNormal();
            Heading = (Heading - Outward * FVector3f::DotProduct(Heading, Outward)).GetSafeNormal();
            const FVector3f Across = FVector3f::CrossProduct(Heading, Outward).GetSafeNormal();
            for (int32 S = 0; S < 2; ++S)
            {
                Out.Position.Add(FVector(Point + Across * ((S ? 0.5f : -0.5f) * 0.035f * (1.f - 0.7f * T))));
                Out.Normal.Add(FVector(Outward));
                Out.Uv.Add(FVector2D(S * 0.25, T));
                Out.Color.Add(FLinearColor(Shade, 0.5f + 0.5f * T, 1.f, 0.f));
            }
            Heading = (Heading + Across * (Bend / Segments)).GetSafeNormal();
            Point = Skull.Surface((Point + Heading * (Length / Segments) - Centre).GetSafeNormal(), 0.05f + 0.25f * T);
        }
        for (int32 K = 0; K < Segments; ++K)
        {
            const int32 A = First + K * 2;
            Out.Index.Append({ A, A + 2, A + 1, A + 1, A + 2, A + 3 });
        }
    }
}

void TerraSetHair(UProceduralMeshComponent* Mesh, const FTerraHairMesh& Hair, UMaterialInterface* Material)
{
    Mesh->ClearAllMeshSections();
    if (Hair.Index.IsEmpty()) { return; }
    // Tangent along the strand, which is what the hair shading model wants.
    TArray<FProcMeshTangent> Tangents;
    Tangents.SetNum(Hair.Position.Num());
    for (int32 I = 0; I < Hair.Index.Num(); I += 6)
    {
        const int32 A = Hair.Index[I], B = Hair.Index[I + 1];
        const FProcMeshTangent T((Hair.Position[B] - Hair.Position[A]).GetSafeNormal(), false);
        for (int32 K = 0; K < 6; ++K) { Tangents[Hair.Index[I + K]] = T; }
    }
    Mesh->CreateMeshSection_LinearColor(0, Hair.Position, Hair.Index, Hair.Normal, Hair.Uv, Hair.Color, Tangents, false);
    Mesh->SetMaterial(0, Material);
}
