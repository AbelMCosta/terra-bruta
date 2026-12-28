// Studio used by the character editor: the person, three lights and a scene capture.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerraTypes.h"
#include "TerraCharacterPreview.generated.h"

class USceneCaptureComponent2D;
class UStaticMeshComponent;
class UTerraHumanComponent;
class UTextureRenderTarget2D;

UCLASS()
class TERRABRUTA_API ATerraCharacterPreview : public AActor
{
    GENERATED_BODY()
public:
    ATerraCharacterPreview();
    virtual void PostInitializeComponents() override;
    virtual void Tick(float DeltaSeconds) override;

    void SetLook(const FTerraCharacterLook& Look);
    UTextureRenderTarget2D* Target() const { return RenderTarget; }
    void Orbit(float DeltaYaw);   // degrees
    void Zoom(float Delta);       // positive = closer, about 1 per wheel notch
    void ShowHead(bool bHead) { Closeness = bHead ? 1.f : 0.f; }

private:
    void Frame();

    UPROPERTY() TObjectPtr<USceneComponent> Root;
    UPROPERTY() TObjectPtr<USceneComponent> Rig;   // camera and lights turn together
    UPROPERTY() TObjectPtr<UTerraHumanComponent> Human;
    UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Capture;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Backdrop;
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> RenderTarget;

    float Yaw = 20.f;
    float Closeness = 0.f;   // 0 full body .. 1 face
    float Shown = 0.f;
    float Height = 1.78f;
};
