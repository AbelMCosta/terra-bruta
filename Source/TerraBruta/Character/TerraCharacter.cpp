// Movement from the core, animation inputs, cameras and seating.
#include "Character/TerraCharacter.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "TerraHumanComponent.h"
#include "TerraWorldSubsystem.h"
#include "UI/TerraUiSettings.h"
#include "Vehicles/TerraVehicleActor.h"

using terra::ECharMove;

namespace
{
constexpr float kTerraCharHalf = 90.f; // actor origin above the feet, cm
constexpr float kWalkToDoor = 0.55f, kClimbIn = 0.9f, kClimbDown = 0.9f, kStepsIn = 2.8f, kStepsDown = 2.8f, kGather = 0.14f; // s
}

ATerraCharacter::ATerraCharacter()
{
    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Root);
    Human = CreateDefaultSubobject<UTerraHumanComponent>(TEXT("Human"));
    Human->SetupAttachment(Root);
    Human->SetRelativeLocation(FVector(0.0, 0.0, -kTerraCharHalf));
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(Root);
    Camera->SetUsingAbsoluteLocation(true);
    Camera->SetUsingAbsoluteRotation(true);
    AutoPossessAI = EAutoPossessAI::Disabled;
}

void ATerraCharacter::BeginPlay()
{
    Super::BeginPlay();
    CamYaw = BodyYaw = GetActorRotation().Yaw;
    LastPlaced = GetActorLocation();
    ApplyLook(CurrentLook);
    if (UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>())
    {
        // Stepping right after the simulation keeps the character in phase with what it rides.
        SimHandle = World->OnSimulated.AddUObject(this, &ATerraCharacter::Simulated);
    }
}

void ATerraCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
    if (UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>())
    {
        World->OnSimulated.Remove(SimHandle);
    }
    Sim.Reset();
    Super::EndPlay(Reason);
}

void ATerraCharacter::ApplyLook(const FTerraCharacterLook& NewLook)
{
    CurrentLook = NewLook;
    Human->ApplyLook(NewLook);
    if (Sim) { Sim->SetBody(NewLook.Height, 62.f + 42.f * NewLook.Build); }
}

void ATerraCharacter::TeleportSim(const FVector& ActorLocation)
{
    if (Sim) { Sim->Teleport(TerraUnits::ToCore(ActorLocation - FVector(0.0, 0.0, kTerraCharHalf))); }
    LastPlaced = ActorLocation;
    StepLag = 0.f;
}

void ATerraCharacter::Simulated(float Dt)
{
    UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (!World || !World->IsRunning() || Dt <= 0.f) { return; }
    if (!Sim)
    {
        Sim = MakeUnique<terra::CharacterSim>(World->Sim());
        Sim->SetBody(CurrentLook.Height, 62.f + 42.f * CurrentLook.Build);
        TeleportSim(GetActorLocation());
    }
    if (Seat && !IsValid(Seat)) { SetSeated(nullptr); }
    if (!Seat) { TickOnFoot(Dt); } // seated: see RideSeat
    TickGrime(Dt);
    TickCamera(Dt);
}

void ATerraCharacter::TickOnFoot(float Dt)
{
    // Someone else moved the actor (load, respawn): follow it.
    if (FVector::DistSquared(GetActorLocation(), LastPlaced) > 4.0) { TeleportSim(GetActorLocation()); }

    const UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    const terra::ITerrain& Terrain = World->Terrain();
    const bool bControlled = IsPlayerControlled();

    const float Rad = FMath::DegreesToRadians(CamYaw);
    const FVector2D Forward(FMath::Cos(Rad), FMath::Sin(Rad)), Right(-Forward.Y, Forward.X);
    const FVector2D Wish = bControlled ? Forward * MoveInput.Y + Right * MoveInput.X : FVector2D::ZeroVector;
    terra::CharInput In;
    In.moveX = float(Wish.X);
    In.moveY = float(Wish.Y);
    In.run = bControlled && (bRunHeld || bRunToggle);
    In.crouch = bControlled && (bCrouchHeld || bCrouchToggle);
    // A heavy person gathers first: the jump leaves the ground a moment after the key.
    const bool bJumpWanted = bControlled && (bJumpHeld || bJumpLatch);
    bJumpLatch = false;
    const terra::CharState& Before = Sim->State();
    if (Gather < 0.f && bJumpWanted && !bJumpSpent && Before.mode == ECharMove::Ground && !Before.crouched) { Gather = 0.f; }
    bJumpSpent = bJumpWanted;
    In.jump = bJumpWanted && Gather < 0.f;
    if (Gather >= 0.f)
    {
        Gather += Dt;
        if (Gather >= kGather) { In.jump = true; Gather = -1.f; }
    }
    const float OldZ = Sim->State().pos.z;
    Sim->Step(Dt, In);
    const terra::CharState& S = Sim->State();

    CamYaw += FMath::RadiansToDegrees(S.carryYaw);
    BodyYaw += FMath::RadiansToDegrees(S.carryYaw);
    const bool bMoving = Wish.SizeSquared() > 0.04;
    if (bFirstPerson || S.mode == ECharMove::Swim || bMoving)
    {
        const float Want = (bFirstPerson || !bMoving) ? CamYaw : float(FMath::RadiansToDegrees(FMath::Atan2(Wish.Y, Wish.X)));
        if (S.mode != ECharMove::Mantle)
        {
            BodyYaw += FMath::FindDeltaAngleDegrees(BodyYaw, Want) * (1.f - FMath::Exp(-(bFirstPerson ? 20.f : 9.f) * Dt));
        }
    }

    // Steps up are eased so that the body does not pop.
    const float Rise = S.pos.z - OldZ;
    if (S.mode == ECharMove::Ground && Rise > 0.07f && Rise < 0.5f) { StepLag -= Rise * 100.f; }
    StepLag *= FMath::Exp(-12.f * Dt);

    const FVector Location = TerraUnits::ToUE(S.pos) + FVector(0.0, 0.0, kTerraCharHalf);
    SetActorLocationAndRotation(Location, FRotator(0.f, BodyYaw, 0.f));
    LastPlaced = Location;
    Human->SetRelativeLocationAndRotation(FVector(0.0, 0.0, -kTerraCharHalf - S.sink * 100.0 + StepLag), FRotator::ZeroRotator);

    // Feet find the terrain under themselves, except on machines and rocks.
    if (S.groundBody == 0 && S.mode == ECharMove::Ground)
    {
        const float FeetZ = S.pos.z;
        const terra::ITerrain* Soil = &Terrain;
        Human->Ground = [Soil, FeetZ](const FVector& World, float& Height, FVector& Normal)
        {
            const terra::TerrainSample T = Soil->Sample(float(World.X * 0.01), float(World.Y * 0.01));
            Height = T.height - FeetZ;
            Normal = TerraUnits::DirToUE(T.normal);
            return true;
        };
    }
    else
    {
        // A flat floor: planted feet do not slide on rocks or decks either.
        Human->Ground = S.mode == ECharMove::Ground
            ? FTerraGroundFn([](const FVector&, float& Height, FVector& Normal) { Height = 0.f; Normal = FVector::UpVector; return true; })
            : FTerraGroundFn();
    }

    // Animation inputs in the body frame.
    const FQuat Body = FRotator(0.f, BodyYaw, 0.f).Quaternion();
    FTerraAnimInput A;
    switch (S.mode)
    {
    case ECharMove::Air: A.Pose = ETerraPose::Air; break;
    case ECharMove::Slide: A.Pose = ETerraPose::Slide; break;
    case ECharMove::Swim: A.Pose = ETerraPose::Swim; break;
    case ECharMove::Climb: A.Pose = ETerraPose::Climb; break;
    case ECharMove::Mantle: A.Pose = ETerraPose::Mantle; break;
    default: A.Pose = ETerraPose::Ground; break;
    }
    const FVector Vel = Body.UnrotateVector(TerraUnits::DirToUE(S.vel));
    A.LocalVel = FVector2f(float(Vel.X), float(Vel.Y));
    A.bCrouch = S.crouched;
    A.VerticalSpeed = S.vel.z;
    A.Mantle = S.mantle;
    A.MantleHeight = S.mantleHeight;
    if (S.landings != SeenLandings) { SeenLandings = S.landings; A.LandSeverity = S.severity; }
    const FVector Normal = Body.UnrotateVector(TerraUnits::DirToUE(S.groundNormal));
    if (S.mode == ECharMove::Ground) { A.SlopePitch = FMath::Asin(FMath::Clamp(float(-Normal.X), -1.f, 1.f)); }
    if (S.mode == ECharMove::Ground && S.groundBody == 0)
    {
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const FVector Foot = Location + Body.RotateVector(FVector(0.0, Side == 0 ? -11.5 : 11.5, 0.0));
            const terra::TerrainSample T = Terrain.Sample(float(Foot.X * 0.01), float(Foot.Y * 0.01));
            A.FootGround[Side] = FMath::Clamp((T.height - S.pos.z) / Human->BodyScale(), -0.35f, 0.35f);
            A.FootNormal[Side] = FVector3f(Body.UnrotateVector(TerraUnits::DirToUE(T.normal)));
        }
    }
    else
    {
        A.FootNormal[0] = A.FootNormal[1] = FVector3f(Normal);
    }
    const FRotator Aim(CamPitch, CamYaw, 0.f);
    A.LookDir = FVector3f(Body.UnrotateVector(Aim.Vector()));
    A.Sink = S.mode == ECharMove::Ground ? S.sink : 0.f;
    A.Gather = Gather >= 0.f ? FMath::SmoothStep(0.f, 1.f, Gather / kGather) : 0.f;
    if (Alighting >= 0.f)
    {
        TickAlighting(Dt);
        if (Alighting >= 0.f)
        {
            A = FTerraAnimInput();
            A.Pose = ETerraPose::Mantle;
            A.Mantle = 1.f - Alighting / (Steps.Num() > 0 ? kStepsDown : kClimbDown);
            A.MantleHeight = FMath::Clamp(float(AlightFrom.Z - GetActorLocation().Z + kTerraCharHalf) * 0.01f, 0.4f, 1.6f);
            const float T = Alighting / (Steps.Num() > 0 ? kStepsDown : kClimbDown);
            const float LastT = (Alighting - Dt) / (Steps.Num() > 0 ? kStepsDown : kClimbDown);
            if (Steps.Num() > 0 && ((T >= 0.2f && LastT < 0.2f) || (T >= 0.8f && LastT < 0.8f))) { Human->BlendFromCurrent(0.18f); }
            if (Steps.Num() > 0 && (T < 0.2f || T >= 0.8f))
            {
                // Between seat and door ducking, and from the last tread to where one stands: on foot.
                A.Pose = ETerraPose::Ground;
                A.bCrouch = T < 0.13f;
                const FVector Way = T < 0.2f ? FVector(ClimbOut * 90.0) : FVector(GetActorLocation() - ClimbStand);
                const float Part = T < 0.2f ? T / 0.2f : (T - 0.8f) / 0.2f;
                const FVector Walk = Way.GetSafeNormal2D() * FMath::Min(2.0, Way.Size2D() * 0.01 / (0.2 * kStepsDown)) * 1.5 * FMath::Sin(UE_PI * Part);
                const FVector Local = Human->GetComponentTransform().InverseTransformVectorNoScale(Walk);
                A.LocalVel = FVector2f(float(Local.X), float(Local.Y));
            }
            if (Steps.Num() > 0 && T >= 0.2f && T < 0.8f)
            {
                // Back to the machine's steps, the same way down, facing it.
                FVector Feet;
                const float U = 1.f - (T - 0.2f) / 0.6f;
                Human->Ground = nullptr;
                ClimbSteps(U, ClimbStand, ClimbOut, Feet, A);
                ClimbLimbs(U, ClimbStand, ClimbOut, A);
            }
        }
    }
    Human->Animate(A, Dt);
}

namespace
{
// The way up is N + 1 moves, one limb at a time: foot (m & 1) goes to tread m while the body rises onto the other foot, then the
// hand on that side takes the next place on its rail. Everything is a function of how far up (0..1), so climbing down is the same backwards.
struct FClimbAt
{
    const TArray<FVector>& Steps;
    FVector Stand, Out, Right;

    // Level -1 is the ground; a foot stands a little to its side of the middle of the tread.
    FVector Tread(int32 Level) const { return (Level < 0 ? Stand : Steps[FMath::Min(Level, Steps.Num() - 1)]) + Out * 6.0; }
    static float Ramp(float F, float From, float To) { return FMath::SmoothStep(0.f, 1.f, FMath::Clamp((F - From) / (To - From), 0.f, 1.f)); }
    // Where the body stands (its feet's origin) when move M starts: between the two planted feet, no higher than the lower one.
    FVector Rest(int32 M) const
    {
        const FVector Low = Tread(M - 2), High = Tread(M - 1);
        // Treads straight above one another leave no room for the knees: further out there.
        const double Steep = 1.0 - FMath::Clamp(FVector::Dist2D(Low, High) / 25.0, 0.0, 1.0);
        FVector At = (Low + High) * 0.5 + Out * (14.0 + (M > 0 ? 12.0 * Steep : 0.0));
        At.Z = Low.Z - (M > 0 ? 8.0 + 2.0 * Steep : 0.0); // knees a little bent, so that the boots reach
        return At;
    }
    void Move(float U, int32& M, float& F) const
    {
        const float Q = FMath::Clamp(U, 0.f, 1.f) * (Steps.Num() + 1);
        M = FMath::Min(FMath::FloorToInt32(Q), Steps.Num());
        F = Q - M;
    }
    FVector Body(float U) const
    {
        int32 M; float F;
        Move(U, M, F);
        // The weight goes over the foot that stays.
        const double Over = ((M + 1) & 1) == 0 ? -1.0 : 1.0;
        return FMath::Lerp(Rest(M), Rest(M + 1), double(Ramp(F, 0.15f, 0.9f))) + Right * (Over * 7.0 * FMath::Sin(UE_PI * F));
    }
    FVector Foot(float U, int32 Side) const
    {
        int32 M; float F;
        Move(U, M, F);
        const FVector Aside = Right * (Side == 0 ? -11.0 : 11.0);
        if ((M & 1) != Side)
        {
            // Planted: on the last tread this foot took.
            return Tread(FMath::Max(M - 1, -1)) + Aside;
        }
        const float P = Ramp(F, 0.f, 0.65f);
        const double Arc = FMath::Sin(UE_PI * P);
        return FMath::Lerp(Tread(FMath::Max(M - 2, -1)), Tread(M), double(P)) + Aside + Out * (9.0 * Arc) + FVector(0.0, 0.0, 9.0 * Arc);
    }
    // The place on this side's rail that suits the body after move M.
    const FVector* Grip(const TArray<FVector>& Holds, int32 M, int32 Side) const
    {
        const double Y = Side == 0 ? -1.0 : 1.0;
        const FVector At = Rest(M + 1), Shoulder = At + Right * (Y * 19.0) + FVector(0.0, 0.0, 142.0);
        const FVector Wish = Shoulder - Out * 25.0 - FVector(0.0, 0.0, 17.0);
        const FVector* Best = nullptr;
        double Nearest = TNumericLimits<double>::Max();
        for (const FVector& H : Holds)
        {
            const double Aside = FVector::DotProduct(H - At, Right) * Y;
            if (Aside < 8.0 || Aside > 66.0 || FVector::Dist(H, Shoulder) > 85.0) { continue; }
            const double D = FVector::DistSquared(H, Wish);
            if (D < Nearest) { Nearest = D; Best = &H; }
        }
        return Best;
    }
};
}

// The body rises over the foot that carries it.
void ATerraCharacter::ClimbSteps(float U, const FVector& Stand, const FVector& Out, FVector& Feet, FTerraAnimInput& A) const
{
    const FClimbAt C{Steps, Stand, Out, FVector::CrossProduct(Out, FVector::UpVector)};
    Feet = C.Body(U);
    A = FTerraAnimInput();
    A.Pose = ETerraPose::Ground;
    A.ClimbLean = 0.3f * FMath::Sin(UE_PI * FMath::Clamp(U, 0.f, 1.f) * 0.9f + 0.15f); // towards the machine
}

// Each foot on its tread and each hand on its rail; after the body has been placed.
void ATerraCharacter::ClimbLimbs(float U, const FVector& Stand, const FVector& Out, FTerraAnimInput& A) const
{
    const FTransform Here = Human->GetComponentTransform();
    const FClimbAt C{Steps, Stand, Out, FVector::CrossProduct(Out, FVector::UpVector)}; // the climber faces the machine
    auto Set = [&](FTerraSeatTouch& T, const FVector& World, const FVector& Along, const FVector& Palm)
    {
        T.bUsed = true;
        T.Pos = FVector3f((Here.InverseTransformPosition(World) - Human->HipOffset()) * 0.01);
        T.Along = FVector3f(Here.InverseTransformVectorNoScale(Along));
        T.Palm = FVector3f(Here.InverseTransformVectorNoScale(Palm));
    };
    int32 M; float F;
    C.Move(U, M, F);
    for (int32 I = 0; I < 2; ++I)
    {
        const double Y = I == 0 ? -1.0 : 1.0;
        Set(A.SeatFeet[I], C.Foot(U, I), -Out, -FVector::UpVector);
        // One hand a move, once its foot is down; the other keeps its hold.
        const bool bMoving = (M & 1) == I;
        const int32 Last = bMoving ? M - 2 : M - 1;
        const FVector* From = C.Grip(Holds, Last, I);
        const FVector* To = bMoving ? C.Grip(Holds, M, I) : From;
        const float P = FClimbAt::Ramp(F, 0.65f, 1.f);
        if (!From && !To) { continue; }
        const FVector At = From && To ? FMath::Lerp(*From, *To, double(P)) + Out * (7.0 * FMath::Sin(UE_PI * P)) : (P < 0.5f && From ? *From : (To ? *To : *From));
        Set(A.SeatHands[I], At, -Out, -C.Right * Y * 0.7 - FVector::UpVector * 0.7);
    }
}
void ATerraCharacter::TickAlighting(float Dt)
{
    Alighting += Dt;
    if (Alighting >= (Steps.Num() > 0 ? kStepsDown : kClimbDown) || !MoveInput.IsNearlyZero() || bJumpHeld)
    {
        Alighting = -1.f;
        Human->SetRelativeRotation(FRotator::ZeroRotator);
        Human->BlendFromCurrent(0.2f);
        return;
    }
    const float U = FMath::SmoothStep(0.f, 1.f, Alighting / (Steps.Num() > 0 ? kStepsDown : kClimbDown));
    if (LeftSeat.IsValid() && U < 0.7f) { LeftSeat->HoldDoor(); }
    const FVector Down = Human->GetComponentLocation();
    if (Steps.Num() > 0)
    {
        // Out of the seat to the door, down the steps, then over to where one stands.
        const float T = Alighting / (Steps.Num() > 0 ? kStepsDown : kClimbDown), Faces = float((-ClimbOut).Rotation().Yaw);
        FVector Feet;
        FTerraAnimInput Unused;
        ClimbSteps(1.f - FMath::Clamp((T - 0.2f) / 0.6f, 0.f, 1.f), ClimbStand, ClimbOut, Feet, Unused);
        if (T < 0.2f) { Feet = FMath::Lerp(AlightFrom, Feet, double(FMath::SmoothStep(0.f, 0.2f, T))); }
        if (T > 0.8f) { Feet = FMath::Lerp(ClimbStand, Down, double(FMath::SmoothStep(0.8f, 1.f, T))); }
        float Yaw = AlightYaw + FMath::FindDeltaAngleDegrees(AlightYaw, Faces) * FMath::SmoothStep(0.f, 0.25f, T);
        Yaw += FMath::FindDeltaAngleDegrees(Yaw, BodyYaw) * FMath::SmoothStep(0.75f, 1.f, T);
        Human->SetWorldLocationAndRotation(Feet, FRotator(0.f, Yaw, 0.f));
        return;
    }
    Human->SetWorldLocationAndRotation(FMath::Lerp(AlightFrom, Down, double(U)) + FVector(0.0, 0.0, 30.0 * FMath::Sin(UE_PI * U)),
        FRotator(0.f, AlightYaw + FMath::FindDeltaAngleDegrees(AlightYaw, BodyYaw) * U, 0.f));
}

void ATerraCharacter::TickBoarding(float Dt)
{
    Boarding += Dt;
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    bool bDone = Boarding >= kWalkToDoor + (Steps.Num() > 0 ? kStepsIn : kClimbIn) || !Seat->Core();
    if (PC)
    {
        // Any key or click skips; a cab camera sits where the body would pass, so no show there.
        bDone |= Boarding > 0.15f && PC->WasInputKeyJustPressed(EKeys::AnyKey);
        const FVector HeadSeated = Seat->SeatTransform().TransformPosition(FVector(0.0, 0.0, 70.0));
        bDone |= PC->PlayerCameraManager && Boarding > 0.05f &&
                 FVector::DistSquared(PC->PlayerCameraManager->GetCameraLocation(), HeadSeated) < FMath::Square(80.0);
    }
    if (bDone)
    {
        Boarding = -1.f;
        Human->BlendFromCurrent(0.3f);
        Human->SetRelativeRotation(FRotator::ZeroRotator);
        TickSeated(Dt);
        return;
    }

    // Opened from the ground, before the body is in its way.
    if (Boarding > 0.4f * kWalkToDoor) { Seat->HoldDoor(); }
    const UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    const FTransform Hips = Seat->SeatTransform();
    const FVector Final = Hips.GetLocation() - Hips.GetRotation().RotateVector(Human->HipOffset());
    const float SeatYaw = Hips.Rotator().Yaw;
    const terra::IVehicle* Core = Seat->Core();
    FVector Door = TerraUnits::ToUE(Core->ModelTransform().ToWorld(Core->ExitLocal()));
    // Stand close to the machine: part of the way from the exit point towards the seat.
    Door = FMath::Lerp(Door, FVector(Final.X, Final.Y, Door.Z), 0.3);
    if (Steps.Num() > 0) { Door = ClimbStand; }
    Door.Z = World->Terrain().HeightAt(float(Door.X * 0.01), float(Door.Y * 0.01)) * 100.f;

    FTerraAnimInput A;
    FVector Feet;
    float Yaw;
    if (Boarding < kWalkToDoor)
    {
        const float U = Boarding / kWalkToDoor;
        Feet = FMath::Lerp(BoardFrom, Door, double(FMath::SmoothStep(0.f, 1.f, U)));
        Feet.Z = World->Terrain().HeightAt(float(Feet.X * 0.01), float(Feet.Y * 0.01)) * 100.f;
        const FVector Way = Door - BoardFrom;
        const float Heading = Way.Size2D() > 20.0 ? float(Way.Rotation().Yaw) : SeatYaw;
        Yaw = BoardYaw + FMath::FindDeltaAngleDegrees(BoardYaw, Heading) * FMath::Min(1.f, U * 3.f);
        const float Speed = FMath::Min(4.5f, float(Way.Size2D()) * 0.01f / kWalkToDoor * 1.5f * FMath::Sin(UE_PI * FMath::Clamp(U, 0.08f, 0.92f)));
        A.LocalVel = FVector2f(Speed, 0.f);
        const terra::ITerrain* Soil = &World->Terrain();
        const float FeetZ = float(Feet.Z) * 0.01f;
        Human->Ground = [Soil, FeetZ](const FVector& At, float& Height, FVector& Normal)
        {
            const terra::TerrainSample T = Soil->Sample(float(At.X * 0.01), float(At.Y * 0.01));
            Height = T.height - FeetZ;
            Normal = TerraUnits::DirToUE(T.normal);
            return true;
        };
    }
    else if (Steps.Num() > 0)
    {
        const float U = (Boarding - kWalkToDoor) / (Steps.Num() > 0 ? kStepsIn : kClimbIn);
        const float Climb = FMath::Min(1.f, U / 0.75f), In = FMath::SmoothStep(0.75f, 1.f, U);
        ClimbSteps(Climb, Door, ClimbOut, Feet, A);
        Feet = FMath::Lerp(Feet, Final, double(In));
        const FVector Way = Door - BoardFrom;
        const float Faces = float((-ClimbOut).Rotation().Yaw), Heading = Way.Size2D() > 20.0 ? float(Way.Rotation().Yaw) : Faces;
        Yaw = Heading + FMath::FindDeltaAngleDegrees(Heading, Faces) * FMath::Min(1.f, U * 5.f);
        Yaw += FMath::FindDeltaAngleDegrees(Yaw, SeatYaw) * In;
        if (In > 0.f)
        {
            A.LocalVel = FVector2f(0.8f * FMath::Sin(UE_PI * In), 0.f); // steps in through the door, ducking
            A.bCrouch = In > 0.35f;
        }
        Human->Ground = nullptr;
    }
    else
    {
        const float U = (Boarding - kWalkToDoor) / (Steps.Num() > 0 ? kStepsIn : kClimbIn);
        const float E = FMath::SmoothStep(0.f, 1.f, U);
        Feet = FMath::Lerp(Door, Final, double(E));
        Feet.Z = FMath::Lerp(Door.Z, Final.Z, double(FMath::SmoothStep(0.f, 0.8f, U))) + 25.0 * FMath::Sin(UE_PI * E);
        const FVector Way = Door - BoardFrom;
        const float Heading = Way.Size2D() > 20.0 ? float(Way.Rotation().Yaw) : SeatYaw;
        Yaw = Heading + FMath::FindDeltaAngleDegrees(Heading, SeatYaw) * E;
        A.Pose = ETerraPose::Mantle;
        A.Mantle = U;
        A.MantleHeight = FMath::Clamp(float(Final.Z - Door.Z) * 0.01f, 0.4f, 1.6f);
        Human->Ground = nullptr;
    }
    SetActorLocationAndRotation(Feet + FVector(0.0, 0.0, kTerraCharHalf), FRotator(0.f, Yaw, 0.f));
    Human->SetRelativeLocationAndRotation(FVector(0.0, 0.0, -kTerraCharHalf), FRotator::ZeroRotator);
    LastPlaced = GetActorLocation();
    if (Steps.Num() > 0 && Boarding >= kWalkToDoor && Boarding < kWalkToDoor + (Steps.Num() > 0 ? kStepsIn : kClimbIn) * 0.75f)
    {
        ClimbLimbs((Boarding - kWalkToDoor) / ((Steps.Num() > 0 ? kStepsIn : kClimbIn) * 0.75f), Door, ClimbOut, A);
    }
    Human->Animate(A, Dt);
}

void ATerraCharacter::SetSeated(ATerraVehicleActor* Vehicle)
{
    if (Vehicle == Seat) { return; }
    ATerraVehicleActor* Old = Seat;
    Seat = Vehicle;
    MoveInput = StickLook = FVector2D::ZeroVector;
    bRunHeld = bCrouchHeld = bCrouchToggle = bJumpHeld = bJumpLatch = false;
    Human->SetRelativeRotation(FRotator::ZeroRotator);
    // The way in: the machine's own steps and rails, if the first tread is by the door.
    Steps.Reset();
    Holds.Reset();
    ATerraVehicleActor* Boarded = Vehicle ? Vehicle : Old;
    const UTerraWorldSubsystem* Soil = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    const IConsoleVariable* New = IConsoleManager::Get().FindConsoleVariable(TEXT("terra.Mocap"));
    if (New && New->GetInt() != 0 && IsValid(Boarded) && Boarded->Core() && Soil && Soil->IsRunning())
    {
        Boarded->BoardingPoints(Steps, Holds);
        const terra::IVehicle* Core = Boarded->Core();
        const FVector Door = TerraUnits::ToUE(Core->ModelTransform().ToWorld(Core->ExitLocal()));
        if (Steps.Num() > 0 && FVector::Dist2D(Steps[0], Door) < 250.0)
        {
            ClimbOut = (Door - Boarded->SeatTransform().GetLocation()).GetSafeNormal2D();
            ClimbStand = Steps[0] + ClimbOut * 35.0;
            ClimbStand.Z = Soil->Terrain().HeightAt(float(ClimbStand.X * 0.01), float(ClimbStand.Y * 0.01)) * 100.f;
        }
        else { Steps.Reset(); }
    }
    if (Seat)
    {
        Alighting = -1.f;
        const IConsoleVariable* Captured = IConsoleManager::Get().FindConsoleVariable(TEXT("terra.Mocap"));
        if (!Old && Sim && Captured && Captured->GetInt() != 0)
        {
            Boarding = 0.f;
            BoardFrom = GetActorLocation() - FVector(0.0, 0.0, kTerraCharHalf);
            BoardYaw = GetActorRotation().Yaw;
        }
        return;
    }
    Boarding = -1.f;
    Alighting = 0.f;
    LeftSeat = Old;
    AlightFrom = Human->GetComponentLocation();
    AlightYaw = Human->GetComponentRotation().Yaw;
    Human->BlendFromCurrent(0.3f);

    // Step out beside the machine.
    FVector Exit = GetActorLocation() + GetActorRightVector() * 250.0;
    float Yaw = GetActorRotation().Yaw;
    if (IsValid(Old))
    {
        if (const terra::IVehicle* Core = Old->Core())
        {
            const terra::Transform Model = Core->ModelTransform();
            Exit = TerraUnits::ToUE(Model.ToWorld(Core->ExitLocal())) + FVector(0.0, 0.0, kTerraCharHalf + 10.0);
        }
        Yaw = Old->SeatTransform().Rotator().Yaw;
    }
    const UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (World && World->IsRunning())
    {
        const float Ground = World->Terrain().HeightAt(float(Exit.X * 0.01), float(Exit.Y * 0.01)) * 100.f;
        Exit.Z = FMath::Max(Exit.Z, double(Ground + kTerraCharHalf + 5.f));
    }
    CamYaw = BodyYaw = Yaw;
    SetActorLocationAndRotation(Exit, FRotator(0.f, Yaw, 0.f));
    Human->SetRelativeLocation(FVector(0.0, 0.0, -kTerraCharHalf));
    TeleportSim(Exit);
    Human->SetWorldLocation(AlightFrom); // the body is still in the seat until the climbing down starts
}

void ATerraCharacter::RideSeat(float Dt)
{
    if (Boarding >= 0.f) { TickBoarding(Dt); }
    else { TickSeated(Dt); }
}

void ATerraCharacter::TickSeated(float Dt)
{
    const FTransform Hips = Seat->SeatTransform();
    const FQuat Rot = Hips.GetRotation();
    Human->SetRelativeLocation(FVector(0.0, 0.0, -kTerraCharHalf));
    const FVector Origin = Hips.GetLocation() - Rot.RotateVector(Human->HipOffset() + FVector(0.0, 0.0, -kTerraCharHalf));
    SetActorLocationAndRotation(Origin, Rot);
    LastPlaced = Origin;
    BodyYaw = Rot.Rotator().Yaw;

    FTerraAnimInput A;
    A.Pose = ETerraPose::Seated;
    if (Seat->VehicleType == ETerraVehicle::DirtBike)
    {
        A.SeatHand = FVector3f(0.52f, 0.34f, 0.27f);
        A.SeatFoot = FVector3f(0.10f, 0.20f, -0.46f);
        A.SeatLean = 0.47f;
        A.SeatElbows = 1.f;
    }
    Seat->Touch(A.SeatHands, A.SeatFeet);
    if (const terra::IVehicle* Core = Seat->Core())
    {
        const terra::VehicleTelemetry T = Core->Telemetry();
        const bool bBars = Seat->VehicleType == ETerraVehicle::DirtBike;
        A.SeatLean += FMath::Clamp(-T.pitch * 0.3f, bBars ? -0.05f : -0.2f, 0.2f);
        if (bBars) { A.SeatLean += 0.25f * FMath::Abs(A.SeatHands[1].Pos.X - A.SeatHands[0].Pos.X); } // follows the outer end of the turned bars
    }
    // The driver glances where the vehicle camera looks.
    if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
    {
        if (PC->PlayerCameraManager)
        {
            A.LookDir = FVector3f(Rot.UnrotateVector(PC->PlayerCameraManager->GetCameraRotation().Vector()));
        }
    }
    Human->Animate(A, Dt);
}

void ATerraCharacter::TickGrime(float Dt)
{
    const UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    const terra::CharState& S = Sim->State();
    float Rain = World->Terrain().Rain();
    if (!Seat)
    {
        const float Speed = terra::Length(S.vel);
        const float Mud = S.sink + (S.moisture > 0.5f ? 0.04f : 0.008f);
        if (S.mode == ECharMove::Ground && S.groundBody == 0) { Dirt += Mud * Speed * Dt * 0.05f; }
        if (S.mode == ECharMove::Slide || S.mode == ECharMove::Climb) { Dirt += Dt * 0.08f; }
        if (S.waterDepth > 0.25f)
        {
            Wet += Dt * S.waterDepth;
            Dirt -= Dt * 0.06f * S.waterDepth; // washes off
        }
    }
    else { Rain = 0.f; } // cabs keep the rain out
    Wet += Dt * Rain * 0.0012f - (Rain > 0.f ? 0.f : Dt * 0.008f);
    Dirt = FMath::Clamp(Dirt, 0.f, 1.f);
    Wet = FMath::Clamp(Wet, 0.f, 1.f);
    Human->SetGrime(Dirt, Wet);
}

void ATerraCharacter::TickCamera(float Dt)
{
    const UTerraUiSettings& Ui = UTerraUiSettings::Get();
    Camera->SetFieldOfView(Ui.FieldOfView);
    CamYaw += float(StickLook.X) * 170.f * Ui.LookSensitivity * Dt;
    CamPitch += float(StickLook.Y) * 110.f * Ui.LookSensitivity * Dt * (Ui.bInvertY ? -1.f : 1.f);
    CamPitch = FMath::Clamp(CamPitch, -80.f, 80.f);
    const FRotator Aim(CamPitch, CamYaw, 0.f);
    if (AController* C = GetController()) { C->SetControlRotation(Aim); }

    if (!Seat)
    {
        if (bFirstPerson)
        {
            // Eyes at their natural height, steady: only a slight bob with the steps. Looking down moves them
            // forward, past the chest, so that hands, legs and boots come into view.
            const terra::CharState& S = Sim->State();
            FVector Eye = Human->EyeLocation();
            if (Alighting < 0.f && (S.mode == ECharMove::Ground || S.mode == ECharMove::Air))
            {
                const double Want = S.pos.z * 100.0 + (S.height - 0.11) * 100.0 - S.sink * 100.0 + StepLag;
                EyeZ = FMath::Abs(Want - EyeZ) > 60.0 ? float(Want) : float(Want + (EyeZ - Want) * FMath::Exp(-18.f * Dt));
                const float Down = FMath::Clamp(-CamPitch / 65.f, 0.f, 1.f);
                const float Step = Human->Motion().Phase * 2.f * UE_PI, Gait = Human->Motion().Moving;
                const FRotationMatrix Body(FRotator(0.f, BodyYaw, 0.f));
                Eye = TerraUnits::ToUE(S.pos) + Body.GetScaledAxis(EAxis::X) * (10.0 + 12.0 * Down) +
                      Body.GetScaledAxis(EAxis::Y) * (0.7 * Gait * FMath::Sin(Step));
                Eye.Z = EyeZ + 1.4 * Gait * FMath::Cos(2.f * Step);
            }
            Camera->SetWorldLocationAndRotation(Eye, Aim);
        }
        else
        {
            const terra::CharState& S = Sim->State();
            const FVector Pivot = TerraUnits::ToUE(S.pos) + FVector(0.0, 0.0, S.height * 88.f) +
                                  FRotationMatrix(Aim).GetScaledAxis(EAxis::Y) * 35.0;
            const FVector Back = -Aim.Vector();
            const terra::BodyHit Hit = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Sim().Raycast(
                TerraUnits::ToCore(Pivot), TerraUnits::DirToCore(Back), CamDistance + 0.2f);
            const float Distance = Hit.hit ? FMath::Max(0.4f, Hit.distance - 0.2f) : CamDistance;
            Camera->SetWorldLocationAndRotation(Pivot + Back * (Distance * 100.f), Aim);
        }
    }

    // Looking down in first person, the eyes see past the chest to hands, legs and boots.
    const bool bDown = bFirstPerson && !Seat && Boarding < 0.f && Alighting < 0.f && CamPitch < -25.f && IsPlayerControlled();
    if (bDown || bSawPast)
    {
        Human->SeePastChest(bDown);
        bSawPast = bDown;
    }

    // Any camera inside the head (first person, cockpit) must not see the inside of it.
    bool bInside = bFirstPerson && !Seat && IsPlayerControlled();
    if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
    {
        // On a fast machine the camera of the last frame is far behind: the view itself decides, not only the distance.
        bInside |= Seat && Seat->InCabView() && PC->GetViewTarget() == Seat;
        if (PC->PlayerCameraManager)
        {
            bInside |= FVector::DistSquared(PC->PlayerCameraManager->GetCameraLocation(), Human->EyeLocation()) < FMath::Square(35.0);
        }
    }
    Human->SetHeadHidden(bInside);
}

ATerraVehicleActor* ATerraCharacter::NearestVehicle() const
{
    const UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (!World || Seat) { return nullptr; }
    ATerraVehicleActor* Best = nullptr;
    double BestDistance = 170.0; // cm from the machine
    const FVector Here = GetActorLocation();
    for (const TWeakObjectPtr<ATerraVehicleActor>& Weak : World->Vehicles())
    {
        ATerraVehicleActor* V = Weak.Get();
        if (!V || (V->Driver() && V->Driver() != this)) { continue; }
        const FBox Box = V->GetComponentsBoundingBox(true);
        double Distance = FVector::Dist(Here, V->SeatTransform().GetLocation()) - 150.0;
        if (Box.IsValid) { Distance = FMath::Min(Distance, FMath::Sqrt(Box.ComputeSquaredDistanceToPoint(Here))); }
        if (Distance < BestDistance)
        {
            Best = V;
            BestDistance = Distance;
        }
    }
    return Best;
}
