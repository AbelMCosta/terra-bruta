// The first five things to learn, one at a time, in a new game. Each step ends when the player has done it.
#include "Game/TerraGameSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UI/TerraUiSettings.h"
#include "Vehicles/TerraVehicleActor.h"

#define LOCTEXT_NAMESPACE "TerraFirstSteps"

void UTerraGameSubsystem::StartFirstSteps()
{
    FirstStep = UTerraUiSettings::Get().bFirstStepsDone ? INDEX_NONE : 0;
    FirstStepTime = 0.f;
}

void UTerraGameSubsystem::EndFirstSteps()
{
    if (FirstStep == INDEX_NONE) { return; }
    FirstStep = INDEX_NONE;
    UTerraUiSettings* Prefs = GetMutableDefault<UTerraUiSettings>();
    Prefs->bFirstStepsDone = true;
    Prefs->SaveConfig();
}

FText UTerraGameSubsystem::FirstStepText() const
{
    switch (FirstStep)
    {
    case 0: return LOCTEXT("Enter", "Aproxima-te do buldózer e entra com F.");
    case 1: return LOCTEXT("Push", "Baixa a lâmina com a seta para baixo\ne avança com W para empurrar terra.");
    case 2: return LOCTEXT("Level", "Carrega em T: a lâmina segura a altura\nsozinha e o chão fica direito.");
    case 3: return LOCTEXT("Stake", "Sai com F, compra uma estaca na loja (B) e\ncoloca-a. As estacas marcam a altura da estrada.");
    case 4: return LOCTEXT("Mission", "Abre as missões com J e começa a primeira.");
    default: return FText::GetEmpty();
    }
}

void UTerraGameSubsystem::TickFirstSteps(float Dt)
{
    if (FirstStep == INDEX_NONE) { return; }
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    const ATerraVehicleActor* Driven = PC ? Cast<ATerraVehicleActor>(PC->GetPawn()) : nullptr;
    bool bDone = false;
    switch (FirstStep)
    {
    case 0: bDone = Driven != nullptr; break;
    case 1:
        // Two seconds of real pushing, not a touch.
        if (Driven && Driven->Core() && Driven->VehicleType == ETerraVehicle::Dozer && Driven->Core()->Telemetry().bladeForce > 5000.f) { FirstStepTime += Dt; }
        bDone = FirstStepTime > 2.f;
        break;
    case 2: bDone = Driven && Driven->IsAutoGrade(); break;
    case 3: bDone = Stakes.Num() > 0; break;
    default: bDone = MissionList.ContainsByPredicate([](const FTerraMission& M) { return M.State != ETerraMissionState::Available; }); break;
    }
    if (!bDone) { return; }
    FirstStepTime = 0.f;
    if (++FirstStep < FirstSteps) { return; }
    EndFirstSteps();
    Notify(LOCTEXT("Done", "Já sabes o essencial. As missões mostram sempre o que falta."));
}

#undef LOCTEXT_NAMESPACE