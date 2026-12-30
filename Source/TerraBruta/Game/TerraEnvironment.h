// Sun, moon, sky, clouds, fog, sky light, post process and rain, all created from C++.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerraEnvironment.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPostProcessComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UVolumetricCloudComponent;

UCLASS()
class TERRABRUTA_API ATerraEnvironment : public AActor
{
    GENERATED_BODY()
public:
    ATerraEnvironment();
    void Apply(float Hours, float RainMmPerHour);
    struct FRoof { FTransform Frame; FBox Room; }; // closed cab, cm in the space of Frame
    void TickRain(float Dt, float RainMmPerHour, const FVector& Around, TConstArrayView<FRoof> Roofs);

private:
    UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
    UPROPERTY() TObjectPtr<UDirectionalLightComponent> Moon;
    UPROPERTY() TObjectPtr<USkyAtmosphereComponent> Atmosphere;
    UPROPERTY() TObjectPtr<UVolumetricCloudComponent> Clouds;
    UPROPERTY() TObjectPtr<UExponentialHeightFogComponent> Fog;
    UPROPERTY() TObjectPtr<USkyLightComponent> SkyLight;
    UPROPERTY() TObjectPtr<UPostProcessComponent> Post;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Drops;

    UPROPERTY() TObjectPtr<UMaterialInterface> RainMaterial;
    TArray<FTransform> DropTransforms;
    float Cover = 0.f;             // 0 clear .. 1 overcast
    float ShadowAngle = -1000.f;   // deg, sun direction in use
};
