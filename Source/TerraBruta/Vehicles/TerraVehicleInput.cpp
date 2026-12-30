// Driver input (Enhanced Input, created in code) and camera.
#include "Vehicles/TerraVehicleActor.h"

#include "Camera/CameraComponent.h"
#include "Character/TerraHumanComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Game/TerraGameSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Input/TerraWheel.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "TerraWorldSubsystem.h"
#include "UI/TerraKeys.h"
#include "UI/TerraUiSettings.h"
#include "Vehicles/TerraVehicleParts.h"

namespace TerraVehIn
{
enum EAct
{
    Throttle, Steer, Brake, Hand, ToolA, ToolB, ToolC, ToolD, Zoom,                        // 1D
    Look, StickL, StickR,                                                                  // 2D
    GripA, GripB, PadA, PadB, Action, LightsKey, ViewKey, GradeKey, GradeTrim, Num                    // buttons
};
}
using namespace TerraVehIn;

void ATerraVehicleActor::BuildInput()
{
    if (!Context) { Context = NewObject<UInputMappingContext>(this, TEXT("IMC_Vehicle")); }
    Context->UnmapAll(); // mapped again each time: the player may have changed keys
    for (int32 I = Actions.Num(); I < Num; ++I)
    {
        UInputAction* A = NewObject<UInputAction>(this);
        A->ValueType = I == GradeTrim ? EInputActionValueType::Axis2D : I <= Zoom ? EInputActionValueType::Axis1D : (I <= StickR ? EInputActionValueType::Axis2D : EInputActionValueType::Boolean);
        Actions.Add(A);
    }
    auto Key = [this](EAct Act, const FKey& K, bool bNegate = false)
    {
        if (!K.IsValid()) { return; }
        FEnhancedActionKeyMapping& M = Context->MapKey(Actions[Act], K);
        if (bNegate) { M.Modifiers.Add(NewObject<UInputModifierNegate>(Context)); }
    };
    auto Pad2 = [this](EAct Act, const FKey& K)
    {
        FEnhancedActionKeyMapping& M = Context->MapKey(Actions[Act], K);
        UInputModifierDeadZone* Dead = NewObject<UInputModifierDeadZone>(Context);
        Dead->LowerThreshold = 0.15f;
        Dead->Type = EDeadZoneType::Radial;
        M.Modifiers.Add(Dead);
    };
    Key(Throttle, TerraKeys::Get(ETerraKey::Forward));
    Key(Throttle, TerraKeys::Get(ETerraKey::Back), true);
    Key(Throttle, EKeys::Gamepad_RightTriggerAxis);
    Key(Throttle, EKeys::Gamepad_LeftTriggerAxis, true);
    Key(Steer, TerraKeys::Get(ETerraKey::Right));
    Key(Steer, TerraKeys::Get(ETerraKey::Left), true);
    Key(Brake, TerraKeys::Get(ETerraKey::Brake));
    Key(Brake, EKeys::Gamepad_FaceButton_Right);
    Key(Hand, TerraKeys::Get(ETerraKey::Hand));
    Key(Hand, EKeys::Gamepad_FaceButton_Bottom);
    Key(ToolA, TerraKeys::Get(ETerraKey::ToolUp));
    Key(ToolA, TerraKeys::Get(ETerraKey::ToolDown), true);
    Key(ToolB, TerraKeys::Get(ETerraKey::ToolRight));
    Key(ToolB, TerraKeys::Get(ETerraKey::ToolLeft), true);
    Key(ToolC, TerraKeys::Get(ETerraKey::ToolE));
    Key(ToolC, TerraKeys::Get(ETerraKey::ToolQ), true);
    Key(ToolD, TerraKeys::Get(ETerraKey::ToolC));
    Key(ToolD, TerraKeys::Get(ETerraKey::ToolZ), true);
    Key(Zoom, EKeys::MouseWheelAxis);
    Key(Look, EKeys::Mouse2D);
    Pad2(StickL, EKeys::Gamepad_Left2D);
    Pad2(StickR, EKeys::Gamepad_Right2D);
    Key(GripA, EKeys::LeftMouseButton);
    Key(GripB, EKeys::RightMouseButton);
    Key(PadA, EKeys::Gamepad_LeftShoulder);
    Key(PadB, EKeys::Gamepad_RightShoulder);
    Key(Action, TerraKeys::Get(ETerraKey::Tool));
    Key(Action, EKeys::Gamepad_DPad_Right);
    Key(LightsKey, TerraKeys::Get(ETerraKey::Lights));
    Key(LightsKey, EKeys::Gamepad_DPad_Up);
    Key(ViewKey, TerraKeys::Get(ETerraKey::View));
    Key(ViewKey, EKeys::Gamepad_DPad_Down);
    Key(GradeKey, TerraKeys::Get(ETerraKey::Grade));
    Key(GradeKey, EKeys::Gamepad_DPad_Left);
    // Fine adjustment of the height (Y) and slope (X) held by the automatic levelling.
    const auto Trim = [this](const FKey& K, bool bHeight, bool bNegate)
    {
        if (!K.IsValid()) { return; }
        FEnhancedActionKeyMapping& M = Context->MapKey(Actions[GradeTrim], K);
        if (bNegate) { M.Modifiers.Add(NewObject<UInputModifierNegate>(Context)); }
        if (bHeight) { M.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Context)); }
    };
    Trim(TerraKeys::Get(ETerraKey::TrimUp), true, false);
    Trim(TerraKeys::Get(ETerraKey::TrimDown), true, true);
    Trim(TerraKeys::Get(ETerraKey::TrimMore), false, false);
    Trim(TerraKeys::Get(ETerraKey::TrimLess), false, true);
}

void ATerraVehicleActor::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    UEnhancedInputComponent* E = Cast<UEnhancedInputComponent>(Input);
    if (!E)
    {
        UE_LOG(LogTerra, Error, TEXT("Enhanced Input component class is not set; vehicle controls disabled."));
        return;
    }
    BuildInput();
    for (int32 I = 0; I <= PadB; ++I) { E->BindActionValue(Actions[I]); } // polled in ReadInput
    E->BindAction(Actions[Action], ETriggerEvent::Started, this, &ATerraVehicleActor::OnToolStart);
    E->BindAction(Actions[Action], ETriggerEvent::Completed, this, &ATerraVehicleActor::OnToolEnd);
    E->BindAction(Actions[LightsKey], ETriggerEvent::Started, this, &ATerraVehicleActor::OnLights);
    E->BindAction(Actions[ViewKey], ETriggerEvent::Started, this, &ATerraVehicleActor::OnView);
    E->BindAction(Actions[GradeKey], ETriggerEvent::Started, this, &ATerraVehicleActor::OnGrade);
    E->BindAction(Actions[GradeTrim], ETriggerEvent::Started, this, &ATerraVehicleActor::OnGradeTrim);
}

void ATerraVehicleActor::PawnClientRestart()
{
    Super::PawnClientRestart();
    const APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC || !PC->GetLocalPlayer()) { return; }
    if (UEnhancedInputLocalPlayerSubsystem* S = PC->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
    {
        BuildInput();
        S->RemoveMappingContext(Context);
        S->AddMappingContext(Context, 0);
    }
}

void ATerraVehicleActor::RemoveContext()
{
    const APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC || !PC->GetLocalPlayer() || !Context) { return; }
    if (UEnhancedInputLocalPlayerSubsystem* S = PC->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()) { S->RemoveMappingContext(Context); }
}

void ATerraVehicleActor::UnPossessed()
{
    RemoveContext();
    ClearInput();
    Super::UnPossessed();
}

void ATerraVehicleActor::ClearInput()
{
    Stick[0] = Stick[1] = FVector2D::ZeroVector;
    Grading = FTerraGrading();
    bBraking = false;
    if (VehicleType != ETerraVehicle::Compactor) { bTool = false; }
}

void ATerraVehicleActor::OnLights() { bLights = !bLights; }
void ATerraVehicleActor::OnView() { bCabView = !bCabView; bEyeKnown = false; CamYaw = 0.f; CamPitch = bCabView ? CabPitch() : -14.f; }
float ATerraVehicleActor::CabPitch() const { return Model ? Model->ViewPitch : -17.f; }
float ATerraVehicleActor::ViewAngle() const { const float Own = UTerraUiSettings::Get().FieldOfView; return bCabView && Model ? FMath::Max(Own, FMath::Min(Own + Model->ViewWide, 115.f)) : Own; }
void ATerraVehicleActor::OnToolStart() { bTool = VehicleType == ETerraVehicle::Compactor ? !bTool : true; } // vibration is a switch
void ATerraVehicleActor::OnToolEnd() { if (VehicleType != ETerraVehicle::Compactor) { bTool = false; } }

void ATerraVehicleActor::ReadInput(float Dt)
{
    const UEnhancedInputComponent* E = Cast<UEnhancedInputComponent>(InputComponent);
    if (!E || Actions.Num() < Num) { return; }
    auto Axis = [&](EAct A) { return E->GetBoundActionValue(Actions[A]).Get<float>(); };
    auto Axis2 = [&](EAct A) { return E->GetBoundActionValue(Actions[A]).Get<FVector2D>(); };
    auto Held = [&](EAct A) { return E->GetBoundActionValue(Actions[A]).Get<bool>(); };
    const UTerraUiSettings& Ui = UTerraUiSettings::Get();
    const float Flip = Ui.bInvertY ? -1.f : 1.f;
    const bool bExcavator = VehicleType == ETerraVehicle::Excavator;

    // Steering wheel, pedals and joysticks add to the keys; their levers mean the same as the tool keys.
    const auto Wheel = [](ETerraAxis Which) { return TerraWheel::Value(Which); };
    float A = Axis(ToolA) + Wheel(ETerraAxis::LeverA), B = Axis(ToolB) + Wheel(ETerraAxis::LeverB), C = Axis(ToolC) + Wheel(ETerraAxis::LeverC), D = Axis(ToolD) + Wheel(ETerraAxis::LeverD);
    // Mouse: while a button is held the mouse is that hand's lever; it returns to neutral when released.
    const FVector2D Mouse = Axis2(Look), Ls = Axis2(StickL), Rs = Axis2(StickR);
    const bool bGrip[2] = { Held(GripA), Held(GripB) };
    const bool bPadA = Held(PadA), bPadB = Held(PadB);
    for (int32 I = 0; I < 2; ++I)
    {
        if (!bGrip[I]) { Stick[I] = FVector2D::ZeroVector; continue; }
        Stick[I] = (Stick[I] + Mouse * 0.045).ClampAxes(-1.0, 1.0);
    }
    FVector2D Left = Stick[0], Right = Stick[1];
    if (bExcavator && bPadA) { Left += Ls; Right += Rs; }
    else if (bPadA) { Left += Rs; }
    else if (bPadB) { Right += Rs; }
    auto Lever = [](double V) { return FMath::Abs(V) < 0.08 ? 0.f : float(V); };

    terra::VehicleInput In;
    In.throttle = FMath::Clamp(Axis(Throttle) + Wheel(ETerraAxis::Gas) * (TerraWheel::Reversing() ? -1.f : 1.f), -1.f, 1.f);
    In.steer = FMath::Clamp(Axis(Steer) + Wheel(ETerraAxis::Steer) + (bExcavator && bPadA ? 0.f : float(Ls.X * FMath::Abs(Ls.X))), -1.f, 1.f);
    In.brake = FMath::Clamp(Axis(Brake) + Wheel(ETerraAxis::Brake), 0.f, 1.f);
    In.handbrake = Axis(Hand) > 0.5f;
    float H[4] = {};
    switch (VehicleType)
    {
    case ETerraVehicle::Excavator: // ISO pattern: left hand swing and stick, right hand boom and bucket
        H[0] = A - Lever(Right.Y);
        H[1] = -B - Lever(Left.Y);
        H[2] = -D - Lever(Right.X);
        H[3] = C + Lever(Left.X);
        break;
    case ETerraVehicle::WheelLoader:
        H[0] = A - Lever(Left.Y);
        H[1] = -B - Lever(Left.X);
        H[2] = C + Lever(Right.Y);
        break;
    default:
        H[0] = A - Lever(Left.Y);
        H[1] = B + Lever(Left.X);
        H[2] = C + Lever(Right.Y);
        H[3] = D + Lever(Right.X);
        break;
    }
    if (VehicleType == ETerraVehicle::DirtBike) { H[0] = A + float(Ls.Y); H[1] = H[2] = H[3] = 0.f; } // rider forward and back
    for (int32 I = 0; I < 4; ++I) { In.hydraulic[I] = FMath::Clamp(H[I], -1.f, 1.f); }
    In.toolAction = bTool;
    Given = In;
    Level.Apply(*Machine, In);
    LevelLoader(In);

    ApplyGrading(In, Dt);
    Machine->SetInput(In);
    const terra::VehicleTelemetry Now = Machine->Telemetry();
    TerraWheel::Drive(Now.speed, FMath::Clamp((Now.roll - LastRoll) / FMath::Max(Dt, 0.005f), -3.f, 3.f), VehicleType == ETerraVehicle::Dozer || bExcavator);
    LastRoll = Now.roll;
    bBraking = In.brake > 0.05f || In.throttle * Machine->Telemetry().speed < -0.1f;

    if (!bGrip[0] && !bGrip[1])
    {
        CamYaw += float(Mouse.X) * 2.f * Ui.LookSensitivity;
        CamPitch += float(Mouse.Y) * 2.f * Ui.LookSensitivity * Flip;
    }
    if (!bPadA && !bPadB)
    {
        CamYaw += float(Rs.X) * 150.f * Ui.LookSensitivity * Dt;
        CamPitch += float(Rs.Y) * 100.f * Ui.LookSensitivity * Dt * Flip;
    }
    CamYaw = bCabView ? FMath::Clamp(CamYaw, -150.f, 150.f) : FRotator::NormalizeAxis(CamYaw);
    CamPitch = FMath::Clamp(CamPitch, bCabView ? -70.f : -75.f, bCabView ? 55.f : 25.f);
    CamDistance = FMath::Clamp(CamDistance * FMath::Pow(0.9f, Axis(Zoom)), Model->Orbit * 0.45f, Model->Orbit * 2.4f);
}

void ATerraVehicleActor::UpdateCamera(float Dt)
{
    Camera->SetFieldOfView(ViewAngle());
    const FTransform Seat = SeatTransform();
    if (bCabView)
    {
        const FQuat Look = Seat.GetRotation() * FRotator(CamPitch, CamYaw, 0.f).Quaternion();
        // At the eyes of the driver, wherever the pose puts the head. Taken relative to the seat, because the person is posed at another moment of the frame than the machine moves.
        FVector Eye = FVector(Model->Eye) * 100.0;
        if (UTerraHumanComponent* Human = Driver() ? Driver()->FindComponentByClass<UTerraHumanComponent>() : nullptr)
        {
            Eye = Human->GetComponentTransform().InverseTransformPosition(Human->EyeLocation()) - Human->HipOffset();
            // The rider leans over the bars. From the back of the (hidden) head both the bars and the horizon are in sight.
            if (VehicleType == ETerraVehicle::DirtBike) { Eye.X -= 14.0; }
            Eye += FVector(-Model->ViewBack, 0.0, Model->ViewUp) * 100.0;
            Human->SetHeadHidden(true);
        }
        SeatEye = bEyeKnown ? FMath::Lerp(SeatEye, Eye, 1.0 - FMath::Exp(-15.0 * Dt)) : Eye;
        bEyeKnown = true;
        Camera->SetWorldLocationAndRotation(Seat.TransformPosition(SeatEye), Look);
        return;
    }
    // Follows the heading softly; an excavator's camera follows its house.
    const float Heading = float(Seat.Rotator().Yaw);
    CamHeading += FMath::FindDeltaAngleDegrees(CamHeading, Heading) * (1.f - FMath::Exp(-4.f * Dt));
    const FRotator Aim(CamPitch, CamHeading + CamYaw, 0.f);
    const FVector Pivot = GetActorLocation() + FVector(0.0, 0.0, VehicleType == ETerraVehicle::DirtBike ? 110.0 : 230.0), Back = -Aim.Vector();

    // Start outside the machine's own bodies: anything hit inside this radius belongs to it or its load.
    const terra::IPhysics& Sim = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Sim();
    const float Skip = Model->Orbit * 0.42f;
    const terra::BodyHit Hit = Sim.Raycast(TerraUnits::ToCore(Pivot + Back * (Skip * 100.f)), TerraUnits::DirToCore(Back), FMath::Max(0.1f, CamDistance - Skip + 0.3f), Machine->Chassis());
    const float Want = Hit.hit ? FMath::Max(Skip, Skip + Hit.distance - 0.3f) : CamDistance;
    CamArm = Want < CamArm ? Want : CamArm + (Want - CamArm) * (1.f - FMath::Exp(-5.f * Dt));
    FVector Eye = Pivot + Back * (CamArm * 100.f);
    const float Floor = Sim.Raycast(TerraUnits::ToCore(FVector(Eye.X, Eye.Y, Eye.Z + 3000.0)), terra::Vec3(0.f, 0.f, -1.f), 60.f, Machine->Chassis()).point.z * 100.f + 35.f;
    if (Eye.Z < Floor) { Eye.Z = Floor; }
    Camera->SetWorldLocationAndRotation(Eye, (Pivot - Eye).Rotation());
}
