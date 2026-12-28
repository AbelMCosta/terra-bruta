#include "Terrain/TerraGrainScene.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DynamicRHI.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/TerraGameSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RenderTimer.h"
#include "TerraWorldSubsystem.h"
#include "Terrain/TerraGrains.h"
#include "Terrain/TerraTerrainActor.h"
#include "Terrain/ToolSurfaces.h"
#include "UnrealClient.h"

namespace
{
using terra::Vec3;
constexpr float kPush = 7.5f, kSpeed = 1.2f, kDepth = 0.2f;      // m, m/s, m
constexpr float kEnd[] = {7.5f, 10.f, 15.f, 19.f, 26.f};         // s: push, back off, scoop, pour, rest
const TCHAR* const kName[] = {TEXT("push"), TEXT("back off"), TEXT("scoop"), TEXT("pour"), TEXT("rest")};
const Vec3 kBladeHalf(0.05f, 1.75f, 0.6f);
struct FPart { Vec3 Half, At, Inner; };
const FPart kBucket[] = {{Vec3(0.6f, 0.9f, 0.03f), Vec3(-0.6f, 0, 0), Vec3(0, 0, 1)}, {Vec3(0.03f, 0.9f, 0.45f), Vec3(-1.2f, 0, 0.45f), Vec3(1, 0, 0)},
                         {Vec3(0.6f, 0.03f, 0.45f), Vec3(-0.6f, 0.9f, 0.45f), Vec3(0, -1, 0)}, {Vec3(0.6f, 0.03f, 0.45f), Vec3(-0.6f, -0.9f, 0.45f), Vec3(0, 1, 0)}};
float Ease(float From, float To, float T) { const float S = FMath::Clamp((T - From) / (To - From), 0.f, 1.f); return S * S * (3.f - 2.f * S); }
}

bool UTerraGrainScene::ShouldCreateSubsystem(UObject* Outer) const { FString S; return Super::ShouldCreateSubsystem(Outer) && FParse::Value(FCommandLine::Get(), TEXT("TerraGrainShots="), S); }
TStatId UTerraGrainScene::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraGrainScene, STATGROUP_Tickables); }

float UTerraGrainScene::Line(float X) const
{
    const float I = FMath::Clamp(X / 0.5f + 8.f, 0.f, float(Ground.Num() - 2));
    return FMath::Lerp(Ground[int32(I)], Ground[int32(I) + 1], I - int32(I));
}

void UTerraGrainScene::Prepare()
{
    FParse::Value(FCommandLine::Get(), TEXT("TerraGrainShots="), Folder);
    bTimes = FParse::Param(FCommandLine::Get(), TEXT("TerraGrainTimes"));
    bSoils = FParse::Param(FCommandLine::Get(), TEXT("TerraGrainSoils"));
    UTerraGameSubsystem* G = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    G->SetTimeOfDay(9.5f);
    G->SetWeather(0.f);
    const UTerraWorldSubsystem* Terra = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    for (const terra::MapPoi& P : Terra->Pois()) { if (P.type == terra::MapPoi::Depot) { Base = P.pos + Vec3(40.f, 40.f, 0.f); break; } }
    const terra::ITerrain& T = Terra->Terrain();
    for (int32 I = 0; I < 50; ++I)
    {
        float H = 0.f;
        for (int32 K = -2; K <= 2; ++K) { H += T.HeightAt(Base.x + (I - 8) * 0.5f, Base.y + K * 0.7f) / 5.f; }
        Ground.Add(H);
    }
    if (!bTimes) { FApp::SetFixedDeltaTime(1.0 / 60.0); FApp::SetUseFixedTimeStep(true); }
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* Steel = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Terra/Vehicles/M_VehSteel.M_VehSteel"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    AActor* Holder = GetWorld()->SpawnActor<AActor>();
    for (int32 I = 0; I < 5; ++I)
    {
        UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
        M->SetMobility(EComponentMobility::Movable);
        M->SetStaticMesh(Cube);
        if (Steel) { M->SetMaterial(0, Steel); }
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        const Vec3 H = I == 0 ? kBladeHalf : kBucket[I - 1].Half;
        M->SetWorldScale3D(FVector(H.x, H.y, H.z) * 2.0);
        M->RegisterComponent();
        Parts.Add(M);
    }
    Camera = GetWorld()->SpawnActor<ACameraActor>();
    Camera->GetCameraComponent()->SetFieldOfView(70.f);
    Camera->GetCameraComponent()->bConstrainAspectRatio = false;
    GetWorld()->GetFirstPlayerController()->SetViewTarget(Camera);
}

UTerraGrainScene::FRig UTerraGrainScene::Pose(float At) const
{
    FRig R;
    // Blade: sinks in over the first metre, pushes, backs off, rises out of sight.
    const float X = FMath::Min(At * kSpeed, kPush) - 1.6f * Ease(kPush / kSpeed + 0.4f, 8.2f, At);
    const float Deep = kDepth * FMath::Min(At * kSpeed, 1.f);
    R.Blade.pos = Vec3(Base.x + X, Base.y, Line(X) - Deep + 0.6f + 7.f * Ease(8.2f, 9.4f, At));
    // Bucket: drives into the heap, curls, lifts, swings aside and tips.
    const float Bx = 4.6f + 3.4f * Ease(9.8f, 12.4f, At), Curl = -0.55f * Ease(12.2f, 13.4f, At) + 1.75f * Ease(15.6f, 17.4f, At);
    const float Up = 6.f * (1.f - Ease(8.8f, 9.8f, At)) + 1.9f * Ease(12.6f, 14.4f, At) + 6.f * Ease(19.5f, 21.f, At);
    R.Bucket.pos = Vec3(Base.x + Bx, Base.y + 5.f * Ease(13.6f, 15.4f, At), Line(FMath::Min(Bx, kPush)) - kDepth + 0.05f + Up);
    R.Bucket.rot = terra::Quat::FromAxisAngle(Vec3(0, 1, 0), Curl);
    return R;
}

void UTerraGrainScene::Work(const FRig& A, const FRig& B)
{
    UTerraGrains* Grains = GetWorld()->GetSubsystem<UTerraGrains>();
    if (Grains && Grains->IsActive())
    {
        std::vector<terra::GrainTool> Tools;
        const auto Add = [&](const Vec3& Half, const Vec3& At, const Vec3& Inner, const terra::Transform& From, const terra::Transform& To)
        {
            terra::GrainTool K;
            K.half = Half; K.inner = Inner; K.cuts = true;
            K.prev.pos = From.ToWorld(At); K.prev.rot = From.rot; K.curr.pos = To.ToWorld(At); K.curr.rot = To.rot;
            Tools.push_back(K);
        };
        Add(kBladeHalf, Vec3(), Vec3(1, 0, 0), A.Blade, B.Blade);
        for (const FPart& P : kBucket) { Add(P.Half, P.At, P.Inner, A.Bucket, B.Bucket); }
        Grains->SetTools(Tools);
        return;
    }
    // Today's way: edges cut the height field, the load is a number, it pours as deposits.
    terra::ITerrain& T = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain();
    constexpr int32 kSub = 4;
    for (int32 S = 0; S < kSub; ++S)
    {
        const auto Mix = [&](const terra::Transform& From, const terra::Transform& To, const Vec3& P, int32 K) { const float U = float(K) / kSub; return From.ToWorld(P) * (1.f - U) + To.ToWorld(P) * U; };
        terra::EdgeStroke E;
        E.prevA = Mix(A.Blade, B.Blade, Vec3(0, -1.75f, -0.6f), S); E.prevB = Mix(A.Blade, B.Blade, Vec3(0, 1.75f, -0.6f), S);
        E.currA = Mix(A.Blade, B.Blade, Vec3(0, -1.75f, -0.6f), S + 1); E.currB = Mix(A.Blade, B.Blade, Vec3(0, 1.75f, -0.6f), S + 1);
        E.facing = Vec3(1, 0, 0);
        E.faceHeight = 1.2f;
        if (E.currA.x > E.prevA.x) { T.CutEdge(E); }
        terra::EdgeStroke K;
        K.prevA = Mix(A.Bucket, B.Bucket, Vec3(0, -0.9f, 0), S); K.prevB = Mix(A.Bucket, B.Bucket, Vec3(0, 0.9f, 0), S);
        K.currA = Mix(A.Bucket, B.Bucket, Vec3(0, -0.9f, 0), S + 1); K.currB = Mix(A.Bucket, B.Bucket, Vec3(0, 0.9f, 0), S + 1);
        K.facing = B.Bucket.rot.Rotate(Vec3(1, 0, 0));
        K.faceHeight = 0.9f;
        K.capacity = FMath::Max(0.f, 1.9f - Load.Total());
        if (Time < kEnd[2] && Time > 9.f && K.capacity > 0.f)
        {
            const terra::EdgeResult R = T.CutEdge(K);
            for (int32 Q = 0; Q < terra::kSoilCount; ++Q) { Load.volume[Q] += R.picked.volume[Q]; }
            if (R.picked.Total() > 0.f) { Load.moisture = R.picked.moisture; }
        }
    }
    if (Time > 16.2f && Load.Total() > 0.f)
    {
        terra::SoilLoad Part = Load;
        const float Share = FMath::Min(1.f, 0.03f / FMath::Max(Load.Total(), 1e-4f));
        for (int32 Q = 0; Q < terra::kSoilCount; ++Q) { Part.volume[Q] *= Share; Load.volume[Q] -= Part.volume[Q]; }
        T.Deposit(B.Bucket.pos, 0.5f, Part);
    }
}

void UTerraGrainScene::Look(float At, const FRig& R)
{
    const auto Ue = [](const Vec3& V) { return TerraUnits::ToUE(V); };
    FVector Eye, Target;
    const Vec3 Heap(Base.x + kPush, Base.y, Line(kPush));
    if (At < kEnd[1]) { const float X = Base.x + FMath::Min(At * kSpeed, kPush); const Vec3 B(X, Base.y, Line(X - Base.x)); Eye = Ue(B + Vec3(3.6f, -3.6f, 1.9f)); Target = Ue(B + Vec3(0.7f, 0.1f, 0.2f)); }
    else if (At < 14.f) { Eye = Ue(Heap + Vec3(1.2f, -4.6f, 1.9f)); Target = Ue(Heap + Vec3(0.2f, 0.f, 0.5f)); }
    else { const Vec3 P(Heap.x + 1.f, Heap.y + 5.f, Heap.z); Eye = Ue(P + Vec3(4.2f, -2.6f, 1.7f)); Target = Ue(P + Vec3(-0.3f, 0.f, 0.7f)); }
    Camera->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation());
}

void UTerraGrainScene::Report(const TCHAR* Name)
{
    const auto Mean = [](TArray<float>& V) { double S = 0.0; for (const float X : V) { S += X; } return V.Num() ? S / V.Num() : 0.0; };
    const auto High = [](TArray<float>& V) { if (!V.Num()) { return 0.f; } V.Sort(); return V[V.Num() * 95 / 100]; };
    UE_LOG(LogTerra, Display, TEXT("TERRA_SHOT %-9s frame %.1f mean %.1f p95 | game %.1f render %.1f GPU %.1f (p95 %.1f) | grains up to %d, drawn %d: solve %.2f (p95 %.2f) wait %.2f exchange %.2f draw %.2f, prepared in the background %.2f ms"),
        Name, Mean(Total), High(Total), Mean(Game), Mean(Render), Mean(Gpu), High(Gpu), MostGrains, MostDrawn, Mean(Solve), High(Solve), Mean(Wait), Mean(Begin), Mean(Drawing), Mean(Preparing));
    for (TActorIterator<ATerraTerrainActor> It(GetWorld()); It; ++It)
    {
        const ATerraTerrainActor::FCost& C = It->Cost;
        const double F = 1000.0 / FMath::Max(Total.Num(), 1);
        UE_LOG(LogTerra, Display, TEXT("TERRA_SHOT %-9s terrain ms per frame: soil %.2f (worst %.1f, %d builds) grass %.2f (worst %.1f, %d builds) debris %.2f dust and prints %.2f"),
            Name, C.Soil * F, C.WorstSoil * 1000.0, C.SoilBuilds, C.Grass * F, C.WorstGrass * 1000.0, C.GrassBuilds, C.Debris * F, C.Fx * F);
        It->Cost = ATerraTerrainActor::FCost();
    }
    for (TArray<float>* V : {&Total, &Game, &Render, &Gpu, &Solve, &Wait, &Begin, &Drawing, &Preparing}) { V->Reset(); }
    MostGrains = MostDrawn = 0;
}

void UTerraGrainScene::TickSoils(float Dt)
{
    struct FSample { const TCHAR* Name; terra::ESoil Soil; float Moisture; };
    static const FSample Samples[] = {{TEXT("sand_dry"), terra::ESoil::Sand, 0.02f}, {TEXT("topsoil_dry"), terra::ESoil::Topsoil, 0.08f}, {TEXT("topsoil_wet"), terra::ESoil::Topsoil, 0.65f},
                                      {TEXT("clay_moist"), terra::ESoil::Clay, 0.3f}, {TEXT("clay_wet"), terra::ESoil::Clay, 0.7f}, {TEXT("gravel"), terra::ESoil::Gravel, 0.1f}};
    constexpr float kPour = 2.f, kEach = 6.f, kShots[] = {1.2f, 5.5f};
    const float Was = Time;
    Time += Dt;
    const int32 N = int32(Time / kEach);
    if (N >= UE_ARRAY_COUNT(Samples)) { UE_LOG(LogTerra, Display, TEXT("TERRA_SHOT done")); FPlatformMisc::RequestExitWithStatus(false, 0); Phase = UE_ARRAY_COUNT(kEnd); return; }
    const float At = Time - N * kEach, Before = Was - N * kEach;
    terra::ITerrain& T = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain();
    Vec3 P(Base.x + 5.f * (N % 3), Base.y + 6.f * (N / 3), 0.f);
    P.z = T.HeightAt(P.x + 1.6f, P.y); // beside the heap
    const Vec3 Eye = P + Vec3(-1.2f, -2.9f, 1.5f);
    Camera->SetActorLocationAndRotation(TerraUnits::ToUE(Eye), (TerraUnits::ToUE(P + Vec3(0.f, 0.f, 0.5f)) - TerraUnits::ToUE(Eye)).Rotation());
    if (At < kPour)
    {
        terra::SoilLoad L;
        L.volume[int32(Samples[N].Soil)] = 1.2f * Dt / kPour;
        L.moisture = Samples[N].Moisture;
        terra::PourSoil(T, P + Vec3(0.f, 0.f, 2.f), 0.3f, Vec3(0.f, 0.f, -1.f), L);
    }
    for (const float K : kShots)
    {
        if (Before < K && At >= K) { FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, FString::Printf(TEXT("g%d_%s_%.1f.png"), N, Samples[N].Name, K)), false, false); }
    }
}

void UTerraGrainScene::Tick(float Dt)
{
    Super::Tick(Dt);
    const UTerraWorldSubsystem* Terra = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!Terra || !Terra->IsRunning() || !PC || !PC->GetPawn()) { return; }
    if (GetWorld()->IsPaused()) { UGameplayStatics::SetGamePaused(this, false); return; }
    Settle += Dt;
    if (!Camera) { if (Settle > 5.f) { Prepare(); Look(0.f, Pose(0.f)); Settle = 0.f; } return; }
    if (Settle < 5.f || Phase >= UE_ARRAY_COUNT(kEnd)) { return; } // streaming and exposure at the new place
    if (Time < 0.f) { Time = 0.f; return; }

    const float Step = FMath::Min(Dt, 0.1f);
    if (bSoils) { TickSoils(Step); return; }
    const FRig A = Pose(Time);
    Time += Step;
    const FRig B = Pose(Time);
    Work(A, B);
    for (int32 I = 0; I < Parts.Num(); ++I)
    {
        const terra::Transform& W = I == 0 ? B.Blade : B.Bucket;
        Parts[I]->SetWorldLocationAndRotation(TerraUnits::ToUE(I == 0 ? W.pos : W.ToWorld(kBucket[I - 1].At)), TerraUnits::ToUE(W.rot));
    }
    Look(Time, B);

    Total.Add(Dt * 1000.f);
    Game.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
    Render.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
    Gpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
    const UTerraGrains* G = GetWorld()->GetSubsystem<UTerraGrains>();
    if (G && G->IsActive())
    {
        const terra::GrainStats& S = G->Core()->Stats();
        Solve.Add(S.solveMs); Wait.Add(S.waitMs); Begin.Add(S.gameMs); Drawing.Add(G->DrawMs()); Preparing.Add(G->PrepareMs());
        MostGrains = FMath::Max(MostGrains, S.active);
        MostDrawn = FMath::Max(MostDrawn, G->Drawn());
    }
    if (!bTimes && Time >= NextShot)
    {
        // -TerraGrainEvery=<s> -TerraGrainFrom=<s>: dense series, to see single steps.
        float Every = 0.3f, From = 0.f;
        FParse::Value(FCommandLine::Get(), TEXT("TerraGrainEvery="), Every);
        FParse::Value(FCommandLine::Get(), TEXT("TerraGrainFrom="), From);
        NextShot = FMath::Max(NextShot + Every, From);
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, FString::Printf(TEXT("g%03d_%05.2f.png"), Shot++, Time)), false, false);
    }
    // -TerraProfile: where the game thread spends its time, while the heap settles.
    if (Time > 9.f && Time - Step <= 9.f && FParse::Param(FCommandLine::Get(), TEXT("TerraProfile"))) { PC->ConsoleCommand(TEXT("stat dumpframe -ms=0.15")); }
    if (Time < kEnd[Phase]) { return; }
    Report(kName[Phase]);
    if (++Phase < UE_ARRAY_COUNT(kEnd)) { return; }
    UE_LOG(LogTerra, Display, TEXT("TERRA_SHOT done"));
    FPlatformMisc::RequestExitWithStatus(false, 0);
}