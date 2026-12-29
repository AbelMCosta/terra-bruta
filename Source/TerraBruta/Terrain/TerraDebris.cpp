// Broken soil on screen. Clods and lumps are the simulated pieces of the core; crumbs, splashes and
// dust are emitted from the volumes the core measured, never at random.
#include "Terrain/TerraTerrainActor.h"
#include "Game/TerraSoil.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "ProceduralMeshComponent.h"
#include "StaticMeshAttributes.h"
#include "TerraWorldSubsystem.h"
#include "Terrain/TerraGrains.h"
#include "Terrain/ToolSurfaces.h"

namespace
{
constexpr int32 kMaxCrumbs = 3000;
constexpr float kCrumbRange = 60.f;       // m from the camera
constexpr float kCrumbVolume = 1.5e-4f;   // m3 of crumbs that one visible grain stands for
constexpr float kPuffVolume = 2.5e-3f;    // m3 of dry fines per dust puff
constexpr float kBakedVolume = 1.1e-2f;   // m3 of baked earth per soft puff
constexpr float kSplashVolume = 6e-5f;    // m3 of mud per droplet

// Irregular piece of mean radius 100 cm: instance scale = radius in metres.
// Clods are lumpy with a few broken faces; stones are cut by many planes and have hard edges.
UStaticMesh* BuildPiece(UObject* Outer, UMaterialInterface* Material, int32 Seed, bool bStone, int32 Levels)
{
    TArray<FVector3f> P;
    TArray<int32> T;
    const float G = 1.618034f;
    for (const FVector3f& V : {FVector3f(-1, G, 0), FVector3f(1, G, 0), FVector3f(-1, -G, 0), FVector3f(1, -G, 0), FVector3f(0, -1, G), FVector3f(0, 1, G),
                               FVector3f(0, -1, -G), FVector3f(0, 1, -G), FVector3f(G, 0, -1), FVector3f(G, 0, 1), FVector3f(-G, 0, -1), FVector3f(-G, 0, 1)}) { P.Add(V.GetSafeNormal()); }
    T = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
         3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};
    for (int32 L = 0; L < Levels; ++L)
    {
        TMap<uint64, int32> Middle;
        TArray<int32> Next;
        const auto Mid = [&](int32 A, int32 B)
        {
            const uint64 Key = (uint64(FMath::Min(A, B)) << 32) | uint64(FMath::Max(A, B));
            if (const int32* Found = Middle.Find(Key)) { return *Found; }
            const FVector3f New = (P[A] + P[B]).GetSafeNormal(); // copied first: Add may reallocate
            const int32 Index = P.Add(New);
            Middle.Add(Key, Index);
            return Index;
        };
        for (int32 I = 0; I < T.Num(); I += 3)
        {
            const int32 A = T[I], B = T[I + 1], C = T[I + 2], Ab = Mid(A, B), Bc = Mid(B, C), Ca = Mid(C, A);
            Next.Append({A, Ab, Ca, B, Bc, Ab, C, Ca, Bc, Ab, Bc, Ca});
        }
        T = MoveTemp(Next);
    }

    FRandomStream R(Seed * 7919 + 13);
    const auto RandomDir = [&R]() { return FVector3f(R.GetUnitVector()); };
    struct FBump { FVector3f Dir; float Height, Sharp; };
    TArray<FBump> Bumps;
    TArray<FVector4f> Planes;
    for (int32 K = 0; K < (bStone ? 6 : 22); ++K) { Bumps.Add({RandomDir(), float(R.FRandRange(-0.16f, 0.2f)), float(R.FRandRange(4.f, 16.f))}); }
    for (int32 K = 0; K < (bStone ? 13 : 10); ++K) { const FVector3f N = RandomDir(); Planes.Add(FVector4f(N.X, N.Y, N.Z, bStone ? R.FRandRange(0.62f, 0.9f) : R.FRandRange(0.66f, 0.95f))); }
    const FVector3f Squash(1.f, R.FRandRange(0.75f, 0.95f), R.FRandRange(0.6f, 0.85f));
    double Sum = 0.0;
    for (FVector3f& V : P)
    {
        const FVector3f Dir = V;
        float Radius = 1.f;
        for (const FBump& B : Bumps) { Radius += B.Height * FMath::Exp(B.Sharp * (FVector3f::DotProduct(Dir, B.Dir) - 1.f)); }
        for (const FVector4f& N : Planes)
        {
            const float Along = Dir.X * N.X + Dir.Y * N.Y + Dir.Z * N.Z;
            if (Along > 0.05f) { Radius = FMath::Min(Radius, N.W / Along); }
        }
        // Crumbly, torn surface: noise after the cuts so that broken faces are rough too.
        const FVector At = FVector(Dir) * 2.7 + FVector(Seed * 17.3);
        Radius *= 1.f + (bStone ? 0.05f : 0.20f) * FMath::PerlinNoise3D(At) + (bStone ? 0.02f : 0.11f) * FMath::PerlinNoise3D(At * 2.6);
        V = Dir * Radius * Squash;
        Sum += V.Size();
    }
    const float Scale = float(100.0 * P.Num() / Sum);
    for (FVector3f& V : P) { V *= Scale; }

    const auto FaceNormal = [&](int32 I)
    {
        const FVector3f N = FVector3f::CrossProduct(P[T[I + 2]] - P[T[I]], P[T[I + 1]] - P[T[I]]);
        return FVector3f::DotProduct(N, P[T[I]] + P[T[I + 1]] + P[T[I + 2]]) >= 0.f ? N : -N;
    };
    TArray<FVector3f> Smooth;
    Smooth.Init(FVector3f::ZeroVector, P.Num());
    for (int32 I = 0; I < T.Num(); I += 3) { const FVector3f N = FaceNormal(I); for (int32 K = 0; K < 3; ++K) { Smooth[T[I + K]] += N; } }

    FMeshDescription D;
    FStaticMeshAttributes A(D);
    A.Register();
    TVertexAttributesRef<FVector3f> Positions = A.GetVertexPositions();
    TVertexInstanceAttributesRef<FVector3f> Normals = A.GetVertexInstanceNormals();
    TVertexInstanceAttributesRef<FVector3f> Tangents = A.GetVertexInstanceTangents();
    TVertexInstanceAttributesRef<float> Signs = A.GetVertexInstanceBinormalSigns();
    TVertexInstanceAttributesRef<FVector2f> UVs = A.GetVertexInstanceUVs();
    const FPolygonGroupID Group = D.CreatePolygonGroup();
    A.GetPolygonGroupMaterialSlotNames()[Group] = FName(TEXT("Soil"));
    TArray<FVertexID> Vertices;
    for (const FVector3f& V : P) { const FVertexID Id = D.CreateVertex(); Positions[Id] = V; Vertices.Add(Id); }
    for (int32 I = 0; I < T.Num(); I += 3)
    {
        const FVector3f Face = FaceNormal(I).GetSafeNormal();
        // Unreal front faces: (V2 - V0) x (V1 - V0) points outwards.
        const FVector3f Raw = FVector3f::CrossProduct(P[T[I + 2]] - P[T[I]], P[T[I + 1]] - P[T[I]]);
        const bool bFlip = FVector3f::DotProduct(Raw, Face) < 0.f;
        TArray<FVertexInstanceID> Corner;
        for (int32 K = 0; K < 3; ++K)
        {
            const int32 V = T[I + (bFlip ? 2 - K : K)];
            const FVertexInstanceID Id = D.CreateVertexInstance(Vertices[V]);
            const FVector3f N = (Smooth[V].GetSafeNormal() * (bStone ? 0.15f : 0.4f) + Face * (bStone ? 0.85f : 0.6f)).GetSafeNormal();
            Normals[Id] = N;
            const FVector3f Side = FVector3f::CrossProduct(FMath::Abs(N.Z) < 0.9f ? FVector3f(0, 0, 1) : FVector3f(1, 0, 0), N).GetSafeNormal();
            Tangents[Id] = Side;
            Signs[Id] = 1.f;
            UVs.Set(Id, 0, FVector2f(bStone ? 0.f : 1.f, 0.f)); // radius of the ball a wet clod is rounded to (M_Clod)
            Corner.Add(Id);
        }
        D.CreateTriangle(Group, Corner);
    }
    UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer, MakeUniqueObjectName(Outer, UStaticMesh::StaticClass(), FName(TEXT("SoilPiece"))), RF_Transient);
    Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, FName(TEXT("Soil")), FName(TEXT("Soil"))));
    UStaticMesh::FBuildMeshDescriptionsParams Params;
    Params.bBuildSimpleCollision = false;
    Params.bFastBuild = true;
    Params.bCommitMeshDescription = false;
    const TArray<const FMeshDescription*> Lods = {&D};
    Mesh->BuildFromMeshDescriptions(Lods, Params);
    return Mesh;
}

bool IsStone(uint8 Soil)
{
    const terra::ESoil S = static_cast<terra::ESoil>(Soil);
    return S == terra::ESoil::Gravel || S >= terra::ESoil::Bedrock;
}
}

UInstancedStaticMeshComponent* ATerraTerrainActor::NewInstances(const FString& Name, UStaticMesh* Mesh, bool bShadow, float CullMetres)
{
    UInstancedStaticMeshComponent* M = NewObject<UInstancedStaticMeshComponent>(this, FName(*Name), RF_Transient);
    M->SetMobility(EComponentMobility::Movable);
    M->SetStaticMesh(Mesh);
    M->SetNumCustomDataFloats(kPieceFloats);
    // Too small and too restless for the indirect light: every move would have it captured again.
    M->bAffectDynamicIndirectLighting = false;
    M->bAffectDistanceFieldLighting = false;
    M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    M->SetCanEverAffectNavigation(false);
    M->SetCastShadow(bShadow);
    M->SetCullDistances(int32(CullMetres * 85.f), int32(CullMetres * 100.f));
    M->SetupAttachment(RootComponent);
    M->RegisterComponent();
    return M;
}

void ATerraTerrainActor::SetupDebris()
{
    for (int32 S = 0; S < kPieceShapes; ++S)
    {
        // 0-2 clods, 3-5 stones, 6 small clod, 7 small stone.
        const bool bStone = (S >= 3 && S < 6) || S == 7;
        PieceShapes.Add(BuildPiece(this, ClodMaterial, S + 1, bStone, S < 6 ? 2 : 1));
        PieceMeshes.Add(NewInstances(FString::Printf(TEXT("Pieces%d"), S), PieceShapes[S], S < 6, S < 6 ? 180.f : 70.f));
    }
    PieceTransforms.SetNum(kPieceShapes);
    PieceData.SetNum(kPieceShapes);
    FMemory::Memzero(CrumbCarry, sizeof(CrumbCarry));
    FMemory::Memzero(DustCarry, sizeof(DustCarry));
}

void ATerraTerrainActor::AddPiece(uint32 Id, const FVector& Pos, const FQuat& Rot, float Radius, float Shrink, uint8 Soil, float Moisture)
{
    const bool bStone = IsStone(Soil);
    const int32 Shape = Radius < 0.028f ? (bStone ? 7 : 6) : (bStone ? 3 : 0) + int32(Id % 3);
    // Each piece keeps its own proportions for life.
    const FVector Form(0.85 + 0.3 * ((Id * 7) % 11) / 10.0, 0.85 + 0.3 * ((Id * 5) % 13) / 12.0, 0.8 + 0.35 * ((Id * 3) % 7) / 6.0);
    PieceTransforms[Shape].Emplace(Rot, Pos, Form * double(Radius * Shrink));
    PieceData[Shape].Append({float(Soil), Moisture, float((Id * 2654435761u) >> 16) / 65536.f, Radius});
}

void ATerraTerrainActor::EmitGrains(const terra::SoilEvent& E, const FVector& View)
{
    const FVector Pos = TerraUnits::ToUE(E.pos), Vel = TerraUnits::ToUE(E.vel);
    const double Distance = FVector::Dist(Pos, View) * 0.01;
    if (Distance > 2.5 * kCrumbRange) { return; }
    const terra::GrainMix Mix = terra::GetGrainMix(E.soil, E.moisture);
    const int32 S = static_cast<int32>(E.soil);
    const float Speed = float(Vel.Size() * 0.01);
    const double Spread = E.spread * 100.0;
    const auto Launch = [&](float Radius, float Up, float Out, float Moisture)
    {
        if (Crumbs.Num() >= kMaxCrumbs) { return; }
        const float A = Fx.FRandRange(0.f, 2.f * UE_PI), Q = FMath::Sqrt(Fx.FRand());
        const FVector Dir(FMath::Cos(A), FMath::Sin(A), 0.0);
        FCrumb C;
        C.Pos = Pos + Dir * (Q * Spread) + FVector(0.0, 0.0, Fx.FRandRange(1.f, 6.f));
        C.Vel = Vel * Fx.FRandRange(0.5f, 1.15f) + Dir * (Out * Fx.FRandRange(20.f, 100.f)) + FVector(0.0, 0.0, Up * Fx.FRandRange(20.f, 100.f));
        C.Radius = Radius;
        C.Rest = -1.f;
        C.Soil = static_cast<uint8>(S);
        C.Moisture = Moisture;
        C.Id = ++CrumbId;
        Crumbs.Add(C);
    };

    if (Distance < kCrumbRange)
    {
        CrumbCarry[S] += E.volume * Mix.crumbs;
        for (; CrumbCarry[S] >= kCrumbVolume; CrumbCarry[S] -= kCrumbVolume)
        {
            Launch(0.0025f * FMath::Pow(6.f, FMath::Square(Fx.FRand())), 0.25f + 0.25f * Speed, 0.2f + 0.12f * Speed, E.moisture); // 0.25-1.5 cm
        }
        // Saturated fine soil splashes when something moves through it or hits it.
        const bool bFine = !IsStone(static_cast<uint8>(S)) && E.soil != terra::ESoil::Sand;
        if (bFine && E.moisture > 0.65f && Speed > 0.8f && E.kind != terra::SoilEvent::Dump && E.kind != terra::SoilEvent::Slide)
        {
            SplashCarry += E.volume * (E.moisture - 0.65f) / 0.35f * FMath::Min(Speed / 4.f, 1.5f) * 0.25f;
            for (; SplashCarry >= kSplashVolume; SplashCarry -= kSplashVolume)
            {
                Launch(Fx.FRandRange(0.003f, 0.012f), 1.2f + 0.35f * Speed, 0.6f + 0.25f * Speed, 1.f);
            }
        }
    }
    // Only dry fines become airborne; poured sand shows as a dense falling veil.
    // Where the soil moves as grains it is seen itself: a few thin wisps, never a cloud in front of it.
    const bool bGrains = terra::HasGrains(World->Terrain());
    const float Dry = FMath::Square(FMath::Clamp(1.f - E.moisture / 0.35f, 0.f, 1.f));
    const float Stir = E.kind == terra::SoilEvent::Dump ? 1.f : FMath::Clamp(0.3f + 0.25f * Speed, 0.f, 1.5f);
    DustCarry[S] += E.volume * Mix.fines * Dry * Stir * (bGrains ? 0.22f : 1.f);
    // Baked earth shatters: each bite and each dump gives a soft puff that is gone after a second or two.
    if (bGrains && Dry > 0.3f && (E.soil == terra::ESoil::Topsoil || E.soil == terra::ESoil::Clay))
    {
        BakedCarry += E.volume * Dry * Stir;
        for (; BakedCarry >= kBakedVolume; BakedCarry -= kBakedVolume)
        {
            const float A = Fx.FRandRange(0.f, 2.f * UE_PI);
            const FVector Out(FMath::Cos(A), FMath::Sin(A), 0.25);
            AddPuff(Pos + Out * (0.7 * Spread + 8.0), Vel * 0.2 + Out * 70.0, 30.f + 0.25f * float(FMath::Min(Spread, 100.0)), 0.40f + 0.22f * Dry, static_cast<uint8>(S));
            if (Puffs.Num() > 0) { Puffs.Last().Life = FMath::Min(Puffs.Last().Life, Fx.FRandRange(1.f, 1.9f)); }
        }
    }
    for (; DustCarry[S] >= kPuffVolume; DustCarry[S] -= kPuffVolume)
    {
        const float A = Fx.FRandRange(0.f, 2.f * UE_PI);
        if (bGrains)
        {
            // Beside the stream, falling with it until the air has slowed it down.
            const FVector Fall = E.kind == terra::SoilEvent::Dump ? FVector(0.0, 0.0, -Fx.FRandRange(150.f, 350.f)) : Vel * 0.35;
            AddPuff(Pos + FVector(FMath::Cos(A), FMath::Sin(A), 0.0) * (Spread + 12.0), Fall, 14.f + 0.12f * float(FMath::Min(Spread, 100.0)), 0.06f + 0.12f * Dry, static_cast<uint8>(S), true);
            continue;
        }
        AddPuff(Pos + FVector(FMath::Cos(A), FMath::Sin(A), 0.2) * Spread, Vel * 0.35, 22.f + 0.4f * float(Spread), 0.25f + 0.35f * Dry, static_cast<uint8>(S));
    }
}

void ATerraTerrainActor::LandingDust(const FVector& View)
{
    const UTerraGrains* Grains = GetWorld()->GetSubsystem<UTerraGrains>();
    if (!Grains || !Grains->IsActive()) { return; }
    for (const UTerraGrains::FLanding& L : Grains->Landings())
    {
        const float Dry = FMath::Square(FMath::Clamp(1.f - L.Moisture / 0.35f, 0.f, 1.f));
        LandingCarry += L.Volume * terra::GetGrainMix(static_cast<terra::ESoil>(L.Soil), L.Moisture).fines * Dry * FMath::Min(0.03f * L.Fall, 0.2f);
        if (LandingCarry < kPuffVolume) { continue; }
        LandingCarry = 0.f; // one grain, one puff at most
        const FVector Pos(L.Pos);
        if (FVector::DistSquared(Pos, View) > FMath::Square(250.0 * kCrumbRange)) { continue; }
        // Low and thin, pushed outwards along the heap.
        const float A = Fx.FRandRange(0.f, 2.f * UE_PI);
        AddPuff(Pos, FVector(FMath::Cos(A), FMath::Sin(A), 0.0) * (15.f * L.Fall), 14.f + 1.5f * L.Fall, 0.05f + 0.10f * Dry, L.Soil, true);
    }
}

void ATerraTerrainActor::UpdateDebris(float Dt, const FVector& View)
{
    terra::ITerrain& T = World->Terrain();
    terra::ConsumeSoilEvents(T, SoilEvents);
    for (const terra::SoilEvent& E : SoilEvents) { EmitGrains(E, View); }
    LandingDust(View);

    for (int32 S = 0; S < kPieceShapes; ++S) { PieceTransforms[S].Reset(); PieceData[S].Reset(); }

    // Simulated pieces. The core moves them at 30 Hz: carry flying ones along between its steps.
    const std::vector<terra::Clod>& Clods = T.Clods();
    const std::vector<terra::ClodMotion>& Motion = terra::TerrainClodMotion(T);
    if (!Clods.empty())
    {
        const bool bStepped = Clods[0].age != LastClodAge || Motion[0].id != LastClodId;
        ClodAge = bStepped ? 0.f : FMath::Min(ClodAge + Dt, 1.f / 30.f);
        LastClodAge = Clods[0].age;
        LastClodId = Motion[0].id;
    }
    for (size_t K = 0; K < Clods.size(); ++K)
    {
        const terra::Clod& C = Clods[K];
        if (C.radius <= 0.f) { continue; }
        const bool bMoving = Motion[K].rest <= 0.f;
        terra::Vec3 P = bMoving ? C.pos + C.vel * ClodAge : C.pos;
        P.z -= Motion[K].rest > 0.f ? FMath::Min(Motion[K].rest * 0.05f, 0.35f) * C.radius : 0.f; // beds in slowly
        AddPiece(Motion[K].id, TerraUnits::ToUE(P), TerraUnits::ToUE(Motion[K].rot), C.radius, 1.f, static_cast<uint8>(C.soil), C.moisture);
    }

    // Crumbs and droplets: ballistic, then they lie for a moment and sink.
    for (int32 I = Crumbs.Num() - 1; I >= 0; --I)
    {
        FCrumb& C = Crumbs[I];
        if (C.Rest < 0.f)
        {
            C.Vel.Z -= 981.0 * Dt;
            C.Vel *= 1.0 - FMath::Min(0.35 * Dt, 0.5); // small grains lose speed to the air
            C.Pos += C.Vel * Dt;
            const double Ground = T.HeightAt(float(C.Pos.X * 0.01), float(C.Pos.Y * 0.01)) * 100.0;
            if (C.Pos.Z <= Ground) { C.Pos.Z = Ground + 30.0 * C.Radius; C.Rest = 0.f; }
        }
        else
        {
            C.Rest += Dt;
            if (C.Rest > 2.5f) { Crumbs.RemoveAtSwap(I); continue; }
        }
        const float Shrink = C.Rest > 1.5f ? 2.5f - C.Rest : 1.f;
        AddPiece(C.Id, C.Pos, FQuat(FVector(C.Id % 3 - 1.0, C.Id % 5 - 2.0, 1.0).GetSafeNormal(), C.Id % 7 + (C.Rest < 0.f ? C.Pos.Z * 0.1 : 0.0)), C.Radius, Shrink, C.Soil, C.Moisture);
    }

    for (int32 S = 0; S < kPieceShapes; ++S)
    {
        UInstancedStaticMeshComponent* M = PieceMeshes[S];
        TArray<FTransform>& X = PieceTransforms[S];
        TArray<float>& F = PieceData[S];
        const int32 Used = X.Num();
        if (Used == 0) { if (M->GetInstanceCount() > 0) { M->ClearInstances(); } continue; }
        // Grow in steps and hide the spare instances: adding and removing every frame is slow.
        const int32 Slots = FMath::DivideAndRoundUp(Used, 256) * 256;
        const int32 Have = M->GetInstanceCount();
        const int32 Want = Have >= Used && Have <= Slots + 512 ? Have : Slots;
        const FVector Hidden = X[0].GetLocation();
        while (X.Num() < Want) { X.Emplace(FQuat::Identity, Hidden, FVector::ZeroVector); }
        F.SetNumZeroed(Want * kPieceFloats);
        if (Want != Have) { M->ClearInstances(); M->AddInstances(X, false, true, false); }
        else { M->BatchUpdateInstancesTransforms(0, X, true, false, true); }
        M->SetCustomData(0, Want - 1, TConstArrayView<float>(F), false);
    }
}

void ATerraTerrainActor::BuildLitter(int32 PatchIndex, int32 Chunk)
{
    // Pieces lying half buried on loose or stony ground: real relief near the camera. Positions come
    // from a hash of the place, so a rebuild after digging leaves the untouched ones where they were.
    const terra::ITerrain& T = World->Terrain();
    const terra::Vec3 O = T.Origin();
    const int32 N = ChunkCells + 1, Px = Chunk % ChunksX, Py = Chunk / ChunksX;
    constexpr int32 kSide = 90; // one candidate each 18 cm
    TArray<FTransform> Place[2];
    TArray<float> Floats[2];
    for (int32 Y = 0; Y < kSide; ++Y)
    {
        for (int32 X = 0; X < kSide; ++X)
        {
            uint32 H = uint32(Px * kSide + X) * 0x85EBCA77u ^ uint32(Py * kSide + Y) * 0xC2B2AE3Du;
            const auto Next = [&H]() { H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 13; H += 0x9E3779B9u; return float(H >> 8) / 16777216.f; };
            const float Fx01 = (X + Next()) / kSide * ChunkCells, Fy01 = (Y + Next()) / kSide * ChunkCells;
            const terra::TerrainVertex& Q = Cells[FMath::Min(int32(Fy01 + 0.5f), ChunkCells) * N + FMath::Min(int32(Fx01 + 0.5f), ChunkCells)];
            const bool bStone = IsStone(Q.soil);
            const float Moisture = Q.moisture / 255.f, Firm = Q.compaction / 255.f;
            const terra::GrainMix Mix = terra::GetGrainMix(static_cast<terra::ESoil>(Q.soil), Moisture);
            const float Loose = FMath::Clamp(Q.loose / 255.f * 6.f, 0.f, 1.f) * (1.f - 0.8f * Firm);
            const float Chance = FMath::Max(FMath::Min(1.8f * Loose * (Mix.clods + Mix.lumps + 0.6f * Mix.crumbs), 0.9f), bStone ? (Firm < 0.4f ? 0.55f : 0.11f * (1.f - 0.7f * Firm)) : 0.f); // a gravel pit is full of them
            // Crumbs lie along the edge of a cut in firm ground, above and below.
            const int32 Cx = FMath::Clamp(int32(Fx01 + 0.5f), 1, ChunkCells - 1), Cy = FMath::Clamp(int32(Fy01 + 0.5f), 1, ChunkCells - 1);
            const terra::TerrainVertex* R = &Cells[Cy * N + Cx];
            const float Rim = FMath::Max(FMath::Abs(R[-1].height + R[1].height - 2.f * R->height), FMath::Abs(R[-N].height + R[N].height - 2.f * R->height));
            const bool bRim = Rim > 0.14f && Q.soil != uint8(terra::ESoil::Sand) && Q.soil != uint8(terra::ESoil::Mud);
            if (Next() > (bRim ? FMath::Max(Chance, 0.7f) : Chance) || Q.water > 0.15f) { continue; }
            if (Q.soil == uint8(terra::ESoil::Bedrock) && FMath::Max(FMath::Abs(R[1].height - R[-1].height), FMath::Abs(R[N].height - R[-N].height)) > 2.4f * Cell) { continue; } // nothing lies on a rock face
            const float A = Next(), Radius = 0.009f * FMath::Pow(9.f, A * A) * (bStone ? 0.8f : 1.f); // 0.7-8 cm
            const float Wx = O.x + (Px * ChunkCells + Fx01) * Cell, Wy = O.y + (Py * ChunkCells + Fy01) * Cell;
            const FQuat Rot = FRotator(360.0 * Next(), 360.0 * Next(), 0.0).Quaternion();
            const int32 Kind = bStone ? 1 : 0;
            Place[Kind].Emplace(Rot, TerraUnits::ToUE(terra::Vec3(Wx, Wy, T.HeightAt(Wx, Wy) + 0.15f * Radius)), FVector(1.0 + 0.4 * Next(), 1.0, 0.8) * double(Radius));
            Floats[Kind].Append({TerraSoil::Look(Q.soil), Moisture, Next(), Radius});
        }
    }
    for (int32 Kind = 0; Kind < 2; ++Kind)
    {
        UInstancedStaticMeshComponent* M = LitterMeshes[PatchIndex * 2 + Kind];
        M->ClearInstances();
        if (Place[Kind].Num() == 0) { continue; }
        M->AddInstances(Place[Kind], false, true, false);
        M->SetCustomData(0, Place[Kind].Num() - 1, TConstArrayView<float>(Floats[Kind]), false);
    }
}
