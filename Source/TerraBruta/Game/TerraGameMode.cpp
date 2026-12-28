#include "Game/TerraGameMode.h"

#include "Engine/World.h"
#include "Game/TerraGameSubsystem.h"
#include "Game/TerraLanguage.h"
#include "Game/TerraPlayerController.h"
#include "Physics/TerraPropsActor.h"
#include "Terrain/TerraTerrainActor.h"
#include "TerraWorldSubsystem.h"
#include "UI/TerraHUD.h"

ATerraGameMode::ATerraGameMode()
{
    PlayerControllerClass = ATerraPlayerController::StaticClass();
    HUDClass = ATerraHUD::StaticClass();
    DefaultPawnClass = nullptr;   // the character is spawned once the terrain exists
}

void ATerraGameMode::StartPlay()
{
    TerraLanguage::Start();   // before the first text is shown
    // The simulation must exist before any BeginPlay reads it.
    UTerraWorldSubsystem* Sim = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (Sim) { Sim->StartSimulation(terra::TerrainConfig()); }
    Super::StartPlay();
    if (!Sim || !Sim->IsRunning()) { return; }

    GetWorld()->SpawnActor<ATerraTerrainActor>();
    GetWorld()->SpawnActor<ATerraPropsActor>();
    if (UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>())
    {
        Game->BeginSession(GetWorld()->GetFirstPlayerController());
    }
}
