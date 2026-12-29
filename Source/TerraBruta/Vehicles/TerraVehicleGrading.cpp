// Automatic levelling of the dozer blade. Along stakes it follows the staked grade; anywhere else it holds the plane the cutting edge
// was on when the driver switched it on, with fine adjustment of height and slope. It only gives the core a plane to follow: the real
// lift and tilt cylinders do the work, at their own speed and force.
#include "Vehicles/TerraVehicleActor.h"

#include "Game/TerraGameSubsystem.h"
#include "InputActionValue.h"
#include "UI/TerraKeys.h"

#define LOCTEXT_NAMESPACE "TerraGrading"

namespace
{
constexpr float HeightStep = 0.01f, SlopeStep = 0.005f; // one press of the fine adjustment: 1 cm, 0.5 %
constexpr float EaseMax = 0.30f, EaseUp = 0.16f, EaseDown = 0.05f; // m and m/s: how far and fast the blade gives way when it is too much
}

// Middle of the cutting edge, and the way it runs.
bool ATerraVehicleActor::BladeEdge(terra::Vec3& Where, terra::Vec3& Across) const
{
    for (const terra::PartPose& P : Machine->Parts())
    {
        if (P.part != terra::EPart::Blade) { continue; }
        const terra::Transform& M = Machine->ModelTransform();
        Where = M.ToWorld(P.local.pos);
        Across = M.rot.Rotate(P.local.rot.Rotate({ 0.f, 1.f, 0.f }));
        return true;
    }
    return false;
}

bool ATerraVehicleActor::GradeAt(const terra::Vec3& Where, terra::Vec3& Point, terra::Vec3& Normal) const
{
    if (Grading.Mode == ETerraGrading::Hold)
    {
        terra::Vec3 Ahead = Grading.Ahead;
        Ahead.z += Grading.Slope;
        Point = Grading.Point + terra::Vec3(0.f, 0.f, Grading.Raise);
        Normal = terra::Normalize(terra::Cross(Ahead, Grading.Across));
        return Normal.z > 0.3f;
    }
    const UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    return Game && Game->SampleGrade(Where, Point, Normal) && Normal.z > 0.3f;
}

float ATerraVehicleActor::HeldSlope() const
{
    return Grading.Ahead.z + Grading.Slope; // Ahead is one metre long seen from above
}

// Arms moving and the bucket lever at rest: the bucket keeps the angle it had. Moving its lever sets a new one.
void ATerraVehicleActor::LevelLoader(terra::VehicleInput& In)
{
    if (VehicleType != ETerraVehicle::WheelLoader || !Level.on || FMath::Abs(In.hydraulic[0]) < 0.05f || FMath::Abs(In.hydraulic[1]) >= 0.05f) { bLoaderHolds = false; return; }
    float Now = 0.f;
    for (const terra::PartPose& P : Machine->Parts())
    {
        if (P.part != terra::EPart::Bucket) { continue; }
        const terra::Vec3 Lip = P.local.rot.Rotate({ 1.f, 0.f, 0.f });
        Now = FMath::Atan2(Lip.z, Lip.x);
    }
    if (!bLoaderHolds) { bLoaderHolds = true; LoaderAngle = Now; }
    In.hydraulic[1] = FMath::Clamp(-8.f * FMath::FindDeltaAngleRadians(LoaderAngle, Now), -1.f, 1.f); // positive curls the bucket back
}

void ATerraVehicleActor::OnGrade()
{
    UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    const auto Say = [Game](const FText& What) { if (Game) { Game->Notify(What); } };
    if (VehicleType == ETerraVehicle::Excavator || VehicleType == ETerraVehicle::WheelLoader)
    {
        Level.on = !Level.on;
        Say(Level.on ? LOCTEXT("BucketOn", "Nivelamento do balde ligado") : LOCTEXT("BucketOff", "Nivelamento do balde desligado"));
        return;
    }
    terra::Vec3 Edge, Across, Point, Normal;
    if (VehicleType != ETerraVehicle::Dozer || !BladeEdge(Edge, Across)) { return; }
    const ETerraGrading Was = Grading.Mode;
    Grading = FTerraGrading();
    if (Was == ETerraGrading::Hold) { Say(LOCTEXT("Off", "Nivelamento automático desligado")); return; }
    // Off: the stakes when the blade is over them. From the stakes, or away from any: the height of the edge as it is now.
    if (Was == ETerraGrading::Off && GradeAt(Edge, Point, Normal))
    {
        Grading.Mode = ETerraGrading::Stakes;
        Say(FText::Format(LOCTEXT("Stakes", "Nivelamento ligado: segue as estacas. {0} outra vez: manter a altura actual"), TerraKeys::Label(ETerraKey::Grade)));
        return;
    }
    const terra::Vec3 F = Machine->ModelTransform().rot.Rotate({ 1.f, 0.f, 0.f });
    const float Flat = FMath::Max(0.2f, FMath::Sqrt(F.x * F.x + F.y * F.y));
    Grading.Mode = ETerraGrading::Hold;
    Grading.Point = Edge;
    Grading.Ahead = F * (1.f / Flat);
    Grading.Across = Across;
    Say(Was == ETerraGrading::Stakes ? LOCTEXT("Hold", "Nivelamento ligado: mantém a altura e a inclinação actuais da lâmina")
                                     : LOCTEXT("HoldOutside", "Fora das estacas: mantém a altura e a inclinação actuais da lâmina"));
}

void ATerraVehicleActor::OnGradeTrim(const FInputActionValue& Value)
{
    if (Grading.Mode != ETerraGrading::Hold) { return; }
    const FVector2D V = Value.Get<FVector2D>();
    Grading.Raise = FMath::Clamp(Grading.Raise + HeightStep * float(FMath::RoundToInt(V.Y)), -2.f, 2.f);
    Grading.Slope = FMath::Clamp(Grading.Slope + SlopeStep * float(FMath::RoundToInt(V.X)), -0.3f, 0.3f);
}

void ATerraVehicleActor::ApplyGrading(terra::VehicleInput& In, float Dt)
{
    if (Grading.Mode == ETerraGrading::Off) { return; }
    if (FMath::Abs(In.hydraulic[0]) > 0.3f || FMath::Abs(In.hydraulic[1]) > 0.3f) // the driver takes the blade back
    {
        Grading = FTerraGrading();
        if (UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>()) { Game->Notify(LOCTEXT("Back", "Nivelamento desligado: a lâmina é tua")); }
        return;
    }
    terra::Vec3 Edge, Across;
    In.autoGrade = BladeEdge(Edge, Across) && GradeAt(Edge, In.gradePoint, In.gradeNormal);
    Grading.bWaiting = !In.autoGrade;
    // Too much soil for the tracks or the engine: the edge rises a little until the machine moves again, then goes back down.
    const terra::VehicleTelemetry T = Machine->Telemetry();
    const bool bPushing = FMath::Abs(In.throttle) > 0.2f;
    const bool bHeavy = In.autoGrade && bPushing && T.bladeForce > 20000.f && (FMath::Abs(T.slip) > 0.35f || FMath::Abs(T.speed) < 0.3f || T.bladeForce > 170000.f);
    Grading.Ease = FMath::Clamp(Grading.Ease + Dt * (bHeavy ? EaseUp : -EaseDown), 0.f, EaseMax);
    In.gradePoint.z += Grading.Ease;
}

FText ATerraVehicleActor::GradingWord() const
{
    return Grading.Mode == ETerraGrading::Off ? LOCTEXT("WordOff", "DESLIGADO") : Grading.bWaiting ? LOCTEXT("WordWait", "EM ESPERA") : LOCTEXT("WordOn", "LIGADO");
}

FText ATerraVehicleActor::GradingNote() const
{
    if (Grading.Mode == ETerraGrading::Off) { return FText::Format(LOCTEXT("NoteOff", "tecla {0} para ligar"), TerraKeys::Label(ETerraKey::Grade)); }
    if (Grading.bWaiting) { return LOCTEXT("NoteWait", "fora das estacas"); }
    if (Grading.Ease > 0.02f) { return LOCTEXT("NoteEase", "alivia: carga a mais"); }
    if (Grading.Mode == ETerraGrading::Stakes) { return LOCTEXT("NoteStakes", "segue as estacas"); }
    FNumberFormattingOptions One;
    One.MinimumFractionalDigits = One.MaximumFractionalDigits = 1;
    return FText::Format(LOCTEXT("NoteHold", "mantém a altura {0} cm, rampa {1} %"), FText::FromString(FString::Printf(TEXT("%+d"), FMath::RoundToInt(Grading.Raise * 100.f))), FText::AsNumber(HeldSlope() * 100.f, &One));
}

#undef LOCTEXT_NAMESPACE
