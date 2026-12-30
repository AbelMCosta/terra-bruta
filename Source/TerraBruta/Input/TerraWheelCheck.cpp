#include "Input/TerraWheelCheck.h"

#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Input/TerraWheel.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "TerraWorldSubsystem.h"
#include "UI/TerraHUD.h"
#include "UI/TerraUiSettings.h"
#include "UnrealClient.h"
#include "Vehicles/TerraVehicleActor.h"

bool UTerraWheelCheck::ShouldCreateSubsystem(UObject* Outer) const
{
    FString Where;
    return FParse::Value(FCommandLine::Get(), TEXT("TerraWheelTest="), Where) && Super::ShouldCreateSubsystem(Outer);
}

void UTerraWheelCheck::Expect(bool bOk, const FString& What)
{
    Bad += bOk ? 0 : 1;
    UE_LOG(LogTerra, Display, TEXT("TERRA_WHEEL %s: %s"), bOk ? TEXT("ok") : TEXT("WRONG"), *What);
}

void UTerraWheelCheck::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    ATerraHUD* Hud = PC ? Cast<ATerraHUD>(PC->GetHUD()) : nullptr;
    UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (!Hud || !PC->GetPawn() || !World || !World->IsRunning()) { return; }
    if (Since == 0.0)
    {
        Since = FPlatformTime::Seconds();
        FParse::Value(FCommandLine::Get(), TEXT("TerraWheelTest="), Folder);
        // As the real ones report before they are touched: the pedals of the wheel in the middle, which is not where they rest.
        TArray<TerraDevices::FDevice>& P = TerraDevices::Pretend();
        P.SetNum(2);
        P[0].Id = TEXT("c24f046d"); P[0].Name = TEXT("Test Racing Wheel"); P[0].Maker = 0x046D; P[0].bWheel = true;
        P[1].Id = TEXT("12345678"); P[1].Name = TEXT("Test Joystick"); P[1].bStick = true;
        UTerraUiSettings* Prefs = GetMutableDefault<UTerraUiSettings>();
        Prefs->Devices.Reset();
        TerraWheel::Reset();
    }
    TerraDevices::FDevice& W = TerraDevices::Pretend()[0];
    TerraDevices::FDevice& J = TerraDevices::Pretend()[1];
    const auto Move = [](TerraDevices::FDevice& D, int32 Axis, float To) { D.Axis[Axis] = To; D.bLive[Axis] = true; };
    const auto Driving = [PC] { return Cast<ATerraVehicleActor>(PC->GetPawn()); };
    const auto Speed = [&] { return Driving() ? Driving()->Core()->Telemetry().speed : 0.f; };
    const auto Type = [](const FKey& K)
    {
        const uint32* Code = nullptr; const uint32* Char = nullptr;
        FInputKeyManager::Get().GetCodesFromKey(K, Code, Char);
        const FKeyEvent E(K, FModifierKeysState(), 0, false, Char ? *Char : 0, Code ? *Code : 0);
        FSlateApplication::Get().ProcessKeyDownEvent(E);
        FSlateApplication::Get().ProcessKeyUpEvent(E);
    };
    const auto Shot = [this](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(Folder / Name + TEXT(".png"), true, false); };
    if (FPlatformTime::Seconds() - Since < (Step == 0 ? 6.0 : Step == 12 || Step == 14 || Step == 17 ? 3.0 : 0.7)) { return; }
    Since = FPlatformTime::Seconds();
    using enum ETerraKey;
    switch (Step++)
    {
    case 0:
        Expect(TerraWheel::Get(ETerraAxis::Gas).Axis == 1 && TerraWheel::Get(ETerraAxis::LeverA).Device == J.Id, TEXT("wheel and joystick start with something to do"));
        Expect(TerraWheel::Value(ETerraAxis::Gas) == 0.f && TerraWheel::Value(ETerraAxis::Brake) == 0.f, TEXT("pedals that were never touched do nothing"));
        Move(W, 1, 1.f); Move(W, 5, 1.f);
        Expect(TerraWheel::Value(ETerraAxis::Gas) == 0.f, TEXT("a released pedal is zero"));
        Move(W, 1, -1.f);
        Expect(TerraWheel::Value(ETerraAxis::Gas) > 0.99f, TEXT("a pressed one is full"));
        Move(W, 1, 1.f);
        Hud->CloseAll();
        Hud->OpenScreen(ETerraScreen::Devices);
        break;
    // The page: the brake is really on slider 1 of the joystick, pressed towards the plus. It reports for the first time while the line listens.
    case 1: Type(EKeys::Down); Type(EKeys::Down); Type(EKeys::Enter); break;
    case 2: Shot(TEXT("waiting")); Move(J, 6, -0.98f); break;
    case 3: Expect(TerraWheel::Get(ETerraAxis::Brake).Device == W.Id, TEXT("page: the first report of an axis is not taken for a movement")); Move(J, 6, -0.2f); break;
    case 4: Move(J, 6, 1.f); break;
    case 5:
        Expect(TerraWheel::Get(ETerraAxis::Brake).Device == J.Id && TerraWheel::Get(ETerraAxis::Brake).Axis == 6 && TerraWheel::Value(ETerraAxis::Brake) > 0.99f, TEXT("page: the brake learnt its new pedal and its direction"));
        Move(J, 6, -1.f);
        Expect(TerraWheel::Value(ETerraAxis::Brake) == 0.f, TEXT("page: and where it rests"));
        TerraWheel::SetButton(int32(Use), { W.Id, 3 });
        Type(EKeys::Down); Type(EKeys::Enter); // reverse while held
        break;
    case 6: W.bDown[14] = true; break;
    case 7:
        Expect(TerraWheel::GetButton(TerraWheel::ReverseHeld).Button == 14 && TerraWheel::Reversing(), TEXT("page: the gear lever learnt"));
        W.bDown[14] = false;
        W.bDown[3] = true; // must not leave the page or get in anywhere
        break;
    case 8:
        Expect(Hud->IsMenuOpen() && !Driving(), TEXT("page: the buttons press no keys"));
        W.bDown[3] = false;
        Expect(UTerraUiSettings::Get().Devices.Contains(TEXT("Axis.Brake=12345678|6|-1|1")) && UTerraUiSettings::Get().Devices.Contains(TEXT("Button.Use=c24f046d|3")), TEXT("kept in the settings"));
        Shot(TEXT("page"));
        break;
    case 9:
        Hud->CloseAll();
        for (const TWeakObjectPtr<ATerraVehicleActor>& V : World->Vehicles())
        {
            if (V.IsValid() && V->VehicleType == ETerraVehicle::Dozer) { PC->GetPawn()->SetActorLocation(V->GetActorLocation() + V->GetActorRightVector() * 330.0 + FVector(0.0, 0.0, 120.0)); break; }
        }
        break;
    case 10: W.bDown[3] = true; break;
    case 11: W.bDown[3] = false; Expect(Driving() != nullptr, TEXT("the button gets in")); Move(W, 1, -1.f); break;
    case 12: Expect(Speed() > 0.3f, FString::Printf(TEXT("the pedal drives: %.2f m/s"), Speed())); Yaw = Driving() ? float(Driving()->GetActorRotation().Yaw) : 0.f; Move(W, 0, 0.8f); Move(J, 1, 1.f); break;
    case 13: Expect(Driving() && Driving()->GivenInput().steer > 0.7f && Driving()->GivenInput().hydraulic[0] > 0.9f, TEXT("wheel to the right and lever back arrive at the machine")); break;
    case 14:
        Expect(Driving() && FMath::FindDeltaAngleDegrees(Yaw, float(Driving()->GetActorRotation().Yaw)) > 5.0, TEXT("it turns to the right"));
        Move(W, 0, 0.f); Move(J, 1, 0.f); Move(W, 1, 1.f); Move(J, 6, 1.f);
        break;
    case 15: Expect(Driving() && Driving()->GivenInput().brake > 0.99f && FMath::Abs(Speed()) < 0.3f, FString::Printf(TEXT("the other pedal brakes: %.2f m/s"), Speed())); Move(J, 6, -1.f); W.bDown[14] = true; Move(W, 1, -1.f); break;
    case 16: break;
    case 17: Expect(Speed() < -0.2f, FString::Printf(TEXT("reverse: %.2f m/s"), Speed())); W.bDown[14] = false; Move(W, 1, 1.f); break;
    case 18:
        TerraDevices::Pretend().SetNum(1); // pulled out while it is held
        TerraDevices::Pretend()[0].bDown[3] = true;
        Expect(TerraWheel::Value(ETerraAxis::LeverA) == 0.f && TerraWheel::Value(ETerraAxis::Brake) == 0.f, TEXT("a device that is pulled out lets go of everything"));
        TerraDevices::Pretend().AddDefaulted(); // the references above stay good
        break;
    case 19: Expect(!Driving(), TEXT("the button gets out")); break;
    case 20: Hud->OpenScreen(ETerraScreen::Pause); break;
    case 21: Shot(TEXT("pause")); break;
    default:
        GetMutableDefault<UTerraUiSettings>()->Devices.Reset();
        GetMutableDefault<UTerraUiSettings>()->SaveConfig();
        UE_LOG(LogTerra, Display, TEXT("TERRA_WHEEL %s"), Bad == 0 ? TEXT("PASS") : TEXT("FAIL"));
        FPlatformMisc::RequestExit(false);
        break;
    }
}