#include "Terrain/TerraGrains.h"
#include "Game/TerraSoil.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "MeshDescription.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "StaticMeshAttributes.h"
#include "TerraWorldSubsystem.h"
#include "Terrain/TerrainView.h"

namespace
{
TAutoConsoleVariable<int32> CVarGrains(TEXT("terra.Grains"), 1, TEXT("1: soil loosened by tools moves as colliding grains. How many depends on the processor. 0: only the height field."));
TAutoConsoleVariable<float> CVarNear(TEXT("terra.GrainsNear"), 14.f, TEXT("Grains nearer than this (m) carry their small crumbs."));

TAutoConsoleVariable<int32> CVarShadow(TEXT("terra.GrainsShadow"), 2, TEXT("0: none. 1: every grain. 2: fewer, simple stand-ins."));

constexpr float kLanding = 1.5f;     // m/s, slower impacts raise no dust
constexpr float kFar = 90.f;          // m, no grains drawn beyond
constexpr float kTop = 0.1f;          // m, cell of the map that finds grains buried under others
constexpr float kGhostHold = 4.f, kGhostSink = 3.f; // s that a settled grain stays seen, and takes to sink
constexpr int32 kMaxGhosts = 16000;
constexpr float kUnknown = -1e9f;     // ground not read yet

enum class EPiece { Earth, Clod, Stone };

// One lump of soil: a rough ball added to the mesh. Unit: 100 = radius of the grain.
void AddLump(FMeshDescription& D, FStaticMeshAttributes& A, FPolygonGroupID Group, FRandomStream& R, const FVector3f& Centre, float Size, int32 Levels, EPiece Kind)
{
    TArray<FVector3f> P;
    const float G = 1.618034f;
    for (const FVector3f& V : {FVector3f(-1, G, 0), FVector3f(1, G, 0), FVector3f(-1, -G, 0), FVector3f(1, -G, 0), FVector3f(0, -1, G), FVector3f(0, 1, G),
                               FVector3f(0, -1, -G), FVector3f(0, 1, -G), FVector3f(G, 0, -1), FVector3f(G, 0, 1), FVector3f(-G, 0, -1), FVector3f(-G, 0, 1)}) { P.Add(V.GetSafeNormal()); }
    TArray<int32> T = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
                       3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};
    if (Levels < 0) // the smallest crumbs: eight faces are enough
    {
        P = {FVector3f(1, 0, 0), FVector3f(-1, 0, 0), FVector3f(0, 1, 0), FVector3f(0, -1, 0), FVector3f(0, 0, 1), FVector3f(0, 0, -1)};
        T = {0, 2, 4, 2, 1, 4, 1, 3, 4, 3, 0, 4, 2, 0, 5, 1, 2, 5, 3, 1, 5, 0, 3, 5};
    }
    for (int32 L = 0; L < Levels; ++L)
    {
        TMap<uint64, int32> Middle;
        TArray<int32> Next;
        const auto Mid = [&](int32 I, int32 J)
        {
            const uint64 Key = (uint64(FMath::Min(I, J)) << 32) | uint64(FMath::Max(I, J));
            if (const int32* Found = Middle.Find(Key)) { return *Found; }
            const FVector3f New = (P[I] + P[J]).GetSafeNormal();
            return Middle.Add(Key, P.Add(New));
        };
        for (int32 I = 0; I < T.Num(); I += 3)
        {
            const int32 X = T[I], Y = T[I + 1], Z = T[I + 2], Xy = Mid(X, Y), Yz = Mid(Y, Z), Zx = Mid(Z, X);
            Next.Append({X, Xy, Zx, Y, Yz, Xy, Z, Zx, Yz, Xy, Yz, Zx});
        }
        T = MoveTemp(Next);
    }
    const FVector3f Squash(1.f, R.FRandRange(0.75f, 1.f), R.FRandRange(0.65f, 0.95f));
    const FQuat4f Turn(FVector3f(R.GetUnitVector()), R.FRandRange(0.f, 6.f));
    const FVector Seed(R.FRandRange(0.f, 90.f), R.FRandRange(0.f, 90.f), R.FRandRange(0.f, 90.f));
    const bool bStone = Kind == EPiece::Stone;
    TArray<FVector4f> Planes;
    for (int32 K = 0; K < (bStone ? 9 : Kind == EPiece::Clod ? 5 : 0); ++K) { const FVector3f N(R.GetUnitVector()); Planes.Add(FVector4f(N.X, N.Y, N.Z, R.FRandRange(0.68f, 0.92f))); }
    for (FVector3f& V : P)
    {
        float Radius = 1.f + (bStone ? 0.12f : Kind == EPiece::Clod ? 0.35f : 0.28f) * FMath::PerlinNoise3D(FVector(V) * 1.9 + Seed);
        for (const FVector4f& N : Planes) { const float Along = V.X * N.X + V.Y * N.Y + V.Z * N.Z; if (Along > 0.05f) { Radius = FMath::Min(Radius, N.W / Along); } }
        V = Turn.RotateVector(V * Radius * Squash);
    }
    TArray<FVector3f> Smooth;
    Smooth.Init(FVector3f::ZeroVector, P.Num());
    const auto Face = [&](int32 I) { const FVector3f N = FVector3f::CrossProduct(P[T[I + 2]] - P[T[I]], P[T[I + 1]] - P[T[I]]); return FVector3f::DotProduct(N, P[T[I]] + P[T[I + 1]] + P[T[I + 2]]) >= 0.f ? N : -N; };
    for (int32 I = 0; I < T.Num(); I += 3) { const FVector3f N = Face(I); for (int32 K = 0; K < 3; ++K) { Smooth[T[I + K]] += N; } }

    TVertexAttributesRef<FVector3f> Positions = A.GetVertexPositions();
    TVertexInstanceAttributesRef<FVector3f> Normals = A.GetVertexInstanceNormals(), Tangents = A.GetVertexInstanceTangents();
    TVertexInstanceAttributesRef<float> Signs = A.GetVertexInstanceBinormalSigns();
    TVertexInstanceAttributesRef<FVector2f> UVs = A.GetVertexInstanceUVs();
    TArray<FVertexID> Vertices;
    for (const FVector3f& V : P) { const FVertexID Id = D.CreateVertex(); Positions[Id] = (Centre + V * Size) * 100.f; Vertices.Add(Id); }
    for (int32 I = 0; I < T.Num(); I += 3)
    {
        const FVector3f N = Face(I).GetSafeNormal();
        const bool bFlip = FVector3f::DotProduct(FVector3f::CrossProduct(P[T[I + 2]] - P[T[I]], P[T[I + 1]] - P[T[I]]), N) < 0.f;
        TArray<FVertexInstanceID> Corner;
        for (int32 K = 0; K < 3; ++K)
        {
            const int32 V = T[I + (bFlip ? 2 - K : K)];
            const FVertexInstanceID Id = D.CreateVertexInstance(Vertices[V]);
            const float Flat = bStone ? 0.7f : Kind == EPiece::Clod ? 0.35f : 0.f; // fine earth is smooth: neighbours join into one surface
            const FVector3f M = (Smooth[V].GetSafeNormal() * (1.f - Flat) + N * Flat).GetSafeNormal();
            Normals[Id] = M;
            Tangents[Id] = FVector3f::CrossProduct(FMath::Abs(M.Z) < 0.9f ? FVector3f(0, 0, 1) : FVector3f(1, 0, 0), M).GetSafeNormal();
            Signs[Id] = 1.f;
            UVs.Set(Id, 0, FVector2f(!bStone && Centre.IsZero() ? Size : 0.f, 0.f)); // radius of the ball a wet lump is rounded to (M_Clod)
            Corner.Add(Id);
        }
        D.CreateTriangle(Group, Corner);
    }
}

// A flat dome of fine earth, radius 1, lying on a heap. Its normals hardly leave the vertical, so that
// overlapping patches show no edges but one continuous surface.
void AddPatch(FMeshDescription& D, FStaticMeshAttributes& A, FPolygonGroupID Group, FRandomStream& R, int32 Rings, int32 Sides)
{
    TVertexAttributesRef<FVector3f> Positions = A.GetVertexPositions();
    TVertexInstanceAttributesRef<FVector3f> Normals = A.GetVertexInstanceNormals(), Tangents = A.GetVertexInstanceTangents();
    TVertexInstanceAttributesRef<float> Signs = A.GetVertexInstanceBinormalSigns();
    TVertexInstanceAttributesRef<FVector2f> UVs = A.GetVertexInstanceUVs();
    const FVector Seed(R.FRandRange(0.f, 90.f), R.FRandRange(0.f, 90.f), 0.0);
    TArray<FVector3f> P = {FVector3f(0.f, 0.f, 0.2f)};
    for (int32 I = 1; I <= Rings; ++I)
    {
        for (int32 K = 0; K < Sides; ++K)
        {
            const float Phi = 2.f * UE_PI * (K + 0.5f * (I & 1)) / Sides, Q = float(I) / Rings;
            const FVector2f Dir(FMath::Cos(Phi), FMath::Sin(Phi));
            const float Out = Q * (1.f + 0.35f * FMath::PerlinNoise3D(Seed + FVector(Dir.X, Dir.Y, 0.0) * 1.3));
            P.Add(FVector3f(Dir.X * Out, Dir.Y * Out, 0.2f - 0.45f * Q * Q + (I < Rings ? 0.16f * FMath::PerlinNoise3D(Seed + FVector(Dir.X, Dir.Y, 3.0) * (2.5 * Out)) : 0.f)));
        }
    }
    TArray<FVertexID> Vertices;
    for (const FVector3f& V : P) { const FVertexID Id = D.CreateVertex(); Positions[Id] = V * 100.f; Vertices.Add(Id); }
    const auto Face = [&](int32 I0, int32 I1, int32 I2)
    {
        // Unreal front faces: (V2 - V0) x (V1 - V0) points outwards, here up.
        if (FVector3f::CrossProduct(P[I2] - P[I0], P[I1] - P[I0]).Z < 0.f) { Swap(I1, I2); }
        TArray<FVertexInstanceID> Corner;
        for (const int32 V : {I0, I1, I2})
        {
            const FVertexInstanceID Id = D.CreateVertexInstance(Vertices[V]);
            const FVector3f N = FVector3f(0.35f * P[V].X, 0.35f * P[V].Y, 1.f).GetSafeNormal();
            Normals[Id] = N;
            Tangents[Id] = FVector3f::CrossProduct(FVector3f(0.f, 1.f, 0.f), N).GetSafeNormal();
            Signs[Id] = 1.f;
            UVs.Set(Id, 0, FVector2f::ZeroVector);
            Corner.Add(Id);
        }
        D.CreateTriangle(Group, Corner);
    };
    const auto At = [Sides](int32 Ring, int32 K) { return Ring == 0 ? 0 : 1 + (Ring - 1) * Sides + (K + Sides) % Sides; };
    for (int32 I = 1; I <= Rings; ++I)
    {
        for (int32 K = 0; K < Sides; ++K)
        {
            // Odd rings are turned by half a side.
            const int32 Odd = I & 1;
            if (I == 1) { Face(0, At(1, K), At(1, K + 1)); continue; }
            Face(At(I - 1, K), At(I, K + (Odd ? -1 : 0)), At(I, K + (Odd ? 0 : 1)));
            Face(At(I - 1, K), At(I - 1, K + 1), At(I, K + (Odd ? 0 : 1)));
        }
    }
}

// What one physical grain, a handful of soil, looks like. Real soil is mostly fine: where it lies, most
// grains are patches of earth that join into a surface; crumbs, lumps and stones of many sizes lie in it.
UStaticMesh* BuildGrain(UObject* Outer, UMaterialInterface* Material, int32 Kind)
{
    struct FRecipe { float Core; int32 Levels; EPiece CoreKind; int32 Bits; float BitMin, BitMax; EPiece BitKind; }; // Core 0: a patch
    static const FRecipe Recipes[] = {
        {0.f, 3, EPiece::Earth, 20, 0.02f, 0.13f, EPiece::Clod}, {0.f, 3, EPiece::Earth, 12, 0.03f, 0.2f, EPiece::Clod}, {0.f, 3, EPiece::Earth, 0, 0.f, 0.f, EPiece::Clod},
        {0.5f, 0, EPiece::Clod, 24, 0.08f, 0.4f, EPiece::Clod}, {1.f, 1, EPiece::Clod, 4, 0.08f, 0.2f, EPiece::Clod},
        {1.f, 1, EPiece::Stone, 0, 0.f, 0.f, EPiece::Stone}, {0.5f, 0, EPiece::Stone, 13, 0.12f, 0.46f, EPiece::Stone},
        {0.f, 1, EPiece::Earth, 0, 0.f, 0.f, EPiece::Clod}, {1.f, 0, EPiece::Clod, 0, 0.f, 0.f, EPiece::Clod}, {1.f, 0, EPiece::Stone, 0, 0.f, 0.f, EPiece::Stone}, {1.f, 0, EPiece::Earth, 0, 0.f, 0.f, EPiece::Clod}};
    const FRecipe& C = Recipes[Kind];
    FMeshDescription D;
    FStaticMeshAttributes A(D);
    A.Register();
    const FPolygonGroupID Group = D.CreatePolygonGroup();
    A.GetPolygonGroupMaterialSlotNames()[Group] = FName(TEXT("Soil"));
    FRandomStream R(Kind * 977 + 982);
    if (C.Core > 0.f) { AddLump(D, A, Group, R, FVector3f::ZeroVector, C.Core, C.Levels, C.CoreKind); }
    else { AddPatch(D, A, Group, R, C.Levels, 8); }
    for (int32 K = 0; K < C.Bits; ++K)
    {
        // Evenly spread (golden angle), then disturbed.
        const float Phi = 2.399963f * K + R.FRandRange(-0.6f, 0.6f), Size = C.BitMin + (C.BitMax - C.BitMin) * FMath::Pow(R.FRand(), 3.f);
        FVector3f At;
        if (C.Core > 0.f)
        {
            const float Z = 1.f - 2.f * (K + 0.5f) / C.Bits, Q = FMath::Sqrt(1.f - Z * Z);
            At = FVector3f(Q * FMath::Cos(Phi), Q * FMath::Sin(Phi), Z) * (0.83f * R.FRandRange(0.85f, 1.05f));
        }
        else
        {
            const float Q = 0.85f * FMath::Sqrt((K + 0.5f) / C.Bits);
            At = FVector3f(Q * FMath::Cos(Phi), Q * FMath::Sin(Phi), 0.2f - 0.45f * Q * Q + 0.3f * Size);
        }
        AddLump(D, A, Group, R, At, Size, C.Core > 0.f && Size > 0.2f ? 0 : -1, C.BitKind);
    }    UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer, MakeUniqueObjectName(Outer, UStaticMesh::StaticClass(), FName(TEXT("SoilGrain"))), RF_Transient);
    Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, FName(TEXT("Soil")), FName(TEXT("Soil"))));
    UStaticMesh::FBuildMeshDescriptionsParams Params;
    Params.bBuildSimpleCollision = false;
    Params.bFastBuild = true;
    Params.bCommitMeshDescription = false;
    const TArray<const FMeshDescription*> Lods = {&D};
    Mesh->BuildFromMeshDescriptions(Lods, Params);
    return Mesh;
}

bool IsStone(uint8 Soil) { const terra::ESoil S = static_cast<terra::ESoil>(Soil); return S == terra::ESoil::Gravel || S >= terra::ESoil::Bedrock; }
FVector3f Cm(const terra::Vec3& V) { return FVector3f(V.x, V.y, V.z) * 100.f; }
}

bool UTerraGrains::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

void UTerraGrains::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    World = InWorld.GetSubsystem<UTerraWorldSubsystem>();
    if (!World) { return; }
    if (FParse::Param(FCommandLine::Get(), TEXT("TerraNoGrains"))) { CVarGrains->Set(0, ECVF_SetByCommandline); }
    Handle = World->OnSimulated.AddUObject(this, &UTerraGrains::Update);
}

void UTerraGrains::Deinitialize()
{
    if (World) { World->OnSimulated.Remove(Handle); }
    Field.reset(); // joins its threads
    Super::Deinitialize();
}

void UTerraGrains::Start()
{
    Field = terra::CreateGrainField(World->Terrain());
    Looks.Reset();
    Looks.SetNumZeroed(kSlots);
    Field->AfterSolve([this] { Prepare(); });
    if (Holder) { return; }
    Holder = GetWorld()->SpawnActor<AActor>();
    USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"), RF_Transient);
    Root->SetMobility(EComponentMobility::Movable);
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Terra/Terrain/M_Clod.M_Clod"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    if (!Material) { Material = UMaterial::GetDefaultMaterial(MD_Surface); }
    for (int32 K = 0; K < kKinds; ++K)
    {
        Shapes.Add(BuildGrain(this, Material, K));
        UTerraGrainMesh* M = NewObject<UTerraGrainMesh>(Holder, FName(*FString::Printf(TEXT("Grains%d"), K)), RF_Transient);
        M->SetMobility(EComponentMobility::Movable);
        M->SetStaticMesh(Shapes[K]);
        M->SetNumCustomDataFloats(4);
        M->SetHasPerInstancePrevTransforms(true);
        // Too small and too restless for the indirect light: every move would have it captured again.
        M->bAffectDynamicIndirectLighting = false;
        M->bAffectDistanceFieldLighting = false;
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetCanEverAffectNavigation(false);
        if (K == Shade) { M->SetRenderInMainPass(false); M->SetRenderInDepthPass(false); }
        M->SetupAttachment(Root);
        M->RegisterComponent();
        Meshes.Add(M);
    }
}

void UTerraGrains::Stop()
{
    Field->MergeAll();
    Field.reset();
    Ghosts.Reset(); Before.Reset(); Fresh.Reset(); Landing.Reset(); Landed.Reset();
    for (UInstancedStaticMeshComponent* M : Meshes) { M->ClearInstances(); }
    for (int32 K = 0; K < kKinds; ++K) { Spare[K].Reset(); Mirror[K].Reset(); MirrorPrev[K].Reset(); Dirty[K].Reset(); }
    NumDrawn = 0;
}

void UTerraGrains::Update(float Dt)
{
    const bool bWanted = CVarGrains.GetValueOnGameThread() != 0;
    if (bWanted != IsActive()) { if (bWanted) { Start(); } else { Stop(); } }
    if (!IsActive()) { return; }
    Field->Finish();
    Swap(Landing, Landed);
    const double T0 = FPlatformTime::Seconds();
    Settle();
    Apply();
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    View.Eye = FVector3f(PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector);
    View.Near = CVarNear.GetValueOnGameThread() * 100.f;
    const int32 Shadow = CVarShadow.GetValueOnGameThread();
    View.bShade = Shadow == 2;
    for (int32 K = 0; K < kKinds; ++K) { Meshes[K]->SetCastShadow(K == Shade ? Shadow == 2 : Shadow == 1); }
    // What is solved now is seen in the next frame, beside tools that have moved on by then.
    Debt = FMath::Fmod(Debt + Dt, 1.f / 60.f);
    View.Ahead = FMath::Min(Dt + Debt, 0.034f);
    View.Dt = Dt;
    ApplyTime = float((FPlatformTime::Seconds() - T0) * 1000.0);
    Around = Tools;
    Field->Begin(Dt, Tools.data(), int(Tools.size()));
}

void UTerraGrains::Prepare()
{
    const double T0 = FPlatformTime::Seconds();
    const std::vector<terra::Grain>& G = Field->Grains();
    ++Frame;
    // Highest calm grain per cell: what lies well below all its surroundings cannot be seen.
    float X0 = 1e9f, Y0 = 1e9f, X1 = -1e9f, Y1 = -1e9f;
    for (const terra::Grain& P : G) { X0 = FMath::Min(X0, P.pos.x); Y0 = FMath::Min(Y0, P.pos.y); X1 = FMath::Max(X1, P.pos.x); Y1 = FMath::Max(Y1, P.pos.y); }
    const int32 Nx = G.empty() ? 0 : FMath::Min(int32((X1 - X0) / kTop) + 3, 2000), Ny = G.empty() ? 0 : FMath::Min(int32((Y1 - Y0) / kTop) + 3, 2000);
    Tops.Init(-1e9f, Nx * Ny);
    const auto CellOf = [&](const terra::Vec3& P) { return FMath::Min(int32((P.y - Y0) / kTop) + 1, Ny - 2) * Nx + FMath::Min(int32((P.x - X0) / kTop) + 1, Nx - 2); };
    for (const terra::Grain& P : G) { if (FMath::Abs(P.vel.z) < 0.8f) { float& Top = Tops[CellOf(P.pos)]; Top = FMath::Max(Top, P.pos.z); } }

    const auto AtTool = [this](const terra::Vec3& P)
    {
        for (const terra::GrainTool& K : Around)
        {
            const terra::Vec3 L = K.curr.ToLocal(P);
            if (FMath::Abs(L.x) < K.half.x + 0.09f && FMath::Abs(L.y) < K.half.y + 0.09f && FMath::Abs(L.z) < K.half.z + 0.09f) { return true; }
        }
        return false;
    };
    Live.Reset();
    Landing.Reset();
    Extent = FBox3f(ForceInit);
    for (const terra::Grain& P : G)
    {
        FLook& L = Looks[P.id & (kSlots - 1)];
        const FVector3f At = Cm(terra::LengthSq(P.vel) > 0.01f ? P.pos + P.vel * View.Ahead : P.pos);
        if (L.Id != P.id || L.Frame + 1 != Frame)
        {
            Free(L.Place);
            const uint32 H = P.id * 2654435761u;
            L.Id = P.id;
            L.Rot = FQuat4f(FVector3f(float(H & 255) - 127.f, float((H >> 8) & 255) - 127.f, 60.f).GetSafeNormal(), float(H >> 16) * 1e-4f);
            L.Pos = At;
            L.bMoved = 0;
            // The solver's grains are nearly equal; the eye sees the real mix of the soil.
            const terra::GrainMix Mix = terra::GetGrainMix(P.soil, P.moisture);
            const float A = float(H >> 20) / 4096.f, B = float((H >> 8) & 4095) / 4096.f;
            const float Lumps = 0.4f * (Mix.clods + Mix.lumps), Loose = Lumps + 0.3f * (Mix.crumbs + 0.3f);
            const bool bBaked = P.moisture < 0.15f && (P.soil == terra::ESoil::Topsoil || P.soil == terra::ESoil::Clay);
            float Scale;
            if (IsStone(static_cast<uint8>(P.soil))) { L.Near = A < 0.42f ? Stone : Stones; Scale = L.Near == Stone ? 0.55f + 0.95f * B * B : 1.2f; }
            else if (bBaked && A < 0.62f) { L.Near = B < 0.75f ? Stone : Lump; const float Q = FMath::Frac(A * 37.f); Scale = 0.55f + 1.5f * Q * Q * Q; } // hard angular pieces, many small and a few large
            else if (P.soil == terra::ESoil::Sand) { L.Near = Sand; Scale = 1.1f; }
            else if (A < Lumps) { L.Near = Lump; Scale = 0.5f + 1.1f * B * B * B; }
            else if (A < Loose) { L.Near = Crumbs; Scale = 0.8f + 0.4f * B; }
            else { L.Near = B < 0.5f ? Earth : Earth2; Scale = 1.1f; }
            L.Size = P.radius * Scale;
            L.bLies = 0;
            L.Fall = 0.f;
            L.Volume = 6.7f * P.radius * P.radius * P.radius; // loose, with the pores
            L.Moisture = P.moisture;
            L.Soil = static_cast<uint8>(P.soil);
        }
        const float Fall = FMath::Max(-P.vel.z, 0.f);
        if (L.Fall > kLanding && Fall < 0.5f * L.Fall) { Landing.Add({At, L.Fall, L.Volume, L.Moisture, L.Soil}); }
        L.Fall = Fall;
        L.Frame = Frame;
        Live.Add(P.id);
        const FVector3f From = L.Pos;
        const FQuat4f Was = L.Rot;
        // Trembling of less than a millimetre is not worth an update; the one after the last move ends the blur.
        const FVector3f Step = At - From;
        const bool bMoved = Step.SizeSquared() > 0.01f;
        bool bWrite = bMoved || L.bMoved;
        L.bMoved = bMoved;
        if (bMoved)
        {
            // Rolls over what is below, at half the speed of a free ball.
            const FVector3f Axis(-Step.Y, Step.X, 0.f);
            const float Way = Axis.Size();
            if (Way > 0.05f && !L.bLies) { L.Rot = (FQuat4f(Axis / Way, FMath::Min(0.5f * Way / (P.radius * 100.f), 0.8f)) * L.Rot).GetNormalized(); }
            L.Pos = At;
        }
        const int32 C = CellOf(P.pos);
        float Lowest = 1e9f;
        for (int32 Y = -1; Y <= 1; ++Y) { for (int32 X = -1; X <= 1; ++X) { Lowest = FMath::Min(Lowest, Tops[C + Y * Nx + X]); } }
        const float Away = FVector3f::Distance(At, View.Eye);
        int32 Kind = -1;
        if (P.pos.z + P.radius > Lowest - (L.Place.Slot ? 0.13f : 0.10f) && Away < kFar * 100.f)
        {
            const bool bNear = Away < View.Near * (L.Place.Slot && L.Place.Kind < FarEarth ? 1.1f : 1.f);
            const bool bStone = IsStone(static_cast<uint8>(P.soil));
            const bool bLay = L.bLies != 0;
            // Fine earth lies as a patch along the slope of the heap; in the air or against steel it is crumbs.
            L.bLies = L.Near <= Sand && terra::LengthSq(P.vel) < (bLay ? 3.2f : 1.7f) && P.pos.z > Tops[C] - 0.13f && !AtTool(P.pos);
            if (L.bLies)
            {
                const auto Slope = [&](int32 Off)
                {
                    const float Lo = Tops[C - Off], Mid = Tops[C], Hi = Tops[C + Off];
                    const bool bLo = FMath::Abs(Lo - Mid) < 0.25f, bHi = FMath::Abs(Hi - Mid) < 0.25f;
                    return bLo && bHi ? (Hi - Lo) / (2.f * kTop) : bLo ? 0.5f * (Mid - Lo) / kTop : bHi ? 0.5f * (Hi - Mid) / kTop : 0.f;
                };
                FVector3f N = FVector3f(-Slope(1), -Slope(Nx), 1.f);
                if (P.soil == terra::ESoil::Sand) // a sand slope is even: look further along it
                {
                    const auto Wide = [&](int32 Off, int32 Room, int32 Size)
                    {
                        if (Room < 3 || Room >= Size - 3) { return Slope(Off); }
                        const float Lo = Tops[C - 3 * Off], Hi = Tops[C + 3 * Off];
                        return FMath::Abs(Lo - Tops[C]) < 0.4f && FMath::Abs(Hi - Tops[C]) < 0.4f ? (Hi - Lo) / (6.f * kTop) : Slope(Off);
                    };
                    N = FVector3f(-Wide(1, C % Nx, Nx), -Wide(Nx, C / Nx, Ny), 1.f);
                }
                if (P.soil == terra::ESoil::Sand) // never steeper than sand can lie
                {
                    const float Tilt = FVector2f(N.X, N.Y).Size();
                    if (Tilt > 0.62f) { N.X *= 0.62f / Tilt; N.Y *= 0.62f / Tilt; }
                }
                N.Normalize();
                const FQuat4f Flat = FQuat4f::FindBetweenNormals(FVector3f(0.f, 0.f, 1.f), N) * FQuat4f(FVector3f(0.f, 0.f, 1.f), float(P.id % 63) * 0.1f);
                const FQuat4f Turned = bLay ? FQuat4f::Slerp(L.Rot, Flat, 0.15f) : Flat;
                if (!bLay || Turned.AngularDistance(L.Rot) > 0.01f) { L.Rot = Turned; bWrite = true; }
            }
            Kind = bNear ? (L.Near <= Sand && !L.bLies ? int32(Crumbs) : int32(L.Near)) : bStone ? int32(FarStone) : L.bLies ? int32(FarEarth) : int32(FarSoft);
        }
        if (L.Place.Slot && L.Place.Kind != Kind) { Free(L.Place); }
        if (Kind < 0) { continue; }
        Extent += At;
        if (!L.Place.Slot)
        {
            L.Place.Kind = Kind;
            L.Place.Slot = Take(Kind);
            if (!L.Place.Slot) { continue; } // more are made before the next frame
            Fresh.Add({Kind, L.Place.Slot, {TerraSoil::Look(static_cast<uint8>(P.soil)), P.moisture, float((P.id * 2654435761u) >> 16) / 65536.f, L.bLies ? 2.1f * L.Size : L.Size}});
            // Shadows of moving things are redrawn each frame: a third of the grains, larger, simple and a
            // little deeper, casts nearly the same shadow of the heap for a fraction of the cost.
            if (View.bShade && P.id % 3 == 0) { L.Place.Shade = Take(Shade); }
            bWrite = true;
        }
        // A patch is wider than the grain, so that neighbours overlap.
        if (bWrite) { Move(L.Place, L.Pos, L.Rot, From, L.Place.Kind == Kind && L.bLies ? L.Rot : Was, L.bLies ? 2.1f * L.Size : L.Size); }
    }
    Sink();
    // Grains that turned into terrain since the last frame stay in sight and sink into it.
    for (const uint32 Id : Before)
    {
        FLook& L = Looks[Id & (kSlots - 1)];
        if (L.Id != Id || L.Frame == Frame) { continue; }
        if (L.Fall > kLanding) { Landing.Add({L.Pos, L.Fall, L.Volume, L.Moisture, L.Soil}); L.Fall = 0.f; } // caught by a truck bed
        if (!L.Place.Slot) { continue; }
        if (Ghosts.Num() < kMaxGhosts) { const float Size = L.bLies ? 2.1f * L.Size : L.Size; Ghosts.Add({L.Pos, L.Rot, Size, 0.f, kUnknown, L.Place, Size, true}); if (static_cast<terra::ESoil>(L.Soil) == terra::ESoil::Sand) { Ghosts.Last().Age = 2.f; Ghosts.Last().Haste = 3.f; } /* sand runs into one smooth slope at once */ L.Place = FPlace(); }
        else { Free(L.Place); }
    }
    Swap(Live, Before);
    PrepareTime = float((FPlatformTime::Seconds() - T0) * 1000.0);
}

// Lying still: only looked at now and then. Settling and sinking are slow enough for every second and fourth frame.
uint32 UTerraGrains::Pace(float Age) { return Age <= 1.f ? 1 : Age < kGhostHold ? 7 : 3; }

void UTerraGrains::Settle()
{
    const terra::ITerrain& T = World->Terrain();
    for (int32 I = 0; I < Ghosts.Num(); ++I)
    {
        FGhost& Q = Ghosts[I];
        // Read just before Sink needs it: Prepare counts the frame first.
        if ((uint32(I) + Frame + 1) & Pace(Q.Age) && Q.Rest != kUnknown) { continue; }
        if (Q.Rest == kUnknown && Q.Haste > 1.f) // the last sheets of sand lie exactly along the slope
        {
            const FVector3f N(TerraUnits::DirToUE(T.Sample(Q.Pos.X * 0.01f, Q.Pos.Y * 0.01f).normal));
            Q.Rot = FQuat4f::FindBetweenNormals(FVector3f(0.f, 0.f, 1.f), N.GetSafeNormal());
        }
        Q.Rest = T.HeightAt(Q.Pos.X * 0.01f, Q.Pos.Y * 0.01f) * 100.f + (Q.Place.Kind <= Sand || Q.Place.Kind == FarEarth ? 4.f : 25.f) * Q.Size;
    }
}

void UTerraGrains::Sink()
{
    const float Dt = View.Dt;
    for (int32 I = Ghosts.Num() - 1; I >= 0; --I)
    {
        FGhost& Q = Ghosts[I];
        const uint32 Skip = Pace(Q.Age);
        Q.Age += Dt * Q.Haste;
        Extent += Q.Pos;
        if ((uint32(I) + Frame) & Skip)
        {
            // The frame after a step says that it stands again. Without true motion the image history is dragged along.
            if (Q.bStepped) { Q.bStepped = false; Move(Q.Place, Q.Pos, Q.Rot, Q.Pos, Q.Rot, Q.Drawn); }
            continue;
        }
        const float Rest = Q.Rest;
        if (Q.Age > kGhostHold + kGhostSink || Rest < Q.Pos.Z - 60.f) { Free(Q.Place); Ghosts.RemoveAtSwap(I, EAllowShrinking::No); continue; } // gone, or dug away
        // Rises with the ground at once, or the ground would cover it; comes down gently.
        const float Step = Rest > Q.Pos.Z ? Rest - Q.Pos.Z : (Rest - Q.Pos.Z) * FMath::Min(4.f * Dt * (Skip + 1), 1.f);
        if (FMath::Abs(Step) < 0.02f && Q.Age < kGhostHold && !Q.bStepped) { continue; }
        const FVector3f Was = Q.Pos;
        const float WasDrawn = Q.Drawn;
        Q.Pos.Z += Step;
        Q.Drawn = Q.Size * FMath::Clamp((kGhostHold + kGhostSink - Q.Age) / kGhostSink, 0.02f, 1.f);
        Q.bStepped = FMath::Abs(Step) >= 0.02f || Q.Drawn != WasDrawn;
        Move(Q.Place, Q.Pos, Q.Rot, Was, Q.Rot, Q.Drawn, WasDrawn);
    }
}

void UTerraGrains::Free(FPlace& P)
{
    const FVector3f Z = FVector3f::ZeroVector;
    if (P.Slot) { Write(P.Kind, P.Slot, Z, FQuat4f::Identity, Z, FQuat4f::Identity, 0.f); Spare[P.Kind].Add(P.Slot); }
    if (P.Shade) { Write(Shade, P.Shade, Z, FQuat4f::Identity, Z, FQuat4f::Identity, 0.f); Spare[Shade].Add(P.Shade); }
    P = FPlace();
}

void UTerraGrains::Write(int32 Kind, int32 Slot, const FVector3f& Pos, const FQuat4f& Rot, const FVector3f& From, const FQuat4f& Was, float Size, float WasSize)
{
    const FVector Form(1.0, 1.0, Kind == Sand ? 0.3 : 1.0); // sand lies in thin sheets without edges
    Mirror[Kind][Slot - 1].Transform = FTransform(FQuat(Rot), FVector(Pos), Form * double(Size)).ToMatrixWithScale();
    MirrorPrev[Kind][Slot - 1] = FTransform(FQuat(Was), FVector(From), Form * double(WasSize >= 0.f ? WasSize : Size)).ToMatrixWithScale();
    Dirty[Kind][Slot - 1] = 1;
}

void UTerraGrains::Move(const FPlace& P, const FVector3f& Pos, const FQuat4f& Rot, const FVector3f& From, const FQuat4f& Was, float Size, float WasSize)
{
    Write(P.Kind, P.Slot, Pos, Rot, From, Was, Size, WasSize);
    if (!P.Shade) { return; }
    if (P.Kind <= Sand || P.Kind == FarEarth) { Size /= 2.1f; }
    const FVector3f Down(0.f, 0.f, (P.Kind == Sand ? -170.f : -70.f) * Size); // well below a smooth slope of sand, or it speckles
    Write(Shade, P.Shade, Pos + Down, Rot, From + Down, Was, 1.2f * Size);
}

void UTerraGrains::Apply()
{
    NumDrawn = 0;
    for (const FFresh& N : Fresh) { Meshes[N.Kind]->SetCustomData(N.Slot - 1, MakeArrayView(N.Values), false); }
    Fresh.Reset();
    const FBox Seen = Extent.IsValid ? FBox(Extent).ExpandBy(60.0) : FBox(FVector(-100.0), FVector(100.0));
    for (int32 K = 0; K < kKinds; ++K)
    {
        UTerraGrainMesh* M = Meshes[K];
        M->Around = Seen;
        // Handed over in runs; short gaps are cheaper to rewrite than to skip. The holder stands at the origin.
        for (int32 I = 0, N = Dirty[K].Num(); I < N; ++I)
        {
            if (!Dirty[K][I]) { continue; }
            int32 End = I + 1;
            for (int32 X = End; X < N && X < End + 4; ++X) { if (Dirty[K][X]) { End = X + 1; } }
            FMemory::Memcpy(&M->PerInstancePrevTransform[I], &MirrorPrev[K][I], (End - I) * sizeof(FMatrix));
            M->BatchUpdateInstancesData(I, End - I, &Mirror[K][I], false, true);
            FMemory::Memzero(&Dirty[K][I], End - I);
            I = End;
        }
        if (Spare[K].Num() < 1024)
        {
            const FTransform Hidden(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);
            const int32 Have = M->GetInstanceCount(), More = 2048;
            TArray<FTransform> Add;
            Add.Init(Hidden, More);
            M->AddInstances(Add, false, false, false);
            Mirror[K].SetNum(Have + More);
            MirrorPrev[K].SetNum(Have + More);
            for (int32 I = Have; I < Have + More; ++I) { Mirror[K][I].Transform = MirrorPrev[K][I] = Hidden.ToMatrixWithScale(); }
            Dirty[K].AddZeroed(More);
            for (int32 I = More; I > 0; --I) { Spare[K].Add(Have + I); }
        }
        if (K != Shade) { NumDrawn += M->GetInstanceCount() - Spare[K].Num(); }
    }
}