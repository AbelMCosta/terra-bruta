// On-foot Enhanced Input, created in code.
#include "Character/TerraCharacter.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "UI/TerraKeys.h"
#include "UI/TerraUiSettings.h"

namespace
{
enum EAct { ActMove, ActLook, ActStick, ActRun, ActRunToggle, ActCrouch, ActCrouchToggle, ActJump, ActCamera, ActZoom, ActCount };
}

void ATerraCharacter::BuildInput()
{
    if (!Context) { Context = NewObject<UInputMappingContext>(this, TEXT("IMC_OnFoot")); }
    Context->UnmapAll(); // mapped again each time: the player may have changed keys
    for (int32 I = Actions.Num(); I < ActCount; ++I)
    {
        UInputAction* Action = NewObject<UInputAction>(this);
        Action->ValueType = (I == ActMove || I == ActLook || I == ActStick) ? EInputActionValueType::Axis2D
                            : (I == ActZoom ? EInputActionValueType::Axis1D : EInputActionValueType::Boolean);
        Actions.Add(Action);
    }
    // Move: X = right, Y = forward.
    auto Key = [this](EAct Act, const FKey& K, bool bToY = false, bool bNegate = false)
    {
        if (!K.IsValid()) { return; }
        FEnhancedActionKeyMapping& Mapping = Context->MapKey(Actions[Act], K);
        if (bToY)
        {
            UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(Context);
            Swizzle->Order = EInputAxisSwizzle::YXZ;
            Mapping.Modifiers.Add(Swizzle);
        }
        if (bNegate) { Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Context)); }
    };
    auto Stick = [this](EAct Act, const FKey& K)
    {
        FEnhancedActionKeyMapping& Mapping = Context->MapKey(Actions[Act], K);
        UInputModifierDeadZone* Dead = NewObject<UInputModifierDeadZone>(Context);
        Dead->LowerThreshold = 0.18f;
        Dead->Type = EDeadZoneType::Radial;
        Mapping.Modifiers.Add(Dead);
    };
    Key(ActMove, TerraKeys::Get(ETerraKey::Forward), true);
    Key(ActMove, TerraKeys::Get(ETerraKey::Back), true, true);
    Key(ActMove, TerraKeys::Get(ETerraKey::Right));
    Key(ActMove, TerraKeys::Get(ETerraKey::Left), false, true);
    Stick(ActMove, EKeys::Gamepad_Left2D);
    Key(ActLook, EKeys::Mouse2D);
    Stick(ActStick, EKeys::Gamepad_Right2D);
    Key(ActRun, TerraKeys::Get(ETerraKey::Run));
    Key(ActRunToggle, EKeys::Gamepad_LeftThumbstick);
    Key(ActCrouch, TerraKeys::Get(ETerraKey::Crouch));
    Key(ActCrouchToggle, TerraKeys::Get(ETerraKey::CrouchToggle));
    Key(ActCrouchToggle, EKeys::Gamepad_FaceButton_Right);
    Key(ActJump, TerraKeys::Get(ETerraKey::Jump));
    Key(ActJump, EKeys::Gamepad_FaceButton_Bottom);
    Key(ActCamera, TerraKeys::Get(ETerraKey::View));
    Key(ActCamera, EKeys::Gamepad_RightThumbstick);
    Key(ActZoom, EKeys::MouseWheelAxis);
}

void ATerraCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    UEnhancedInputComponent* E = Cast<UEnhancedInputComponent>(Input);
    if (!E)
    {
        UE_LOG(LogTerra, Error, TEXT("Enhanced Input component class is not set; on-foot controls disabled."));
        return;
    }
    BuildInput();
    E->BindAction(Actions[ActMove], ETriggerEvent::Triggered, this, &ATerraCharacter::OnMove);
    E->BindAction(Actions[ActMove], ETriggerEvent::Completed, this, &ATerraCharacter::OnMoveEnd);
    E->BindAction(Actions[ActLook], ETriggerEvent::Triggered, this, &ATerraCharacter::OnLookMouse);
    E->BindAction(Actions[ActStick], ETriggerEvent::Triggered, this, &ATerraCharacter::OnLookStick);
    E->BindAction(Actions[ActStick], ETriggerEvent::Completed, this, &ATerraCharacter::OnLookStickEnd);
    E->BindAction(Actions[ActRun], ETriggerEvent::Started, this, &ATerraCharacter::OnRunStart);
    E->BindAction(Actions[ActRun], ETriggerEvent::Completed, this, &ATerraCharacter::OnRunEnd);
    E->BindAction(Actions[ActRunToggle], ETriggerEvent::Started, this, &ATerraCharacter::OnRunToggle);
    E->BindAction(Actions[ActCrouch], ETriggerEvent::Started, this, &ATerraCharacter::OnCrouchStart);
    E->BindAction(Actions[ActCrouch], ETriggerEvent::Completed, this, &ATerraCharacter::OnCrouchEnd);
    E->BindAction(Actions[ActCrouchToggle], ETriggerEvent::Started, this, &ATerraCharacter::OnCrouchToggle);
    E->BindAction(Actions[ActJump], ETriggerEvent::Started, this, &ATerraCharacter::OnJumpStart);
    E->BindAction(Actions[ActJump], ETriggerEvent::Completed, this, &ATerraCharacter::OnJumpEnd);
    E->BindAction(Actions[ActCamera], ETriggerEvent::Started, this, &ATerraCharacter::OnCameraToggle);
    E->BindAction(Actions[ActZoom], ETriggerEvent::Triggered, this, &ATerraCharacter::OnZoom);
}

void ATerraCharacter::PawnClientRestart()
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

void ATerraCharacter::UnPossessed()
{
    const APlayerController* PC = Cast<APlayerController>(GetController());
    if (PC && PC->GetLocalPlayer() && Context)
    {
        if (UEnhancedInputLocalPlayerSubsystem* S = PC->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
        {
            S->RemoveMappingContext(Context);
        }
    }
    MoveInput = StickLook = FVector2D::ZeroVector;
    bRunHeld = bCrouchHeld = bJumpHeld = bJumpLatch = false;
    Super::UnPossessed();
}

void ATerraCharacter::OnMove(const FInputActionValue& V) { MoveInput = V.Get<FVector2D>().GetClampedToMaxSize(1.0); }
void ATerraCharacter::OnMoveEnd() { MoveInput = FVector2D::ZeroVector; }
void ATerraCharacter::OnLookStick(const FInputActionValue& V) { StickLook = V.Get<FVector2D>(); }
void ATerraCharacter::OnLookStickEnd() { StickLook = FVector2D::ZeroVector; }

void ATerraCharacter::OnLookMouse(const FInputActionValue& V)
{
    const UTerraUiSettings& Ui = UTerraUiSettings::Get();
    const FVector2D D = V.Get<FVector2D>() * (2.0 * Ui.LookSensitivity);
    CamYaw += float(D.X);
    CamPitch = FMath::Clamp(CamPitch + float(D.Y) * (Ui.bInvertY ? -1.f : 1.f), -80.f, 80.f);
}

void ATerraCharacter::OnZoom(const FInputActionValue& V)
{
    CamDistance = FMath::Clamp(CamDistance - V.Get<float>() * 0.4f, 1.6f, 7.f);
}
