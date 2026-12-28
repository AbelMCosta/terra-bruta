// Setup, activation, trees and bushes. Rocks, ropes and saving are in TerraPropsTools.cpp.
#include "Physics/TerraPropsActor.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "TerraWorldSubsystem.h"
#include "Vehicles/TerraVehicleActor.h"

namespace
{
constexpr int32 kPines = 4, kBirches = 3, kBushes = 3, kRocks = 6;
constexpr float kFailLean = 0.1f;   // rad of trunk rotation at which the roots or the wood give way
constexpr float kComHeight = 0.38f; // centre of mass / height
}

ATerraPropsActor::ATerraPropsActor()
{
    PrimaryActorTick.bCanEverTick = false; // driven by the simulation
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent->SetMobility(EComponentMobility::Movable);
}

void ATerraPropsActor::BeginPlay()
{
    Super::BeginPlay();
    Sim = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (!Sim) { return; }
    if (Sim->IsRunning()) { Setup(); }
    else { StartHandle = Sim->OnStarted.AddUObject(this, &ATerraPropsActor::Setup); }
}

void ATerraPropsActor::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Sim)
    {
        Sim->OnStarted.Remove(StartHandle);
        Sim->OnSimulated.Remove(SimHandle);
        if (Sim->IsRunning()) { ClearAll(); }
    }
    Super::EndPlay(Reason);
}

void ATerraPropsActor::Setup()
{
    if (SimHandle.IsValid()) { return; }
    const double T0 = FPlatformTime::Seconds();
    const TerraPropMeshes::FMaterials M = TerraPropMeshes::LoadMaterials();
    for (int32 i = 0; i < kPines + kBirches; ++i)
    {
        FTerraTreeShape Shape;
        const bool bPine = i < kPines;
        TreeMeshes.Add(bPine ? TerraPropMeshes::Pine(this, i + 1, true, M, Shape) : TerraPropMeshes::Birch(this, i + 1, true, M, Shape));
        CutMeshes.Add(bPine ? TerraPropMeshes::Pine(this, i + 1, false, M, Shape) : TerraPropMeshes::Birch(this, i + 1, false, M, Shape));
        TreeShapes.Add(Shape);
        TreeInst.Add(NewInstances(TreeMeshes[i], 0));
    }
    for (int32 i = 0; i < 2; ++i) { StumpInst.Add(NewInstances(TerraPropMeshes::Stump(this, i + 1, i == 1, M), 20000)); }
    for (int32 i = 0; i < kBushes; ++i)
    {
        BushMeshes.Add(TerraPropMeshes::Bush(this, i + 1, M));
        BushInst.Add(NewInstances(BushMeshes[i], 18000));
    }
    for (int32 i = 0; i < kRocks; ++i)
    {
        RockMeshes.Add(TerraPropMeshes::Rock(this, i + 1, M));
        RockInst.Add(NewInstances(RockMeshes[i], 40000));
    }
    LinkMesh = TerraPropMeshes::ChainLink(this, M);
    Populate();
    SimHandle = Sim->OnSimulated.AddUObject(this, &ATerraPropsActor::OnSimulated);
    UE_LOG(LogTerra, Log, TEXT("Props ready in %.2f s: %d trees, %d bushes, %d rocks"), FPlatformTime::Seconds() - T0, Trees.Num(), Bushes.Num(), Rocks.Num());
}

UHierarchicalInstancedStaticMeshComponent* ATerraPropsActor::NewInstances(UStaticMesh* Mesh, int32 CullCm)
{
    UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
    C->SetMobility(EComponentMobility::Movable);
    C->SetupAttachment(RootComponent);
    C->SetStaticMesh(Mesh);
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetCanEverAffectNavigation(false);
    C->bAffectDistanceFieldLighting = false;
    C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid; // wind must not redraw the shadows
    C->SetWorldPositionOffsetDisableDistance(7000); // no wind animation further away
    if (CullCm > 0) { C->SetCullDistances(int32(CullCm * 0.8f), CullCm); }
    C->RegisterComponent();
    AddInstanceComponent(C);
    return C;
}

UStaticMeshComponent* ATerraPropsActor::NewMesh(UStaticMesh* Mesh)
{
    UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
    C->SetMobility(EComponentMobility::Movable);
    C->SetupAttachment(RootComponent);
    C->SetStaticMesh(Mesh);
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetCanEverAffectNavigation(false);
    C->bAffectDistanceFieldLighting = false;
    C->RegisterComponent();
    AddInstanceComponent(C);
    return C;
}

void ATerraPropsActor::HideInstance(UHierarchicalInstancedStaticMeshComponent* Comp, int32 Instance, const FVector& Where)
{
    // Scaling to nothing in place keeps every index valid and avoids rebuilding the instance tree.
    if (Comp && Instance != INDEX_NONE)
    {
        Comp->UpdateInstanceTransform(Instance, FTransform(FQuat::Identity, Where, FVector(0.0001)), true, true, true);
    }
}

void ATerraPropsActor::Populate()
{
    const TArray<terra::MapScatter>& Scatter = Sim->Scatter();
    TArray<TArray<FTransform>> TreeT, BushT, RockT;
    TreeT.SetNum(TreeMeshes.Num());
    BushT.SetNum(BushMeshes.Num());
    RockT.SetNum(RockMeshes.Num());
    for (int32 i = 0; i < Scatter.Num(); ++i)
    {
        const terra::MapScatter& S = Scatter[i];
        FRandomStream Rand(i * 2654435 + 97);
        const float Scale = FMath::Clamp(S.scale, 0.3f, 3.f);
        const terra::TerrainSample Ground = Sim->Terrain().Sample(S.pos.x, S.pos.y);
        const FVector3f Base(S.pos.x, S.pos.y, Ground.height);
        if (S.type == terra::MapScatter::Pine || S.type == terra::MapScatter::Birch)
        {
            FTree T;
            T.Base = Base;
            T.Yaw = S.yaw;
            T.Scale = Scale;
            T.Variant = uint8(S.type == terra::MapScatter::Pine ? Rand.RandHelper(kPines) : kPines + Rand.RandHelper(kBirches));
            T.Instance = TreeT[T.Variant].Add(TreeTransform(T));
            Trees.Add(T);
        }
        else if (S.type == terra::MapScatter::Bush)
        {
            FBush B;
            B.Base = Base;
            B.Yaw = S.yaw;
            B.Scale = Scale;
            B.Variant = uint8(Rand.RandHelper(kBushes));
            B.Instance = BushT[B.Variant].Add(FTransform(FQuat(FVector::UpVector, B.Yaw), FVector(Base) * 100.0, FVector(Scale)));
            Bushes.Add(B);
        }
        else
        {
            FRock R;
            R.Size = FVector3f(Rand.FRandRange(0.8f, 1.2f), Rand.FRandRange(0.65f, 1.f), Rand.FRandRange(0.5f, 0.8f)) * (0.7f * Scale);
            R.Variant = uint8(Rand.RandHelper(kRocks));
            const terra::Vec3 N = Ground.normal;
            const FQuat Q = FQuat::FindBetweenNormals(FVector::UpVector, TerraUnits::DirToUE(N)) * FQuat(FVector::UpVector, S.yaw);
            R.Pose.rot = TerraUnits::ToCore(Q);
            R.Pose.pos = terra::Vec3(Base.X, Base.Y, Base.Z) + N * (0.34f * R.Size.Z); // embedded, as deep as its collision shape allows
            R.Ground = Ground.height;
            R.Instance = RockT[R.Variant].Add(FTransform(Q, TerraUnits::ToUE(R.Pose.pos), FVector(R.Size)));
            Rocks.Add(R);
        }
    }
    for (int32 i = 0; i < TreeT.Num(); ++i) { TreeInst[i]->AddInstances(TreeT[i], false, true); }
    for (int32 i = 0; i < BushT.Num(); ++i) { BushInst[i]->AddInstances(BushT[i], false, true); }
    for (int32 i = 0; i < RockT.Num(); ++i) { RockInst[i]->AddInstances(RockT[i], false, true); }
}

void ATerraPropsActor::ClearAll()
{
    while (Ropes.Num()) { DetachRope(Ropes.Last().Id); }
    PendingRopes.Reset();
    for (FTree& T : Trees)
    {
        if (T.Body) { Sim->Sim().DestroyBody(T.Body); }
        if (T.Mesh) { T.Mesh->DestroyComponent(); }
    }
    for (FRock& R : Rocks)
    {
        if (R.Body) { Sim->Sim().DestroyBody(R.Body); }
        if (R.Mesh) { R.Mesh->DestroyComponent(); }
    }
    Trees.Reset();
    Bushes.Reset();
    Rocks.Reset();
    SolidTrees.Reset();
    Logs.Reset();
    TreeOfBody.Reset();
    CheckCursor = 0;
    for (const auto& C : TreeInst) { C->ClearInstances(); }
    for (const auto& C : StumpInst) { C->ClearInstances(); }
    for (const auto& C : BushInst) { C->ClearInstances(); }
    for (const auto& C : RockInst) { C->ClearInstances(); }
}

void ATerraPropsActor::ResetProps()
{
    if (!SimHandle.IsValid()) { return; }
    ClearAll();
    Populate();
}

// ---- frame ----

void ATerraPropsActor::OnSimulated(float Dt)
{
    ActivationClock -= Dt;
    if (ActivationClock <= 0.f)
    {
        ActivationClock = 0.1f;
        GatherAgents();
        UpdateActivation();
        CrushBushes();
    }
    CheckGround();
    UpdateTrees(Dt);

    terra::IPhysics& P = Sim->Sim();
    for (int32 Index : Logs)
    {
        FTree& T = Trees[Index];
        const terra::BodyState S = P.GetState(T.Body);
        if (S.sleeping || !T.Mesh) { continue; }
        terra::Transform Foot = S.transform;
        Foot.pos = S.transform.ToWorld(terra::Vec3(0.f, 0.f, -kComHeight * TreeShapes[T.Variant].Height * T.Scale));
        FTransform X = TerraUnits::ToUE(Foot);
        X.SetScale3D(FVector(T.Scale));
        T.Mesh->SetWorldTransform(X);
    }
    for (FRock& R : Rocks)
    {
        if (!R.Body) { continue; }
        const terra::BodyState S = P.GetState(R.Body);
        if (S.sleeping) { continue; }
        R.Pose = S.transform;
        FTransform X = TerraUnits::ToUE(R.Pose);
        X.SetScale3D(FVector(R.Size));
        if (R.Mesh) { R.Mesh->SetWorldTransform(X); }
    }
    UpdateRopes(Dt);
}

void ATerraPropsActor::GatherAgents()
{
    Agents.Reset();
    terra::IPhysics& P = Sim->Sim();
    auto Add = [this](const terra::Vec3& V, float Reach, bool bHeavy) { Agents.Add({FVector3f(V.x, V.y, V.z), Reach, bHeavy}); };
    for (const TWeakObjectPtr<ATerraVehicleActor>& V : Sim->Vehicles())
    {
        const ATerraVehicleActor* A = V.Get();
        if (A && A->Core()) { Add(P.GetState(A->Core()->Chassis()).transform.pos, 9.f, true); }
    }
    for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        const APlayerController* C = It->Get();
        if (C && C->GetPawn()) { Add(TerraUnits::ToCore(C->GetPawn()->GetActorLocation()), 3.5f, false); }
    }
    for (int32 Index : Logs)
    {
        const terra::BodyState S = P.GetState(Trees[Index].Body);
        if (!S.sleeping) { Add(S.transform.pos, 2.f + 0.65f * TreeShapes[Trees[Index].Variant].Height * Trees[Index].Scale, true); }
    }
    for (const FRock& R : Rocks)
    {
        if (!R.Body) { continue; }
        const terra::BodyState S = P.GetState(R.Body);
        if (!S.sleeping && terra::LengthSq(S.vel) > 0.25f) { Add(S.transform.pos, 2.f + 2.f * R.Size.GetMax(), true); }
    }
}

void ATerraPropsActor::UpdateActivation()
{
    // Distance to the closest agent beyond its reach, metres (negative = within reach).
    auto Beyond = [this](const FVector3f& At)
    {
        float Best = 1e9f;
        for (const FAgent& A : Agents) { Best = FMath::Min(Best, FVector2f(A.Pos.X - At.X, A.Pos.Y - At.Y).Size() - A.Reach); }
        return Best;
    };
    for (int32 i = 0; i < Trees.Num(); ++i)
    {
        FTree& T = Trees[i];
        if (T.bStanding && !T.Body && Beyond(T.Base) < 0.f) { SolidTree(i); }
    }
    for (int32 k = SolidTrees.Num() - 1; k >= 0; --k)
    {
        FTree& T = Trees[SolidTrees[k]];
        if (Beyond(T.Base) < 3.f || T.Lean.Size() > 0.003f) { continue; }
        bool bRoped = false;
        for (const FRope& R : Ropes) { bRoped |= R.Ends[0].Tree == SolidTrees[k] || R.Ends[1].Tree == SolidTrees[k]; }
        if (bRoped) { continue; }
        RestTree(T);
        SolidTrees.RemoveAtSwap(k);
    }
    for (FRock& R : Rocks)
    {
        if (!R.bAlive) { continue; }
        const float D = Beyond(FVector3f(R.Pose.pos.x, R.Pose.pos.y, R.Pose.pos.z)) - R.Size.GetMax();
        if (!R.Body && D < 0.f) { WakeRock(R); }
        else if (R.Body && D > 8.f && Sim->Sim().GetState(R.Body).sleeping)
        {
            const bool bRoped = Ropes.ContainsByPredicate([&R](const FRope& Q) { return Q.Ends[0].Body == R.Body || Q.Ends[1].Body == R.Body; });
            if (!bRoped) { RestRock(R); }
        }
    }
}

void ATerraPropsActor::CheckGround()
{
    // A slice per frame: thousands of props are all visited about once a second.
    const terra::ITerrain& G = Sim->Terrain();
    const int32 Total = Trees.Num() + Bushes.Num() + Rocks.Num();
    for (int32 n = FMath::Min(Total, 32 + Total / 50); n > 0; --n)
    {
        CheckCursor = (CheckCursor + 1) % Total;
        int32 i = CheckCursor;
        if (i < Trees.Num())
        {
            FTree& T = Trees[i];
            if (!T.bStanding) { continue; }
            // Soil removed around the foot weakens the roots; the tree falls towards the hole.
            float Lost = 0.f;
            FVector2f Hole = FVector2f::ZeroVector;
            for (int32 k = 0; k < 8; ++k)
            {
                const float A = k * UE_PI / 4.f;
                const FVector2f D(FMath::Cos(A), FMath::Sin(A));
                const float Drop = FMath::Clamp(T.Base.Z - G.HeightAt(T.Base.X + D.X * 0.8f, T.Base.Y + D.Y * 0.8f) - 0.15f, 0.f, 1.f);
                Lost += Drop / 8.f;
                Hole += D * Drop;
            }
            T.Roots = FMath::Clamp(1.f - Lost / 0.6f, 0.f, 1.f);
            if (T.Roots < 0.12f) { Fell(i, Hole.GetSafeNormal(), 0.1f, false); }
            continue;
        }
        i -= Trees.Num();
        if (i < Bushes.Num())
        {
            FBush& B = Bushes[i];
            if (B.State < 2 && B.Base.Z - G.HeightAt(B.Base.X, B.Base.Y) > 0.25f)
            {
                B.State = 2; // dug out with the topsoil
                HideInstance(BushInst[B.Variant], B.Instance, FVector(B.Base) * 100.0);
            }
            continue;
        }
        FRock& R = Rocks[i - Bushes.Num()];
        if (R.bAlive && !R.Body && FMath::Abs(G.HeightAt(R.Pose.pos.x, R.Pose.pos.y) - R.Ground) > 0.08f) { WakeRock(R); }
    }
}

// ---- trees ----

FTransform ATerraPropsActor::TreeTransform(const FTree& T) const
{
    const FVector Axis(-T.Lean.Y, T.Lean.X, 0.f); // turning about it moves the top towards Lean
    const FQuat Tilt = Axis.IsNearlyZero(1e-6) ? FQuat::Identity : FQuat(Axis.GetSafeNormal(), T.Lean.Size());
    return FTransform(Tilt * FQuat(FVector::UpVector, T.Yaw), FVector(T.Base) * 100.0, FVector(T.Scale));
}

float ATerraPropsActor::TreeMass(const FTree& T) const
{
    const FTerraTreeShape& S = TreeShapes[T.Variant];
    // Green wood at 900 kg/m3, tapered trunk, a quarter more for branches and foliage.
    return 900.f * UE_PI * FMath::Square(S.TrunkRadius * T.Scale) * S.Height * T.Scale * 0.45f * 1.25f;
}

float ATerraPropsActor::TreeStrength(const FTree& T, bool& bBreaks) const
{
    const float D3 = FMath::Pow(2.f * TreeShapes[T.Variant].TrunkRadius * T.Scale, 3.f);
    const terra::TerrainSample G = Sim->Terrain().Sample(T.Base.X, T.Base.Y);
    // Winching tests give an overturning moment close to 2.6 MPa * d^3; wet or loose soil holds less.
    const float Soil = FMath::Lerp(1.15f, 0.5f, FMath::Clamp(G.moisture, 0.f, 1.f)) * (G.soil == terra::ESoil::Sand ? 0.75f : 1.f);
    const float Uproot = 2.6e6f * D3 * Soil * T.Roots;
    // Bending strength of green wood: sigma * pi / 32 * d^3 (birch here is thinner barked and more brittle).
    const float Break = (T.Variant < kPines ? 35.e6f : 27.e6f) * UE_PI / 32.f * D3;
    bBreaks = Break < Uproot;
    return FMath::Max(200.f, FMath::Min(Break, Uproot));
}

void ATerraPropsActor::SolidTree(int32 Index)
{
    FTree& T = Trees[Index];
    const FTerraTreeShape& S = TreeShapes[T.Variant];
    terra::BodyDef D;
    D.flags = terra::BodyKinematic;
    D.userTag = terra::TagTree;
    D.friction = 0.5f;
    D.mass = TreeMass(T);
    D.transform.pos = terra::Vec3(T.Base.X, T.Base.Y, T.Base.Z);
    terra::Shape Trunk;
    Trunk.type = terra::Shape::Capsule;
    Trunk.radius = FMath::Max(0.05f, S.TrunkRadius * T.Scale);
    Trunk.halfHeight = 0.35f * S.Height * T.Scale; // the thin top hits nothing
    Trunk.local.pos = terra::Vec3(0.f, 0.f, Trunk.halfHeight - 0.3f);
    Trunk.local.rot = terra::Quat::FromAxisAngle(terra::Vec3(0.f, 1.f, 0.f), -terra::kPi * 0.5f);
    D.shapes.push_back(Trunk);
    T.Body = Sim->Sim().CreateBody(D);
    if (!T.Body) { return; }
    TreeOfBody.Add(T.Body, Index);
    SolidTrees.Add(Index);
}

void ATerraPropsActor::RestTree(FTree& T)
{
    TreeOfBody.Remove(T.Body);
    Sim->Sim().DestroyBody(T.Body);
    T.Body = 0;
    T.Lean = T.LeanVel = FVector2f::ZeroVector;
    if (T.Mesh)
    {
        T.Mesh->DestroyComponent();
        T.Mesh = nullptr;
        TreeInst[T.Variant]->UpdateInstanceTransform(T.Instance, TreeTransform(T), true, true, true);
    }
}

void ATerraPropsActor::UpdateTrees(float Dt)
{
    if (SolidTrees.Num() == 0) { return; }
    terra::IPhysics& P = Sim->Sim();
    const float Step = 1.f / 120.f;
    const int32 Steps = FMath::Clamp(FMath::RoundToInt(Dt / Step), 1, 8);

    // Angular impulse at the foot of each touched tree. The trunk is a stiff damped spring: a slow
    // strong push bends it past its limit, a light fast hit only shakes it.
    TMap<int32, FVector2f> Push;
    TMap<int32, float> Hits;
    for (const terra::ContactEvent& E : P.Contacts())
    {
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const int32* Index = TreeOfBody.Find(Side ? E.b : E.a);
            if (!Index || !Trees[*Index].bStanding) { continue; }
            FTree& T = Trees[*Index];
            // Contacts() reports the strongest substep: a steady push repeats, a spike does not.
            const float Repeat = E.impulse > 2.5f * T.LastImpulse ? 1.f : float(Steps);
            const float Lever = FMath::Clamp(E.point.z - T.Base.Z, 0.2f, 0.7f * TreeShapes[T.Variant].Height * T.Scale);
            const FVector2f Dir = FVector2f(E.normal.x, E.normal.y) * (Side ? -1.f : 1.f);
            Push.FindOrAdd(*Index) += Dir * (E.impulse * Repeat * Lever);
            float& H = Hits.FindOrAdd(*Index);
            H = FMath::Max(H, E.impulse);
        }
    }
    for (const FRope& R : Ropes)
    {
        for (int32 e = 0; e < 2; ++e)
        {
            const int32 Index = R.Ends[e].Tree;
            if (Index == INDEX_NONE || !Trees[Index].bStanding) { continue; }
            const terra::Vec3 From = EndPoint(R.Ends[e]), Pull = terra::Normalize(EndPoint(R.Ends[1 - e]) - From);
            const float Lever = FMath::Max(0.1f, From.z - Trees[Index].Base.Z);
            Push.FindOrAdd(Index) += FVector2f(Pull.x, Pull.y) * (P.JointForce(R.Joint) * Dt * Lever);
        }
    }

    for (int32 k = SolidTrees.Num() - 1; k >= 0; --k)
    {
        const int32 Index = SolidTrees[k];
        FTree& T = Trees[Index];
        const FVector2f* L = Push.Find(Index);
        const float* H = Hits.Find(Index);
        T.LastImpulse = H ? *H : 0.f;
        if (!L && T.Lean.SizeSquared() < 1e-10f && T.LeanVel.SizeSquared() < 1e-8f) { continue; }

        bool bBreaks = false;
        const float Strength = TreeStrength(T, bBreaks);
        const float Inertia = 0.2f * TreeMass(T) * FMath::Square(TreeShapes[T.Variant].Height * T.Scale);
        const float K = Strength / kFailLean, C = 0.3f * FMath::Sqrt(K * Inertia);
        if (L) { T.LeanVel += *L / Inertia; }
        const float H1 = Dt / float(Steps);
        for (int32 s = 0; s < Steps; ++s) // implicit in the spring and damper, stable for any stiffness
        {
            T.LeanVel = (T.LeanVel - T.Lean * (K * H1 / Inertia)) / (1.f + H1 * C / Inertia + H1 * H1 * K / Inertia);
            T.Lean += T.LeanVel * H1;
        }
        if (T.Lean.Size() > kFailLean)
        {
            Fell(Index, T.Lean.GetSafeNormal(), T.LeanVel.Size(), bBreaks); // removes entry k
            continue;
        }
        if (!T.Mesh)
        {
            if (T.Lean.Size() < 0.002f) { continue; }
            T.Mesh = NewMesh(TreeMeshes[T.Variant]);
            HideInstance(TreeInst[T.Variant], T.Instance, FVector(T.Base) * 100.0);
        }
        const FTransform X = TreeTransform(T);
        T.Mesh->SetWorldTransform(X);
        P.SetTransform(T.Body, TerraUnits::ToCore(X), false);
    }
}

void ATerraPropsActor::Fell(int32 Index, FVector2f Direction, float AngularSpeed, bool bCut)
{
    FTree& T = Trees[Index];
    if (!T.bStanding) { return; }
    terra::IPhysics& P = Sim->Sim();
    if (Direction.IsNearlyZero()) { Direction = FVector2f(FMath::Cos(T.Yaw), FMath::Sin(T.Yaw)); }
    // Ropes keep their place on the trunk: remember it before the solid trunk goes away.
    TArray<TPair<int32, int32>> Held;
    TArray<terra::Vec3> HeldAt;
    for (int32 r = 0; r < Ropes.Num(); ++r)
    {
        for (int32 e = 0; e < 2; ++e)
        {
            if (Ropes[r].Ends[e].Tree == Index) { Held.Emplace(r, e); HeldAt.Add(EndPoint(Ropes[r].Ends[e])); }
        }
    }
    T.Lean = Direction * FMath::Max(T.Lean.Size(), 0.06f); // beyond balance: gravity does the rest
    const terra::Transform Foot = TerraUnits::ToCore(TreeTransform(T));
    if (T.Body)
    {
        TreeOfBody.Remove(T.Body);
        P.DestroyBody(T.Body);
        T.Body = 0;
        SolidTrees.RemoveSingleSwap(Index);
    }
    if (T.Mesh) { T.Mesh->DestroyComponent(); T.Mesh = nullptr; }
    T.bStanding = false;
    T.bCut = bCut;
    MakeLog(Index, Foot);
    const float Spin = FMath::Clamp(AngularSpeed, 0.15f, 2.f);
    const terra::Vec3 W(-Direction.Y * Spin, Direction.X * Spin, 0.f);
    const terra::Vec3 Arm = P.GetState(T.Body).transform.pos - Foot.pos;
    P.SetVelocity(T.Body, terra::Cross(W, Arm), W);
    for (int32 h = 0; h < Held.Num(); ++h)
    {
        FRope& R = Ropes[Held[h].Key];
        FRopeEnd& E = R.Ends[Held[h].Value];
        E.Body = T.Body;
        E.Tree = INDEX_NONE;
        E.Local = P.GetState(T.Body).transform.ToLocal(HeldAt[h]);
        MakeRopeJoint(R);
    }
}

void ATerraPropsActor::MakeLog(int32 Index, const terra::Transform& Foot)
{
    FTree& T = Trees[Index];
    const FTerraTreeShape& S = TreeShapes[T.Variant];
    const float H = S.Height * T.Scale, R = FMath::Max(0.06f, S.TrunkRadius * T.Scale), Crown = S.CrownRadius * T.Scale;
    const float Com = kComHeight * H, M = TreeMass(T);
    terra::BodyDef D;
    D.userTag = terra::TagLog;
    D.mass = M;
    const float Across = M * H * H / 13.f, Around = M * (0.5f * R * R + 0.03f * Crown * Crown);
    D.inertia = terra::Vec3(Across, Across, Around);
    D.friction = 0.7f;
    D.restitution = 0.02f;
    D.linearDamping = 0.05f;
    D.angularDamping = 0.25f; // air drag of the crown
    D.transform.rot = Foot.rot;
    D.transform.pos = Foot.ToWorld(terra::Vec3(0.f, 0.f, Com));
    auto Add = [&](float Z0, float Z1, float Radius)
    {
        terra::Shape C;
        C.type = terra::Shape::Capsule;
        C.radius = Radius;
        C.halfHeight = FMath::Max(0.05f, 0.5f * (Z1 - Z0) - Radius);
        C.local.pos = terra::Vec3(0.f, 0.f, 0.5f * (Z0 + Z1) - Com);
        C.local.rot = terra::Quat::FromAxisAngle(terra::Vec3(0.f, 1.f, 0.f), -terra::kPi * 0.5f);
        D.shapes.push_back(C);
    };
    Add(T.bCut ? 0.32f : 0.f, 0.92f * H, 0.8f * R);
    // The crown props the trunk up, but its branches crush to a fraction of their spread.
    Add(S.CrownStart * T.Scale, 0.85f * H, FMath::Max(R, 0.18f * Crown));
    T.Body = Sim->Sim().CreateBody(D);
    Logs.Add(Index);
    HideInstance(TreeInst[T.Variant], T.Instance, FVector(T.Base) * 100.0);
    T.Mesh = NewMesh(T.bCut ? CutMeshes[T.Variant] : TreeMeshes[T.Variant]);
    FTransform X = TerraUnits::ToUE(Foot);
    X.SetScale3D(FVector(T.Scale));
    T.Mesh->SetWorldTransform(X);
    if (T.bCut) { AddStump(T); }
}

void ATerraPropsActor::AddStump(const FTree& T)
{
    const float R = TreeShapes[T.Variant].TrunkRadius * T.Scale;
    StumpInst[T.Variant < kPines ? 0 : 1]->AddInstance(
        FTransform(FQuat(FVector::UpVector, T.Yaw), FVector(T.Base) * 100.0, FVector(R, R, T.Scale)), true);
}

bool ATerraPropsActor::CutTree(const FVector& Point, float RadiusCm, const FVector& FallDirection)
{
    int32 Best = INDEX_NONE;
    double BestD = RadiusCm;
    for (int32 i = 0; i < Trees.Num(); ++i)
    {
        const double D = FVector::Dist2D(FVector(Trees[i].Base) * 100.0, Point);
        if (Trees[i].bStanding && D < BestD) { BestD = D; Best = i; }
    }
    if (Best == INDEX_NONE) { return false; }
    Fell(Best, FVector2f(float(FallDirection.X), float(FallDirection.Y)).GetSafeNormal(), 0.2f, true);
    return true;
}

int32 ATerraPropsActor::StandingTrees(const FVector& Center, float RadiusCm) const
{
    int32 Count = 0;
    for (const FTree& T : Trees)
    {
        Count += T.bStanding && FVector::DistSquared2D(FVector(T.Base) * 100.0, Center) <= FMath::Square(double(RadiusCm)) ? 1 : 0;
    }
    return Count;
}

int32 ATerraPropsActor::LooseRocks(const FVector& Center, float RadiusCm) const
{
    int32 Count = 0;
    for (const FRock& R : Rocks)
    {
        const double Reach = RadiusCm + 100.0 * FMath::Max(R.Size.X, R.Size.Y);
        Count += R.bAlive && FVector::DistSquared2D(TerraUnits::ToUE(R.Pose.pos), Center) <= FMath::Square(Reach) ? 1 : 0;
    }
    return Count;
}

void ATerraPropsActor::CrushBushes()
{
    const terra::IPhysics& P = Sim->Sim();
    for (FBush& B : Bushes)
    {
        if (B.State != 0) { continue; }
        bool bNear = false;
        for (const FAgent& A : Agents)
        {
            bNear |= A.bHeavy && FVector2f(A.Pos.X - B.Base.X, A.Pos.Y - B.Base.Y).SizeSquared() < A.Reach * A.Reach;
        }
        if (!bNear) { continue; }
        // Anything heavy less than a bush height above the ground flattens it.
        const float Z = Sim->Terrain().HeightAt(B.Base.X, B.Base.Y) + 0.05f;
        const terra::BodyHit H = P.Raycast(terra::Vec3(B.Base.X, B.Base.Y, Z), terra::Vec3(0.f, 0.f, 1.f), 0.9f * B.Scale);
        if (!H.hit || H.body == 0) { continue; }
        const terra::BodyState S = P.GetState(H.body);
        if (S.mass < 120.f || S.userTag == terra::TagTree) { continue; }
        B.State = 1;
        const FVector Along = TerraUnits::DirToUE(S.vel).GetSafeNormal2D();
        const FQuat Q = FQuat(FVector(-Along.Y, Along.X, 0.0), 0.3) * FQuat(FVector::UpVector, B.Yaw); // pressed along the travel
        BushInst[B.Variant]->UpdateInstanceTransform(B.Instance,
            FTransform(Along.IsNearlyZero() ? FQuat(FVector::UpVector, B.Yaw) : Q, FVector(B.Base) * 100.0, FVector(1.25, 1.25, 0.16) * B.Scale), true, true, true);
    }
}
