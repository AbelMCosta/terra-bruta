#include "Vehicles/TerraVehicleShots.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Character/TerraCharacter.h"
#include "Character/TerraHumanComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/TerraGameSubsystem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Physics/TerraPropsActor.h"
#include "TerraWorldSubsystem.h"
#include "UnrealClient.h"
#include "Vehicle/VehicleLoad.h"
#include "Vehicles/TerraVehicleActor.h"
#include "UI/TerraHUD.h"
#include "Vehicles/TerraVehicleParts.h"

namespace TerraVehShot
{
constexpr float Settle = 6.f, Work = 11.f, Hold = 1.6f;
// Direction from the machine (degrees), distance as a share of the orbit, height of the eye and of the target (m).
struct FView { const TCHAR* Name; float Yaw, Distance, Eye, Target, Along; int32 Stage = 0; };
const FView Views[] = {
    { TEXT("front"), 35.f, 0.62f, 2.6f, 1.4f, 0.4f },
    { TEXT("rear"), 215.f, 0.62f, 3.4f, 1.4f, 0.f },
    { TEXT("side"), 90.f, 0.60f, 1.6f, 1.2f, 0.f },
    { TEXT("close"), 55.f, 0.34f, 1.5f, 1.0f, 0.12f },
    { TEXT("nose"), 2.f, 0.72f, 1.5f, 1.3f, 0.f },
    { TEXT("left"), 270.f, 0.60f, 1.6f, 1.2f, 0.f },
    { TEXT("above"), 145.f, 0.62f, 6.5f, 1.2f, 0.f },
    { TEXT("low"), 325.f, 0.50f, 0.7f, 1.4f, 0.1f },
};
constexpr int32 CabView = UE_ARRAY_COUNT(Views); // extra: from the driver seat
// The truck is also shown at work. Stage 1: body raised with the load; 2: full steering lock, body down.
const FView TruckViews[] = {
    { TEXT("hero"), 38.f, 0.80f, 2.3f, 1.55f, 0.05f, 0 },
    { TEXT("tip"), 235.f, 0.80f, 3.6f, 2.4f, -0.1f, 1 },
    { TEXT("tipside"), 90.f, 0.95f, 2.2f, 2.4f, 0.f, 1 },
    { TEXT("turn"), 40.f, 0.80f, 5.5f, 1.2f, 0.f, 2 },
    { TEXT("joint"), 100.f, 0.40f, 2.4f, 1.3f, 0.06f, 2 },
    { TEXT("top"), 150.f, 0.70f, 8.0f, 1.5f, 0.f, 2 },
};
constexpr int32 NumViews = CabView + 1, NumTruckViews = NumViews + UE_ARRAY_COUNT(TruckViews);

FVector Ground(UTerraWorldSubsystem& W, const FVector& P, float Lift)
{
    return FVector(P.X, P.Y, (W.Terrain().HeightAt(float(P.X * 0.01), float(P.Y * 0.01)) + Lift) * 100.0);
}

FVector Depot(UTerraWorldSubsystem& W)
{
    for (const terra::MapPoi& P : W.Pois()) { if (P.type == terra::MapPoi::Depot) { return TerraUnits::ToUE(P.pos); } }
    return FVector::ZeroVector;
}
}
using namespace TerraVehShot;

bool UTerraVehicleShots::ShouldCreateSubsystem(UObject* Outer) const
{
    FString Unused;
    return Super::ShouldCreateSubsystem(Outer) && FParse::Value(FCommandLine::Get(), TEXT("TerraVehShots="), Unused);
}

TStatId UTerraVehicleShots::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraVehicleShots, STATGROUP_Tickables); }

// Works the machine for a few seconds so that it is seen in use: tools moved, soil in the bucket.
void UTerraVehicleShots::Pose()
{
    if (!Vehicle || !Vehicle->Core()) { return; }
    terra::VehicleInput In;
    const float T = Time;
    switch (Vehicle->VehicleType)
    {
    case ETerraVehicle::Dozer: // pushes a heap, then backs off with the blade up
        In.throttle = T < 5.5f ? 0.8f : (T < 8.6f ? -0.8f : 0.f);
        In.hydraulic[0] = T < 2.0f ? -0.4f : (T > 5.5f && T < 8.4f ? 0.8f : 0.f);
        break;
    case ETerraVehicle::WheelLoader:
        In.throttle = T > 1.f && T < 6.f ? 0.7f : 0.f; In.hydraulic[0] = T < 0.9f ? -1.f : (T > 6.f && T < 9.f ? 0.7f : 0.f); In.hydraulic[1] = T > 4.5f && T < 7.f ? 0.8f : (T < 0.9f ? -0.65f : 0.f); break;
    case ETerraVehicle::Excavator:
    {
        // Reach out, lower the teeth into the ground, crowd and curl, lift.
        const terra::Transform Tool = terra::Compose(Vehicle->Core()->ModelTransform(), Vehicle->Core()->Parts().back().local);
        const terra::Vec3 Tip = Tool.ToWorld({ 1.45f, 0.f, 0.f });
        const bool bDeep = Tip.z < GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain().HeightAt(Tip.x, Tip.y) - 0.3f;
        if (T < 1.2f) { In.hydraulic[1] = -1.f; In.hydraulic[2] = -1.f; }
        else if (T < 5.5f) { In.hydraulic[0] = Frames ? 0.f : -1.f; if (bDeep) { Frames = 1; } }
        if (Frames)
        {
            const terra::Vec3 Lip = Tool.rot.Rotate({ 1.f, 0.f, 0.f }), Mouth = Tool.rot.Rotate({ 0.f, 0.f, -1.f });
            const bool bFull = Vehicle->Core()->Load().Total() > 0.7f;
            In.hydraulic[1] = bFull ? 0.f : 0.8f;
            In.hydraulic[2] = Mouth.z < 0.f ? (bFull ? 1.f : 0.35f) : FMath::Clamp(4.f * (0.05f - Lip.z), -1.f, 1.f);
            In.hydraulic[0] = bFull ? 0.5f : 0.f;
        }
        break;
    }
    case ETerraVehicle::ArticulatedTruck:
        if (T < 2.f && Vehicle->Core()->Load().Total() < 1.f)
        {
            terra::SoilLoad Dug;
            Dug.volume[int32(terra::ESoil::Topsoil)] = 9.f; Dug.volume[int32(terra::ESoil::Clay)] = 5.f; Dug.volume[int32(terra::ESoil::Gravel)] = 3.f; Dug.moisture = 0.25f;
            terra::AddLoad(*Vehicle->Core(), Dug);
        }
        In.throttle = T < 1.5f ? 0.4f : 0.f;
        break;
    case ETerraVehicle::Trailer: In.hydraulic[0] = T < 4.f ? 0.7f : 0.f; break;
    case ETerraVehicle::Compactor: In.steer = T < 1.2f ? 0.4f : 0.f; In.throttle = T < 2.f ? 0.5f : 0.f; break;
    case ETerraVehicle::DirtBike: In.throttle = T < 1.f ? 0.3f : 0.f; In.brake = T > 1.2f ? 0.5f : 0.f; break;
    default: break;
    }
    Vehicle->Core()->SetInput(In);
}

void UTerraVehicleShots::Aim()
{
    Camera->GetCameraComponent()->SetFieldOfView(View == CabView ? 85.f : 55.f);
    if (View == CabView)
    {
        const FTransform Seat = Vehicle->SeatTransform();
        const float Back = Vehicle->VehicleType == ETerraVehicle::DirtBike ? 0.f : 0.25f;
        Camera->SetActorLocationAndRotation(Seat.TransformPosition(FVector(TerraVehicleModel(Vehicle->VehicleType).Eye - FVector3f(Back, 0.f, 0.f)) * 100.0), Seat.GetRotation() * FRotator(-16.f, 0.f, 0.f).Quaternion());
        return;
    }
    const FView& V = View > CabView ? TruckViews[View - NumViews] : Views[View];
    const FTransform At = Vehicle->GetActorTransform();
    const float Orbit = TerraVehicleModel(Vehicle->VehicleType).Orbit, Yaw = float(At.Rotator().Yaw) + V.Yaw, Small = Vehicle->VehicleType == ETerraVehicle::DirtBike ? 0.55f : 1.f;
    const FVector Target = At.GetLocation() + FRotator(0.f, float(At.Rotator().Yaw), 0.f).Vector() * (V.Along * Orbit * 100.f) + FVector(0.0, 0.0, V.Target * 100.0 * Small);
    FVector Eye = Target + FRotator(0.f, Yaw, 0.f).Vector() * (V.Distance * Orbit * 100.f);
    Eye.Z = FMath::Max(At.GetLocation().Z + V.Eye * 100.0 * Small, Ground(*GetWorld()->GetSubsystem<UTerraWorldSubsystem>(), Eye, 0.6f).Z);
    Camera->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation());
}

void UTerraVehicleShots::Save(const FString& Name, bool bClean) const
{
    const bool bHud = !bClean && FParse::Param(FCommandLine::Get(), TEXT("TerraVehHud"));
    ATerraHUD* Hud = bHud ? Cast<ATerraHUD>(GetWorld()->GetFirstPlayerController()->GetHUD()) : nullptr;
    if (Hud) { Hud->CloseAll(); } // the title screen
    FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, Name + TEXT(".png")), bHud, false);
}

void UTerraVehicleShots::Press(const FKey& Key, bool bDown) const
{
    GetWorld()->GetFirstPlayerController()->InputKey(FInputKeyEventArgs::CreateSimulated(Key, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
}

// Key presses go through the player controller, the mapping context and the actor, exactly as for a player.
void UTerraVehicleShots::Drive(float)
{
    UTerraWorldSubsystem* Terra = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    auto Fail = [this](const TCHAR* Why) { bFailed = true; UE_LOG(LogTerra, Error, TEXT("TERRA_VEHDRIVE %d: %s"), Type, Why); };
    auto ToolPose = [this]
    {
        for (const terra::PartPose& P : Vehicle->Core()->Parts())
        {
            if (P.part == terra::EPart::Blade || P.part == terra::EPart::Bucket || P.part == terra::EPart::Bed) { return TerraUnits::ToUE(P.local); }
        }
        return FTransform::Identity;
    };
    static const float When[] = { 1.f, 1.2f, 4.6f, 4.8f, 6.0f, 6.1f, 7.3f, 7.4f, 8.2f, 8.6f };
    if (Time < When[Step]) { return; }
    switch (Step++)
    {
    case 0:
        if (!Vehicle->Enter(Cast<ATerraCharacter>(PC->GetPawn())) || PC->GetPawn() != Vehicle) { Fail(TEXT("could not get in")); }
        break;
    case 1: From = Vehicle->GetActorLocation(); Press(EKeys::W, true); break;
    case 2: Save(FString::Printf(TEXT("%d_drive"), Type)); break;
    case 3:
    {
        Press(EKeys::W, false);
        BrakeFrom = FMath::Abs(Vehicle->Core()->Telemetry().speed);
        Press(EKeys::SpaceBar, true);
        const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
        const float Moved = float(FVector::Dist(From, Vehicle->GetActorLocation())) * 0.01f, Arm = float(FVector::Dist(Eye, Vehicle->GetActorLocation())) * 0.01f;
        UE_LOG(LogTerra, Display, TEXT("TERRA_VEHDRIVE %d: W moved %.1f m, %.1f km/h, camera %.1f m away, tilt %.0f deg (nose %.0f, side %.0f)"), Type, Moved, Vehicle->Core()->Telemetry().speed * 3.6f, Arm, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Vehicle->GetActorUpVector().Z, -1.0, 1.0))),
                FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Vehicle->GetActorForwardVector().Z, -1.0, 1.0))), FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Vehicle->GetActorRightVector().Z, -1.0, 1.0))));
        if (Vehicle->GetActorUpVector().Z < 0.2) { Fail(TEXT("turned over")); }
        if (Moved < 1.f) { Fail(TEXT("W does not drive")); }
        if (Arm < 1.5f || Arm > 30.f) { Fail(TEXT("follow camera is lost")); }
        break;
    }
    case 4:
        // 1.2 s of braking: stopped, or slowed by at least 0.35 g when it came in fast.
        UE_LOG(LogTerra, Display, TEXT("TERRA_VEHDRIVE %d: braked from %.1f to %.1f km/h in 1.2 s"), Type, BrakeFrom * 3.6f, Vehicle->Core()->Telemetry().speed * 3.6f);
        if (FMath::Abs(Vehicle->Core()->Telemetry().speed) > FMath::Max(1.5f, BrakeFrom - 4.1f)) { Fail(TEXT("Space does not brake")); }
        Press(EKeys::SpaceBar, false);
        OldTool = ToolPose();
        break;
    case 5: Press(EKeys::Up, true); break;
    case 6:
        Press(EKeys::Up, false);
        if (Type != int32(ETerraVehicle::Compactor) && Type != int32(ETerraVehicle::DirtBike) && ToolPose().Equals(OldTool, 0.01)) { Fail(TEXT("Up does not move the tool")); }
        break;
    case 7: Press(EKeys::V, true); if (Type == int32(ETerraVehicle::DirtBike)) { Press(EKeys::D, true); } break; // hands on turned bars
    case 8:
        Press(EKeys::V, false);
        Press(EKeys::D, false);
        UE_LOG(LogTerra, Display, TEXT("TERRA_VEHDRIVE %d: at rest, up %.2f"), Type, Vehicle->GetActorUpVector().Z);
        if (Vehicle->GetActorUpVector().Z < 0.7) { Fail(TEXT("fell over")); }
        Save(FString::Printf(TEXT("%d_seat"), Type));
        if (const UTerraHumanComponent* Human = Vehicle->Driver() ? Vehicle->Driver()->FindComponentByClass<UTerraHumanComponent>() : nullptr)
        {
            const FVector Off = PC->PlayerCameraManager->GetCameraLocation() - (Human->EyeLocation() + Vehicle->SeatTransform().TransformVectorNoScale(FVector(-Vehicle->Drawn()->ViewBack, 0.0, Vehicle->Drawn()->ViewUp) * 100.0)), Seen = Vehicle->SeatTransform().InverseTransformPosition(Human->EyeLocation());
            UE_LOG(LogTerra, Display, TEXT("TERRA_VEHDRIVE %d: camera %.1f cm from where it belongs, eyes (%.0f, %.0f, %.0f) cm from the seat"), Type, Off.Size(), Seen.X, Seen.Y, Seen.Z);
            if (Off.Size() > (Type == int32(ETerraVehicle::DirtBike) ? 18.0 : 8.0)) { Fail(TEXT("V does not look from the eyes of the driver")); }
        }
        else { Fail(TEXT("no driver in the seat")); }
        break;
    default:
        Vehicle->Exit();
        if (!PC->GetPawn() || PC->GetPawn() == Vehicle) { Fail(TEXT("could not get out")); }
        Vehicle->Destroy();
        Vehicle = nullptr;
        Step = 0;
        if (++Type <= FMath::Min(Last, 5)) { return; }
        UE_LOG(LogTerra, Display, TEXT("TERRA_VEHDRIVE %s"), bFailed ? TEXT("FAIL") : TEXT("PASS"));
        FPlatformMisc::RequestExitWithStatus(false, bFailed ? 1 : 0);
        Type = -1;
        Time = -1000.f;
        break;
    }
}

// Six machines of each type start at full throttle on grassy slopes of the real map: four uphill, two across.
void UTerraVehicleShots::Hills()
{
    UTerraWorldSubsystem* Terra = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (Party.Num() == 0)
    {
        const terra::Vec3 Mid = TerraUnits::ToCore(Depot(*Terra));
        FRandomStream Rand(77);
        Climbs.Reset();
        for (int32 Try = 0; Try < 1000000 && Party.Num() < 6; ++Try) // earlier machines have worn the grass off the first places
        {
            const float X = Mid.x + Rand.FRandRange(-420.f, 420.f), Y = Mid.y + Rand.FRandRange(-420.f, 420.f);
            const terra::TerrainSample S = Terra->Terrain().Sample(X, Y);
            const bool bUp = Party.Num() < 4;
            const float Yaw = FMath::Atan2(-S.normal.y, -S.normal.x) + (bUp ? 0.f : 0.5f * UE_PI);
            const terra::Vec3 F(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.f), R(-F.y, F.x, 0.f);
            // Mean slope over the machine and the stretch ahead; grass, dry, nothing solid in the way.
            const float H0 = Terra->Terrain().HeightAt(X - 4.f * F.x, Y - 4.f * F.y), H1 = Terra->Terrain().HeightAt(X + 12.f * F.x, Y + 12.f * F.y);
            const float Slope = bUp ? FMath::Max(0.f, H1 - H0) / 16.f : (Terra->Terrain().HeightAt(X - 3.f * R.x, Y - 3.f * R.y) - Terra->Terrain().HeightAt(X + 3.f * R.x, Y + 3.f * R.y)) / 6.f;
            bool bClear = FMath::Abs(Slope) > 0.10f && FMath::Abs(Slope) < 0.35f && S.grass > 0.6f && S.waterDepth < 0.01f && S.normal.z > 0.94f;
            // No bank steeper than 38 % and no rock or water anywhere on the way: this checks slopes, not cliffs.
            for (float D = -7.f; D < 45.f && bClear; D += 1.f)
            {
                auto H = [&](float Along, float Side) { return Terra->Terrain().HeightAt(X + Along * F.x + Side * R.x, Y + Along * F.y + Side * R.y); };
                const terra::TerrainSample G = Terra->Terrain().Sample(X + D * F.x, Y + D * F.y);
                bClear = G.waterDepth < 0.02f && G.grass > 0.3f && FMath::Abs(H(D, 1.5f) - H(D, -1.5f)) < 0.38f * 3.f;
                for (float W : { -1.5f, 0.f, 1.5f }) { bClear = bClear && FMath::Abs(H(D + 1.5f, W) - H(D, W)) < 0.38f * 1.5f; }
            }
            // Trees only become solid near a machine, so ask for them by name.
            for (TActorIterator<ATerraPropsActor> It(GetWorld()); It && bClear; ++It)
            {
                for (float D = -7.f; D < 45.f && bClear; D += 3.f) { bClear = It->StandingTrees(FVector(X + D * F.x, Y + D * F.y, 0.0) * 100.0, 350.f) == 0; }
            }
            // Boulders: short rays just above the ground, all along the way.
            for (float D = -7.f; D < 45.f && bClear; D += 4.f)
            {
                for (float W : { -1.7f, -0.8f, 0.f, 0.8f, 1.7f })
                {
                    auto P = [&](float Along) { const float Px = X + Along * F.x + W * R.x, Py = Y + Along * F.y + W * R.y; return terra::Vec3(Px, Py, Terra->Terrain().HeightAt(Px, Py) + 0.45f); };
                    const terra::Vec3 A = P(D), B = P(D + 4.f);
                    const float Way = terra::Length(B - A);
                    bClear = bClear && Terra->Sim().Raycast(A, (B - A) * (1.f / Way), Way).body == 0;
                }
            }
            for (const ATerraVehicleActor* O : Party) { bClear = bClear && FVector::Dist2D(O->GetActorLocation(), FVector(X, Y, 0.0) * 100.0) > 4000.0; }
            if (!bClear) { continue; }
            if (FParse::Param(FCommandLine::Get(), TEXT("TerraVehDump"))) // ground around the start, along the machine, to replay it in the core tests
            {
                TArray<float> Patch;
                for (int32 J = 0; J <= 160; ++J) { for (int32 I = 0; I <= 240; ++I) { const float U = I * 0.25f - 14.f, W = J * 0.25f - 20.f; Patch.Add(Terra->Terrain().HeightAt(X + U * F.x + W * R.x, Y + U * F.y + W * R.y)); } }
                FFileHelper::SaveArrayToFile(TArrayView<const uint8>(reinterpret_cast<const uint8*>(Patch.GetData()), Patch.Num() * 4), *FPaths::Combine(Folder, FString::Printf(TEXT("patch_%d_%d.bin"), Type, Party.Num())));
            }
            const double Start = FPlatformTime::Seconds();
            ATerraVehicleActor* V = Terra->SpawnVehicle(static_cast<ETerraVehicle>(Type), Ground(*Terra, FVector(X, Y, 0.0) * 100.0, 0.1f), FMath::RadiansToDegrees(Yaw));
            UE_LOG(LogTerra, Display, TEXT("TERRA_VEHSPAWN %d: %.1f ms"), Type, 1000.0 * (FPlatformTime::Seconds() - Start));
            if (!V) { continue; }
            Party.Add(V);
            Climbs.Add({ Yaw, FVector::ZeroVector, 0.f, 0.f, Slope, bUp });
        }
        Time = 0.f;
        Step = 0;
        return;
    }
    if (Time < 2.f) { return; }
    for (int32 I = 0; I < Party.Num(); ++I)
    {
        FClimb& C = Climbs[I];
        if (Step == 0) { C.From = Party[I]->GetActorLocation(); }
        const FVector F = Party[I]->GetActorForwardVector();
        terra::VehicleInput In;
        const bool bBike = Type == int32(ETerraVehicle::DirtBike);
        const float Speed = Party[I]->Core()->Telemetry().speed;
        In.throttle = bBike ? FMath::Clamp((7.f - Speed) * 0.4f, 0.f, 1.f) : 1.f;
        In.steer = float(FMath::Clamp(2.0 * FMath::FindDeltaAngleRadians(FMath::Atan2(F.Y, F.X), C.Yaw), -1.0, 1.0));
        Party[I]->Core()->SetInput(In);
        C.Best = FMath::Max(C.Best, float(FVector::Dist2D(C.From, Party[I]->GetActorLocation())) * 0.01f);
        C.Tilt = FMath::Max(C.Tilt, FMath::RadiansToDegrees(float(FMath::Acos(FMath::Clamp(Party[I]->GetActorUpVector().Z, -1.0, 1.0)))));
    }
    Step = 1;
    if (Time < 10.f) { return; }
    for (int32 I = 0; I < Party.Num(); ++I)
    {
        const FClimb& C = Climbs[I];
        const bool bOk = C.Best > 4.f && C.Tilt < 50.f;
        bFailed |= !bOk;
        const terra::TerrainSample G = Terra->Terrain().Sample(float(C.From.X * 0.01), float(C.From.Y * 0.01));
        float Lip = 0.f; // height of the cutting edge above the ground
        for (const terra::PartPose& P : Party[I]->Core()->Parts())
        {
            if (P.part != terra::EPart::Bucket && P.part != terra::EPart::Blade) { continue; }
            const terra::Vec3 E = terra::Compose(Party[I]->Core()->ModelTransform(), P.local).ToWorld({ 1.25f, 0.f, -0.25f });
            Lip = E.z - Terra->Terrain().HeightAt(E.x, E.y);
        }
        UE_LOG(LogTerra, Display, TEXT("TERRA_VEHHILL %d: %s %.0f %%, %.1f m in 8 s, largest tilt %.0f deg, slip %.2f, soil %d moisture %.2f compaction %.2f, tool %.2f m up, load %.2f m3, at (%.0f, %.0f) %s"), Type, C.bUp ? TEXT("up") : TEXT("across"), C.Slope * 100.f, C.Best, C.Tilt,
               Party[I]->Core()->Telemetry().slip, int32(G.soil), G.moisture, G.compaction, Lip, Party[I]->Core()->Load().Total(), C.From.X * 0.01, C.From.Y * 0.01, bOk ? TEXT("ok") : TEXT("STUCK"));
        if (!bOk)
        {
            const terra::Transform M = Party[I]->Core()->ModelTransform();
            const terra::VehicleTelemetry Te = Party[I]->Core()->Telemetry();
            UE_LOG(LogTerra, Display, TEXT("TERRA_VEHHILL   gear %d, %.0f rpm, %.1f km/h, pitch %.1f, roll %.1f"), Te.gear, Te.rpm, Te.speed * 3.6f, FMath::RadiansToDegrees(Te.pitch), FMath::RadiansToDegrees(Te.roll));
            for (const terra::PartPose& P : Party[I]->Core()->Parts())
            {
                const terra::Vec3 W = M.ToWorld(P.local.pos);
                UE_LOG(LogTerra, Display, TEXT("TERRA_VEHHILL   part %d.%d at (%.2f, %.2f, %.2f), %.2f m above the ground, spin %.1f"), int32(P.part), P.index, P.local.pos.x, P.local.pos.y, P.local.pos.z, W.z - Terra->Terrain().HeightAt(W.x, W.y), P.spin);
            }
            uint32 Seen = 0;
            for (int32 K = 0; K < 720; ++K) // what stands around it, seen from outside
            {
                const float An = 2.f * UE_PI * float(K % 360) / 360.f, H = K < 360 ? 0.5f : 1.3f;
                const terra::Vec3 Out = M.ToWorld({ 7.f * FMath::Cos(An), 7.f * FMath::Sin(An), H }), In = M.ToWorld({ 0.f, 0.f, H });
                const terra::BodyHit Hit = Terra->Sim().Raycast(Out, (In - Out) * (1.f / 7.f), 7.f);
                if (!Hit.body || Hit.body == Seen) { continue; }
                Seen = Hit.body;
                const terra::BodyState S = Terra->Sim().GetState(Hit.body);
                const terra::Vec3 L = M.ToLocal(S.transform.pos);
                if (S.userTag != terra::TagVehicle) { UE_LOG(LogTerra, Display, TEXT("TERRA_VEHHILL   body tag %u, %.0f kg, centre at (%.2f, %.2f, %.2f)"), S.userTag, S.mass, L.x, L.y, L.z); }
            }
        }
        Party[I]->Destroy();
    }
    if (Party.Num() < 6) { bFailed = true; UE_LOG(LogTerra, Error, TEXT("TERRA_VEHHILL %d: only %d slopes found"), Type, Party.Num()); }
    Party.Reset();
    if (++Type <= FMath::Min(Last, 5)) { return; }
    UE_LOG(LogTerra, Display, TEXT("TERRA_VEHHILL %s"), bFailed ? TEXT("FAIL") : TEXT("PASS"));
    FPlatformMisc::RequestExitWithStatus(false, bFailed ? 1 : 0);
    Type = -1;
    Time = -1000.f;
}

void UTerraVehicleShots::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    UTerraWorldSubsystem* Terra = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!Terra || !Terra->IsRunning() || !Game || !PC || !PC->GetPawn()) { return; }
    if (GetWorld()->IsPaused()) { UGameplayStatics::SetGamePaused(this, false); return; }
    Time += DeltaTime;
    if (Type < 0)
    {
        if (Time < Settle) { return; }
        FParse::Value(FCommandLine::Get(), TEXT("TerraVehShots="), Folder);
        float Hour = 9.5f;
        FParse::Value(FCommandLine::Get(), TEXT("TerraVehHour="), Hour);
        Game->SetTimeOfDay(Hour);
        float Wet = 0.f;
        FParse::Value(FCommandLine::Get(), TEXT("TerraVehRain="), Wet); // mm per hour
        Game->SetWeather(Wet);
        Camera = GetWorld()->SpawnActor<ACameraActor>();
        Camera->GetCameraComponent()->SetFieldOfView(55.f);
        Camera->GetCameraComponent()->bConstrainAspectRatio = false;
        bDrive = FParse::Param(FCommandLine::Get(), TEXT("TerraVehDrive"));
        bHills = FParse::Param(FCommandLine::Get(), TEXT("TerraVehHills"));
        bCabs = FParse::Param(FCommandLine::Get(), TEXT("TerraVehCab"));
        bGrades = FParse::Param(FCommandLine::Get(), TEXT("TerraVehGrade"));
        bHolds = FParse::Param(FCommandLine::Get(), TEXT("TerraVehHold"));
        if (!bDrive && !bCabs && !bGrades && !bHolds) { PC->SetViewTarget(Camera); }
        Type = 0;
        if (FParse::Value(FCommandLine::Get(), TEXT("TerraVehOnly="), Type)) { Last = Type; }
        Vehicle = nullptr;
    }
    if (bHills) { Hills(); return; }
    if (!Vehicle)
    {
        const FVector Site = Depot(*Terra) + FVector(5800.0, 5000.0, 0.0);
        Vehicle = Terra->SpawnVehicle(static_cast<ETerraVehicle>(Type), Ground(*Terra, Site, 0.1f), 20.f);
        if (!Vehicle) { UE_LOG(LogTerra, Error, TEXT("TERRA_VEHSHOT could not spawn %d"), Type); FPlatformMisc::RequestExitWithStatus(false, 1); return; }
        if (Type == int32(ETerraVehicle::WheelLoader))
        {
            terra::SoilLoad Heap; // something to load
            Heap.volume[int32(terra::ESoil::Topsoil)] = 5.f;
            Heap.moisture = 0.3f;
            for (int32 I = 0; I < 3; ++I) { Terra->Terrain().Deposit(TerraUnits::ToCore(Ground(*Terra, Site + FRotator(0.f, 20.f, 0.f).Vector() * (900.0 + 60.0 * I), 0.f)), 2.f, Heap); }
        }
        View = -1;
        Time = 0.f;
        return;
    }
    if (bDrive) { Drive(DeltaTime); return; }
    if (bCabs) { Cabs(); return; }
    if (bGrades) { Grades(); return; }
    if (bHolds) { Holds(); return; }
    if (View < 0)
    {
        Pose();
        View = 0;
        Aim();
        View = -1;
        if (Time < Work) { return; }
        Vehicle->Core()->SetInput(terra::VehicleInput());
        View = 0;
        Time = 0.f;
        Frames = 0;
    }
    const int32 Stage = View > CabView ? TruckViews[View - NumViews].Stage : 0;
    if (Stage > 0)
    {
        if (StageShown != Stage) { StageShown = Stage; StageTime = 0.f; }
        StageTime += DeltaTime;
        terra::VehicleInput In;
        if (Stage == 1) { In.hydraulic[0] = StageTime < 14.f ? 1.f : 0.f; }
        else { In.hydraulic[0] = -1.f; In.steer = 1.f; In.throttle = StageTime > 9.f && StageTime < 14.f ? 0.25f : 0.f; }
        Vehicle->Core()->SetInput(In);
        if (StageTime < (Stage == 1 ? 10.f : 16.f)) { Time = 0.f; Frames = 0; }
    }
    Aim();
    ++Frames;
    if (!bShot && Time >= Hold)
    {
        const FString Name = FString::Printf(TEXT("%d_%s"), Type, View == CabView ? TEXT("cab") : (View > CabView ? TruckViews[View - NumViews].Name : Views[View].Name));
        UE_LOG(LogTerra, Display, TEXT("TERRA_VEHSHOT %s: %.1f ms, load %.2f m3"), *Name, 1000.f * Time / float(Frames), Vehicle->Core()->Load().Total());
        Save(Name);
        bShot = true;
    }
    if (!bShot || Time < Hold + 0.4f) { return; }
    bShot = false;
    Time = 0.f;
    Frames = 0;
    if (++View < (Type == int32(ETerraVehicle::ArticulatedTruck) ? NumTruckViews : NumViews)) { return; }
    View = -1;
    StageShown = 0;
    Vehicle->Destroy();
    Vehicle = nullptr;
    if (++Type > Last)
    {
        UE_LOG(LogTerra, Display, TEXT("TERRA_VEHSHOT done"));
        FPlatformMisc::RequestExitWithStatus(false, 0);
        Type = -1;
        Time = -1000.f;
    }
}
