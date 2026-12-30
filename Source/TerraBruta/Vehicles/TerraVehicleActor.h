// Unreal side of a machine: draws the parts reported by the core vehicle, reads input, camera, lights, smoke, sound.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "TerraTypes.h"
#include "Vehicle/VehicleLoad.h"
#include <memory>
#include "TerraVehicleActor.generated.h"

class ATerraCharacter;
class UAudioComponent;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class USpotLightComponent;
class UStaticMeshComponent;
class UTerraVehicleSound;
struct FTerraVehicleModel;
struct FTerraSeatTouch;
class UTextureRenderTarget2D;

struct FInputActionValue;

enum class ETerraGrading : uint8 { Off, Stakes, Hold };
struct FTerraGrading
{
    ETerraGrading Mode = ETerraGrading::Off;
    bool bWaiting = false;                        // on, but the blade is off the staked strip
    float Raise = 0.f, Slope = 0.f, Ease = 0.f;   // fine adjustment, m and m/m; m the blade gives way now
    terra::Vec3 Point, Ahead, Across;             // plane held: a point, one metre forward, the line of the edge
};

UCLASS()
class TERRABRUTA_API ATerraVehicleActor : public APawn
{
    GENERATED_BODY()
public:
    ATerraVehicleActor();

    UPROPERTY(EditAnywhere) ETerraVehicle VehicleType = ETerraVehicle::Dozer; // set before FinishSpawning

    const terra::VehicleInput& GivenInput() const { return Given; }
    terra::IVehicle* Core() const { return Machine.get(); } // null after ReleaseSimulation
    void ReleaseSimulation();
    APawn* Driver() const;
    bool Enter(ATerraCharacter* Who);
    void Exit();
    void SetPaint(const FLinearColor& Color);
    FLinearColor Paint() const { return PaintColor; }
    FTransform SeatTransform() const;
    // Where the controls hold the hands and feet of the driver now (left, right), in seat space, m. Follows the drawn levers.
    void Touch(FTerraSeatTouch (&Hands)[2], FTerraSeatTouch (&Feet)[2]) const;
    bool IsCabView() const { return bCabView; }
    void MuteSound(); // while the game is paused, when this actor does not tick
    FTransform LeverPose(int32 Index) const; // checks
    float CabPitch() const;    // where the first-person view looks at first, degrees
    float ViewAngle() const;   // horizontal, degrees: wider in some cabs than the setting of the player
    // Way up on the left side in world space, cm: treads from the ground up to the cab floor, holds of the grab rails from low to high. Both empty: nothing to climb.
    void BoardingPoints(TArray<FVector>& Steps, TArray<FVector>& Holds) const;
    void MeasureHold(float (&Cm)[4]) const; // distance between what the visible hands and feet close on and the drawn control; negative: nothing to hold
    float ScreenMs() const { return ScreenCount > 0 ? float(1000.0 * ScreenSeconds / ScreenCount) : 0.f; } // average cost of redrawing one screen

    float Grime() const { return Dirt; }
    void Rinse(float Amount) { Dirt = FMath::Max(0.05f, Dirt - Amount); Wet = 1.f; } // pressure washer
    void Stain(float Mud, float Water) { Dirt = Mud; Wet = Water; } // pictures
    bool InCabView() const { return bCabView; }
    void LookInCab(float Pitch, float Yaw) { if (!bCabView) { OnView(); } CamPitch = Pitch; CamYaw = Yaw; } // pictures and checks
    // TerraVehicleGrading.cpp: automatic levelling of the blade, its state in words for the HUD and the display, and the plane it follows.
    bool IsAutoGrade() const { return Grading.Mode != ETerraGrading::Off; }
    const FTerraGrading& GradingState() const { return Grading; }
    FText GradingWord() const;
    FText GradingNote() const;
    bool GradeAt(const terra::Vec3& Where, terra::Vec3& Point, terra::Vec3& Normal) const; // held plane, or staked grade under Where; false: none
    bool BladeEdge(terra::Vec3& Where, terra::Vec3& Across) const;
    float LeverTurn(int32 Index) const; // degrees a control of the cab is drawn away from its rest now; -1: no such control
    void HoldDoor() { DoorHeld = 1.f; } // open for this frame; let go, it falls shut
    float Given01(int32 Give) const { return Give < GiveCount ? FMath::Abs(Hold[Give]) : 0.f; }
    const FTerraVehicleModel* Drawn() const { return Model; }
    bool Roof(FTransform& Frame, FBox& Room) const; // closed cab in the space of Frame, cm; false: this machine has none
    void LookOutside(float Pitch, float Yaw, float Distance) { if (bCabView) { OnView(); } CamPitch = Pitch; CamYaw = Yaw; CamDistance = Distance; }
    bool IsBucketLevelling() const { return (VehicleType == ETerraVehicle::Excavator || VehicleType == ETerraVehicle::WheelLoader) && Level.on; }

    virtual void Tick(float DeltaTime) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void PawnClientRestart() override;
    virtual void UnPossessed() override;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    struct FPuff { FVector Pos, Vel; float Age, Life, Size, Alpha; uint8 Grey; };

    void BuildVisuals();
    UProceduralMeshComponent* NewMesh(USceneComponent* Parent);
    void OnSimulated(float Dt);
    void UpdateParts();
    void UpdateRams();
    void UpdateLevers(float Dt);
    // TerraVehicleScreens.cpp
    void BuildScreens();
    void UpdateScreens(float Dt);
    void UpdateTrack(int32 Side, float Travel);
    void UpdateChain(); // of the bike, over both sprockets
    void UpdateLoad(float Dt);
    void UpdateSurface(float Dt);
    void UpdateSmoke(float Dt);
    void UpdateSound(float Dt);
    int32 PartIndex(terra::EPart Part, int32 Index) const;

    // TerraVehicleInput.cpp
    void BuildInput();
    void ReadInput(float Dt);
    void ClearInput();
    void UpdateCamera(float Dt);
    void OnLights();
    void OnView();
    void OnGrade();
    void OnGradeTrim(const FInputActionValue& Value);
    void ApplyGrading(terra::VehicleInput& In, float Dt);
    float HeldSlope() const;
    void OnToolStart();
    void OnToolEnd();
    void RemoveContext();

    std::unique_ptr<terra::IVehicle> Machine;
    const FTerraVehicleModel* Model = nullptr;
    FDelegateHandle SimHandle;

    UPROPERTY() TObjectPtr<USceneComponent> Root;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> PartMeshes; // same order as Model->Parts
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> RamMeshes;  // barrel, rod, eye for each ram
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> LeverMeshes; // same order as Model->Levers
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> ScreenMeshes; // same order as Model->Screens; made when a player first gets in
    UPROPERTY() TArray<TObjectPtr<UTextureRenderTarget2D>> ScreenImages;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> ScreenMaterials;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> TrackMeshes; // left, then right; one for each look of the shoe
    UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Lights;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> LoadMesh;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> SmokeMesh;
    UPROPERTY() TObjectPtr<UAudioComponent> Audio;
    UPROPERTY() TObjectPtr<UTerraVehicleSound> Sound;
    UPROPERTY() TObjectPtr<ATerraCharacter> DriverCharacter;
    UPROPERTY() TObjectPtr<UInputMappingContext> Context;
    UPROPERTY() TArray<TObjectPtr<UInputAction>> Actions;

    FLinearColor PaintColor = FLinearColor(0.f, 0.f, 0.f, 0.f); // alpha 0: the paint of the make
    float TrackDrawn[2] = { 1.e9f, 1.e9f };
    float ChainSpin = 0.f, ChainDrawn = 1.e9f; // rad, turn of the rear wheel
    FVector ChainEnd = FVector::ZeroVector;
    float LoadDrawn = -1.f, LoadTimer = 0.f;
    FVector LoadUp = FVector::UpVector;
    float Dirt = 0.12f, Wet = 0.f, SurfaceTimer = 0.f;
    float Impact = 0.f;
    static constexpr int32 GiveCount = 12;
    float LastRoll = 0.f;
    terra::VehicleInput Given;      // by the driver, before any automatic help
    float DoorHeld = 0.f;
    float Hold[GiveCount] = {};    // position of each control, follows the driver at the speed of a hand
    float ScreenTimer[3] = {};
    double ScreenSeconds = 0.0;
    int32 ScreenCount = 0;
    TArray<FPuff> Puffs;
    float PuffDebt = 0.f;
    FVector SeatEye = FVector::ZeroVector; // first-person camera, from the seat, cm
    bool bEyeKnown = false;
    FVector2D Stick[2] = { FVector2D::ZeroVector, FVector2D::ZeroVector }; // mouse used as the two hand levers
    bool bLights = false, bCabView = false, bTool = false;
    FTerraGrading Grading;
    bool bBraking = false;
    terra::BucketHelp Level; // excavator: keeps the bucket level while the boom rises
    void LevelLoader(terra::VehicleInput& In); // the same for the arms of the loader, up and down
    float LoaderAngle = 0.f; // rad, bucket above the plane of the machine
    bool bLoaderHolds = false;
    float CamYaw = 0.f, CamPitch = -14.f, CamDistance = 9.f, CamArm = 9.f, CamHeading = 0.f;
};
