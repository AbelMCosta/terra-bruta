// CONTRACT: owned by the integrator. Shared Unreal-side types. No agent edits this file.
#pragma once

#include "CoreMinimal.h"
#include "IVehicle.h"
#include "TerraTypes.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogTerra, Log, All);

// Core works in metres, Unreal in centimetres. Axes are identical.
namespace TerraUnits
{
inline FVector ToUE(const terra::Vec3& v) { return FVector(v.x, v.y, v.z) * 100.0; }
inline FVector DirToUE(const terra::Vec3& v) { return FVector(v.x, v.y, v.z); }
inline FQuat ToUE(const terra::Quat& q) { return FQuat(q.x, q.y, q.z, q.w); }
inline FTransform ToUE(const terra::Transform& t) { return FTransform(ToUE(t.rot), ToUE(t.pos)); }
inline terra::Vec3 ToCore(const FVector& v) { return terra::Vec3(float(v.X * 0.01), float(v.Y * 0.01), float(v.Z * 0.01)); }
inline terra::Vec3 DirToCore(const FVector& v) { return terra::Vec3(float(v.X), float(v.Y), float(v.Z)); }
inline terra::Quat ToCore(const FQuat& q) { return terra::Quat(float(q.X), float(q.Y), float(q.Z), float(q.W)); }
inline terra::Transform ToCore(const FTransform& t) { terra::Transform r; r.pos = ToCore(t.GetLocation()); r.rot = ToCore(t.GetRotation()); return r; }
}

// Same order as terra::EVehicle.
UENUM(BlueprintType)
enum class ETerraVehicle : uint8 { Dozer, WheelLoader, Excavator, ArticulatedTruck, Compactor, DirtBike, Trailer, Count UMETA(Hidden) };

UENUM(BlueprintType)
enum class ETerraMissionState : uint8 { Available, Active, Completed };

USTRUCT(BlueprintType)
struct FTerraMission
{
    GENERATED_BODY()
    UPROPERTY() FName Id;
    UPROPERTY() FText Title;
    UPROPERTY() FText Description;
    UPROPERTY() FText Objective;         // current step, shown on the HUD
    UPROPERTY() int32 Reward = 0;
    UPROPERTY() float Progress = 0.f;    // 0..1
    UPROPERTY() ETerraMissionState State = ETerraMissionState::Available;
    UPROPERTY() FVector Location = FVector::ZeroVector; // HUD marker, zero = none
};

USTRUCT(BlueprintType)
struct FTerraShopItem
{
    GENERATED_BODY()
    UPROPERTY() FName Id;
    UPROPERTY() FText Name;
    UPROPERTY() FText Description;
    UPROPERTY() int32 Price = 0;
    UPROPERTY() int32 TankCost = 0;      // full tank, machines only
    UPROPERTY() bool bIsVehicle = true;
    UPROPERTY() ETerraVehicle Vehicle = ETerraVehicle::Dozer;
};

// Everything the player can customise. Saved with the game and replicated.
USTRUCT(BlueprintType)
struct FTerraCharacterLook
{
    GENERATED_BODY()
    UPROPERTY() uint8 Body = 0;          // body type
    UPROPERTY() float Height = 1.78f;    // m
    UPROPERTY() float Build = 0.5f;      // 0 slim .. 1 heavy
    UPROPERTY() FLinearColor Skin = FLinearColor(0.55f, 0.33f, 0.22f);
    UPROPERTY() uint8 Hair = 1;
    UPROPERTY() FLinearColor HairColor = FLinearColor(0.05f, 0.03f, 0.02f);
    UPROPERTY() uint8 Beard = 0;
    UPROPERTY() FLinearColor EyeColor = FLinearColor(0.12f, 0.07f, 0.03f);
    UPROPERTY() uint8 Helmet = 1;        // 0 none, 1 hard hat, 2 cap, 3 motocross
    UPROPERTY() FLinearColor HelmetColor = FLinearColor(0.9f, 0.6f, 0.02f);
    UPROPERTY() uint8 Jacket = 1;        // 0 t-shirt, 1 hi-vis vest, 2 jacket, 3 overalls
    UPROPERTY() FLinearColor JacketColor = FLinearColor(0.9f, 0.25f, 0.02f);
    UPROPERTY() uint8 Trousers = 0;
    UPROPERTY() FLinearColor TrousersColor = FLinearColor(0.045f, 0.046f, 0.052f);
    UPROPERTY() uint8 Gloves = 1;
    UPROPERTY() uint8 Glasses = 0;
    UPROPERTY() uint8 Face = 0;          // 0 .. 4, which person of the body type
};

DECLARE_MULTICAST_DELEGATE_OneParam(FTerraOnMoney, int32 /*newBalance*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FTerraOnNotice, const FText& /*message*/, bool /*bWarning*/);
DECLARE_MULTICAST_DELEGATE(FTerraOnChanged);
