#include "Game/TerraUiShots.h"

#include "Engine/World.h"
#include "Game/TerraLanguage.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "TerraTypes.h"
#include "UI/TerraHUD.h"
#include "UnrealClient.h"

namespace
{
struct FPage { const TCHAR* Name; ETerraScreen Screen; };
const FPage kPages[] = {
    {TEXT("0_language"), ETerraScreen::Language}, {TEXT("1_title"), ETerraScreen::Main}, {TEXT("2_settings"), ETerraScreen::Settings},
    {TEXT("3_shop"), ETerraScreen::Shop}, {TEXT("4_missions"), ETerraScreen::Missions}, {TEXT("5_character"), ETerraScreen::Character},
    {TEXT("6_map"), ETerraScreen::Map}, {TEXT("7_saves"), ETerraScreen::Loads}, {TEXT("8_hud"), ETerraScreen::Main}};   // the last one closes the menus
constexpr int32 kPageCount = UE_ARRAY_COUNT(kPages);
}

bool UTerraUiShots::ShouldCreateSubsystem(UObject* Outer) const
{
    FString Unused;
    return Super::ShouldCreateSubsystem(Outer) && FParse::Value(FCommandLine::Get(), TEXT("TerraUiShots="), Unused);
}

TStatId UTerraUiShots::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraUiShots, STATGROUP_Tickables); }

void UTerraUiShots::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    ATerraHUD* Hud = PC && PC->GetPawn() ? Cast<ATerraHUD>(PC->GetHUD()) : nullptr;
    if (!Hud) { return; }
    const double Now = FPlatformTime::Seconds();   // real time: the game clock stops while paused
    if (Since == 0.0) { Since = Now; FParse::Value(FCommandLine::Get(), TEXT("TerraUiShots="), Folder); }

    if (Index < 0)
    {
        // What a player sees first, before anything is touched.
        if (!bShot && Now - Since > 6.0) { FScreenshotRequest::RequestScreenshot(Folder / TEXT("start.png"), true, false); bShot = true; }
        if (Now - Since < 7.0) { return; }
    }
    else
    {
        if (!bShot && Now - Since > 1.2)
        {
            const FString Name = FString::Printf(TEXT("%s_%s.png"), kPages[Index % kPageCount].Name, TerraLanguage::All()[Index / kPageCount].Code);
            FScreenshotRequest::RequestScreenshot(Folder / Name, true, false);
            bShot = true;
        }
        if (Now - Since < 1.7) { return; }
    }
    if (++Index >= kPageCount * TerraLanguage::All().Num())
    {
        UE_LOG(LogTerra, Display, TEXT("TERRA_SHOT done"));
        FPlatformMisc::RequestExitWithStatus(false, 0);
        Since = Now + 1000.0;
        return;
    }
    if (Index % kPageCount == 0) { TerraLanguage::Set(Index / kPageCount, false); Hud->LanguageChanged(); }
    Hud->CloseAll();
    if (Index % kPageCount != kPageCount - 1) { Hud->OpenScreen(kPages[Index % kPageCount].Screen); }
    Since = Now;
    bShot = false;
}
