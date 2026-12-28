// Driver input (Enhanced Input, created in code), camera and the list of controls.
#include "Vehicles/TerraVehicleActor.h"

#include "Camera/CameraComponent.h"
#include "Character/TerraHumanComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Game/TerraGameSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "TerraWorldSubsystem.h"
#include "UI/TerraUiSettings.h"
#include "Vehicles/TerraVehicleParts.h"

#define LOCTEXT_NAMESPACE "TerraVehicle"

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
    if (Context) { return; }
    Context = NewObject<UInputMappingContext>(this, TEXT("IMC_Vehicle"));
    for (int32 I = 0; I < Num; ++I)
    {
        UInputAction* A = NewObject<UInputAction>(this);
        A->ValueType = I == GradeTrim ? EInputActionValueType::Axis2D : I <= Zoom ? EInputActionValueType::Axis1D : (I <= StickR ? EInputActionValueType::Axis2D : EInputActionValueType::Boolean);
        Actions.Add(A);
    }
    auto Key = [this](EAct Act, const FKey& K, bool bNegate = false)
    {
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
    Key(Throttle, EKeys::W);
    Key(Throttle, EKeys::S, true);
    Key(Throttle, EKeys::Gamepad_RightTriggerAxis);
    Key(Throttle, EKeys::Gamepad_LeftTriggerAxis, true);
    Key(Steer, EKeys::D);
    Key(Steer, EKeys::A, true);
    Key(Brake, EKeys::SpaceBar);
    Key(Brake, EKeys::Gamepad_FaceButton_Right);
    Key(Hand, EKeys::X);
    Key(Hand, EKeys::Gamepad_FaceButton_Bottom);
    Key(ToolA, EKeys::Up);
    Key(ToolA, EKeys::Down, true);
    Key(ToolB, EKeys::Right);
    Key(ToolB, EKeys::Left, true);
    Key(ToolC, EKeys::E);
    Key(ToolC, EKeys::Q, true);
    Key(ToolD, EKeys::C);
    Key(ToolD, EKeys::Z, true);
    Key(Zoom, EKeys::MouseWheelAxis);
    Key(Look, EKeys::Mouse2D);
    Pad2(StickL, EKeys::Gamepad_Left2D);
    Pad2(StickR, EKeys::Gamepad_Right2D);
    Key(GripA, EKeys::LeftMouseButton);
    Key(GripB, EKeys::RightMouseButton);
    Key(PadA, EKeys::Gamepad_LeftShoulder);
    Key(PadB, EKeys::Gamepad_RightShoulder);
    Key(Action, EKeys::H);
    Key(Action, EKeys::Gamepad_DPad_Right);
    Key(LightsKey, EKeys::L);
    Key(LightsKey, EKeys::Gamepad_DPad_Up);
    Key(ViewKey, EKeys::V);
    Key(ViewKey, EKeys::Gamepad_DPad_Down);
    Key(GradeKey, EKeys::T);
    Key(GradeKey, EKeys::Gamepad_DPad_Left);
    // Fine adjustment of the height (Y) and slope (X) held by the automatic levelling.
    const auto Trim = [this](const FKey& K, bool bHeight, bool bNegate)
    {
        FEnhancedActionKeyMapping& M = Context->MapKey(Actions[GradeTrim], K);
        if (bNegate) { M.Modifiers.Add(NewObject<UInputModifierNegate>(Context)); }
        if (bHeight) { M.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Context)); }
    };
    Trim(EKeys::PageUp, true, false);
    Trim(EKeys::PageDown, true, true);
    Trim(EKeys::Home, false, false);
    Trim(EKeys::End, false, true);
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

    float A = Axis(ToolA), B = Axis(ToolB), C = Axis(ToolC), D = Axis(ToolD);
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
    In.throttle = FMath::Clamp(Axis(Throttle), -1.f, 1.f);
    In.steer = FMath::Clamp(Axis(Steer) + (bExcavator && bPadA ? 0.f : float(Ls.X * FMath::Abs(Ls.X))), -1.f, 1.f);
    In.brake = FMath::Clamp(Axis(Brake), 0.f, 1.f);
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

TArray<FTerraControl> ATerraVehicleActor::Controls(ETerraVehicle Type)
{
    TArray<FTerraControl> L;
    if (Type == ETerraVehicle::Trailer) { return L; }
    auto Add = [&L](const FText& What, const TCHAR* Keys, const TCHAR* Pad) { const auto Name = [](const TCHAR* K) { return FText::AsLocalizable_Advanced(TEXT("TerraKeys"), K, K); }; L.Add({ What, Name(Keys), Name(Pad) }); };
    Add(LOCTEXT("Drive", "Avançar / travar e recuar"), TEXT("W / S"), TEXT("RT / LT"));
    Add(LOCTEXT("Steer", "Virar"), TEXT("A / D"), TEXT("Stick esquerdo"));
    Add(LOCTEXT("Brake", "Travão / travão de mão"), TEXT("Espaço / X"), TEXT("B / A"));
    switch (Type)
    {
    case ETerraVehicle::Dozer:
        Add(LOCTEXT("BladeLift", "Subir / descer a lâmina"), TEXT("Cima / Baixo, ou rato com botão esq."), TEXT("LB + stick direito"));
        Add(LOCTEXT("BladeTilt", "Inclinar a lâmina"), TEXT("Esquerda / Direita"), TEXT("LB + stick direito"));
        Add(LOCTEXT("BladePitch", "Ângulo de corte"), TEXT("Q / E"), TEXT("RB + stick direito"));
        Add(LOCTEXT("Ripper", "Escarificador: subir / descer"), TEXT("Z / C"), TEXT("RB + stick direito"));
        Add(LOCTEXT("Grade", "Nivelamento automático"), TEXT("T"), TEXT("D-pad esquerda"));
        Add(LOCTEXT("GradeTrim", "Nivelamento sem estacas: altura / rampa"), TEXT("PgUp, PgDn / Home, End"), TEXT("-"));
        Add(LOCTEXT("Hitch", "Engatar / soltar reboque"), TEXT("H"), TEXT("D-pad direita"));
        break;
    case ETerraVehicle::WheelLoader:
        Add(LOCTEXT("ArmLift", "Subir / descer os braços"), TEXT("Cima / Baixo, ou rato com botão esq."), TEXT("LB + stick direito"));
        Add(LOCTEXT("BucketTilt", "Balde: recolher / despejar"), TEXT("Esquerda / Direita"), TEXT("LB + stick direito"));
        Add(LOCTEXT("LevelArms", "Manter o balde nivelado ao subir e descer os braços (ligar / desligar)"), TEXT("T"), TEXT("D-pad esquerda"));
        Add(LOCTEXT("TrailerTip", "Bascular o reboque"), TEXT("Q / E"), TEXT("RB + stick direito"));
        Add(LOCTEXT("Hitch", "Engatar / soltar reboque"), TEXT("H"), TEXT("D-pad direita"));
        break;
    case ETerraVehicle::Excavator:
        Add(LOCTEXT("Boom", "Lança: subir / descer"), TEXT("Cima / Baixo, ou rato com botão dir."), TEXT("LB + stick direito"));
        Add(LOCTEXT("StickArm", "Braço: recolher / estender"), TEXT("Esquerda / Direita, ou rato com botão esq."), TEXT("LB + stick esquerdo"));
        Add(LOCTEXT("ExBucket", "Balde: fechar / abrir"), TEXT("Z / C, ou rato com botão dir."), TEXT("LB + stick direito"));
        Add(LOCTEXT("Level", "Manter o balde nivelado ao subir a lança (ligar / desligar)"), TEXT("T"), TEXT("D-pad esquerda"));
        Add(LOCTEXT("Swing", "Rodar a cabina"), TEXT("Q / E, ou rato com botão esq."), TEXT("LB + stick esquerdo"));
        Add(LOCTEXT("Hammer", "Martelo hidráulico"), TEXT("H"), TEXT("D-pad direita"));
        break;
    case ETerraVehicle::ArticulatedTruck:
        Add(LOCTEXT("Bed", "Subir / descer a caixa"), TEXT("Cima / Baixo"), TEXT("LB + stick direito"));
        Add(LOCTEXT("TrailerTip", "Bascular o reboque"), TEXT("Q / E"), TEXT("RB + stick direito"));
        Add(LOCTEXT("Hitch", "Engatar / soltar reboque"), TEXT("H"), TEXT("D-pad direita"));
        break;
    case ETerraVehicle::Compactor:
        Add(LOCTEXT("Vibration", "Ligar / desligar a vibração"), TEXT("H"), TEXT("D-pad direita"));
        break;
    default:
        Add(LOCTEXT("Lean", "Peso à frente / atrás"), TEXT("Cima / Baixo"), TEXT("Stick esquerdo"));
        break;
    }
    Add(LOCTEXT("Lights", "Luzes"), TEXT("L"), TEXT("D-pad cima"));
    Add(LOCTEXT("View", "Câmara exterior / cabina"), TEXT("V"), TEXT("D-pad baixo"));
    Add(LOCTEXT("Zoom", "Aproximar / afastar"), TEXT("Roda do rato"), TEXT("-"));
    Add(LOCTEXT("Leave", "Sair da máquina"), TEXT("F"), TEXT("Y"));
    return L;
}

#undef LOCTEXT_NAMESPACE
