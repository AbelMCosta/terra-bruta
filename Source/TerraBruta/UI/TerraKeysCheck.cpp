#include "UI/TerraKeysCheck.h"

#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/TerraGameSubsystem.h"
#include "Game/TerraLanguage.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "TerraWorldSubsystem.h"
#include "UI/TerraHUD.h"
#include "UI/TerraKeys.h"
#include "UI/TerraUiSettings.h"
#include "UnrealClient.h"
#include "Vehicles/TerraVehicleActor.h"

bool UTerraKeysCheck::ShouldCreateSubsystem(UObject* Outer) const
{
    FString Where;
    return FParse::Value(FCommandLine::Get(), TEXT("TerraKeysTest="), Where) && Super::ShouldCreateSubsystem(Outer);
}

void UTerraKeysCheck::Expect(bool bOk, const TCHAR* What)
{
    Bad += bOk ? 0 : 1;
    UE_LOG(LogTerra, Display, TEXT("TERRA_KEYS %s: %s"), bOk ? TEXT("ok") : TEXT("WRONG"), What);
}

void UTerraKeysCheck::Finish()
{
    UE_LOG(LogTerra, Display, TEXT("TERRA_KEYS %s run %s"), bSecond ? TEXT("second") : TEXT("first"), Bad == 0 ? TEXT("PASS") : TEXT("FAIL"));
    FPlatformMisc::RequestExit(false);
}

void UTerraKeysCheck::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    ATerraHUD* Hud = PC ? Cast<ATerraHUD>(PC->GetHUD()) : nullptr;
    UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (!Hud || !PC->GetPawn() || !Game || !World || !World->IsRunning()) { return; }
    if (Since == 0.0) { Since = FPlatformTime::Seconds(); FParse::Value(FCommandLine::Get(), TEXT("TerraKeysTest="), Folder); }
    const auto Type = [](const FKey& K) // to the page, as the keyboard does
    {
        const uint32* Code = nullptr; const uint32* Char = nullptr;
        FInputKeyManager::Get().GetCodesFromKey(K, Code, Char);
        const FKeyEvent E(K, FModifierKeysState(), 0, false, Char ? *Char : 0, Code ? *Code : 0);
        FSlateApplication::Get().ProcessKeyDownEvent(E);
        FSlateApplication::Get().ProcessKeyUpEvent(E);
    };
    const auto Play = [PC](const FKey& K, bool bDown) { PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f)); };
    const auto Shot = [this](const FString& Name) { FScreenshotRequest::RequestScreenshot(Folder / Name + TEXT(".png"), true, false); };
    const auto Driving = [PC] { return Cast<ATerraVehicleActor>(PC->GetPawn()); };
    const auto Saved = []
    {
        FString Text;
        FFileHelper::LoadFileToString(Text, *(FPaths::GeneratedConfigDir() / ANSI_TO_TCHAR(FPlatformProperties::PlatformName()) / TEXT("GameUserSettings.ini")));
        return Text;
    };
    if (FPlatformTime::Seconds() - Since < (Step == 0 ? 6.0 : Step == 8 || Step == 10 ? 8.0 : 0.7)) { return; }
    Since = FPlatformTime::Seconds();
    using enum ETerraKey;
    switch (Step++)
    {
    case 0:
    {
        bSecond = UTerraUiSettings::Get().Keys.Num() > 0;
        if (bSecond)
        {
            Expect(TerraKeys::Get(Use) == EKeys::J && TerraKeys::Get(Missions) == EKeys::U && TerraKeys::Get(Forward) == EKeys::I, TEXT("the keys changed in the run before are back"));
            TerraKeys::Reset();
            Expect(TerraKeys::Get(Use) == EKeys::F && TerraKeys::Get(Forward) == EKeys::W, TEXT("original keys after the reset"));
            Expect(!Saved().Contains(TEXT("Use=J")), TEXT("no changed key left in the file"));
        }
        int32 Shared = 0;
        for (int32 I = 0; I < int32(Count); ++I) { Shared += TerraKeys::Clashes(ETerraKey(I), TerraKeys::Get(ETerraKey(I))).Num() + (TerraKeys::Get(ETerraKey(I)).IsValid() ? 0 : 1); }
        Expect(Shared == 0, TEXT("no conflict among the original keys"));
        if (bSecond) { Finish(); return; }
        Hud->CloseAll();
        TerraLanguage::Set(0, false);
        Hud->OpenScreen(ETerraScreen::Keys);
        break;
    }
    case 1: Type(EKeys::Down); Type(EKeys::Enter); break; // the second line: get in / out
    case 2: Type(EKeys::U); break;
    case 3:
        Expect(TerraKeys::Get(Use) == EKeys::U, TEXT("page: 'get in' changed to U"));
        Type(EKeys::Enter);
        Type(EKeys::J); // the key of the missions: asks
        break;
    case 4: Expect(TerraKeys::Get(Use) == EKeys::U, TEXT("page: nothing changes before the answer")); Shot(TEXT("clash")); break;
    case 5: Type(EKeys::Right); Type(EKeys::Enter); break;
    case 6:
        Expect(TerraKeys::Get(Use) == EKeys::J && TerraKeys::Get(Missions) == EKeys::U, TEXT("page: the two actions swapped keys"));
        TerraKeys::Assign(Forward, EKeys::I);
        Expect(Saved().Contains(TEXT("Use=J")) && Saved().Contains(TEXT("Forward=I")), TEXT("written to the settings file"));
        Hud->CloseAll();
        break;
    case 7:
        Expect(Game->FirstStepText().IsEmpty() || Game->FirstStepText().ToString().Contains(TEXT("[J]")), *FString::Printf(TEXT("the guide names the new key: '%s'"), *Game->FirstStepText().ToString().Replace(TEXT("\n"), TEXT(" "))));
        for (const TWeakObjectPtr<ATerraVehicleActor>& V : World->Vehicles())
        {
            if (V.IsValid() && V->VehicleType == ETerraVehicle::Dozer) { PC->GetPawn()->SetActorLocation(V->GetActorLocation() + V->GetActorRightVector() * 330.0 + FVector(0.0, 0.0, 120.0)); break; }
        }
        Play(EKeys::F, true); Play(EKeys::F, false);
        break;
    case 8: Expect(!Driving(), TEXT("the old key F no longer gets in")); Shot(TEXT("hint")); break;
    case 9: Play(EKeys::J, true); Play(EKeys::J, false); break;
    case 10: Expect(Driving() != nullptr, TEXT("J gets in")); Play(EKeys::W, true); break;
    case 11: break;
    case 12: Expect(Driving() && FMath::Abs(Driving()->Core()->Telemetry().speed) < 0.05f, TEXT("the old key W no longer drives")); Play(EKeys::W, false); Play(EKeys::I, true); break;
    case 13: case 14: break;
    case 15:
        Expect(Driving() && Driving()->Core()->Telemetry().speed > 0.2f, TEXT("I drives forward"));
        Shot(TEXT("cab"));
        break;
    case 16: Play(EKeys::I, false); Hud->OpenScreen(ETerraScreen::Settings); break;
    case 17: case 19: case 21: case 23: Shot(FString::Printf(TEXT("settings_%d"), (Step - 18) / 2)); break;
    case 18: case 20: case 22: TerraLanguage::Set((Step - 17) / 2, false); Hud->LanguageChanged(); break;
    case 24: Hud->CloseAll(); Hud->OpenScreen(ETerraScreen::Keys); break;
    case 25: case 27: case 29: case 31: Shot(FString::Printf(TEXT("keys_%d"), 3 - (Step - 26) / 2)); break;
    case 26: case 28: case 30: TerraLanguage::Set(2 - (Step - 27) / 2, false); Hud->LanguageChanged(); break;
    default: Finish(); break;
    }
}