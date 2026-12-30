// The player on foot: core controller, cameras, input and seating.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "TerraTypes.h"
#include "Character/CharacterSim.h"
#include "TerraCharacter.generated.h"

class ATerraVehicleActor;
struct FTerraAnimInput;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UTerraHumanComponent;
struct FInputActionValue;

UCLASS()
class TERRABRUTA_API ATerraCharacter : public APawn
{
    GENERATED_BODY()
public:
    ATerraCharacter();

    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void PawnClientRestart() override;
    virtual void UnPossessed() override;

    void ApplyLook(const FTerraCharacterLook& NewLook);
    float Grime() const { return Dirt; }
    void Rinse(float Amount) { Dirt = FMath::Max(0.f, Dirt - Amount); Wet = 1.f; } // pressure washer
    const FTerraCharacterLook& Look() const { return CurrentLook; }
    void SetSeated(ATerraVehicleActor* Vehicle);     // null = standing up
    // By the machine, once its seat and controls have moved.
    void RideSeat(float Dt);
    ATerraVehicleActor* NearestVehicle() const;      // in interaction range, or null

private:
    void Simulated(float Dt);
    void TickOnFoot(float Dt);
    void TickSeated(float Dt);
    void TickBoarding(float Dt);   // walking to the door and climbing in, before the seated pose
    void TickAlighting(float Dt);  // climbing down after getting out
    // Up the machine's own steps with the hands on its rails; U 0 on the ground .. 1 in the cab door.
    void ClimbSteps(float U, const FVector& Stand, const FVector& Out, FVector& Feet, FTerraAnimInput& A) const;
    void ClimbLimbs(float U, const FVector& Stand, const FVector& Out, FTerraAnimInput& A) const;
    TArray<FVector> Steps, Holds; // of the machine being boarded or left, world
    FVector ClimbOut = FVector::ForwardVector, ClimbStand = FVector::ZeroVector; // away from the machine; the ground under the first step
    void TickCamera(float Dt);
    void TickGrime(float Dt);
    void TeleportSim(const FVector& ActorLocation);
    void BuildInput();

    void OnMove(const FInputActionValue& V);
    void OnMoveEnd();
    void OnLookMouse(const FInputActionValue& V);
    void OnLookStick(const FInputActionValue& V);
    void OnLookStickEnd();
    void OnZoom(const FInputActionValue& V);
    void OnRunStart() { bRunHeld = true; }
    void OnRunEnd() { bRunHeld = false; }
    void OnRunToggle() { bRunToggle = !bRunToggle; }
    void OnCrouchStart() { bCrouchHeld = true; }
    void OnCrouchEnd() { bCrouchHeld = false; }
    void OnCrouchToggle() { bCrouchToggle = !bCrouchToggle; }
    void OnJumpStart() { bJumpHeld = bJumpLatch = true; }
    void OnJumpEnd() { bJumpHeld = false; }
    void OnCameraToggle() { bFirstPerson = !bFirstPerson; }

    UPROPERTY() TObjectPtr<USceneComponent> Root;
    UPROPERTY() TObjectPtr<UTerraHumanComponent> Human;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<UInputMappingContext> Context;
    UPROPERTY() TArray<TObjectPtr<UInputAction>> Actions;
    UPROPERTY() TObjectPtr<ATerraVehicleActor> Seat;
    TWeakObjectPtr<ATerraVehicleActor> LeftSeat; // whose door is still open while getting out

    TUniquePtr<terra::CharacterSim> Sim;
    FDelegateHandle SimHandle, StartHandle;
    FTerraCharacterLook CurrentLook;

    FVector2D MoveInput = FVector2D::ZeroVector, StickLook = FVector2D::ZeroVector;
    FVector LastPlaced = FVector::ZeroVector;
    float CamYaw = 0.f, CamPitch = -10.f, BodyYaw = 0.f, CamDistance = 3.2f;
    float Dirt = 0.f, Wet = 0.f, StepLag = 0.f;
    uint32 SeenLandings = 0;
    float Boarding = -1.f, Alighting = -1.f; // seconds since it began, negative: not happening
    FVector BoardFrom = FVector::ZeroVector, AlightFrom = FVector::ZeroVector; // feet, world
    float BoardYaw = 0.f, AlightYaw = 0.f, EyeZ = 0.f;
    bool bSawPast = false;
    bool bJumpSpent = false; // the key has already made its jump
    float Gather = -1.f; // seconds into the crouch before a jump, negative: none
    bool bFirstPerson = false;
    bool bRunHeld = false, bRunToggle = false, bCrouchHeld = false, bCrouchToggle = false;
    bool bJumpHeld = false, bJumpLatch = false;
};
