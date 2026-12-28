#include "Soil/TerraSoilAssets.h"

#include "Misc/AutomationTest.h"
#include "TerraTypes.h"

namespace
{
// Every plain number once, for both directions.
template <class A_, class M_, class F_> void ForNumbers(A_& A, M_& M, F_&& F)
{
    F(A.Density, M.density);
    F(A.Swell, M.swell);
    F(A.Shrink, M.shrink);
    F(A.Permeability, M.permeability);
    F(A.Cohesion, M.cohesion);
    F(A.WetCohesion, M.wetCohesion);
    F(A.DampCohesion, M.dampCohesion);
    F(A.Friction, M.friction);
    F(A.WetFriction, M.wetFriction);
    F(A.Repose, M.repose);
    F(A.WetRepose, M.wetRepose);
    F(A.DampRepose, M.dampRepose);
    F(A.PlasticLimit, M.plasticLimit);
    F(A.DampPeak, M.dampPeak);
    F(A.DampEnd, M.dampEnd);
    F(A.RestMoisture, M.restMoisture);
    F(A.DryingTime, M.dryingTime);
    F(A.Capillarity, M.capillarity);
    F(A.CohesionLoose, M.cohesionLoose);
    F(A.CohesionDense, M.cohesionDense);
    F(A.FrictionLoose, M.frictionLoose);
    F(A.FrictionDense, M.frictionDense);
    F(A.StiffLoose, M.stiffLoose);
    F(A.StiffDense, M.stiffDense);
    F(A.SlipLoose, M.slipLoose);
    F(A.SlipDense, M.slipDense);
    F(A.PackPressure, M.packPressure);
    F(A.PackWetLoss, M.packWetLoss);
    F(A.PenetrationNc, M.penetrationNc);
    F(A.PenetrationNq, M.penetrationNq);
    F(A.PenetrationDense, M.penetrationDense);
    F(A.CrushStrength, M.crushStrength);
    F(A.RutDense, M.rutDense);
    F(A.RutWet, M.rutWet);
    F(A.BekkerKc, M.bekkerKc);
    F(A.BekkerKphi, M.bekkerKphi);
    F(A.BekkerN, M.bekkerN);
    F(A.WetBekker, M.wetBekker);
    F(A.ShearK, M.shearK);
    F(A.WetShearK, M.wetShearK);
    F(A.Hardness, M.hardness);
    F(A.Stickiness, M.stickiness);
    F(A.Flow, M.flow);
    F(A.BootDry, M.bootDry);
    F(A.BootWet, M.bootWet);
    F(A.GrainFilm, M.grainFilm);
}
template <class A_, class M_, class F_> void ForRules(A_& A, M_& M, F_&& F)
{
    F(A.WetFrom, M.wetFrom); F(A.PackedFrom, M.packedFrom);
    F(A.RockHardness, M.globals.rockHardness); F(A.FractureEnergy, M.globals.fractureEnergy); F(A.TearEnergy, M.globals.tearEnergy);
    F(A.TearDense, M.globals.tearDense); F(A.TearCohesion, M.globals.tearCohesion); F(A.MaxFriction, M.globals.maxFriction);
    F(A.ToolDense, M.globals.toolDense); F(A.ToolLoosest, M.globals.toolLoosest); F(A.ToolDensest, M.globals.toolDensest);
}
const auto Take = [](float& Asset, const float& Core) { Asset = Core; };
const auto Give = [](const float& Asset, float& Core) { Core = Asset; };
const TCHAR* const kLibrary = TEXT("/Game/Terra/Soils/DA_Soils.DA_Soils");
}

UTerraSoilMaterial::UTerraSoilMaterial() { Read(terra::SoilMaterial()); }

void UTerraSoilMaterial::ResetTo(ETerraSoil Soil)
{
    if (Soil >= ETerraSoil::Count) { return; }
    Modify();
    Read(terra::DefaultSoilModel().material[int32(Soil)]);
}

void UTerraSoilMaterial::Read(const terra::SoilMaterial& M)
{
    ForNumbers(*this, M, Take);
    bGranular = M.granular;
    BreaksInto = ETerraSoil(M.breaksInto);
    Grains.SetNum(3);
    for (int32 I = 0; I < 3; ++I) { Grains[I] = {M.grain[I][0], M.grain[I][1], M.grain[I][2], M.grain[I][3]}; }
    SplitSpeed = TArray<float>(M.splitSpeed, 3);
    Bounce = TArray<float>(M.bounce, 3);
}

terra::SoilMaterial UTerraSoilMaterial::ToCore() const
{
    terra::SoilMaterial M;
    ForNumbers(*this, M, Give);
    M.granular = bGranular;
    M.breaksInto = terra::ESoil(BreaksInto);
    for (int32 I = 0; I < 3; ++I)
    {
        // A missing row stays invalid, so that the check of the model reports it.
        const FTerraGrainShares G = Grains.IsValidIndex(I) ? Grains[I] : FTerraGrainShares{-1.f, 0.f, 0.f, 0.f};
        M.grain[I][0] = G.Clods; M.grain[I][1] = G.Lumps; M.grain[I][2] = G.Crumbs; M.grain[I][3] = G.Fines;
        M.splitSpeed[I] = SplitSpeed.IsValidIndex(I) ? SplitSpeed[I] : -1.f;
        M.bounce[I] = Bounce.IsValidIndex(I) ? Bounce[I] : -1.f;
    }
    return M;
}

UTerraSoilLibrary::UTerraSoilLibrary()
{
    const terra::SoilModel M = terra::DefaultSoilModel();
    ForRules(*this, M, Take);
    for (int32 C = 0; C < terra::kSoilConditionCount; ++C) { Conditions.Add(ETerraSoilCondition(C), {ETerraSoil(M.condition[C].soil), M.condition[C].moisture, M.condition[C].compaction}); }
}

bool UTerraSoilLibrary::ToCore(terra::SoilModel& Out, FString& Why) const
{
    ForRules(*this, Out, Give);
    for (int32 S = 0; S < terra::kSoilCount; ++S)
    {
        const TObjectPtr<UTerraSoilMaterial>* M = Materials.Find(ETerraSoil(S));
        if (!M || !*M) { Why = FString::Printf(TEXT("material %d has no Data Asset"), S); return false; }
        Out.material[S] = (*M)->ToCore();
    }
    for (int32 C = 0; C < terra::kSoilConditionCount; ++C)
    {
        const FTerraSoilState* S = Conditions.Find(ETerraSoilCondition(C));
        if (!S) { Why = FString::Printf(TEXT("condition %d is missing"), C); return false; }
        Out.condition[C] = {terra::ESoil(S->Soil), S->Moisture, S->Compaction};
    }
    std::string Reason;
    const bool bGood = terra::CheckSoilModel(Out, &Reason);
    Why = UTF8_TO_TCHAR(Reason.c_str());
    return bGood;
}

bool TerraSoils::Apply()
{
    const UTerraSoilLibrary* Library = LoadObject<UTerraSoilLibrary>(nullptr, kLibrary, nullptr, LOAD_NoWarn | LOAD_Quiet);
    if (!Library) { UE_LOG(LogTerra, Warning, TEXT("Soils: %s not found, built-in values used. Run Tools/Editor/build_soils.py"), kLibrary); return false; }
    terra::SoilModel M;
    FString Why;
    std::string Reason;
    if (!Library->ToCore(M, Why)) { UE_LOG(LogTerra, Warning, TEXT("Soils: Data Assets ignored, %s"), *Why); return false; }
    if (!terra::SetSoilModel(M, &Reason)) { UE_LOG(LogTerra, Warning, TEXT("Soils: Data Assets not applied, %hs"), Reason.c_str()); return false; }
    UE_LOG(LogTerra, Display, TEXT("Soils: %d materials from Data Assets"), terra::kSoilCount);
    return true;
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerraSoilAssetsTest, "TerraBruta.Soil.Assets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FTerraSoilAssetsTest::RunTest(const FString&)
{
    // Core -> asset -> core must return every number unchanged.
    const terra::SoilModel Made = terra::DefaultSoilModel();
    for (int32 S = 0; S < terra::kSoilCount; ++S)
    {
        UTerraSoilMaterial* A = NewObject<UTerraSoilMaterial>();
        A->ResetTo(ETerraSoil(S));
        const terra::SoilMaterial Back = A->ToCore();
        bool bSame = Back.granular == Made.material[S].granular && Back.breaksInto == Made.material[S].breaksInto;
        UTerraSoilMaterial* B = NewObject<UTerraSoilMaterial>();
        B->Read(Back);
        for (TFieldIterator<FProperty> It(UTerraSoilMaterial::StaticClass(), EFieldIterationFlags::None); It; ++It) { bSame &= It->Identical_InContainer(A, B); }
        for (int32 I = 0; I < 12; ++I) { bSame &= Back.grain[I / 4][I % 4] == Made.material[S].grain[I / 4][I % 4]; }
        bSame &= Back.density == Made.material[S].density && Back.crushStrength == Made.material[S].crushStrength && Back.bekkerN == Made.material[S].bekkerN && Back.shearK == Made.material[S].shearK;
        TestTrue(FString::Printf(TEXT("material %d survives the round trip"), S), bSame);
    }
    const UTerraSoilLibrary* Library = LoadObject<UTerraSoilLibrary>(nullptr, kLibrary);
    if (!TestNotNull(TEXT("DA_Soils exists"), Library)) { return false; }
    terra::SoilModel M;
    FString Why;
    TestTrue(TEXT("the saved assets are valid: ") + Why, Library->ToCore(M, Why));
    TestEqual(TEXT("one asset for each material"), Library->Materials.Num(), int32(terra::kSoilCount));
    // An edited asset must reach the simulation, an impossible one must not.
    UTerraSoilLibrary* Edited = DuplicateObject<UTerraSoilLibrary>(Library, GetTransientPackage());
    UTerraSoilMaterial* Sand = DuplicateObject<UTerraSoilMaterial>(Edited->Materials[ETerraSoil::Sand], GetTransientPackage());
    Edited->Materials[ETerraSoil::Sand] = Sand;
    Sand->Density = 2000.f;
    TestTrue(TEXT("an edited density is accepted"), Edited->ToCore(M, Why));
    const terra::SoilModel Before = terra::GetSoilModel();
    if (terra::SetSoilModel(M)) // not while a game is running in the editor
    {
        TestEqual(TEXT("and used by the simulation"), terra::GetSoilProps(terra::ESoil::Sand, 0.f).density, 2000.f);
        terra::SetSoilModel(Before);
    }
    Sand->Density = -1.f;
    TestFalse(TEXT("a negative density is refused"), Edited->ToCore(M, Why));
    Edited->Materials.Remove(ETerraSoil::Clay);
    TestFalse(TEXT("a missing material is refused"), Edited->ToCore(M, Why));
    return true;
}
#endif