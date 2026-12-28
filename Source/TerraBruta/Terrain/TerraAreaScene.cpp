#include "Terrain/TerraAreaScene.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "DynamicRHI.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/TerraGameSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Physics/TerraPropsActor.h"
#include "TerraWorldSubsystem.h"
#include "UnrealClient.h"

namespace
{
using terra::Vec3;
constexpr float kLook = 4.f, kDigFrom = 5.f, kDigTo = 13.f, kEnd = 18.f; // s in each area
constexpr float kLong = 5.f, kDeep = 0.9f, kHalf = 0.8f;                  // m, the trench
constexpr int32 kPasses = 5;
}

bool UTerraAreaScene::ShouldCreateSubsystem(UObject* Outer) const { FString S; return Super::ShouldCreateSubsystem(Outer) && FParse::Value(FCommandLine::Get(), TEXT("TerraAreaShots="), S); }
TStatId UTerraAreaScene::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraAreaScene, STATGROUP_Tickables); }

void UTerraAreaScene::Aim(const Vec3& Eye, const Vec3& At)
{
    const FVector From = TerraUnits::ToUE(Eye);
    Camera->SetActorLocationAndRotation(From, (TerraUnits::ToUE(At) - From).Rotation());
}

void UTerraAreaScene::Shoot(const TCHAR* What) const
{
    static const TCHAR* const Names[] = {TEXT("wet"), TEXT("dry"), TEXT("sand"), TEXT("gravel"), TEXT("stony")};
    FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, FString::Printf(TEXT("g%d_%s_%s.png"), Index, Names[Areas[Index].type - terra::MapPoi::WetGround], What)), false, false);
}

void UTerraAreaScene::Prepare()
{
    FParse::Value(FCommandLine::Get(), TEXT("TerraAreaShots="), Folder);
    int32 Only = INDEX_NONE;
    FParse::Value(FCommandLine::Get(), TEXT("TerraAreaOnly="), Only);
    UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    Game->SetTimeOfDay(9.5f);
    Game->SetWeather(0.f);
    int32 N = 0;
    for (const terra::MapPoi& P : GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Pois())
    {
        if (P.type >= terra::MapPoi::WetGround && (N++ == Only || Only == INDEX_NONE)) { Areas.Add(P); }
    }
    FApp::SetFixedDeltaTime(1.0 / 60.0);
    FApp::SetUseFixedTimeStep(true);
    Camera = GetWorld()->SpawnActor<ACameraActor>();
    Camera->GetCameraComponent()->SetFieldOfView(75.f);
    Camera->GetCameraComponent()->bConstrainAspectRatio = false;
    GetWorld()->GetFirstPlayerController()->SetViewTarget(Camera);
}

void UTerraAreaScene::Dig(float From, float To)
{
    // Level passes, each deeper. What the bucket takes falls beside the trench.
    terra::ITerrain& T = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain();
    const float Each = (kDigTo - kDigFrom) / kPasses;
    constexpr int32 kSub = 4;
    terra::SoilLoad Got;
    for (int32 S = 0; S < kSub; ++S)
    {
        // In and out on a curve, each pass a little shorter, as an arm digs.
        const auto Lip = [&](float At)
        {
            const float P = At / Each; const int32 N = int32(P); const float Q = P - N;
            const float Bite = FMath::Sqrt(FMath::Clamp(FMath::Min(Q, 1.f - Q) / 0.14f, 0.f, 1.f));
            return Vec3(Start.x + FMath::Lerp(0.10f * N, kLong - 0.16f * N, Q), Start.y, Start.z - kDeep * (N + Bite) / kPasses);
        };
        const Vec3 A = Lip(FMath::Lerp(From, To, float(S) / kSub)), B = Lip(FMath::Lerp(From, To, float(S + 1) / kSub));
        if (B.x <= A.x) { continue; } // back to the start of the next pass
        const Vec3 Side(0.f, kHalf, 0.f);
        terra::EdgeStroke E;
        E.prevA = A - Side; E.prevB = A + Side; E.currA = B - Side; E.currB = B + Side;
        E.facing = Vec3(1.f, 0.f, 0.f);
        E.faceHeight = 1.f;
        E.capacity = 1.f;
        const terra::EdgeResult R = T.CutEdge(E);
        for (int32 K = 0; K < terra::kSoilCount; ++K) { Got.volume[K] += R.picked.volume[K]; }
        if (R.picked.Total() > 0.f) { Got.moisture = R.picked.moisture; }
    }
    const Vec3 Heap(Start.x + 0.5f * kLong, Start.y + 3.3f, 0.f);
    if (Got.Total() > 0.f) { T.Deposit(Heap + Vec3(0.f, 0.f, T.HeightAt(Heap.x, Heap.y) + 1.6f), 0.5f, Got); }
}

void UTerraAreaScene::Tick(float Dt)
{
    Super::Tick(Dt);
    const UTerraWorldSubsystem* Terra = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (bDone || !Terra || !Terra->IsRunning() || !PC || !PC->GetPawn()) { return; }
    if (GetWorld()->IsPaused()) { UGameplayStatics::SetGamePaused(this, false); return; }
    Settle += Dt;
    if (!Camera) { if (Settle > 5.f) { Prepare(); } return; }
    if (!Areas.IsValidIndex(Index)) { return; }

    const terra::ITerrain& T = Terra->Terrain();
    const terra::MapPoi& P = Areas[Index];
    const float Was = Time;
    Time += FMath::Min(Dt, 0.1f);
    const auto Passed = [&](float At) { return Was < At && Time >= At; };
    if (Was < kLook)
    {
        // From the edge, across the whole area, out of a cab.
        const float Ex = P.pos.x - 0.75f * P.radius, Ey = P.pos.y + 0.95f * P.radius;
        Aim(Vec3(Ex, Ey, T.HeightAt(Ex, Ey) + 3.2f), Vec3(P.pos.x, P.pos.y, P.pos.z));
        if (Passed(kLook - 0.1f)) { Shoot(TEXT("area")); }
        if (Passed(kLook))
        {
            // The most even dry place near the middle, clear of boulders; in wet clay one that runs into a puddle.
            const ATerraPropsActor* Props = nullptr;
            for (TActorIterator<ATerraPropsActor> It(GetWorld()); It; ++It) { Props = *It; }
            const float Puddle = P.type == terra::MapPoi::WetGround ? 0.3f : 0.f;
            float Best = 1e9f;
            for (float Y = -0.5f; Y <= 0.5f; Y += 0.1f)
            {
                for (float X = -0.5f; X <= 0.5f; X += 0.1f)
                {
                    const float Px = P.pos.x + X * P.radius, Py = P.pos.y + Y * P.radius;
                    float Lo = 1e9f, Hi = -1e9f, Wet = 0.f;
                    for (float A = 0.f; A <= kLong; A += 1.f)
                    {
                        for (float B = -1.f; B <= 3.f; B += 1.f) // trench and heap
                        {
                            const terra::TerrainSample Q = T.Sample(Px + A, Py + B);
                            Lo = FMath::Min(Lo, Q.height); Hi = FMath::Max(Hi, Q.height); Wet += Q.waterDepth > 0.02f ? 1.f / 30.f : 0.f;
                        }
                    }
                    float Bad = Hi - Lo + 3.f * FMath::Abs(Wet - Puddle);
                    if (Props) { Bad += 2.f * Props->LooseRocks(TerraUnits::ToUE(Vec3(Px + 0.5f * kLong, Py + 1.f, 0.f)), 380.f); }
                    for (const terra::MapScatter& M : Terra->Scatter())
                    {
                        // No plant in the picture: between the camera and the heap.
                        if (M.type != terra::MapScatter::Rock && FMath::Abs(M.pos.x - Px - 1.5f) < 5.f && FMath::Abs(M.pos.y - Py) < 6.f) { Bad += 1.f; }
                    }
                    if (Bad < Best) { Best = Bad; Start = Vec3(Px, Py, T.HeightAt(Px, Py)); }
                }
            }
        }
    }
    else
    {
        const Vec3 Mid = Start + Vec3(0.5f * kLong, 0.8f, -0.1f);
        const float Ex = Mid.x - 2.4f, Ey = Mid.y - 4.6f;
        Aim(Vec3(Ex, Ey, FMath::Max(T.HeightAt(Ex, Ey), Start.z) + 2.3f), Mid);
        if (Time > kDigFrom && Was < kDigTo) { Dig(FMath::Max(Was - kDigFrom, 0.f), FMath::Min(Time, kDigTo - 0.01f) - kDigFrom); }
        if (Passed(kDigTo - 1.f)) { Shoot(TEXT("digging")); }
        if (Passed(kEnd - 0.2f)) { Shoot(TEXT("trench")); }
    }
    Frames.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
    Gpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
    if (Time < kEnd) { return; }
    const auto Mean = [](const TArray<float>& V) { double S = 0.0; for (const float X : V) { S += X; } return S / FMath::Max(V.Num(), 1); };
    const terra::TerrainSample Q = T.Sample(P.pos.x, P.pos.y);
    UE_LOG(LogTerra, Display, TEXT("TERRA_SHOT area %d type %d at %.0f, %.0f: soil %d, moisture %.2f; game %.1f, GPU %.1f ms"), Index, int32(P.type), P.pos.x, P.pos.y, int32(Q.soil), Q.moisture, Mean(Frames), Mean(Gpu));
    Frames.Reset();
    Gpu.Reset();
    Time = 0.f;
    if (++Index < Areas.Num()) { return; }
    bDone = true;
    UE_LOG(LogTerra, Display, TEXT("TERRA_SHOT done"));
    FPlatformMisc::RequestExitWithStatus(false, 0);
}
