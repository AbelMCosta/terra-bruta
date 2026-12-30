#include "Audio/TerraSoundscape.h"

#include "Audio/TerraLiveWave.h"
#include "Character/TerraCharacter.h"
#include "Components/AudioComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/World.h"
#include "Game/TerraGameSubsystem.h"
#include "Game/TerraPlaceables.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Terrain/TerraGrains.h"
#include "TerraWorldSubsystem.h"
#include "UI/TerraUiSettings.h"
#include "Vehicles/TerraVehicleActor.h"
#include "Vehicles/TerraVehicleParts.h"

using namespace TerraSound;

namespace
{
TWeakObjectPtr<UTerraSoundscape> GCurrent;
constexpr float kSoilFar = 7000.f, kStepFar = 2500.f, kWaterFar = 3000.f; // cm

terra::ESoil Mostly(const float (&Volume)[terra::kSoilCount])
{
    int32 Best = 0;
    for (int32 S = 1; S < terra::kSoilCount; ++S) { if (Volume[S] > Volume[Best]) { Best = S; } }
    return static_cast<terra::ESoil>(Best);
}
// One cell as it is drawn. ITerrain::Sample would also map the heaps of loose grains, which costs milliseconds while there are many.
terra::TerrainSample Look(const terra::ITerrain& T, float X, float Y)
{
    const terra::Vec3 O = T.Origin();
    terra::TerrainVertex V;
    terra::ReadTerrainPatch(T, FMath::RoundToInt((X - O.x) / T.CellSize()), FMath::RoundToInt((Y - O.y) / T.CellSize()), 1, 1, 1, &V);
    terra::TerrainSample S;
    S.height = T.HeightAt(X, Y);
    S.soil = static_cast<terra::ESoil>(V.soil);
    S.moisture = V.moisture / 255.f;
    S.compaction = V.compaction / 255.f;
    S.grass = V.grass / 255.f;
    S.waterDepth = V.water;
    return S;
}
float Follow(float Dt, float PerSecond) { return FMath::Min(1.f, Dt * PerSecond); }
}

void TerraSound::PlayClick()
{
    if (UTerraSoundscape* S = GCurrent.Get()) { if (S->Mix()) { S->Mix()->Play(Click()); } }
}

bool UTerraSoundscape::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UTerraSoundscape::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraSoundscape, STATGROUP_Tickables); }

void UTerraSoundscape::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("TerraSoundTest="), Folder))
    {
        RunCheck(Folder);
        FPlatformMisc::RequestExit(false);
        return;
    }
    if (InWorld.GetNetMode() == NM_DedicatedServer) { return; }
    bLog = FParse::Param(FCommandLine::Get(), TEXT("TerraSoundLog"));
    if (FParse::Value(FCommandLine::Get(), TEXT("TerraSoundWalk="), ActFolder)) { bLog = true; ActStep = 0; ActTime = FPlatformTime::Seconds(); }
    World = InWorld.GetSubsystem<UTerraWorldSubsystem>();
    Shared = MakeShared<FMix, ESPMode::ThreadSafe>();
    Known.Reserve(32);
    Wave = NewObject<UTerraLiveWave>(this);
    // The wave shares the mixer, which therefore outlives this object for as long as the audio thread needs it.
    Wave->Setup(Rate, 2, [M = Shared](int16* Out, int32 Samples) { M->Render(Out, Samples / 2); });
    Player = NewObject<UAudioComponent>(InWorld.GetWorldSettings());
    Player->bAutoActivate = false;
    Player->bAllowSpatialization = false;
    Player->bIsUISound = true; // menus pause the world; Tick silences the world itself
    Player->SetSound(Wave);
    Player->RegisterComponentWithWorld(&InWorld);
    Player->Play();
    GCurrent = this;
}

void UTerraSoundscape::Deinitialize()
{
    Report();
    if (Player) { Player->Stop(); }
    if (GCurrent.Get() == this) { GCurrent.Reset(); }
    Player = nullptr;
    Shared.Reset();
    Super::Deinitialize();
}

float UTerraSoundscape::Reach(const FVector& At, float Far, float& Pan, float& Cut) const
{
    const FVector To = At - Ear;
    const float D = float(To.Size());
    const float Share = FMath::Clamp(1.f - D / Far, 0.f, 1.f);
    Pan = 0.75f * float(FVector::DotProduct(To, EarRight)) / FMath::Max(D, 150.f);
    Cut = FMath::Lerp(1200.f, 14000.f, Share * Share);
    if (bInside) { Cut = FMath::Min(Cut, 1700.f); }
    return Share * Share * 500.f / FMath::Max(500.f, 0.5f * (500.f + D)) * (bInside ? 0.6f : 1.f);
}

void UTerraSoundscape::Listen()
{
    const APlayerController* PC = GetWorld()->GetFirstPlayerController(); // the ears of this computer, not a game rule
    if (!PC) { return; }
    FVector Front;
    PC->GetAudioListenerPosition(Ear, Front, EarRight);
    const ATerraVehicleActor* Ride = Cast<ATerraVehicleActor>(PC->GetViewTarget());
    bInside = Ride && Ride->IsCabView() && Ride->VehicleType != ETerraVehicle::DirtBike;
}

void UTerraSoundscape::Tick(float Dt)
{
    Super::Tick(Dt);
    if (!Shared) { return; }
    const double Start = FPlatformTime::Seconds();
    const UTerraUiSettings& Prefs = UTerraUiSettings::Get();
    const bool bRuns = !GetWorld()->IsPaused() && World && World->IsRunning();
    Shared->SetBus(EBus::Soil, bRuns ? FMath::Square(Prefs.SoilVolume) : 0.f);
    Shared->SetBus(EBus::World, bRuns ? FMath::Square(Prefs.WorldVolume) : 0.f);
    Shared->SetBus(EBus::Menu, FMath::Square(Prefs.MenuVolume));
    if (bRuns && Dt > 1.e-4f)
    {
        double Since = Start;
        int32 Part = 0;
        const auto Lap = [&] { const double Now = FPlatformTime::Seconds(); Took[Part++] += 1000.0 * (Now - Since); Since = Now; };
        WadeDepth = WadeSpeed = 0.f;
        Listen(); Lap();
        Machines(Dt); Lap();
        Grains(Dt); Lap();
        Feet(Dt); Lap();
        Water(Dt); Lap();
        Weather(); Lap();
    }
    else if (World && GetWorld()->IsPaused())
    {
        for (const TWeakObjectPtr<ATerraVehicleActor>& V : World->Vehicles()) { if (V.IsValid()) { V->MuteSound(); } }
    }
    const double Ms = 1000.0 * (FPlatformTime::Seconds() - Start);
    Spent += Ms;
    Worst = FMath::Max(Worst, Ms);
    ++Frames;
    if (ActStep >= 0) { Act(); }
    else if (bLog && (LogWait += Dt) > 5.f) { LogWait = 0.f; Report(); }
}

void UTerraSoundscape::Machines(float Dt)
{
    FBest Cuts[2], Dump;
    for (int32 I = Known.Num() - 1; I >= 0; --I) { if (!Known[I].Actor.IsValid()) { Known.RemoveAtSwap(I, 1, EAllowShrinking::No); } }
    for (const TWeakObjectPtr<ATerraVehicleActor>& Weak : World->Vehicles())
    {
        const ATerraVehicleActor* V = Weak.Get();
        const terra::IVehicle* Core = V ? V->Core() : nullptr;
        if (!Core) { continue; }
        FMachine* M = Known.FindByPredicate([&Weak](const FMachine& K) { return K.Actor == Weak; });
        if (!M) { M = &Known.AddDefaulted_GetRef(); M->Actor = Weak; }
        if (FVector::DistSquared(V->GetActorLocation(), Ear) > FMath::Square(kSoilFar + 1000.0)) { M->bKnown = false; continue; }

        // Tool or bed in the world.
        const terra::Transform Model = Core->ModelTransform();
        terra::Vec3 Edge = Model.pos;
        const FTerraVehicleModel* Drawn = V->Drawn();
        for (const terra::PartPose& P : Core->Parts())
        {
            if (P.part != terra::EPart::Blade && P.part != terra::EPart::Bucket && P.part != terra::EPart::Bed) { continue; }
            const FVector3f E = Drawn ? Drawn->Edge : FVector3f::ZeroVector;
            Edge = terra::Compose(Model, P.local).ToWorld({ E.X, E.Y, E.Z });
        }
        const FVector At = TerraUnits::ToUE(Edge);
        const terra::VehicleTelemetry T = Core->Telemetry();
        const terra::SoilLoad& Load = Core->Load();
        const float Carried = Load.Total();
        if (FVector::DistSquared(At, M->Edge) > FMath::Square(300.0)) { M->bKnown = false; M->Flow = 0.f; } // put elsewhere, as by loading a game: its load did not fall out
        if (M->bKnown)
        {
            M->Speed += (FMath::Min(float(FVector::Dist(At, M->Edge)) * 0.01f / Dt, 6.f) - M->Speed) * Follow(Dt, 12.f);
            const float Lost = FMath::Min(FMath::Max(0.f, M->Carried - Carried) / Dt, 4.f);
            M->Flow += (Lost - M->Flow) * Follow(Dt, Lost > M->Flow ? 15.f : 6.f);
        }
        if (Carried > 0.02f) { M->Soil = Mostly(Load.volume); M->Moisture = Load.moisture; }
        M->Edge = At;
        M->Carried = Carried;
        M->bKnown = true;

        const bool bPushes = T.bladeForce > 400.f, bPours = M->Flow > 0.02f, bMoves = FMath::Abs(T.speed) > 0.15f;
        if (!bPushes && !bPours && !bMoves) { continue; } // parked: nothing to ask the ground
        const terra::TerrainSample Under = bPushes || bPours ? Look(World->Terrain(), Edge.x, Edge.y) : terra::TerrainSample();
        if (bPushes && Edge.z < Under.height + 1.f)
        {
            FBed B = Cutting(Under.soil, Under.moisture, T.bladeForce / 120000.f, M->Speed);
            B[FBed::Gain] *= Reach(At, kSoilFar, B[FBed::Pan], B[FBed::Cut]);
            FBest* Slot = B[FBed::Gain] > Cuts[0].Gain ? &Cuts[0] : (B[FBed::Gain] > Cuts[1].Gain ? &Cuts[1] : nullptr);
            if (Slot == &Cuts[0]) { Cuts[1] = Cuts[0]; }
            if (Slot) { Slot->Gain = B[FBed::Gain]; Slot->Bed = B; }
        }
        if (bPours)
        {
            FBed B = Pouring(M->Soil, M->Moisture, M->Flow, FMath::Sqrt(19.6f * FMath::Clamp(Edge.z - Under.height, 0.2f, 5.f)));
            B[FBed::Gain] *= Reach(At, kSoilFar, B[FBed::Pan], B[FBed::Cut]);
            if (B[FBed::Gain] > Dump.Gain) { Dump.Gain = B[FBed::Gain]; Dump.Bed = B; }
        }
        // Wheels or tracks through water.
        const terra::TerrainSample Low = bMoves ? Look(World->Terrain(), Model.pos.x, Model.pos.y) : terra::TerrainSample();
        if (Low.waterDepth > 0.05f && Model.pos.z < Low.height + 0.5f)
        {
            const float Speed = FMath::Abs(T.speed) * FMath::Clamp(1.f - float(FVector::Dist(V->GetActorLocation(), Ear)) / kWaterFar, 0.f, 1.f);
            if (Speed * Low.waterDepth > WadeSpeed * WadeDepth) { WadeSpeed = Speed; WadeDepth = Low.waterDepth; }
        }
    }
    Set(Cut0, Cuts[0].Bed);
    Set(Cut1, Cuts[1].Bed);
    Set(Dumping, Dump.Bed);
}

void UTerraSoundscape::Grains(float Dt)
{
    const UTerraGrains* G = GetWorld()->GetSubsystem<UTerraGrains>();
    float Volume[terra::kSoilCount] = {};
    float Sum = 0.f, Fall = 0.f, Wet = 0.f, Big = 0.f;
    FVector Middle = FVector::ZeroVector;
    const UTerraGrains::FLanding* Lump = nullptr;
    ThudWait -= Dt;
    const auto Count = [&](const FVector& At, float V, float Speed, float Moist, uint8 Soil)
    {
        const float D = float(FVector::Dist(At, Ear));
        if (D > kSoilFar || Soil >= terra::kSoilCount) { return 0.f; }
        const float W = V * FMath::Square(1.f - D / kSoilFar);
        Volume[Soil] += W; Sum += W; Fall += W * Speed; Wet += W * Moist; Middle += At * W;
        return W;
    };
    UTerraGrains::FLanding Own;
    if (G && G->IsActive())
    {
        const TArray<UTerraGrains::FLanding>& Landed = G->Landings();
        const int32 Every = 1 + Landed.Num() / 400; // a sample is enough when there are very many
        for (int32 I = 0; I < Landed.Num(); I += Every)
        {
            const UTerraGrains::FLanding& L = Landed[I];
            const float W = Count(FVector(L.Pos), L.Volume * float(Every), L.Fall, L.Moisture, L.Soil);
            if (L.Volume > 0.0012f && L.Fall > 1.2f && W * L.Fall > Big) { Big = W * L.Fall; Lump = &L; }
        }
    }
    else // without grains: the clods of the terrain that are about to land
    {
        const std::vector<terra::Clod>& Clods = World->Terrain().Clods();
        for (size_t I = 0; I < FMath::Min<size_t>(Clods.size(), 96); ++I)
        {
            const terra::Clod& C = Clods[I];
            if (C.vel.z > -1.f || C.radius <= 0.f || C.pos.z - World->Terrain().HeightAt(C.pos.x, C.pos.y) > C.radius - C.vel.z * Dt) { continue; }
            const float V = 4.2f * C.radius * C.radius * C.radius;
            const float W = Count(TerraUnits::ToUE(C.pos), V, -C.vel.z, C.moisture, uint8(C.soil));
            if (V > 0.0012f && W * -C.vel.z > Big) { Big = -W * C.vel.z; Own = { FVector3f(TerraUnits::ToUE(C.pos)), -C.vel.z, V, C.moisture, uint8(C.soil) }; Lump = &Own; }
        }
    }
    const float Falling = FMath::Min(Sum / Dt, 6.f);
    GrainFlow += (Falling - GrainFlow) * Follow(Dt, Falling > GrainFlow ? 18.f : 7.f);
    if (Sum > 0.f)
    {
        const float K = Follow(Dt, 10.f);
        GrainAt = GrainFlow < 0.01f ? Middle / Sum : FMath::Lerp(GrainAt, Middle / Sum, double(K));
        GrainFall += (Fall / Sum - GrainFall) * K;
        GrainWet += (Wet / Sum - GrainWet) * K;
        GrainSoil = Mostly(Volume);
    }
    FBed B;
    if (GrainFlow > 0.002f)
    {
        B = Pouring(GrainSoil, GrainWet, GrainFlow, GrainFall);
        B[FBed::Gain] *= Reach(GrainAt, kSoilFar, B[FBed::Pan], B[FBed::Cut]);
    }
    Set(Landing, B);
    if (Lump && ThudWait <= 0.f)
    {
        FHit H = Thud(static_cast<terra::ESoil>(Lump->Soil), Lump->Moisture, Lump->Volume * 1000.f, Lump->Fall);
        H.Gain *= Reach(FVector(Lump->Pos), kSoilFar, H.Pan, H.Cut) * FMath::FRandRange(0.8f, 1.1f);
        H.BodyHz *= FMath::FRandRange(0.88f, 1.14f);
        if (H.Gain > 0.01f && Shared->Play(H)) { ++Thuds; }
        ThudWait = FMath::FRandRange(0.05f, 0.14f);
    }
}

void UTerraSoundscape::Step(const FVector& At, float Speed, float Loud)
{
    const terra::Vec3 K = TerraUnits::ToCore(At);
    const terra::TerrainSample S = Look(World->Terrain(), K.x, K.y);
    const bool bOnTop = K.z > S.height + FMath::Max(0.f, S.waterDepth) + 0.45f // on a machine, not on a heap of loose soil
        && Known.ContainsByPredicate([&At](const FMachine& M) { return M.Actor.IsValid() && FVector::DistSquared(M.Actor->GetActorLocation(), At) < FMath::Square(600.0); });
    FHit H = bOnTop ? StepOn(EGround::Rock, 0.f, Speed) : StepOn(GroundOf(S), S.moisture, Speed);
    H.Gain *= Loud * FMath::FRandRange(0.78f, 1.05f) * Reach(At, kStepFar, H.Pan, H.Cut);
    H.BodyHz *= FMath::FRandRange(0.90f, 1.12f);
    H.ThumpHz *= FMath::FRandRange(0.93f, 1.08f);
    H.Decay *= FMath::FRandRange(0.88f, 1.15f);
    if (Shared->Play(H)) { ++Steps; }
    H.Delay = FMath::FRandRange(0.055f, 0.075f) * FMath::GetMappedRangeValueClamped(FVector2f(1.f, 5.f), FVector2f(1.3f, 0.5f), Speed); // the toe follows the heel
    H.Gain *= 0.5f;
    H.Thump *= 0.4f;
    H.BodyHz *= 1.2f;
    Shared->Play(H);
}

void UTerraSoundscape::Feet(float Dt)
{
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    ATerraCharacter* Who = PC ? Cast<ATerraCharacter>(PC->GetPawn()) : nullptr;
    if (!Who) { Walker.Reset(); return; }
    const FVector At = Who->GetActorLocation();
    if (Walker.Get() != Who || FVector::Dist(At, WalkerAt) > 300.0) // new, or put elsewhere
    {
        Walker = Who;
        Body.Reset();
        TInlineComponentArray<UPoseableMeshComponent*> Found(Who);
        for (UPoseableMeshComponent* P : Found) { if (P->GetBoneIndex(TEXT("foot_l")) != INDEX_NONE && P->GetBoneIndex(TEXT("foot_r")) != INDEX_NONE) { Body = P; break; } }
        WalkerAt = At;
        for (int32 I = 0; I < 2; ++I) { bDown[I] = true; FootWait[I] = 0.3f; FootAt[I] = Body.IsValid() ? Body->GetBoneLocation(I == 0 ? TEXT("foot_l") : TEXT("foot_r")) : At; }
        FallSpeed = 0.f;
        return;
    }
    const FVector Move = At - WalkerAt;
    WalkerAt = At;
    const float Pace = float(Move.Size2D()) * 0.01f / Dt, Rise = float(Move.Z) * 0.01f / Dt;
    const FVector Sole = At - FVector(0.0, 0.0, 88.0);

    if (FallSpeed < -2.2f && Rise > 0.4f * FallSpeed) // landed
    {
        Step(Sole, Pace, FMath::Clamp(0.9f - 0.22f * FallSpeed, 1.2f, 2.2f));
        FootWait[0] = FootWait[1] = 0.2f;
    }
    FallSpeed = Rise;
    const bool bWalks = Pace > 0.35f && Rise > -2.2f;
    if (UPoseableMeshComponent* P = Body.Get())
    {
        for (int32 I = 0; I < 2; ++I)
        {
            const FVector F = P->GetBoneLocation(I == 0 ? TEXT("foot_l") : TEXT("foot_r"));
            const float Speed = float((F - FootAt[I]).Size2D()) * 0.01f / Dt;
            FootAt[I] = F;
            FootWait[I] -= Dt;
            if (!bWalks) { bDown[I] = true; continue; }
            if (bDown[I]) { if (Speed > 1.1f * Pace) { bDown[I] = false; } }
            else if (Speed < 0.55f * Pace && FootWait[I] <= 0.f) // the foot stops while the body goes on: it carries weight now
            {
                bDown[I] = true;
                FootWait[I] = 0.18f;
                Step(FVector(F.X, F.Y, FMath::Min(F.Z, Sole.Z + 20.0)), Pace, 1.f);
            }
        }
    }
    else if (bWalks && (Walked += Pace * Dt) > (Pace > 3.f ? 1.25f : 0.76f)) // no skeleton: by the length of a stride
    {
        Walked = 0.f;
        Step(Sole, Pace, 1.f);
    }
    const terra::Vec3 K = TerraUnits::ToCore(Sole);
    const terra::TerrainSample S = Look(World->Terrain(), K.x, K.y);
    if (S.waterDepth > 0.12f && K.z < S.height + S.waterDepth && Pace * S.waterDepth > WadeSpeed * WadeDepth) { WadeSpeed = Pace; WadeDepth = S.waterDepth; }
}

void UTerraSoundscape::Water(float Dt)
{
    FBed W;
    if (WadeDepth > 0.05f && WadeSpeed > 0.15f)
    {
        W = Wade(WadeDepth, WadeSpeed);
        if (bInside) { W[FBed::Gain] *= 0.6f; W[FBed::Cut] = 1700.f; }
    }
    Set(Wading, W);

    // Flowing water within 24 m, looked at four times a second.
    if ((WaterWait -= Dt) <= 0.f)
    {
        WaterWait = 0.25f;
        constexpr int32 Side = 25;
        const terra::ITerrain& T = World->Terrain();
        const terra::Vec3 K = TerraUnits::ToCore(Ear), O = T.Origin();
        const int32 Stride = FMath::Max(1, FMath::RoundToInt(2.f / T.CellSize()));
        const int32 X0 = FMath::RoundToInt((K.x - O.x) / T.CellSize()) - Side / 2 * Stride, Y0 = FMath::RoundToInt((K.y - O.y) / T.CellSize()) - Side / 2 * Stride;
        Patch.SetNumUninitialized(Side * Side);
        terra::ReadTerrainPatch(T, X0, Y0, Side, Side, Stride, Patch.GetData());
        float Power = 0.f, Fast = 0.f;
        FVector Middle = FVector::ZeroVector;
        for (int32 I = 0; I < Side * Side; ++I)
        {
            const terra::TerrainVertex& V = Patch[I];
            const float Speed2 = V.flowX * V.flowX + V.flowY * V.flowY;
            if (V.water < 0.04f || Speed2 < 0.04f) { continue; } // puddles and slow seepage are silent
            const FVector At(100.0 * (O.x + float(X0 + I % Side * Stride) * T.CellSize()), 100.0 * (O.y + float(Y0 + I / Side * Stride) * T.CellSize()), 100.0 * (V.height + V.water));
            const float Near = FMath::Square(FMath::Clamp(1.f - float(FVector::Dist(At, Ear)) / kWaterFar, 0.f, 1.f));
            const float E = FMath::Min(V.water, 0.4f) * FMath::Min(Speed2, 9.f) * Near;
            Power += E;
            Fast += E * FMath::Sqrt(Speed2);
            Middle += At * double(E);
        }
        WaterFlow = FMath::Min(FMath::Sqrt(Power), 1.f);
        if (Power > 1.e-5f) { WaterSpeed = Fast / Power; WaterAt = Middle / double(Power); }
    }
    FBed S;
    if (WaterFlow > 0.03f)
    {
        S = Running(WaterFlow, WaterSpeed);
        const FVector To = WaterAt - Ear;
        S[FBed::Pan] = 0.6f * float(FVector::DotProduct(To, EarRight) / FMath::Max(To.Size(), 600.0));
        if (bInside) { S[FBed::Gain] *= 0.5f; S[FBed::Cut] = 1500.f; }
    }
    if (const ATerraPlaceable* Washer = World->GetWorld()->GetSubsystem<UTerraGameSubsystem>()->RunningWasher()) // jets on steel
    {
        const FVector To = Washer->GetActorLocation() - Ear;
        const float Near = FMath::Square(FMath::Clamp(1.f - float(To.Size()) / 5000.f, 0.f, 1.f));
        if (Near > WaterFlow)
        {
            S = Running(0.9f * Near, 3.f);
            S[FBed::Pan] = 0.6f * float(FVector::DotProduct(To, EarRight) / FMath::Max(To.Size(), 600.0));
            if (bInside) { S[FBed::Gain] *= 0.6f; S[FBed::Cut] = 2500.f; }
        }
    }
    Set(Stream, S);
}

void UTerraSoundscape::Weather()
{
    if (Highest <= 1.f) // once: how high the map goes
    {
        const terra::ITerrain& T = World->Terrain();
        const terra::Vec3 O = T.Origin();
        const float Wide = float(T.CellsX() - 1) * T.CellSize(), Long = float(T.CellsY() - 1) * T.CellSize();
        Lowest = 1.e6f; Highest = -1.e6f;
        for (int32 I = 0; I < 144; ++I)
        {
            const float H = T.HeightAt(O.x + Wide * (float(I % 12) + 0.5f) / 12.f, O.y + Long * (float(I / 12) + 0.5f) / 12.f);
            Lowest = FMath::Min(Lowest, H);
            Highest = FMath::Max(Highest, H);
        }
        Highest = FMath::Max(Highest, Lowest + 10.f) + 2.f;
    }
    const UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    const float RainNow = Game ? Game->RainRate() : 0.f;
    const float High = FMath::Clamp((float(Ear.Z) * 0.01f - Lowest) / (Highest - Lowest), 0.f, 1.f);
    Set(Wind, Blowing(0.10f + 0.65f * High + 0.25f * FMath::Clamp(RainNow / 20.f, 0.f, 1.f), bInside));
    FBed R;
    if (RainNow > 0.2f) { R = Raining(RainNow, bInside); }
    Set(TerraSound::Rain, R);
}

void UTerraSoundscape::Report()
{
    if (!bLog || Frames == 0) { return; }
    UE_LOG(LogTerra, Display, TEXT("TERRA_SOUND game thread mean %.3f ms, worst %.3f ms in %d frames | blocks rendered %u, highest sample %.3f | steps %d, thuds %d | loudest: cut %.2f %.2f, landing %.2f, dumping %.2f, stream %.2f, wading %.2f, wind %.2f, rain %.2f"),
        Spent / Frames, Worst, Frames, Shared ? Shared->Blocks() : 0u, Shared ? Shared->Level() : 0.f, Steps, Thuds,
        Heard[Cut0], Heard[Cut1], Heard[Landing], Heard[Dumping], Heard[Stream], Heard[Wading], Heard[Wind], Heard[TerraSound::Rain]);
    UE_LOG(LogTerra, Display, TEXT("TERRA_SOUND by part, ms a frame: listener %.4f, machines %.4f, grains %.4f, feet %.4f, water %.4f, weather %.4f"), Took[0] / Frames, Took[1] / Frames, Took[2] / Frames, Took[3] / Frames, Took[4] / Frames, Took[5] / Frames);
    Spent = Worst = 0.0;
    for (double& X : Took) { X = 0.0; }
    Frames = Steps = Thuds = 0;
    for (float& H : Heard) { H = 0.f; }
}