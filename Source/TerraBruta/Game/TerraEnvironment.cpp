#include "Game/TerraEnvironment.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

static TAutoConsoleVariable<float> CVarSunStep(TEXT("terra.SunStep"), 0.02f, TEXT("Degrees the sun turns at a time; 0 = every frame. Each turn redraws the cached shadows."));
static TAutoConsoleVariable<float> CVarMoon(TEXT("terra.Moon"), 0.4f, TEXT("Moonlight, lux."));
static TAutoConsoleVariable<float> CVarMinEV(TEXT("terra.MinEV"), -3.f, TEXT("Darkest scene the camera still adapts to, EV100: keeps night dark and lamps from burning out."));
static TAutoConsoleVariable<float> CVarNightSky(TEXT("terra.NightSky"), 2.5f, TEXT("Sky light at night, factor."));

ATerraEnvironment::ATerraEnvironment()
{
    Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
    SetRootComponent(Sun);
    Sun->SetMobility(EComponentMobility::Movable);
    Sun->SetAtmosphereSunLight(true);
    Sun->LightSourceAngle = 0.54f;

    Moon = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Moon"));
    Moon->SetupAttachment(Sun);
    Moon->SetUsingAbsoluteRotation(true);
    Moon->SetMobility(EComponentMobility::Movable);
    Moon->SetLightColor(FLinearColor(0.45f, 0.58f, 0.9f));

    Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
    Atmosphere->SetupAttachment(Sun);

    Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Clouds"));
    Clouds->SetupAttachment(Sun);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> CloudMat(
        TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"));
    if (CloudMat.Succeeded()) { Clouds->SetMaterial(CloudMat.Object); }
    // The clouds were the dearest single pass of a wide view (2.7 ms at 1440p). Half the steps look the same on this soft sky.
    Clouds->ViewSampleCountScale = 0.5f;

    Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
    Fog->SetupAttachment(Sun);
    Fog->SetUsingAbsoluteRotation(true);

    SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
    SkyLight->SetupAttachment(Sun);
    SkyLight->SetMobility(EComponentMobility::Movable);
    SkyLight->bRealTimeCapture = true;

    Post = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Post"));
    Post->SetupAttachment(Sun);
    Post->bUnbound = true;
    FPostProcessSettings& P = Post->Settings;
    P.bOverride_BloomIntensity = true;       P.BloomIntensity = 0.35f;
    P.bOverride_VignetteIntensity = true;    P.VignetteIntensity = 0.25f;
    P.bOverride_MotionBlurAmount = true;     P.MotionBlurAmount = 0.f;
    P.bOverride_AutoExposureBias = true;     P.AutoExposureBias = 0.f;
    P.bOverride_ColorSaturation = true;      P.ColorSaturation = FVector4(1.16, 1.16, 1.16, 1.0);
    P.bOverride_ColorContrast = true;        P.ColorContrast = FVector4(1.08, 1.08, 1.08, 1.0);
    // Stylised light: warm where the sun falls, slightly blue in the shade.
    P.bOverride_ColorGainHighlights = true;  P.ColorGainHighlights = FVector4(1.05, 1.0, 0.93, 1.0);
    P.bOverride_ColorGainShadows = true;     P.ColorGainShadows = FVector4(0.94, 0.99, 1.1, 1.0);

    Drops = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Rain"));
    Drops->SetupAttachment(Sun);
    Drops->SetUsingAbsoluteLocation(true);
    Drops->SetUsingAbsoluteRotation(true);
    Drops->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Drops->SetCastShadow(false);
    Drops->bAffectDynamicIndirectLighting = false;
    Drops->bAffectDistanceFieldLighting = false;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Drops->SetStaticMesh(CubeAsset.Object);
}

void ATerraEnvironment::Apply(float Hours, float Rain)
{
    const float Day = FMath::Sin((Hours - 6.f) / 12.f * PI);    // 1 at noon, -1 at midnight
    // Clouds close in and clear up over some seconds.
    Cover = FMath::FInterpConstantTo(Cover, FMath::Clamp(Rain / 15.f, 0.f, 1.f), GetWorld()->GetDeltaSeconds(), 0.15f);
    const float Overcast = Cover;
    const float Elevation = Day * 48.f; // stays low enough for relief to cast readable shadows
    // Any change of direction redraws the cached shadows. Steps of 0.02 degrees cannot be seen and cost nothing measurable at 1440p;
    // turning every frame cost 0.4 to 2.4 ms, and the earlier 0.3 degrees made the shadows jump.
    if (FMath::Abs(FMath::FindDeltaAngleDegrees(ShadowAngle, Hours * 15.f)) >= CVarSunStep.GetValueOnGameThread())
    {
        ShadowAngle = Hours * 15.f;
        Sun->SetWorldRotation(FRotator(-Elevation, ShadowAngle, 0.f));
        Moon->SetWorldRotation(FRotator(-FMath::Max(20.f, -Elevation), ShadowAngle + 180.f, 0.f));
    }
    Sun->SetIntensity(FMath::SmoothStep(-0.05f, 0.15f, Day) * FMath::Lerp(9.f, 0.7f, Overcast)); // heavy cloud leaves mostly sky light
    const float Warm = FMath::SmoothStep(0.f, 0.35f, Day);
    Sun->SetLightColor(FMath::Lerp(FLinearColor(1.f, 0.55f, 0.3f), FLinearColor(1.f, 0.92f, 0.79f), Warm));
    Moon->SetIntensity(FMath::SmoothStep(-0.05f, 0.15f, -Day) * CVarMoon.GetValueOnGameThread() * FMath::Lerp(1.f, 0.25f, Overcast));
    // The sky is lit by the sun, so dimming the sun alone keeps the look of a clear day: under cloud the light
    // comes from the whole sky, flatter, darker and with less colour.
    SkyLight->SetIntensity(FMath::Lerp(1.f, 5.f, Overcast) * FMath::Lerp(1.f, CVarNightSky.GetValueOnGameThread(), FMath::SmoothStep(-0.05f, 0.15f, -Day)));
    Sun->SetLightSourceAngle(FMath::Lerp(0.54f, 5.f, Overcast));
    Post->Settings.bOverride_AutoExposureMinBrightness = true;
    Post->Settings.AutoExposureMinBrightness = CVarMinEV.GetValueOnGameThread();
    Post->Settings.AutoExposureBias = -0.3f * Overcast;
    const double Colour = FMath::Lerp(1.16, 0.88, double(Overcast));
    Post->Settings.ColorSaturation = FVector4(Colour, Colour, Colour, 1.0);
    Fog->SetFogDensity(FMath::Lerp(0.008f, 0.06f, Overcast));
    Fog->SetFogHeightFalloff(0.12f);
    Fog->SetVolumetricFog(true);
}

void ATerraEnvironment::TickRain(float Dt, float Rain, const FVector& Around, TConstArrayView<FRoof> Roofs)
{
    const int32 Wanted = Rain > 0.1f ? FMath::Clamp(int32(Rain * 350.f), 500, 7000) : 0;
    constexpr float Half = 900.f, Top = 800.f;   // cm: dense near the camera, fog does the distance
    if (Wanted > 0 && !RainMaterial)
    {
        RainMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Terra/World/M_Rain.M_Rain"));
        // Without its material the rain would be opaque bars: draw none.
        if (!RainMaterial) { Drops->SetVisibility(false); }
        else { Drops->SetVisibility(true); Drops->SetMaterial(0, RainMaterial); }
    }
    if (DropTransforms.Num() != Wanted)
    {
        Drops->ClearInstances();
        DropTransforms.Reset();
        for (int32 I = 0; I < Wanted; ++I)
        {
            const FVector Pos = Around + FVector(FMath::FRandRange(-Half, Half), FMath::FRandRange(-Half, Half), FMath::FRandRange(-200.f, Top));
            DropTransforms.Add(FTransform(FQuat::Identity, Pos, FVector(0.01, 0.01, FMath::FRandRange(0.35, 0.7))));
            Drops->AddInstance(DropTransforms.Last(), true);
        }
    }
    if (Wanted == 0) { return; }
    for (FTransform& T : DropTransforms)
    {
        FVector Pos = T.GetLocation() - FVector(0.f, 0.f, 900.f * Dt);
        if (Pos.Z < Around.Z - 300.f || FVector::Dist2D(Pos, Around) > Half * 1.5f)
        {
            Pos = Around + FVector(FMath::FRandRange(-Half, Half), FMath::FRandRange(-Half, Half), FMath::FRandRange(Top * 0.6f, Top));
        }
        T.SetLocation(Pos);
        // Thin streaks: about one and a half pixels wide at any distance, never a bar across the view.
        double Wide = FMath::Max(0.12, 0.0011 * FVector::Dist(Pos, Around)) * 0.01;
        const double Long = T.GetScale3D().Z;
        for (const FRoof& R : Roofs) // a roof stops it: nothing is drawn from there down
        {
            const FVector In = R.Frame.InverseTransformPositionNoScale(Pos);
            if (In.X > R.Room.Min.X && In.X < R.Room.Max.X && In.Y > R.Room.Min.Y && In.Y < R.Room.Max.Y && In.Z < R.Room.Max.Z + 50.0 * Long) { Wide = 0.0; break; }
        }
        T.SetScale3D(FVector(Wide, Wide, Long));
    }
    Drops->BatchUpdateInstancesTransforms(0, DropTransforms, true, true, true);
}
