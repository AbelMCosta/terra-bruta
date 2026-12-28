// Isolated on lighting channel 1 so that the sun of the world does not reach the studio.
#include "Character/TerraCharacterPreview.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "TerraHumanComponent.h"

ATerraCharacterPreview::ATerraCharacterPreview()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Root);
    Human = CreateDefaultSubobject<UTerraHumanComponent>(TEXT("Human"));
    Human->bFullDetail = true;
    Human->SetupAttachment(Root);
    Rig = CreateDefaultSubobject<USceneComponent>(TEXT("Rig"));
    Rig->SetupAttachment(Root);

    auto Light = [this](const TCHAR* Name, const FVector& At, float Candelas, const FLinearColor& Color, bool bShadow)
    {
        UPointLightComponent* L = CreateDefaultSubobject<UPointLightComponent>(Name);
        L->SetupAttachment(Rig);
        L->SetRelativeLocation(At);
        L->IntensityUnits = ELightUnits::Candelas;
        L->Intensity = Candelas;
        L->LightColor = Color.ToFColor(true);
        L->AttenuationRadius = 900.f;
        L->SourceRadius = 60.f;
        L->CastShadows = bShadow;
        L->LightingChannels.bChannel0 = false;
        L->LightingChannels.bChannel1 = true;
    };
    // A portrait set-up. The rig looks along +X of the person: a soft key near the camera, a fill from the other
    // side and a light rim from behind.
    Light(TEXT("Key"), FVector(260.0, 100.0, 215.0), 24.f, FLinearColor(1.f, 0.97f, 0.93f), true);
    Light(TEXT("Fill"), FVector(250.0, -140.0, 130.0), 12.f, FLinearColor(0.90f, 0.94f, 1.f), false);
    Light(TEXT("Rim"), FVector(-170.0, -80.0, 220.0), 18.f, FLinearColor(0.90f, 0.95f, 1.f), false);

    // A soft studio wall behind the person; it turns with the camera.
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    Backdrop = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Backdrop"));
    Backdrop->SetupAttachment(Rig);
    Backdrop->SetStaticMesh(Plane.Object);
    Backdrop->SetRelativeLocationAndRotation(FVector(-220.0, 0.0, 150.0), FRotator(90.f, 0.f, 0.f));
    Backdrop->SetRelativeScale3D(FVector(7.0));
    Backdrop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Backdrop->CastShadow = false;
    Backdrop->SetVisibleInSceneCaptureOnly(true);

    Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Capture"));
    Capture->SetupAttachment(Rig);
    Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
    Capture->FOVAngle = 30.f;
    Capture->bCaptureEveryFrame = true;
    Capture->bCaptureOnMovement = false;
    Capture->PrimaryComponentTick.bTickEvenWhenPaused = true;
    Capture->ShowFlags.SetAtmosphere(false);
    Capture->ShowFlags.SetFog(false);
    Capture->ShowFlags.SetVolumetricFog(false);
    Capture->ShowFlags.SetSkyLighting(false);
    Capture->ShowFlags.SetMotionBlur(false);
    FPostProcessSettings& Post = Capture->PostProcessSettings;
    Post.bOverride_AutoExposureMethod = true;
    Post.AutoExposureMethod = AEM_Manual;
    Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
    Post.AutoExposureApplyPhysicalCameraExposure = false;
    Post.bOverride_AutoExposureBias = true;
    Post.AutoExposureBias = 0.f;
    // Colours as they are chosen: without the filmic curve, which darkens and reddens skin in soft light.
    Post.bOverride_ToneCurveAmount = true;
    Post.ToneCurveAmount = 0.f;
    Post.bOverride_ExpandGamut = true;
    Post.ExpandGamut = 0.f;
}

void ATerraCharacterPreview::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    const TCHAR* Wall = TEXT("/Game/Terra/Character/Human/M_Human_Backdrop");
    UMaterialInterface* Paint = FPackageName::DoesPackageExist(Wall) ? LoadObject<UMaterialInterface>(nullptr, Wall) : nullptr;
    if (Paint) { Backdrop->SetMaterial(0, Paint); }
    Backdrop->SetVisibility(Paint != nullptr);
    RenderTarget = NewObject<UTextureRenderTarget2D>(this, NAME_None, RF_Transient);
    RenderTarget->RenderTargetFormat = RTF_RGBA8_SRGB;
    RenderTarget->ClearColor = FLinearColor(0.012f, 0.014f, 0.017f, 1.f);
    RenderTarget->InitAutoFormat(768, 1024);
    Capture->TextureTarget = RenderTarget;
    Frame();
}

void ATerraCharacterPreview::SetLook(const FTerraCharacterLook& Look)
{
    Height = FMath::Clamp(Look.Height, 1.5f, 2.1f);
    Human->ApplyLook(Look);

    TArray<UPrimitiveComponent*> Parts;
    GetComponents(Parts);
    Capture->ClearShowOnlyComponents();
    if (AActor* Meta = Human->MetaHumanActor())
    {
        TArray<UPrimitiveComponent*> MetaParts;
        Meta->GetComponents(MetaParts);
        Parts.Append(MetaParts);
    }
    for (UPrimitiveComponent* Part : Parts)
    {
        Part->SetLightingChannels(false, true, false);
        Capture->ShowOnlyComponent(Part);
    }
}

void ATerraCharacterPreview::Orbit(float DeltaYaw)
{
    Yaw = FMath::Fmod(Yaw + DeltaYaw, 360.f);
}

void ATerraCharacterPreview::Zoom(float Delta)
{
    Closeness = FMath::Clamp(Closeness + Delta * 0.12f, 0.f, 1.f);
}

void ATerraCharacterPreview::Frame()
{
    Rig->SetRelativeRotation(FRotator(0.f, Yaw, 0.f));
    const float Scale = Height / 1.78f;
    const float Focus = FMath::Lerp(92.f, 163.f, Shown) * Scale;
    const float Distance = FMath::Lerp(310.f, 92.f, Shown) * Scale;
    Capture->SetRelativeLocationAndRotation(FVector(Distance, 0.0, Focus + FMath::Lerp(10.f, 1.f, Shown)),
        FRotator(FMath::Lerp(-2.f, -0.7f, Shown), 180.f, 0.f));
}

void ATerraCharacterPreview::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const float Dt = FMath::Min(DeltaSeconds, 0.05f);
    Shown += (Closeness - Shown) * (1.f - FMath::Exp(-10.f * Dt));
    Frame();

    FTerraAnimInput Idle;
    // Looks into the lens while it is in front of the person.
    const float Rad = FMath::DegreesToRadians(Yaw);
    Idle.LookDir = FVector3f(FMath::Cos(Rad), FMath::Sin(Rad), 0.f);
    Human->Animate(Idle, Dt);
}
