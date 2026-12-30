// What each thing sounds like: the numbers behind the mixer's voices. Pitches in Hz, times in seconds.
#include "Audio/TerraSoundMix.h"

namespace TerraSound
{
namespace
{
struct FSoilVoice
{
    float Rumble, RumbleHz, Band, BandHz, BandDamp, Grit, GritRate, GritHz, GritDamp, Rough, RoughHz, Level;
};
const FSoilVoice& VoiceOf(terra::ESoil Soil)
{
    static constexpr FSoilVoice Topsoil = { 0.55f, 95.f, 0.45f, 650.f, 1.6f, 0.30f, 110.f, 1000.f, 1.2f, 0.35f, 5.f, 0.80f };
    static constexpr FSoilVoice Sand = { 0.22f, 110.f, 0.60f, 2500.f, 1.7f, 0.25f, 700.f, 4600.f, 1.0f, 0.18f, 3.f, 0.70f };
    static constexpr FSoilVoice Clay = { 0.65f, 80.f, 0.55f, 360.f, 1.1f, 0.10f, 40.f, 700.f, 1.4f, 0.60f, 8.f, 0.85f };
    static constexpr FSoilVoice Gravel = { 0.24f, 120.f, 0.25f, 1500.f, 1.5f, 1.00f, 420.f, 2700.f, 0.5f, 0.35f, 9.f, 0.75f };
    static constexpr FSoilVoice Mud = { 0.45f, 70.f, 0.45f, 300.f, 0.9f, 0.04f, 30.f, 600.f, 1.5f, 0.45f, 4.f, 0.80f };
    static constexpr FSoilVoice Rock = { 0.32f, 150.f, 0.28f, 1900.f, 0.7f, 1.10f, 170.f, 3300.f, 0.25f, 0.60f, 13.f, 0.75f };
    static constexpr FSoilVoice Rubble = { 0.36f, 130.f, 0.25f, 1100.f, 1.3f, 1.10f, 230.f, 1700.f, 0.40f, 0.45f, 9.f, 0.75f };
    switch (Soil)
    {
    case terra::ESoil::Topsoil: return Topsoil;
    case terra::ESoil::Sand: return Sand;
    case terra::ESoil::Clay: return Clay;
    case terra::ESoil::Gravel: return Gravel;
    case terra::ESoil::Mud: return Mud;
    case terra::ESoil::Rubble: return Rubble;
    default: return Rock;
    }
}
bool IsFine(terra::ESoil S) { return S == terra::ESoil::Topsoil || S == terra::ESoil::Sand || S == terra::ESoil::Clay || S == terra::ESoil::Mud; }

FBed Dress(terra::ESoil Soil, float Moisture)
{
    const FSoilVoice& S = VoiceOf(Soil);
    const float Wet = FMath::Clamp(Moisture, 0.f, 1.f), Soak = IsFine(Soil) ? Wet : 0.35f * Wet; // water dulls what is fine
    FBed B;
    B[FBed::Rumble] = S.Rumble; B[FBed::RumbleHz] = S.RumbleHz;
    B[FBed::Band] = S.Band; B[FBed::BandHz] = S.BandHz * (1.f - 0.5f * Soak); B[FBed::BandDamp] = S.BandDamp;
    B[FBed::Grit] = S.Grit * (1.f - 0.7f * Soak); B[FBed::GritRate] = S.GritRate; B[FBed::GritHz] = S.GritHz * (1.f - 0.3f * Soak); B[FBed::GritDamp] = S.GritDamp;
    B[FBed::Rough] = S.Rough; B[FBed::RoughHz] = S.RoughHz;
    B[FBed::Babble] = 0.5f * FMath::SmoothStep(0.65f, 0.95f, Wet) * (IsFine(Soil) ? 1.f : 0.4f); B[FBed::BabbleRate] = 7.f; B[FBed::BabbleHz] = 380.f;
    return B;
}
}

FBed Cutting(terra::ESoil Soil, float Moisture, float Force, float Speed)
{
    FBed B = Dress(Soil, Moisture);
    const float Pace = FMath::Clamp(Speed / 1.5f, 0.f, 1.f), Push = FMath::Pow(FMath::Clamp(Force, 0.f, 1.f), 0.6f);
    B[FBed::Gain] = 0.55f * VoiceOf(Soil).Level * Push * FMath::Clamp(Pace * 4.f, 0.f, 1.f) * (0.45f + 0.55f * Pace);
    B[FBed::BandHz] *= 0.7f + 0.5f * Pace;
    B[FBed::GritRate] *= 0.35f + 0.9f * Pace;
    B[FBed::RoughHz] *= 0.5f + Pace;
    B[FBed::Rumble] *= 0.6f + 0.6f * Push; // a heavy cut groans
    return B;
}

FBed Pouring(terra::ESoil Soil, float Moisture, float Flow, float Fall)
{
    FBed B = Dress(Soil, Moisture);
    const float Amount = FMath::Clamp(FMath::Sqrt(FMath::Max(0.f, Flow) / 1.5f), 0.f, 1.f), Hard = FMath::Clamp(Fall / 6.f, 0.f, 1.f);
    B[FBed::Gain] = 0.60f * VoiceOf(Soil).Level * Amount * (0.4f + 0.6f * Hard);
    B[FBed::Rumble] *= 0.4f + 0.8f * Amount;
    B[FBed::Band] *= 0.9f;
    B[FBed::BandHz] *= 1.15f;
    B[FBed::Grit] = FMath::Max(B[FBed::Grit], 0.18f) * 1.1f;
    B[FBed::GritRate] *= 0.25f + 1.1f * Amount;
    B[FBed::Rough] *= 0.6f;
    return B;
}

FBed Running(float Flow, float Speed)
{
    FBed B;
    const float Pace = FMath::Clamp(Speed / 2.5f, 0.f, 1.f);
    B[FBed::Gain] = 0.42f * FMath::Clamp(Flow, 0.f, 1.f);
    B[FBed::Rumble] = 0.25f * Pace; B[FBed::RumbleHz] = 140.f;
    B[FBed::Band] = 0.08f + 0.34f * Pace; B[FBed::BandHz] = 1100.f + 500.f * Pace; B[FBed::BandDamp] = 1.9f; // fast water roars, slow water babbles
    B[FBed::Rough] = 0.20f; B[FBed::RoughHz] = 1.5f;
    B[FBed::Babble] = 0.75f - 0.15f * Pace; B[FBed::BabbleRate] = 4.5f + 4.f * Pace; B[FBed::BabbleHz] = 760.f;
    return B;
}

FBed Wade(float Depth, float Speed)
{
    FBed B;
    const float Pace = FMath::Clamp(Speed / 2.5f, 0.f, 1.f), Deep = FMath::Clamp(Depth / 0.6f, 0.f, 1.f);
    B[FBed::Gain] = 0.50f * Pace * (0.35f + 0.65f * Deep);
    B[FBed::Rumble] = 0.30f * Deep; B[FBed::RumbleHz] = 110.f;
    B[FBed::Band] = 0.35f; B[FBed::BandHz] = 1000.f - 350.f * Deep; B[FBed::BandDamp] = 1.5f;
    B[FBed::Rough] = 0.75f; B[FBed::RoughHz] = 2.2f + 2.f * Pace; // sloshes
    B[FBed::Babble] = 0.60f; B[FBed::BabbleRate] = 6.f; B[FBed::BabbleHz] = 620.f - 150.f * Deep;
    return B;
}

FBed Blowing(float Strength, bool bInside)
{
    FBed B;
    const float S = FMath::Clamp(Strength, 0.f, 1.f);
    B[FBed::Gain] = (0.05f + 0.24f * S) * (bInside ? 0.35f : 1.f);
    B[FBed::Cut] = bInside ? 700.f : 5000.f;
    B[FBed::Rumble] = 0.45f; B[FBed::RumbleHz] = 90.f + 60.f * S;
    B[FBed::Band] = 0.65f; B[FBed::BandHz] = 330.f + 330.f * S; B[FBed::BandDamp] = 1.0f;
    B[FBed::Rough] = 0.75f; B[FBed::RoughHz] = 0.35f + 0.4f * S; // gusts
    return B;
}

FBed Raining(float MmPerHour, bool bInside)
{
    FBed B;
    const float S = FMath::Clamp(FMath::Sqrt(FMath::Max(0.f, MmPerHour) / 25.f), 0.f, 1.f);
    B[FBed::Gain] = 0.30f * S;
    B[FBed::Rough] = 0.12f; B[FBed::RoughHz] = 0.8f;
    if (bInside) // on the roof of the cab
    {
        B[FBed::Band] = 0.30f; B[FBed::BandHz] = 520.f; B[FBed::BandDamp] = 1.3f;
        B[FBed::Grit] = 0.60f; B[FBed::GritRate] = 40.f + 260.f * S; B[FBed::GritHz] = 900.f; B[FBed::GritDamp] = 0.5f;
        B[FBed::Cut] = 2600.f;
    }
    else
    {
        B[FBed::Band] = 0.60f; B[FBed::BandHz] = 4200.f; B[FBed::BandDamp] = 1.9f;
        B[FBed::Grit] = 0.35f; B[FBed::GritRate] = 60.f + 500.f * S; B[FBed::GritHz] = 2600.f; B[FBed::GritDamp] = 0.8f;
        B[FBed::Cut] = 9000.f;
    }
    return B;
}

EGround GroundOf(const terra::TerrainSample& S)
{
    if (S.waterDepth > 0.03f) { return EGround::Water; }
    if (IsFine(S.soil) && S.moisture > 0.75f && S.compaction < 0.8f) { return EGround::Mud; }
    if (S.grass > 0.35f) { return EGround::Grass; }
    switch (S.soil)
    {
    case terra::ESoil::Topsoil: return EGround::Earth;
    case terra::ESoil::Sand: return EGround::Sand;
    case terra::ESoil::Clay: return EGround::Clay;
    case terra::ESoil::Mud: return EGround::Mud;
    case terra::ESoil::Gravel: case terra::ESoil::Rubble: return EGround::Gravel;
    default: return EGround::Rock;
    }
}

FHit StepOn(EGround Ground, float Wet, float Speed)
{
    FHit H;
    switch (Ground)
    {
    case EGround::Grass: H.Attack = 0.012f; H.Decay = 0.045f; H.Body = 0.45f; H.BodyHz = 1100.f; H.Damp = 1.8f; H.Grit = 0.25f; H.GritRate = 600.f; H.GritHz = 3800.f; H.Thump = 0.30f; H.ThumpHz = 72.f; break;
    case EGround::Earth: H.Attack = 0.004f; H.Decay = 0.032f; H.Body = 0.65f; H.BodyHz = 430.f; H.Damp = 1.5f; H.Grit = 0.18f; H.GritRate = 300.f; H.GritHz = 1900.f; H.Thump = 0.45f; H.ThumpHz = 78.f; break;
    case EGround::Sand: H.Attack = 0.020f; H.Decay = 0.055f; H.Body = 0.60f; H.BodyHz = 2300.f; H.Damp = 1.8f; H.Grit = 0.12f; H.GritRate = 1500.f; H.GritHz = 5000.f; H.Thump = 0.12f; H.ThumpHz = 62.f; break;
    case EGround::Clay: H.Attack = 0.005f; H.Decay = 0.038f; H.Body = 0.70f; H.BodyHz = 300.f; H.Slide = 0.7f; H.Damp = 1.1f; H.Thump = 0.45f; H.ThumpHz = 66.f; break;
    case EGround::Gravel: H.Attack = 0.006f; H.Decay = 0.052f; H.Body = 0.22f; H.BodyHz = 1300.f; H.Damp = 1.6f; H.Grit = 0.85f; H.GritRate = 1000.f; H.GritHz = 2900.f; H.Thump = 0.25f; H.ThumpHz = 74.f; break;
    case EGround::Mud: H.Attack = 0.018f; H.Decay = 0.065f; H.Body = 0.75f; H.BodyHz = 280.f; H.Slide = 2.3f; H.Damp = 0.6f; H.Thump = 0.25f; H.ThumpHz = 58.f; break;
    case EGround::Rock: H.Attack = 0.0008f; H.Decay = 0.013f; H.Body = 0.75f; H.BodyHz = 1700.f; H.Damp = 0.8f; H.Grit = 0.20f; H.GritRate = 500.f; H.GritHz = 4200.f; H.Thump = 0.40f; H.ThumpHz = 120.f; break;
    default: return Splash(0.25f + 0.12f * Speed);
    }
    if (Ground != EGround::Rock && Ground != EGround::Gravel && Ground != EGround::Mud) // the wetter, the more it sucks at the boot
    {
        const float W = FMath::SmoothStep(0.35f, 0.8f, Wet);
        H.BodyHz *= 1.f - 0.35f * W;
        H.Slide = FMath::Lerp(H.Slide, 2.1f, W);
        H.Damp = FMath::Lerp(H.Damp, 0.7f, W);
        H.Attack = FMath::Lerp(H.Attack, 0.014f, W);
        H.Decay *= 1.f + 0.5f * W;
        H.Thump *= 1.f - 0.4f * W;
        H.Grit *= 1.f - 0.7f * W;
    }
    H.Gain = 0.16f + 0.05f * FMath::Clamp(Speed, 0.f, 5.f);
    return H;
}

FHit Splash(float Size)
{
    FHit H;
    const float S = FMath::Clamp(Size, 0.f, 1.f);
    H.Attack = 0.008f; H.Decay = 0.06f + 0.07f * S;
    H.Body = 0.65f; H.BodyHz = 1300.f - 500.f * S; H.Slide = 1.7f; H.Damp = 1.6f;
    H.Grit = 0.45f; H.GritRate = 700.f; H.GritHz = 2000.f;
    H.Thump = 0.25f * S; H.ThumpHz = 85.f;
    H.Gain = 0.18f + 0.30f * S;
    return H;
}

FHit Thud(terra::ESoil Soil, float Moisture, float Litres, float Fall)
{
    const FSoilVoice& S = VoiceOf(Soil);
    const float Heavy = FMath::Clamp(FMath::Loge(1.f + FMath::Max(0.f, Litres)) / 4.f, 0.f, 1.f), Hard = FMath::Clamp(Fall / 6.f, 0.f, 1.f);
    const bool bStone = !IsFine(Soil);
    FHit H;
    H.Attack = bStone ? 0.001f : 0.004f;
    H.Decay = (bStone ? 0.020f : 0.035f) + 0.05f * Heavy;
    H.Body = 0.6f; H.BodyHz = S.BandHz * 0.7f * (1.f - 0.4f * Heavy) * (IsFine(Soil) ? 1.f - 0.4f * FMath::Clamp(Moisture, 0.f, 1.f) : 1.f); H.Damp = bStone ? 0.8f : 1.5f;
    H.Grit = 0.5f * S.Grit; H.GritRate = 350.f; H.GritHz = S.GritHz;
    H.Thump = 0.2f + 0.6f * Heavy; H.ThumpHz = 105.f - 50.f * Heavy;
    H.Gain = (0.06f + 0.34f * Heavy) * (0.3f + 0.7f * Hard);
    return H;
}

FHit Click()
{
    FHit H;
    H.Bus = EBus::Menu;
    H.Attack = 0.0015f; H.Decay = 0.007f;
    H.Body = 0.35f; H.BodyHz = 1500.f; H.Damp = 0.7f;
    H.Thump = 0.30f; H.ThumpHz = 340.f;
    H.Cut = 5000.f;
    H.Gain = 0.16f;
    return H;
}
}