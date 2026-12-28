// ATerraPropsActor: rocks, drilling, tow chains and saving.
#include "Physics/TerraPropsActor.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "TerraWorldSubsystem.h"

namespace
{
constexpr float kRockFill = 0.72f;        // volume of a cut boulder / its ellipsoid
constexpr float kRockDensity = 2650.f;
constexpr float kBreakEnergy = 40.f;      // J per kg to split a boulder with a hydraulic hammer
constexpr float kGravelSize = 0.28f;      // m half size: smaller pieces become gravel
constexpr uint32 kPropsMagic = 0x31505254; // "TRP1"

float RockVolume(const FVector3f& Size) { return 4.f / 3.f * UE_PI * Size.X * Size.Y * Size.Z * kRockFill; }

// Fragmented rock with the mass of the given solid rock.
terra::SoilLoad GravelOf(float RockM3)
{
    const terra::SoilProps G = terra::GetSoilProps(terra::ESoil::Rubble, 0.05f);
    terra::SoilLoad L;
    L.volume[int32(terra::ESoil::Rubble)] = RockM3 * kRockDensity / G.density * G.swell;
    L.moisture = 0.05f;
    return L;
}
}

// ---- rocks ----

float ATerraPropsActor::RockMass(const FRock& R) const { return RockVolume(R.Size) * kRockDensity; }

void ATerraPropsActor::WakeRock(FRock& R)
{
    terra::BodyDef D;
    D.userTag = terra::TagRock;
    D.mass = RockMass(R);
    const FVector3f S = R.Size;
    D.inertia = terra::Vec3(S.Y * S.Y + S.Z * S.Z, S.X * S.X + S.Z * S.Z, S.X * S.X + S.Y * S.Y) * (D.mass * 0.2f);
    D.transform = R.Pose;
    D.friction = 0.75f;
    D.restitution = 0.08f;
    D.angularDamping = 0.15f;
    // Flat faces from the box, rounded corners from the capsule along the longest side. The lower third is
    // left out: a boulder lies sunk in the ground, not on it.
    terra::Shape B;
    B.type = terra::Shape::Box;
    B.halfExtents = terra::Vec3(S.X * 0.62f, S.Y * 0.62f, S.Z * 0.52f);
    B.local.pos.z = S.Z * 0.20f;
    D.shapes.push_back(B);
    terra::Shape C;
    C.type = terra::Shape::Capsule;
    C.radius = 0.6f * FMath::Min(S.Y, S.Z);
    C.local.pos.z = C.radius - S.Z * 0.32f;
    C.halfHeight = FMath::Max(0.01f, 0.88f * S.X - C.radius);
    D.shapes.push_back(C);
    R.Body = Sim->Sim().CreateBody(D);
    if (!R.Body) { return; }
    HideInstance(RockInst[R.Variant], R.Instance, TerraUnits::ToUE(R.Pose.pos));
    if (!R.Mesh) { R.Mesh = NewMesh(RockMeshes[R.Variant]); }
    FTransform X = TerraUnits::ToUE(R.Pose);
    X.SetScale3D(FVector(S));
    R.Mesh->SetWorldTransform(X);
}

void ATerraPropsActor::RestRock(FRock& R)
{
    R.Pose = Sim->Sim().GetState(R.Body).transform;
    R.Ground = Sim->Terrain().HeightAt(R.Pose.pos.x, R.Pose.pos.y);
    Sim->Sim().DestroyBody(R.Body);
    R.Body = 0;
    if (R.Mesh) { R.Mesh->DestroyComponent(); R.Mesh = nullptr; }
    FTransform X = TerraUnits::ToUE(R.Pose);
    X.SetScale3D(FVector(R.Size));
    if (R.Instance == INDEX_NONE) { R.Instance = RockInst[R.Variant]->AddInstance(X, true); }
    else { RockInst[R.Variant]->UpdateInstanceTransform(R.Instance, X, true, true, true); }
}

void ATerraPropsActor::RemoveRock(FRock& R)
{
    HideInstance(RockInst[R.Variant], R.Instance, TerraUnits::ToUE(R.Pose.pos));
    if (R.Body) { Sim->Sim().DestroyBody(R.Body); R.Body = 0; }
    if (R.Mesh) { R.Mesh->DestroyComponent(); R.Mesh = nullptr; }
    R.bAlive = false;
}

void ATerraPropsActor::BreakRock(int32 Index)
{
    const FRock Old = Rocks[Index]; // copy: the array may grow below
    terra::Vec3 Vel;
    if (Old.Body) { Vel = Sim->Sim().GetState(Old.Body).vel; }
    RemoveRock(Rocks[Index]);
    const float Volume = RockVolume(Old.Size);
    if (Old.Size.GetMax() < kGravelSize * 1.3f)
    {
        Sim->Terrain().Deposit(Old.Pose.pos, 0.4f, GravelOf(Volume));
        return;
    }
    FRandomStream Rand(Index * 7919 + 3);
    const float Share[3] = {0.38f, 0.3f, 0.2f}; // the rest is rubble
    float Rubble = 0.12f;
    for (int32 i = 0; i < 3; ++i)
    {
        FRock N;
        const FVector3f Form(Rand.FRandRange(0.95f, 1.25f), Rand.FRandRange(0.75f, 1.f), Rand.FRandRange(0.65f, 0.9f));
        N.Size = Form * FMath::Pow(Volume * Share[i] / RockVolume(Form), 1.f / 3.f);
        if (N.Size.GetMax() < kGravelSize) { Rubble += Share[i]; continue; }
        const float Along = (float(i) - 1.f) * 0.62f * Old.Size.X;
        N.Pose.pos = Old.Pose.ToWorld(terra::Vec3(Along, Rand.FRandRange(-0.15f, 0.15f) * Old.Size.Y, 0.05f));
        N.Pose.rot = Old.Pose.rot * terra::Quat::FromAxisAngle(terra::Vec3(0.f, 0.f, 1.f), Rand.FRandRange(-0.6f, 0.6f));
        N.Variant = uint8(Rand.RandHelper(RockMeshes.Num()));
        WakeRock(N);
        if (N.Body)
        {
            const terra::Vec3 Out = terra::Normalize(N.Pose.pos - Old.Pose.pos, terra::Vec3(0.f, 0.f, 1.f));
            Sim->Sim().SetVelocity(N.Body, Vel + Out * 0.4f, terra::Vec3());
        }
        Rocks.Add(N);
    }
    Sim->Terrain().Deposit(Old.Pose.pos, FMath::Max(0.4f, Old.Size.X), GravelOf(Volume * Rubble));
}

float ATerraPropsActor::DrillAt(const FVector& Point, float RadiusCm, float EnergyJ)
{
    if (!SimHandle.IsValid() || EnergyJ <= 0.f) { return 0.f; }
    const terra::Vec3 P = TerraUnits::ToCore(Point);
    const float Radius = RadiusCm * 0.01f;
    int32 Best = INDEX_NONE;
    float BestGap = Radius;
    for (int32 i = 0; i < Rocks.Num(); ++i)
    {
        const FRock& R = Rocks[i];
        if (!R.bAlive) { continue; }
        const terra::Vec3 L = R.Pose.ToLocal(P);
        // Distance to the ellipsoid, good enough for a tool tip.
        const float Unit = FVector3f(L.x / R.Size.X, L.y / R.Size.Y, L.z / R.Size.Z).Size();
        const float Gap = (Unit - 1.f) * R.Size.GetMin();
        if (Gap < BestGap) { BestGap = Gap; Best = i; }
    }
    if (Best == INDEX_NONE) { return Sim->Terrain().Fracture(P, Radius, EnergyJ); }
    FRock& R = Rocks[Best];
    if (!R.Body) { WakeRock(R); }
    R.Damage += EnergyJ;
    if (R.Damage < kBreakEnergy * RockMass(R)) { return 0.f; }
    const float Volume = RockVolume(R.Size);
    BreakRock(Best);
    return Volume;
}

float ATerraPropsActor::ConsumeRocks(const FVector& Center, float RadiusCm, float MaxSizeCm)
{
    float Kg = 0.f;
    for (FRock& R : Rocks)
    {
        if (!R.bAlive || R.Size.GetMax() * 200.f > MaxSizeCm) { continue; }
        if (FVector::DistSquared(TerraUnits::ToUE(R.Pose.pos), Center) > FMath::Square(double(RadiusCm))) { continue; }
        Kg += RockMass(R);
        RemoveRock(R);
    }
    return Kg;
}

// ---- tow chains ----

terra::BodyId ATerraPropsActor::BodyNear(const FVector& Point, float RadiusCm, FVector& OutPoint)
{
    if (!SimHandle.IsValid()) { return 0; }
    const terra::Vec3 P = TerraUnits::ToCore(Point);
    const float Radius = RadiusCm * 0.01f;
    for (int32 i = 0; i < Trees.Num(); ++i)
    {
        const FTree& T = Trees[i];
        if (T.bStanding && !T.Body && FVector2f(T.Base.X - P.x, T.Base.Y - P.y).Size() < Radius + 1.f) { SolidTree(i); }
    }
    for (FRock& R : Rocks)
    {
        if (R.bAlive && !R.Body && terra::Length(R.Pose.pos - P) < Radius + R.Size.GetMax()) { WakeRock(R); }
    }
    const terra::IPhysics& Phys = Sim->Sim();
    terra::BodyHit Best;
    float BestD = Radius;
    for (int32 z = -1; z <= 1; ++z)
    {
        for (int32 k = 0; k < 12; ++k)
        {
            const float A = k * UE_PI / 6.f, C = z ? 0.7f : 1.f;
            const terra::Vec3 D(FMath::Cos(A) * C, FMath::Sin(A) * C, 0.7f * float(z));
            const terra::BodyHit H = Phys.Raycast(P, D, Radius);
            if (H.hit && H.body != 0 && H.distance < BestD) { BestD = H.distance; Best = H; }
        }
    }
    if (!Best.hit) { return 0; }
    OutPoint = TerraUnits::ToUE(Best.point);
    return Best.body;
}

terra::Vec3 ATerraPropsActor::EndPoint(const FRopeEnd& E) const { return Sim->Sim().GetState(E.Body).transform.ToWorld(E.Local); }

bool ATerraPropsActor::MakeRopeJoint(FRope& R)
{
    if (R.Joint) { Sim->Sim().DestroyJoint(R.Joint); }
    terra::JointDef J;
    J.type = terra::JointDef::Rope;
    J.a = R.Ends[0].Body;
    J.b = R.Ends[1].Body;
    J.localA = R.Ends[0].Local;
    J.localB = R.Ends[1].Local;
    J.length = R.Length;
    J.breakForce = R.BreakForce;
    R.Joint = J.b ? Sim->Sim().CreateJoint(J) : 0;
    return R.Joint != 0;
}

int32 ATerraPropsActor::AttachRope(terra::BodyId A, const FVector& PointA, terra::BodyId B, const FVector& PointB, float LengthCm, float BreakForceN)
{
    if (!SimHandle.IsValid() || A == B || !Sim->Sim().IsValid(A) || !Sim->Sim().IsValid(B)) { return 0; }
    FRope R;
    const terra::BodyId Ids[2] = {A, B};
    const FVector Points[2] = {PointA, PointB};
    for (int32 e = 0; e < 2; ++e)
    {
        const terra::BodyState S = Sim->Sim().GetState(Ids[e]);
        R.Ends[e].Body = Ids[e];
        R.Ends[e].Local = S.transform.ToLocal(TerraUnits::ToCore(Points[e]));
        const int32* Tree = TreeOfBody.Find(Ids[e]);
        R.Ends[e].Tree = Tree ? *Tree : INDEX_NONE;
    }
    R.Length = FMath::Clamp((LengthCm > 0.f ? LengthCm : float(FVector::Dist(PointA, PointB))) * 0.01f, 0.3f, 60.f);
    R.BreakForce = BreakForceN;
    if (!MakeRopeJoint(R)) { return 0; }
    R.Id = NextRope++;
    R.Links = NewObject<UInstancedStaticMeshComponent>(this);
    R.Links->SetMobility(EComponentMobility::Movable);
    R.Links->SetupAttachment(RootComponent);
    R.Links->SetStaticMesh(LinkMesh);
    R.Links->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    R.Links->SetCanEverAffectNavigation(false);
    R.Links->bAffectDistanceFieldLighting = false;
    R.Links->RegisterComponent();
    AddInstanceComponent(R.Links);
    DrawRope(R);
    Ropes.Add(R);
    return R.Id;
}

void ATerraPropsActor::DetachRope(int32 RopeId)
{
    const int32 i = Ropes.IndexOfByPredicate([RopeId](const FRope& R) { return R.Id == RopeId; });
    if (i == INDEX_NONE) { return; }
    if (Ropes[i].Joint) { Sim->Sim().DestroyJoint(Ropes[i].Joint); }
    if (Ropes[i].Links) { Ropes[i].Links->DestroyComponent(); }
    Ropes.RemoveAt(i);
}

bool ATerraPropsActor::IsRopeAttached(int32 RopeId) const
{
    return Ropes.ContainsByPredicate([RopeId](const FRope& R) { return R.Id == RopeId; });
}

int32 ATerraPropsActor::CurrentRope(terra::BodyId& OutA, terra::BodyId& OutB) const
{
    if (Ropes.Num() == 0) { return 0; }
    OutA = Ropes.Last().Ends[0].Body;
    OutB = Ropes.Last().Ends[1].Body;
    return Ropes.Last().Id;
}

void ATerraPropsActor::SetRopeLength(int32 RopeId, float LengthCm)
{
    for (FRope& R : Ropes)
    {
        if (R.Id != RopeId) { continue; }
        R.Length = FMath::Clamp(LengthCm * 0.01f, 0.3f, 60.f);
        Sim->Sim().SetRopeLength(R.Joint, R.Length);
    }
}

float ATerraPropsActor::RopeTension(int32 RopeId) const
{
    for (const FRope& R : Ropes) { if (R.Id == RopeId) { return Sim->Sim().JointForce(R.Joint); } }
    return 0.f;
}

void ATerraPropsActor::UpdateRopes(float Dt)
{
    if (PendingRopes.Num() && (PendingClock -= Dt) <= 0.f)
    {
        const TArray<FRopeSave> Pending = MoveTemp(PendingRopes);
        PendingRopes.Reset();
        for (const FRopeSave& S : Pending)
        {
            FVector A = S.A, B = S.B, Unused;
            const terra::BodyId Ia = BodyNear(A, 60.f, Unused), Ib = BodyNear(B, 60.f, Unused);
            if (Ia && Ib) { AttachRope(Ia, A, Ib, B, S.Length * 100.f, S.BreakForce); }
        }
    }
    for (int32 i = Ropes.Num() - 1; i >= 0; --i)
    {
        if (Sim->Sim().IsJointValid(Ropes[i].Joint)) { DrawRope(Ropes[i]); }
        else { DetachRope(Ropes[i].Id); } // broke, or one of its bodies is gone
    }
}

void ATerraPropsActor::DrawRope(FRope& R)
{
    const terra::Vec3 A = EndPoint(R.Ends[0]), B = EndPoint(R.Ends[1]);
    const float Span = terra::Length(B - A), Length = FMath::Max(R.Length, Span);
    // Shallow catenary: length = span + 8 sag^2 / (3 span). A very slack chain hangs in a deep V.
    const float Slack = Length - Span;
    const float Sag = FMath::Min(FMath::Sqrt(3.f * FMath::Max(Span, 0.05f) * Slack / 8.f), 0.5f * Length) + 0.01f * Span;
    const terra::ITerrain& G = Sim->Terrain();
    auto At = [&](float T)
    {
        terra::Vec3 P = A + (B - A) * T;
        P.z -= 4.f * Sag * T * (1.f - T);
        P.z = FMath::Max(P.z, G.HeightAt(P.x, P.y) + 0.02f); // lies on the ground
        return TerraUnits::ToUE(P);
    };
    const int32 Count = FMath::Clamp(FMath::CeilToInt(Length * 100.f / TerraPropMeshes::kLinkPitchCm), 2, 500);
    // Walk a finely sampled curve so that links stay evenly spaced whatever the ground does.
    const int32 Samples = FMath::Clamp(Count / 2, 16, 128);
    TArray<FVector, TInlineAllocator<130>> Curve;
    TArray<double, TInlineAllocator<130>> Along;
    double Total = 0.0;
    for (int32 i = 0; i <= Samples; ++i)
    {
        Curve.Add(At(float(i) / float(Samples)));
        if (i) { Total += FVector::Dist(Curve[i], Curve[i - 1]); }
        Along.Add(Total);
    }
    TArray<FTransform> Links;
    Links.Reserve(Count);
    const double Pitch = Total / Count, Stretch = FMath::Clamp(Pitch / TerraPropMeshes::kLinkPitchCm, 0.8, 1.6);
    int32 s = 1;
    for (int32 i = 0; i < Count; ++i)
    {
        const double D = (double(i) + 0.5) * Pitch;
        while (s < Samples && Along[s] < D) { ++s; }
        const double F = (D - Along[s - 1]) / FMath::Max(1e-3, Along[s] - Along[s - 1]);
        const FVector Dir = (Curve[s] - Curve[s - 1]).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
        const FQuat Q = FRotationMatrix::MakeFromX(Dir).ToQuat() * FQuat(FVector::ForwardVector, (i & 1) ? UE_HALF_PI : 0.0);
        Links.Emplace(Q, FMath::Lerp(Curve[s - 1], Curve[s], F), FVector(Stretch, 1.0, 1.0));
    }
    if (R.Links->GetInstanceCount() != Count)
    {
        R.Links->ClearInstances();
        R.Links->AddInstances(Links, false, true);
    }
    else { R.Links->BatchUpdateInstancesTransforms(0, Links, true, true, false); }
}

// ---- saving ----

namespace
{
struct FTreeSave
{
    int32 Index = 0;
    bool bCut = false;
    FTransform Foot;
    friend FArchive& operator<<(FArchive& Ar, FTreeSave& S) { return Ar << S.Index << S.bCut << S.Foot; }
};
struct FRockSave
{
    uint8 Variant = 0;
    FVector3f Size = FVector3f(0.5f);
    float Damage = 0.f;
    FTransform Pose;
    friend FArchive& operator<<(FArchive& Ar, FRockSave& S) { return Ar << S.Variant << S.Size << S.Damage << S.Pose; }
};
struct FChainSave
{
    FVector A = FVector::ZeroVector, B = FVector::ZeroVector;
    float Length = 0.f, BreakForce = 0.f;
    friend FArchive& operator<<(FArchive& Ar, FChainSave& S) { return Ar << S.A << S.B << S.Length << S.BreakForce; }
};
struct FPropsSave
{
    uint32 Magic = kPropsMagic;
    int32 TreeCount = 0;
    TArray<FTreeSave> Trees;
    TArray<uint8> Bushes;
    TArray<FRockSave> Rocks;
    TArray<FChainSave> Chains;
    void Serialize(FArchive& Ar) { Ar << Magic << TreeCount; if (Magic == kPropsMagic) { Ar << Trees << Bushes << Rocks << Chains; } }
};
}

void ATerraPropsActor::SaveState(TArray<uint8>& Out) const
{
    Out.Reset();
    if (!SimHandle.IsValid()) { return; }
    const terra::IPhysics& P = Sim->Sim();
    FPropsSave S;
    S.TreeCount = Trees.Num();
    for (int32 Index : Logs)
    {
        const FTree& T = Trees[Index];
        const terra::Transform X = P.GetState(T.Body).transform;
        FTreeSave& E = S.Trees.AddDefaulted_GetRef();
        E.Index = Index;
        E.bCut = T.bCut;
        E.Foot = TerraUnits::ToUE(X); // the body frame; MakeLog gets the foot back from it
        E.Foot.SetLocation(TerraUnits::ToUE(X.ToWorld(terra::Vec3(0.f, 0.f, -0.38f * TreeShapes[T.Variant].Height * T.Scale))));
    }
    for (const FBush& B : Bushes) { S.Bushes.Add(B.State); }
    for (const FRock& R : Rocks)
    {
        if (!R.bAlive) { continue; }
        FRockSave& E = S.Rocks.AddDefaulted_GetRef();
        E.Variant = R.Variant;
        E.Size = R.Size;
        E.Damage = R.Damage;
        E.Pose = TerraUnits::ToUE(R.Pose);
    }
    for (const FRope& R : Ropes)
    {
        FChainSave& E = S.Chains.AddDefaulted_GetRef();
        E.A = TerraUnits::ToUE(EndPoint(R.Ends[0]));
        E.B = TerraUnits::ToUE(EndPoint(R.Ends[1]));
        E.Length = R.Length;
        E.BreakForce = R.BreakForce;
    }
    FMemoryWriter Ar(Out);
    S.Serialize(Ar);
}

bool ATerraPropsActor::LoadState(const TArray<uint8>& In)
{
    if (!SimHandle.IsValid() || In.Num() < 8) { return false; }
    FPropsSave S;
    FMemoryReader Ar(In);
    S.Serialize(Ar);
    // Everything is checked before anything changes. The tree count ties the save to this map.
    if (Ar.IsError() || S.Magic != kPropsMagic || S.TreeCount != Trees.Num() || S.Bushes.Num() != Bushes.Num()) { return false; }
    for (const FTreeSave& T : S.Trees)
    {
        if (!Trees.IsValidIndex(T.Index) || T.Foot.ContainsNaN()) { return false; }
    }
    for (const FRockSave& R : S.Rocks)
    {
        if (!RockMeshes.IsValidIndex(R.Variant) || R.Pose.ContainsNaN() || !(R.Size.GetMin() > 0.01f) || !(R.Size.GetMax() < 20.f)) { return false; }
    }

    ResetProps();
    for (const FTreeSave& T : S.Trees)
    {
        if (!Trees[T.Index].bStanding) { continue; } // listed twice
        Trees[T.Index].bStanding = false;
        Trees[T.Index].bCut = T.bCut;
        MakeLog(T.Index, TerraUnits::ToCore(T.Foot));
    }
    for (int32 i = 0; i < Bushes.Num(); ++i)
    {
        FBush& B = Bushes[i];
        B.State = FMath::Min<uint8>(S.Bushes[i], 2);
        if (B.State == 1)
        {
            BushInst[B.Variant]->UpdateInstanceTransform(B.Instance,
                FTransform(FQuat(FVector::UpVector, B.Yaw), FVector(B.Base) * 100.0, FVector(1.25, 1.25, 0.16) * B.Scale), true, true, true);
        }
        else if (B.State == 2) { HideInstance(BushInst[B.Variant], B.Instance, FVector(B.Base) * 100.0); }
    }
    for (FRock& R : Rocks) { RemoveRock(R); }
    Rocks.Reset();
    TArray<TArray<FTransform>> Poses;
    Poses.SetNum(RockInst.Num());
    for (const FRockSave& E : S.Rocks)
    {
        FRock R;
        R.Variant = E.Variant;
        R.Size = E.Size;
        R.Damage = E.Damage;
        R.Pose = TerraUnits::ToCore(E.Pose);
        R.Ground = Sim->Terrain().HeightAt(R.Pose.pos.x, R.Pose.pos.y);
        FTransform X = E.Pose;
        X.SetScale3D(FVector(R.Size));
        R.Instance = Poses[R.Variant].Add(X);
        Rocks.Add(R);
    }
    for (int32 i = 0; i < RockInst.Num(); ++i)
    {
        RockInst[i]->ClearInstances();
        RockInst[i]->AddInstances(Poses[i], false, true);
    }
    for (const FChainSave& C : S.Chains) { PendingRopes.Add({C.A, C.B, C.Length, C.BreakForce}); }
    PendingClock = 0.5f;
    return true;
}
