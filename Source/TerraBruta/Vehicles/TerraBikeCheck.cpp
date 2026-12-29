#include "Vehicles/TerraBikeCheck.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Character/TerraCharacter.h"
#include "DynamicRHI.h"
#include "Game/TerraGameSubsystem.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "TerraWorldSubsystem.h"
#include "UnrealClient.h"
#include "Vehicles/TerraBikeShapes.h"
#include "Vehicles/TerraVehicleActor.h"

using terra::EPart;

namespace TerraBikeFit
{
// Points on the surface of a mesh, no further apart than 8 mm, cm.
static void Points(const FTerraMesh& M, TArray<FVector>& Out)
{
    for (int32 S = 0; S < TerraMatCount; ++S)
    {
        const FTerraVehSection& D = M.Sections[S];
        for (int32 T = 0; T + 2 < D.Tri.Num(); T += 3)
        {
            const FVector A = D.Pos[D.Tri[T]], B = D.Pos[D.Tri[T + 1]], C = D.Pos[D.Tri[T + 2]];
            const int32 N = FMath::Clamp(FMath::CeilToInt32(FMath::Max3((B - A).Size(), (C - A).Size(), (C - B).Size()) / 0.8), 1, 40);
            for (int32 I = 0; I <= N; ++I) { for (int32 J = 0; I + J <= N; ++J) { Out.Add(A + (B - A) * (double(I) / N) + (C - A) * (double(J) / N)); } }
        }
    }
}

// Distance from a point in the space of the wheel to the tyre, cm; 1000 inside the rim, where hub and axle are.
static double ToTyre(const FVector& P, int32 Which)
{
    const double R = terra::bike::kRadius[Which] * 100.0, Rc = terra::bike::kRound[Which] * 100.0, Bead = Which ? 24.8 : 27.3, Wall = Which ? 5.3 : 3.75, Far = FMath::Sqrt(P.X * P.X + P.Z * P.Z), Side = FMath::Abs(P.Y);
    if (Far < Bead) { return Side > 9.0 ? 1000.0 : FMath::Max(1000.0, Side); }
    const double Crown = FVector2D(FMath::Max(0.0, Far - (R - Rc)), Side).Size() - Rc;
    return Far > R - Rc ? Crown : Side - Wall;
}

static const FTerraPartMesh* Find(const FTerraVehicleModel& V, EPart Part, int32 Index)
{
    for (const TUniquePtr<FTerraPartMesh>& P : V.Parts) { if (P->Part == Part && P->Index == Index) { return P.Get(); } }
    return nullptr;
}
}

bool UTerraBikeCheck::Fit()
{
    using namespace TerraBikeFit;
    const FTerraVehicleModel& V = TerraVehicleModel(ETerraVehicle::DirtBike);
    TArray<FVector> Fork, Bars, Frame, Swing;
    const auto Take = [&V](EPart Part, TArray<FVector>& Out) { const FTerraPartMesh* P = Find(V, Part, 0); Points(P->Mesh, Out); Points(P->Detail, Out); };
    Take(EPart::Fork, Fork);
    Take(EPart::Handlebar, Bars);
    Take(EPart::Chassis, Frame);
    Take(EPart::Swingarm, Swing);
    for (const TUniquePtr<FTerraLever>& L : V.Levers)
    {
        TArray<FVector> P;
        Points(L->Mesh, P);
        for (const FVector& Q : P) { (L->Frame == EPart::Handlebar ? Bars : Frame).Add(Q + FVector(L->Pivot) * 100.0); }
    }
    // The axle as it is modelled: middle between its two nuts, the outermost things on the fork below the guards.
    FBox Nuts(ForceInit), Hub(ForceInit);
    for (const FVector& P : Fork) { if (FMath::Abs(P.Y) > 13.05 && FMath::Abs(P.Y) < 14.4 && FVector2D(P.X - 100.0 * terra::bike::kOffset, P.Z + 100.0 * terra::bike::kLeg).Size() < 2.0) { Nuts += P; } }
    for (const FVector& P : Find(V, EPart::Wheel, 0)->Mesh.Sections[int32(ETerraMat::Rubber)].Pos) { Hub += P; }
    UE_LOG(LogTerra, Display, TEXT("TERRA_BIKEFIT axle nuts %s, tyre %s cm"), *Nuts.ToString(), *Hub.ToString());
    double Off = 0.0, Worst[5] = { 1.e3, 1.e3, 1.e3, 1.e3, 1.e3 }; // fork legs, mudguard and bars, frame; rear: frame, swingarm
    FString Where[5];
    const terra::Vec3 Grounds[] = { terra::veh::RollRight(-0.75f).Rotate({ 0.f, 0.f, 1.f }), { 0.f, 0.f, 1.f }, terra::veh::RollRight(0.75f).Rotate({ 0.f, 0.f, 1.f }) };
    for (float Steer = -0.7f; Steer < 0.701f; Steer += 0.1f)
    {
        for (float Travel : { -0.095f, 0.f, 0.06f, 0.13f, 0.21f })
        {
            for (const terra::Vec3& N : Grounds)
            {
                const float Up[2] = { Travel, Travel };
                const terra::Vec3 Two[2] = { N, N };
                const terra::bike::Pose P = terra::bike::Place(Steer, Up, Two);
                const FTransform Wheel = TerraUnits::ToUE(P.wheel[0]), Legs = TerraUnits::ToUE(P.fork), Head = TerraUnits::ToUE(P.head), Back = TerraUnits::ToUE(P.wheel[1]), Arm = TerraUnits::ToUE(P.arm);
                Off = FMath::Max(Off, 10.0 * FVector::Dist(Legs.TransformPosition(Nuts.GetCenter()), Wheel.TransformPosition(Hub.GetCenter())));
                const auto Test = [&](int32 I, const TArray<FVector>& From, const FTransform& At, const FTransform& W, int32 Which)
                {
                    const FTransform To = At.GetRelativeTransform(W);
                    for (const FVector& Q : From)
                    {
                        const FVector L = To.TransformPosition(Q);
                        const double D = ToTyre(L, Which);
                        if (D < Worst[I]) { Worst[I] = D; const FVector M = I < 3 && I != 2 ? Q : At.TransformPosition(Q); Where[I] = FString::Printf(TEXT("steering %.0f deg, travel %.0f mm, at (%.2f, %.2f, %.2f) m"), FMath::RadiansToDegrees(Steer), Travel * 1000.f, M.X * 0.01, M.Y * 0.01, M.Z * 0.01); }
                    }
                };
                Test(0, Fork, Legs, Wheel, 0);
                Test(1, Bars, Head, Wheel, 0);
                Test(2, Frame, FTransform::Identity, Wheel, 0);
                if (FMath::Abs(Steer) < 0.05f) { Test(3, Frame, FTransform::Identity, Back, 1); Test(4, Swing, Arm, Back, 1); }
            }
        }
    }
    // Bars, levers and plate against tank, seat and shrouds; around the steering head itself the parts belong together.
    double Near = 1.e3;
    FString NearAt;
    TMap<FIntVector, TArray<FVector>> Cells;
    for (const FVector& P : Frame) { if (P.Z > 60.0) { Cells.FindOrAdd(FIntVector(FMath::FloorToInt32(P.X / 5.0), FMath::FloorToInt32(P.Y / 5.0), FMath::FloorToInt32(P.Z / 5.0))).Add(P); } }
    for (float Steer = -0.7f; Steer < 0.701f; Steer += 0.1f)
    {
        const terra::Transform Head{ terra::bike::Head(), terra::veh::PitchUp(terra::bike::kRake) * terra::veh::YawRight(Steer) };
        const FTransform T = TerraUnits::ToUE(Head);
        for (const FVector& Q : Bars)
        {
            if (FVector2D(Q.X, Q.Y).Size() < 6.0) { continue; }
            const FVector P = T.TransformPosition(Q);
            const FIntVector C(FMath::FloorToInt32(P.X / 5.0), FMath::FloorToInt32(P.Y / 5.0), FMath::FloorToInt32(P.Z / 5.0));
            for (int32 K = 0; K < 27; ++K)
            {
                const TArray<FVector>* In = Cells.Find(C + FIntVector(K % 3 - 1, (K / 3) % 3 - 1, K / 9 - 1));
                if (!In) { continue; }
                for (const FVector& F : *In) { const double D = FVector::Dist(F, P); if (D < Near) { Near = D; NearAt = FString::Printf(TEXT("steering %.0f deg, at (%.2f, %.2f, %.2f) m"), FMath::RadiansToDegrees(Steer), P.X * 0.01, P.Y * 0.01, P.Z * 0.01); } }
            }
        }
    }
    static const TCHAR* const Names[] = { TEXT("front tyre to fork legs, guards and caliper"), TEXT("front tyre to mudguard, clamps and plate"), TEXT("front tyre to frame, radiators and shrouds"), TEXT("rear tyre to frame, seat and mudguard"), TEXT("rear tyre to swingarm and chain guide") };
    UE_LOG(LogTerra, Display, TEXT("TERRA_BIKEFIT wheel centre off the axle by at most %.3f mm over steering -40 to 40 deg, travel -95 to 210 mm, lean -43 to 43 deg"), Off);
    bool bOk = Off < 1.0 && Nuts.IsValid;
    for (int32 I = 0; I < 5; ++I)
    {
        bOk &= Worst[I] > 0.0;
        UE_LOG(LogTerra, Display, TEXT("TERRA_BIKEFIT %s: %.1f mm at least, %s"), Names[I], Worst[I] * 10.0, *Where[I]);
    }
    bOk &= Near > 0.3;
    UE_LOG(LogTerra, Display, TEXT("TERRA_BIKEFIT bars to tank, shrouds and hoses: %s%.1f mm at least, %s"), Near > 900.0 ? TEXT("more than ") : TEXT(""), FMath::Min(Near, 5.0) * 10.0, *NearAt);
    UE_LOG(LogTerra, Display, TEXT("TERRA_BIKEFIT %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
    return bOk;
}

namespace TerraBikeTour
{
// Eye and target in m in the space of the bike (level, turned with it). Stage: 0 parked, 1 and 2 full lock left and right, 3 dirty,
// 4 rider seated, 5 and 6 rider with the bars at full lock, 7 riding straight, 8 riding a turn, 9 first person, 10 wet and muddy with rider.
struct FView { const TCHAR* Name; int32 Stage; float Eye[3], Target[3], Angle; };
static const FView Views[] = {
    { TEXT("side"), 0, { 0.f, 4.6f, 0.95f }, { 0.f, 0.f, 0.62f }, 32.f },
    { TEXT("left"), 0, { 0.f, -4.6f, 0.95f }, { 0.f, 0.f, 0.62f }, 32.f },
    { TEXT("front34"), 0, { 3.1f, 2.4f, 1.35f }, { 0.05f, 0.f, 0.60f }, 40.f },
    { TEXT("rear34"), 0, { -3.1f, 2.4f, 1.35f }, { 0.f, 0.f, 0.62f }, 40.f },
    { TEXT("rear34left"), 0, { -2.3f, -2.1f, 1.2f }, { 0.f, 0.f, 0.62f }, 40.f },
    { TEXT("nose"), 0, { 3.6f, 0.f, 0.95f }, { 0.f, 0.f, 0.66f }, 34.f },
    { TEXT("engine"), 0, { 0.30f, 1.35f, 0.70f }, { 0.02f, 0.f, 0.52f }, 40.f },
    { TEXT("engineleft"), 0, { 0.25f, -1.35f, 0.70f }, { -0.02f, 0.f, 0.50f }, 40.f },
    { TEXT("wheel"), 0, { 1.75f, 1.25f, 0.62f }, { 0.72f, 0.f, 0.40f }, 42.f },
    { TEXT("caliper"), 0, { 0.95f, -0.95f, 0.55f }, { 0.68f, 0.f, 0.42f }, 38.f },
    { TEXT("bars"), 0, { -0.55f, -0.45f, 1.70f }, { 0.28f, 0.05f, 1.12f }, 48.f },
    { TEXT("tail"), 0, { -1.35f, -0.85f, 0.70f }, { -0.55f, 0.f, 0.45f }, 44.f },
    { TEXT("far16"), 0, { 12.f, 10.5f, 2.2f }, { 0.f, 0.f, 0.62f }, 10.f }, // the two coarser meshes, seen through a long lens
    { TEXT("far48"), 0, { 36.f, 31.5f, 5.0f }, { 0.f, 0.f, 0.62f }, 5.f },
    { TEXT("lockleft_front"), 1, { 3.4f, 0.f, 0.95f }, { 0.4f, 0.f, 0.66f }, 40.f },
    { TEXT("lockleft_side"), 1, { 0.6f, -2.4f, 0.85f }, { 0.5f, 0.f, 0.62f }, 36.f },
    { TEXT("lockright_front"), 2, { 3.4f, 0.f, 0.95f }, { 0.4f, 0.f, 0.66f }, 40.f },
    { TEXT("lockright_side"), 2, { 0.6f, 2.4f, 0.85f }, { 0.5f, 0.f, 0.62f }, 36.f },
    { TEXT("mud"), 3, { 3.0f, 2.3f, 1.1f }, { 0.05f, 0.f, 0.55f }, 42.f },
    { TEXT("mudclose"), 3, { -0.6f, 1.7f, 0.55f }, { -0.25f, 0.f, 0.48f }, 42.f },
    { TEXT("rider_side"), 4, { 0.f, 4.8f, 1.1f }, { 0.f, 0.f, 0.90f }, 42.f },
    { TEXT("rider_behind"), 4, { -3.6f, 1.4f, 1.5f }, { 0.f, 0.f, 0.90f }, 46.f },
    { TEXT("rider_front"), 4, { 3.1f, 2.0f, 1.3f }, { 0.f, 0.f, 0.90f }, 50.f },
    { TEXT("rider_hands"), 4, { -0.10f, -1.15f, 1.55f }, { 0.22f, -0.15f, 1.15f }, 44.f },
    { TEXT("rider_lockleft"), 5, { 2.5f, 1.8f, 1.5f }, { 0.1f, 0.f, 0.88f }, 54.f },
    { TEXT("rider_lockright"), 6, { 2.5f, -1.8f, 1.5f }, { 0.1f, 0.f, 0.88f }, 54.f },
    { TEXT("ride"), 7, { 1.4f, 3.8f, 1.0f }, { 0.1f, 0.f, 0.86f }, 52.f },
    { TEXT("turn"), 8, { 3.2f, -1.6f, 1.0f }, { 0.1f, 0.f, 0.85f }, 54.f },
    { TEXT("turn_side"), 8, { 1.0f, -3.6f, 0.9f }, { 0.1f, 0.f, 0.80f }, 52.f },
    { TEXT("eyes"), 9, { 0.f, 0.f, 0.f }, { 0.f, 0.f, 0.f }, 0.f },
    { TEXT("eyes_turn"), 11, { 0.f, 0.f, 0.f }, { 0.f, 0.f, 0.f }, 0.f },
    { TEXT("rider_mud"), 10, { 3.0f, 2.2f, 1.2f }, { 0.f, 0.f, 0.86f }, 50.f },
};
}

bool UTerraBikeCheck::ShouldCreateSubsystem(UObject* Outer) const
{
    FString Unused;
    return Super::ShouldCreateSubsystem(Outer) && (FParse::Value(FCommandLine::Get(), TEXT("TerraBikeTour="), Unused) || FParse::Param(FCommandLine::Get(), TEXT("TerraBikeFit")));
}

TStatId UTerraBikeCheck::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraBikeCheck, STATGROUP_Tickables); }

void UTerraBikeCheck::Look(const FVector& Eye, const FVector& Target, float Angle)
{
    const FTransform Level(FRotator(0.0, Bike->GetActorRotation().Yaw, 0.0), Bike->GetActorLocation());
    const FVector E = Level.TransformPosition(Eye * 100.0), T = Level.TransformPosition(Target * 100.0);
    Camera->GetCameraComponent()->SetFieldOfView(Angle);
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (PC->GetHUD()) { PC->GetHUD()->SetActorTickEnabled(false); } // it sets the angle of the player's settings
    if (PC->PlayerCameraManager) { PC->PlayerCameraManager->SetFOV(Angle); }
    Camera->SetActorLocationAndRotation(E, (T - E).Rotation());
}

void UTerraBikeCheck::Hold(TArray<FKey> Keys)
{
    // A key let go and pressed in one frame counts as neither: only changes are sent.
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    for (const FKey& K : Down) { if (!Keys.Contains(K)) { PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, IE_Released, 0.f)); } }
    for (const FKey& K : Keys) { if (!Down.Contains(K)) { PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, IE_Pressed, 1.f)); } }
    Down = MoveTemp(Keys);
}

// Wheels against their axles and hands and feet against their holds, as the running game has them.
void UTerraBikeCheck::Measure()
{
    terra::Transform Fork, Wheel;
    for (const terra::PartPose& P : Bike->Core()->Parts())
    {
        if (P.part == EPart::Fork) { Fork = P.local; }
        if (P.part == EPart::Wheel && P.index == 0) { Wheel = P.local; }
    }
    OffAxle = FMath::Max(OffAxle, 1000.f * terra::Length(Fork.ToWorld({ terra::bike::kOffset, 0.f, -terra::bike::kLeg }) - Wheel.pos));
    Steered = FMath::Max(Steered, FMath::RadiansToDegrees(FMath::Abs(FMath::Asin(FMath::Clamp(Wheel.rot.Rotate({ 1.f, 0.f, 0.f }).y, -1.f, 1.f)))));
    float Cm[4];
    Bike->MeasureHold(Cm);
    for (int32 I = 0; I < 4; ++I) { Gap[I] = FMath::Max(Gap[I], Cm[I]); }
}

void UTerraBikeCheck::Tick(float DeltaTime)
{
    using namespace TerraBikeTour;
    Super::Tick(DeltaTime);
    if (!bFitted)
    {
        bFitted = true;
        const bool bOk = Fit();
        if (!FParse::Value(FCommandLine::Get(), TEXT("TerraBikeTour="), Folder)) { FPlatformMisc::RequestExitWithStatus(false, bOk ? 0 : 1); return; }
    }
    if (Folder.IsEmpty()) { return; }
    UTerraWorldSubsystem* Terra = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!Terra || !Terra->IsRunning() || !Game || !PC || !PC->GetPawn()) { return; }
    if (GetWorld()->IsPaused()) { UGameplayStatics::SetGamePaused(this, false); return; }
    Time += DeltaTime;
    if (Shot < 0)
    {
        if (Time < 6.f) { return; }
        float Hour = 10.5f;
        FParse::Value(FCommandLine::Get(), TEXT("TerraVehHour="), Hour);
        Game->SetTimeOfDay(Hour);
        Game->SetWeather(0.f);
        FVector Site = FVector::ZeroVector;
        for (const terra::MapPoi& P : Terra->Pois()) { if (P.type == terra::MapPoi::Depot) { Site = TerraUnits::ToUE(P.pos) + FVector(5450.0, 4700.0, 0.0); } }
        Site.Z = (Terra->Terrain().HeightAt(float(Site.X * 0.01), float(Site.Y * 0.01)) + 0.1f) * 100.0;
        Bike = Terra->SpawnVehicle(ETerraVehicle::DirtBike, Site, 20.f);
        if (!Bike) { UE_LOG(LogTerra, Error, TEXT("TERRA_BIKETOUR could not spawn the bike")); FPlatformMisc::RequestExitWithStatus(false, 1); return; }
        Camera = GetWorld()->SpawnActor<ACameraActor>();
        Camera->GetCameraComponent()->bConstrainAspectRatio = false;
        PC->SetViewTarget(Camera);
        Shot = 0;
        FParse::Value(FCommandLine::Get(), TEXT("TerraBikeFrom="), Shot);
        Time = -3.f; // it settles on its springs
        Look(FVector(0.0, 4.6, 0.95), FVector(0.0, 0.0, 0.62), 32.f);
        return;
    }
    if (Shot >= UE_ARRAY_COUNT(Views))
    {
        // What it costs: the parked bike filling half the picture, shown and hidden in turn.
        const int32 Now = CostStep & 1;
        if (Time < 0.f) { return; }
        Look(FVector(1.9, 1.5, 1.0), FVector(0.05, 0.0, 0.58), 45.f);
        Bike->SetActorHiddenInGame(Now == 1);
        if (Time > 0.6f) { Cost[Now] += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()); ++CostFrames[Now]; }
        if (Time < 2.0f) { return; }
        Time = 0.f;
        if (++CostStep < 12) { return; }
        UE_LOG(LogTerra, Display, TEXT("TERRA_BIKETOUR picture card %.2f ms with the bike close, %.2f ms without: %.2f ms"), Cost[0] / CostFrames[0], Cost[1] / CostFrames[1], Cost[0] / CostFrames[0] - Cost[1] / CostFrames[1]);
        UE_LOG(LogTerra, Display, TEXT("TERRA_BIKETOUR ridden: wheel off its axle %.3f mm, steering up to %.0f deg, largest gap left hand %.2f, right hand %.2f, left foot %.2f, right foot %.2f cm"), OffAxle, Steered, Gap[0], Gap[1], Gap[2], Gap[3]);
        UE_LOG(LogTerra, Display, TEXT("TERRA_BIKETOUR done"));
        FPlatformMisc::RequestExitWithStatus(false, 0);
        Time = -1.e6f;
        return;
    }
    if (Time < 0.f) { return; }
    const FView& V = Views[Shot];
    const bool bRider = V.Stage >= 4, bEyes = V.Stage == 9 || V.Stage == 11;
    const bool bNew = Shot == 0 || Views[Shot - 1].Stage != V.Stage || Frames == 0;
    float Wait = bNew ? 1.6f : 0.7f;
    if (bRider && !Bike->Driver())
    {
        PC->SetViewTarget(PC->GetPawn());
        if (!Bike->Enter(Cast<ATerraCharacter>(PC->GetPawn()))) { UE_LOG(LogTerra, Error, TEXT("TERRA_BIKETOUR could not get on")); }
        PC->SetViewTarget(Camera);
        Time = -4.5f; // walks up and climbs on
        return;
    }
    if (bRider && Time > 0.3f) { Measure(); }
    if (Frames++ == 0)
    {
        TArray<FKey> Keys;
        if (V.Stage == 5 || V.Stage == 8) { Keys.Add(EKeys::A); }
        if (V.Stage == 6 || V.Stage == 11) { Keys.Add(EKeys::D); }
        if ((V.Stage >= 7 && V.Stage <= 9) || V.Stage == 11) { Keys.Add(EKeys::W); }
        if (V.Stage == 10 || V.Stage == 4) { Keys.Add(EKeys::SpaceBar); }
        Hold(MoveTemp(Keys));
        if (bEyes && PC->GetHUD()) { PC->GetHUD()->SetActorTickEnabled(true); }
        if (bEyes) { PC->SetViewTarget(Bike); Bike->LookInCab(Bike->CabPitch(), 0.f); } else { PC->SetViewTarget(Camera); }
    }
    if (!bRider)
    {
        terra::VehicleInput In;
        In.steer = V.Stage == 1 ? -1.f : (V.Stage == 2 ? 1.f : 0.f);
        In.brake = 0.5f;
        Bike->Core()->SetInput(In);
    }
    if (V.Stage == 3) { Bike->Stain(0.75f, 0.f); }
    if (V.Stage >= 4 && V.Stage <= 9) { Bike->Stain(0.22f, 0.f); }
    if (V.Stage == 10) { Bike->Stain(0.85f, 0.8f); }
    if (!bEyes) { Look(FVector(V.Eye[0], V.Eye[1], V.Eye[2]), FVector(V.Target[0], V.Target[1], V.Target[2]), V.Angle); }
    if (V.Stage == 7 || V.Stage == 8) { Wait = V.Stage == 7 ? 1.2f : (bNew ? 1.5f : 0.4f); }
    if (V.Stage == 9 || V.Stage == 11) { Wait = 0.9f; }
    if (!bSaved && Time >= Wait)
    {
        if (V.Stage >= 7)
        {
            const terra::VehicleTelemetry T = Bike->Core()->Telemetry();
            UE_LOG(LogTerra, Display, TEXT("TERRA_BIKETOUR %s: %.1f km/h, engine %.0f rpm, lean %.0f deg"), V.Name, T.speed * 3.6f, T.rpm, FMath::RadiansToDegrees(T.roll));
        }
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, FString(V.Name) + TEXT(".png")), false, false);
        bSaved = true;
        return;
    }
    if (!bSaved || Time < Wait + 0.35f) { return; }
    bSaved = false;
    Time = 0.f;
    Frames = 0;
    ++Shot;
    if (Shot < UE_ARRAY_COUNT(Views) && Views[Shot].Stage == V.Stage) { Frames = 1; }
    if (Shot == UE_ARRAY_COUNT(Views))
    {
        Hold({});
        Bike->Exit();
        PC->SetViewTarget(Camera);
        Time = -2.5f;
    }
}