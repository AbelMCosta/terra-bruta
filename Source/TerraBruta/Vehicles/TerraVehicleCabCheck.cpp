// -TerraVehCab: sits the player in each machine, works every control to both ends with real key presses and takes pictures from the seat.
#include "Vehicles/TerraVehicleShots.h"

#include "Character/TerraCharacter.h"
#include "Components/PoseableMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Game/TerraGameSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TerraWorldSubsystem.h"
#include "Vehicles/TerraVehicleActor.h"
#include "Vehicles/TerraVehicleParts.h"

static const TCHAR* const GiveNames[] = { TEXT("-"), TEXT("throttle"), TEXT("gas"), TEXT("brake"), TEXT("steer"), TEXT("tool 1"), TEXT("tool 2"), TEXT("tool 3"), TEXT("tool 4"), TEXT("left track"), TEXT("right track"), TEXT("door") };

void UTerraVehicleShots::Cabs()
{
    // One control after the other, then two at once while driving.
    struct FKeys { const TCHAR* Name; FKey A, B; };
    static const FKeys All[] = {
        { TEXT("W"), EKeys::W, EKeys::W }, { TEXT("W+A"), EKeys::W, EKeys::A }, { TEXT("W+D"), EKeys::W, EKeys::D }, { TEXT("S"), EKeys::S, EKeys::S }, { TEXT("Space"), EKeys::SpaceBar, EKeys::SpaceBar },
        { TEXT("Up"), EKeys::Up, EKeys::Up }, { TEXT("Down"), EKeys::Down, EKeys::Down }, { TEXT("Left"), EKeys::Left, EKeys::Left }, { TEXT("Right"), EKeys::Right, EKeys::Right },
        { TEXT("Q"), EKeys::Q, EKeys::Q }, { TEXT("E"), EKeys::E, EKeys::E }, { TEXT("Z"), EKeys::Z, EKeys::Z }, { TEXT("C"), EKeys::C, EKeys::C },
        { TEXT("W+Up"), EKeys::W, EKeys::Up }, { TEXT("S+Down"), EKeys::S, EKeys::Down }, { TEXT("D+Right"), EKeys::D, EKeys::Right } };
    constexpr float Hold = 0.9f;
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    auto Fail = [this](const TCHAR* Why) { bFailed = true; UE_LOG(LogTerra, Error, TEXT("TERRA_VEHCAB %d: %s"), Type, Why); };
    auto Next = [this] { ++Step; Time = 0.f; };
    const bool bNight = FParse::Param(FCommandLine::Get(), TEXT("TerraVehNight"));
    if (Step >= 1 && Step <= 7 && Time > 0.3f)
    {
        float Cm[4];
        Vehicle->MeasureHold(Cm);
        for (int32 I = 0; I < 4; ++I)
        {
            if (Cm[I] < 0.f) { MissAll[I] = 1.e3f; } // every machine has something for both hands and both feet
            Miss[I] = FMath::Max(Miss[I], Cm[I]);
            MissAll[I] = FMath::Max(MissAll[I], Cm[I]);
        }
        Travel.SetNumZeroed(Vehicle->Drawn()->Levers.Num());
        for (int32 I = 0; I < Travel.Num(); ++I) { Travel[I] = FMath::Max(Travel[I], Vehicle->LeverTurn(I)); }
        for (int32 I = 0; I < UE_ARRAY_COUNT(GiveNames); ++I) { Worked[I] = FMath::Max(Worked[I], Vehicle->Given01(I)); }
    }
    const auto Tell = [this](const TCHAR* What)
    {
        UE_LOG(LogTerra, Display, TEXT("TERRA_VEHCAB %d %-8s largest gap: left hand %.2f, right hand %.2f, left foot %.2f, right foot %.2f cm"), Type, What, Miss[0], Miss[1], Miss[2], Miss[3]);
        for (float& M : Miss) { M = 0.f; }
    };
    switch (Step)
    {
    case 0:
        if (Time < 1.f) { return; }
        if (!Vehicle->Enter(Cast<ATerraCharacter>(PC->GetPawn()))) { Fail(TEXT("could not get in")); }
        if (bNight) { Press(EKeys::L, true); }
        for (float& M : MissAll) { M = 0.f; }
        Travel.Reset();
        for (float& W : Worked) { W = 0.f; }
        Next();
        break;
    case 1: // at rest
        if (Time < 0.3f) { return; }
        Press(EKeys::L, false);
        Vehicle->LookInCab(Vehicle->CabPitch(), 0.f);
        if (Time < 1.8f) { return; }
        Save(FString::Printf(TEXT("%d_ahead"), Type));
        for (int32 I = 0; I < 4; ++I) { Miss[I] = MissAll[I] = 0.f; } // until now he was still walking up and climbing in
        Next();
        break;
    case 2:
        if (Time < 0.3f) { return; }
        Vehicle->LookInCab(-52.f, 0.f);
        if (Time < 1.5f) { return; }
        Save(FString::Printf(TEXT("%d_down"), Type));
        Tell(TEXT("rest"));
        KeyStep = 0;
        Next();
        break;
    case 3: // round the cab
    case 4:
        if (Time < 0.3f) { return; }
        Vehicle->LookInCab(-28.f, Step == 3 ? -75.f : 75.f);
        if (Time < 1.2f) { return; }
        Save(FString::Printf(TEXT("%d_%s"), Type, Step == 3 ? TEXT("left") : TEXT("right")));
        Tell(TEXT("aside"));
        Next();
        break;
    case 5:
    {
        if (Time < 0.3f) { return; }
        Vehicle->LookInCab(-30.f, 0.f);
        const FKeys& K = All[KeyStep];
        if (!bShot) { Press(K.A, true); if (K.B != K.A) { Press(K.B, true); } bShot = true; }
        if (Time < 0.3f + Hold) { return; }
        Press(K.A, false);
        if (K.B != K.A) { Press(K.B, false); }
        bShot = false;
        Tell(K.Name);
        Time = 0.f;
        if (++KeyStep >= UE_ARRAY_COUNT(All)) { Next(); }
        break;
    }
    case 6: // at work: driving, turning and moving the tool
        if (Type == int32(ETerraVehicle::WheelLoader)) // curl, fill, raise: the bucket has to stay level on the way up
        {
            static float Began = 0.f;
            const auto Angle = [this] { for (const terra::PartPose& P : Vehicle->Core()->Parts()) { if (P.part == terra::EPart::Bucket) { const terra::Vec3 Lip = P.local.rot.Rotate({ 1.f, 0.f, 0.f }); return FMath::RadiansToDegrees(FMath::Atan2(Lip.z, Lip.x)); } } return 0.f; };
            Vehicle->LookInCab(Vehicle->CabPitch(), 0.f);
            if (KeyStep < 100)
            {
                if (!bShot) { Press(EKeys::Left, true); bShot = true; }
                if (Time < 1.8f) { return; }
                Press(EKeys::Left, false);
                terra::SoilLoad Heap;
                Heap.volume[int32(terra::ESoil::Topsoil)] = 2.f;
                Heap.moisture = 0.3f;
                terra::AddLoad(*Vehicle->Core(), Heap);
                KeyStep = 100;
                bShot = false;
                Time = 0.f;
                return;
            }
            if (Time < 0.5f) { return; }
            if (!bShot) { Began = Angle(); Press(EKeys::Up, true); bShot = true; }
            if (Time < 4.5f) { return; }
            const float Off = FMath::Abs(FMath::FindDeltaAngleDegrees(Began, Angle()));
            UE_LOG(LogTerra, Display, TEXT("TERRA_VEHCAB %d raised with %.0f kg, bucket turned %.1f deg"), Type, Vehicle->Core()->Telemetry().loadMass, Off);
            if (Off > 3.f) { Fail(TEXT("the bucket did not stay level")); }
            Save(FString::Printf(TEXT("%d_work"), Type));
            Next();
            break;
        }
        if (!bShot) { Press(EKeys::W, true); Press(EKeys::D, true); Press(Type == int32(ETerraVehicle::Excavator) ? EKeys::Down : EKeys::Up, true); if (Type == int32(ETerraVehicle::Compactor)) { Press(EKeys::H, true); Press(EKeys::H, false); } bShot = true; }
        Vehicle->LookInCab(Vehicle->CabPitch(), 0.f);
        if (Time < 1.0f) { return; }
        Save(FString::Printf(TEXT("%d_work"), Type));
        Next();
        break;
    case 7:
        if (Time < 0.3f) { return; }
        Vehicle->LookInCab(-45.f, 0.f);
        if (Time < 0.9f) { return; }
        Save(FString::Printf(TEXT("%d_workdown"), Type));
        Next();
        break;
    case 8: // from outside: the light on the ground, the driver at the controls
        for (const FKey& K : { EKeys::W, EKeys::D, EKeys::Up, EKeys::Down }) { Press(K, false); }
        Vehicle->LookOutside(-15.f, 32.f, Vehicle->Drawn()->Orbit * 1.1f);
        if (Time < 1.6f) { return; }
        Save(FString::Printf(TEXT("%d_outside"), Type));
        Next();
        break;
    case 9: // the way up: yellow where a foot goes, red where a hand goes
    {
        if (Time < 0.3f) { return; }
        TArray<FVector> Treads, Rails;
        Vehicle->BoardingPoints(Treads, Rails);
        for (const FVector& Q : Treads) { DrawDebugSphere(GetWorld(), Q, 5.f, 10, FColor::Yellow, false, 0.f, SDPG_Foreground, 0.8f); }
        for (const FVector& Q : Rails) { DrawDebugSphere(GetWorld(), Q, 5.f, 10, FColor::Red, false, 0.f, SDPG_Foreground, 0.8f); }
        Vehicle->LookOutside(-7.f, 78.f, Vehicle->Drawn()->Orbit * 0.6f);
        if (Time < 1.6f) { return; }
        Save(FString::Printf(TEXT("%d_way"), Type), true);
        Next();
        break;
    }
    default:
        if (Time < 0.4f) { return; }
        bShot = false;
        Tell(TEXT("work"));
        for (int32 I = 0; I < Travel.Num(); ++I)
        {
            FString What;
            bool bIdle = false;
            for (const FTerraLever::FTurn& T : Vehicle->Drawn()->Levers[I]->Turns)
            {
                if (T.Give == ETerraGive::None || T.Give == ETerraGive::Door) { continue; }
                What += FString::Printf(TEXT("%s%s %.0f of %.0f deg"), What.IsEmpty() ? TEXT("") : TEXT(", "), GiveNames[int32(T.Give)], Worked[int32(T.Give)] * FMath::Abs(T.Angle), FMath::Abs(T.Angle));
                bIdle |= Worked[int32(T.Give)] < 0.9f;
            }
            UE_LOG(LogTerra, Display, TEXT("TERRA_VEHCAB %d lever %d drawn up to %.1f deg from rest: %s"), Type, I, Travel[I], What.IsEmpty() ? TEXT("fixed") : *What);
            if (!What.IsEmpty() && (bIdle || Travel[I] < 5.f)) { Fail(TEXT("a control does not go to its end")); }
        }
        for (float M : MissAll) { if (M > 1.5f) { Fail(TEXT("a hand or foot is more than 1.5 cm from its control")); break; } }
        UE_LOG(LogTerra, Display, TEXT("TERRA_VEHCAB %d screens: %.2f ms on average for one drawing"), Type, Vehicle->ScreenMs());
        Vehicle->Exit();
        Vehicle->Destroy();
        Vehicle = nullptr;
        Step = 0;
        if (++Type <= FMath::Min(Last, 5)) { return; }
        UE_LOG(LogTerra, Display, TEXT("TERRA_VEHCAB %s"), bFailed ? TEXT("FAIL") : TEXT("PASS"));
        FPlatformMisc::RequestExitWithStatus(false, bFailed ? 1 : 0);
        Type = -1;
        Time = -1000.f;
        break;
    }
}

// -TerraVehGrade: automatic levelling of the dozer with real key presses. Without stakes, handed back by the lever, then on a staked strip.
void UTerraVehicleShots::Grades()
{
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    const terra::ITerrain& Ground = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain();
    const auto Next = [this] { ++Step; Time = 0.f; bShot = false; };
    const auto Check = [this](bool bOk, const TCHAR* What) { UE_LOG(LogTerra, Display, TEXT("TERRA_VEHGRADE %s: %s"), bOk ? TEXT("ok  ") : TEXT("FAIL"), What); bFailed |= !bOk; };
    const auto Tap = [this](const FKey& K, float From) { if (Time >= From && Time < From + 0.2f) { Press(K, true); } else if (Time >= From + 0.2f && Time < From + 0.4f) { Press(K, false); } };
    terra::Vec3 Edge, Across, Point, Normal;
    if (Step > 0) { Vehicle->BladeEdge(Edge, Across); }
    const float Above = Edge.z - Ground.HeightAt(Edge.x, Edge.y);
    const auto Follow = [&](float After)
    {
        if (Time < After || !Vehicle->GradeAt(Edge, Point, Normal)) { return; }
        const float Off = Edge.z - (Point.z - (Normal.x * (Edge.x - Point.x) + Normal.y * (Edge.y - Point.y)) / Normal.z) - Vehicle->GradingState().Ease;
        Miss[0] = FMath::Max(Miss[0], FMath::Abs(Off));
        Miss[1] += FMath::Abs(Off);
        Miss[2] += 1.f;
        Miss[3] = FMath::Max(Miss[3], Vehicle->GradingState().Ease);
    };
    const auto Tell = [&](const TCHAR* What)
    {
        UE_LOG(LogTerra, Display, TEXT("TERRA_VEHGRADE %s: edge off the plane %.1f cm at most, %.1f cm on average, gave way up to %.0f cm"), What, Miss[0] * 100.f, 100.f * Miss[1] / FMath::Max(1.f, Miss[2]), Miss[3] * 100.f);
        Check(Miss[2] > 10.f && Miss[1] / FMath::Max(1.f, Miss[2]) < 0.03f && Miss[0] < 0.08f, TEXT("edge follows the plane"));
        for (float& M : Miss) { M = 0.f; }
    };
    const ETerraGrading Mode = Step > 0 ? Vehicle->GradingState().Mode : ETerraGrading::Off;
    switch (Step)
    {
    case 0:
        if (Time < 1.f) { return; }
        Game->ClearGradeStakes();
        if (!Vehicle->Enter(Cast<ATerraCharacter>(PC->GetPawn()))) { Check(false, TEXT("get in")); }
        Next();
        break;
    case 1: // blade a little into the ground
        Vehicle->LookInCab(-19.f, 0.f);
        Press(EKeys::Down, Above > -0.05f && Time < 5.f);
        if (Time < 5.f && Above > -0.05f) { return; }
        Press(EKeys::Down, false);
        Next();
        break;
    case 2: // no stakes: T holds the plane of the edge
        Tap(EKeys::T, 0.4f);
        if (Time < 1.f) { return; }
        Check(Mode == ETerraGrading::Hold, TEXT("T away from stakes holds the present plane"));
        Next();
        break;
    case 3:
        Press(EKeys::W, true);
        Follow(0.8f);
        if (Time > 2.5f && !bShot) { Save(TEXT("grade_hold")); bShot = true; }
        if (Time < 4.5f) { return; }
        Press(EKeys::W, false);
        Tell(TEXT("held plane"));
        Next();
        break;
    case 4: // fine adjustment, then the lever takes over
        for (float T : { 0.3f, 0.9f, 1.5f }) { Tap(EKeys::PageUp, T); }
        Tap(EKeys::Home, 2.1f);
        if (Time < 2.8f) { return; }
        Check(FMath::IsNearlyEqual(Vehicle->GradingState().Raise, 0.03f, 0.001f) && FMath::IsNearlyEqual(Vehicle->GradingState().Slope, 0.005f, 0.0001f), TEXT("three presses raise 3 cm, one gives 0.5 % of slope"));
        Next();
        break;
    case 5:
        Press(EKeys::Up, Time < 1.2f);
        if (Time < 1.5f) { return; }
        Check(Mode == ETerraGrading::Off, TEXT("moving the lever hands the blade back"));
        Check(Above > 0.1f, TEXT("the lever raises it"));
        Next();
        break;
    case 6: // back to where it began, then a strip of stakes ahead, 6 cm under the ground
        Press(EKeys::S, Time < 6.f);
        if (Time < 7.5f) { return; }
        {
            const terra::Vec3 F = Vehicle->Core()->ModelTransform().rot.Rotate({ 1.f, 0.f, 0.f });
            for (float X : { -2.f, 4.f, 10.f, 16.f, 22.f })
            {
                terra::Vec3 K = Edge + F * X;
                K.z = Ground.HeightAt(K.x, K.y) - 0.06f;
                Game->AddGradeStake(FTransform(FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(F.y, F.x)), 0.f), TerraUnits::ToUE(K)));
            }
        }
        Next();
        break;
    case 7:
        Tap(EKeys::T, 0.3f);
        if (Time < 2.5f) { return; }
        Check(Mode == ETerraGrading::Stakes, TEXT("T over the strip follows the stakes"));
        Next();
        break;
    case 8:
        Press(EKeys::W, true);
        Follow(1.f);
        if (Time > 2.8f && !bShot) { Save(TEXT("grade_stakes")); bShot = true; }
        if (Time < 6.f) { return; }
        Press(EKeys::W, false);
        Tell(TEXT("staked strip"));
        Next();
        break;
    case 9:
        Vehicle->LookOutside(-14.f, 30.f, 9.5f);
        if (Time < 1.8f) { return; }
        Save(TEXT("grade_outside"));
        Next();
        break;
    case 10:
        Tap(EKeys::T, 0.4f);
        if (Time < 1.2f) { return; }
        Check(Mode == ETerraGrading::Hold, TEXT("T again holds the present height"));
        Next();
        break;
    case 11:
        Tap(EKeys::T, 0.2f);
        if (Time < 1.f) { return; }
        Check(Mode == ETerraGrading::Off, TEXT("T once more switches it off"));
        Next();
        break;
    default:
        Game->ClearGradeStakes();
        UE_LOG(LogTerra, Display, TEXT("TERRA_VEHGRADE %s"), bFailed ? TEXT("FAIL") : TEXT("PASS"));
        FPlatformMisc::RequestExitWithStatus(false, bFailed ? 1 : 0);
        Type = -1;
        Time = -1000.f;
        break;
    }
}

// -TerraVehHold: does a hand jump on its lever? Every frame, hand and finger bones in the space of the lever: held still, lever worked, driven
// over rough ground, first from the seat and then from outside. Consecutive pictures of the still hand show what only the renderer does.
void UTerraVehicleShots::Holds()
{
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    static const TCHAR* const Bones[] = { TEXT("hand"), TEXT("lowerarm"), TEXT("index_02"), TEXT("middle_03"), TEXT("pinky_02"), TEXT("thumb_02"), TEXT("thumb_03") };
    constexpr int32 N = UE_ARRAY_COUNT(Bones);
    static const TCHAR* const Phases[] = { TEXT("still"), TEXT("lever"), TEXT("rough") };
    if (Step == 0)
    {
        if (Time < 1.f) { return; }
        if (!Vehicle->Enter(Cast<ATerraCharacter>(PC->GetPawn()))) { bFailed = true; }
        ++Step;
        Time = 0.f;
        return;
    }
    if (Step > 6)
    {
        UE_LOG(LogTerra, Display, TEXT("TERRA_VEHHOLD %s"), bFailed ? TEXT("FAIL") : TEXT("PASS"));
        FPlatformMisc::RequestExitWithStatus(false, bFailed ? 1 : 0);
        Type = -1;
        Time = -1000.f;
        return;
    }
    const int32 Phase = (Step - 1) % 3;
    const bool bInside = Step <= 3;
    if (bInside) { Vehicle->LookInCab(Vehicle->CabPitch(), 0.f); } else { Vehicle->LookOutside(-12.f, 60.f, 6.f); }
    const float Beat = FMath::Fmod(Time, 1.2f);
    Press(EKeys::Up, Phase == 1 && Beat < 0.5f);
    Press(EKeys::Down, Phase == 1 && Beat > 0.6f && Beat < 1.1f);
    Press(EKeys::W, Phase == 2);
    Press(EKeys::A, Phase == 2 && Beat < 0.4f);
    // A driver that was only just seated settles first.
    if (Time < 1.f) { HoldLast.Reset(); return; }
    UPoseableMeshComponent* Body = nullptr;
    TInlineComponentArray<UPoseableMeshComponent*> All(Vehicle->Driver());
    for (UPoseableMeshComponent* C : All) { if (C->GetBoneIndex(TEXT("index_02_l")) != INDEX_NONE) { Body = C; break; } }
    if (!Body) { UE_LOG(LogTerra, Error, TEXT("TERRA_VEHHOLD no hand to measure")); bFailed = true; Step = 7; return; }
    const bool bFirst = HoldLast.Num() == 0;
    if (bFirst) { HoldLast.SetNumZeroed(2 * N); HoldStep.SetNumZeroed(2 * N); HoldWorst.Init(0.f, 2 * N); HoldFrames = 0; }
    for (int32 S = 0; S < 2; ++S)
    {
        const FTransform Lever = Vehicle->LeverPose(Vehicle->Drawn()->Hands[S].Lever);
        for (int32 B = 0; B < N; ++B)
        {
            const FString Name = FString(Bones[B]) + (S == 0 ? TEXT("_l") : TEXT("_r"));
            const FVector Now = Lever.InverseTransformPosition(Body->GetBoneTransformByName(*Name, EBoneSpaces::WorldSpace).GetLocation());
            const int32 K = S * N + B;
            const FVector Move = Now - HoldLast[K];
            if (HoldFrames > 1) { HoldWorst[K] = FMath::Max(HoldWorst[K], float((Move - HoldStep[K]).Size())); } // a jump, not a steady movement
            HoldLast[K] = Now;
            HoldStep[K] = Move;
        }
    }
    ++HoldFrames;
    if (Phase == 0 && HoldFrames > 20 && HoldFrames <= 28) { Save(FString::Printf(TEXT("%d_hold%d_%d"), Type, Step, HoldFrames - 20)); }
    if (Time < 4.f) { return; }
    for (int32 S = 0; S < 2; ++S)
    {
        FString Line;
        for (int32 B = 0; B < N; ++B)
        {
            Line += FString::Printf(TEXT(" %s %.2f"), Bones[B], HoldWorst[S * N + B]);
            if (B != 1 && HoldWorst[S * N + B] > 0.3f) { bFailed = true; }
        }
        UE_LOG(LogTerra, Display, TEXT("TERRA_VEHHOLD %d %s %s %s hand, largest jump in one frame, cm:%s (%d frames)"), Type, bInside ? TEXT("inside") : TEXT("outside"), Phases[Phase], S == 0 ? TEXT("left") : TEXT("right"), *Line, HoldFrames);
    }
    HoldLast.Reset();
    ++Step;
    Time = 0.f;
}
