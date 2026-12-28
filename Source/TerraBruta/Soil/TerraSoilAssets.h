// Data Assets of the soils: the only place the game takes material numbers from. /Game/Terra/Soils/DA_Soils lists one
// asset per material. They are made by Tools/Editor/build_soils.py, which never overwrites one that was edited.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Soil/SoilModel.h"
#include "TerraSoilAssets.generated.h"

// Same order as terra::ESoil.
UENUM(BlueprintType)
enum class ETerraSoil : uint8
{
    Topsoil UMETA(DisplayName = "Terra"), Sand UMETA(DisplayName = "Areia"), Clay UMETA(DisplayName = "Argila"), Gravel UMETA(DisplayName = "Cascalho"),
    Mud UMETA(DisplayName = "Lama"), Bedrock UMETA(DisplayName = "Rocha"), CoalOre UMETA(DisplayName = "Carvão"), IronOre UMETA(DisplayName = "Minério de ferro"),
    CopperOre UMETA(DisplayName = "Minério de cobre"), GoldOre UMETA(DisplayName = "Minério de ouro"), Rubble UMETA(DisplayName = "Rocha fragmentada"), Count UMETA(Hidden)
};
static_assert(uint8(ETerraSoil::Count) == terra::kSoilCount, "same materials in the core");

// Same order as terra::ESoilCondition.
UENUM(BlueprintType)
enum class ETerraSoilCondition : uint8
{
    DryEarth UMETA(DisplayName = "Terra seca"), WetEarth UMETA(DisplayName = "Terra húmida"), Clay UMETA(DisplayName = "Argila"), Sand UMETA(DisplayName = "Areia"),
    Gravel UMETA(DisplayName = "Cascalho"), Rubble UMETA(DisplayName = "Rocha fragmentada"), Mud UMETA(DisplayName = "Lama"), PackedEarth UMETA(DisplayName = "Terra compactada"), Count UMETA(Hidden)
};
static_assert(uint8(ETerraSoilCondition::Count) == terra::kSoilConditionCount, "same conditions in the core");

// Mass shares of one row add up to 1.
USTRUCT(BlueprintType)
struct FTerraGrainShares
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grãos", meta = (DisplayName = "Torrões", ClampMin = 0, ClampMax = 1)) float Clods = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grãos", meta = (DisplayName = "Pedaços", ClampMin = 0, ClampMax = 1)) float Lumps = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grãos", meta = (DisplayName = "Migalhas", ClampMin = 0, ClampMax = 1)) float Crumbs = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grãos", meta = (DisplayName = "Finos", ClampMin = 0, ClampMax = 1)) float Fines = 1.f;
};

UCLASS(BlueprintType)
class TERRABRUTA_API UTerraSoilMaterial : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UTerraSoilMaterial();
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Densidade e volume", meta = (DisplayName = "Densidade (kg/m³)", ToolTip = "Material intacto, por escavar.", ClampMin = 300, ClampMax = 8000)) float Density = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Densidade e volume", meta = (DisplayName = "Empolamento", ToolTip = "Volume depois de escavado, em relação ao intacto.", ClampMin = 1, ClampMax = 3)) float Swell = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Densidade e volume", meta = (DisplayName = "Volume compactado", ToolTip = "Volume com compactação total, em relação ao intacto.", ClampMin = 0.5, ClampMax = 3)) float Shrink = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Densidade e volume", meta = (DisplayName = "Permeabilidade (m/s)", ClampMin = 0.000000000001, ClampMax = 1)) float Permeability = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resistência ao cisalhamento", meta = (DisplayName = "Coesão seca (Pa)", ToolTip = "Resistência = coesão + pressão x tan(atrito interno).", ClampMin = 0, ClampMax = 100000000)) float Cohesion = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resistência ao cisalhamento", meta = (DisplayName = "Coesão saturada (fator)", ClampMin = 0.01, ClampMax = 1)) float WetCohesion = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resistência ao cisalhamento", meta = (DisplayName = "Coesão por humidade (Pa)", ToolTip = "Películas de água entre os grãos.", ClampMin = 0, ClampMax = 1000000)) float DampCohesion = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resistência ao cisalhamento", meta = (DisplayName = "Atrito interno (graus)", ClampMin = 1, ClampMax = 60)) float Friction = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resistência ao cisalhamento", meta = (DisplayName = "Atrito saturado (fator)", ClampMin = 0.01, ClampMax = 1)) float WetFriction = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ângulo de repouso", meta = (DisplayName = "Ângulo de repouso (graus)", ToolTip = "Material solto e seco.", ClampMin = 5, ClampMax = 60)) float Repose = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ângulo de repouso", meta = (DisplayName = "Repouso saturado (fator)", ClampMin = 0.01, ClampMax = 1)) float WetRepose = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ângulo de repouso", meta = (DisplayName = "Repouso húmido (aumento)", ClampMin = 0, ClampMax = 0.5)) float DampRepose = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Humidade", meta = (DisplayName = "Limite plástico", ToolTip = "Humidade a partir da qual amolece.", ClampMin = 0, ClampMax = 0.95)) float PlasticLimit = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Humidade", meta = (DisplayName = "Humidade de maior coesão", ClampMin = 0.01, ClampMax = 0.95)) float DampPeak = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Humidade", meta = (DisplayName = "Humidade que desfaz as películas", ClampMin = 0.02, ClampMax = 1)) float DampEnd = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Humidade", meta = (DisplayName = "Humidade em repouso", ToolTip = "O que retém entre chuvas.", ClampMin = 0, ClampMax = 1)) float RestMoisture = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Humidade", meta = (DisplayName = "Tempo de secagem (s)", ClampMin = 1, ClampMax = 1000000)) float DryingTime = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Humidade", meta = (DisplayName = "Capilaridade", ToolTip = "Quanta água do subsolo puxa.", ClampMin = 0, ClampMax = 1)) float Capillarity = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Compactação", meta = (DisplayName = "Coesão solto (fator)", ClampMin = 0, ClampMax = 100)) float CohesionLoose = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Compactação", meta = (DisplayName = "Coesão compactado (fator)", ClampMin = 0, ClampMax = 100)) float CohesionDense = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Compactação", meta = (DisplayName = "Atrito solto (graus a somar)", ClampMin = -30, ClampMax = 30)) float FrictionLoose = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Compactação", meta = (DisplayName = "Atrito compactado (graus a somar)", ClampMin = -30, ClampMax = 30)) float FrictionDense = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Compactação", meta = (DisplayName = "Rigidez solto (fator)", ClampMin = 0.001, ClampMax = 1000)) float StiffLoose = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Compactação", meta = (DisplayName = "Rigidez compactado (fator)", ClampMin = 0.001, ClampMax = 1000)) float StiffDense = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Compactação", meta = (DisplayName = "Deslizamento solto (fator)", ClampMin = 0.001, ClampMax = 100)) float SlipLoose = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Compactação", meta = (DisplayName = "Deslizamento compactado (fator)", ClampMin = 0.001, ClampMax = 100)) float SlipDense = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Compactação", meta = (DisplayName = "Pressão de compactação (Pa)", ToolTip = "Pressão que dá 63 % da compactação total.", ClampMin = 100, ClampMax = 100000000)) float PackPressure = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Compactação", meta = (DisplayName = "Perda por água", ToolTip = "Parte da compactação que se perde com o material saturado.", ClampMin = 0, ClampMax = 1)) float PackWetLoss = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resistência à penetração", meta = (DisplayName = "Fator da coesão", ToolTip = "(Nc x coesão + Nq x peso x profundidade) x (1 + K x compactação²) + esmagamento.", ClampMin = 0, ClampMax = 1000)) float PenetrationNc = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resistência à penetração", meta = (DisplayName = "Fator da profundidade", ClampMin = 0, ClampMax = 10000)) float PenetrationNq = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resistência à penetração", meta = (DisplayName = "Aumento com a compactação", ClampMin = 0, ClampMax = 100)) float PenetrationDense = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resistência à penetração", meta = (DisplayName = "Esmagamento dos grãos (Pa)", ClampMin = 0, ClampMax = 1000000000)) float CrushStrength = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rodas", meta = (DisplayName = "Rigidez do sulco com compactação", ClampMin = 0, ClampMax = 100)) float RutDense = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rodas", meta = (DisplayName = "Perda de rigidez com água", ClampMin = 0, ClampMax = 1)) float RutWet = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rodas", meta = (DisplayName = "Bekker kc (kN/m^(n+1))", ClampMin = 0, ClampMax = 1000000)) float BekkerKc = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rodas", meta = (DisplayName = "Bekker kphi (kN/m^(n+2))", ClampMin = 1, ClampMax = 100000000)) float BekkerKphi = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rodas", meta = (DisplayName = "Bekker n", ClampMin = 0.1, ClampMax = 3)) float BekkerN = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rodas", meta = (DisplayName = "Bekker saturado (fator)", ClampMin = 0.01, ClampMax = 1)) float WetBekker = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rodas", meta = (DisplayName = "Deslocamento de corte K (m)", ClampMin = 0.0001, ClampMax = 1)) float ShearK = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rodas", meta = (DisplayName = "Aumento de K saturado", ClampMin = 0, ClampMax = 10)) float WetShearK = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quebra e montes", meta = (DisplayName = "Dureza", ToolTip = "A partir do limite de rocha, só ferramentas de rocha o cortam.", ClampMin = 0, ClampMax = 1)) float Hardness = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quebra e montes", meta = (DisplayName = "Aderência ao aço", ClampMin = 0, ClampMax = 1)) float Stickiness = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quebra e montes", meta = (DisplayName = "Facilidade de escoar", ClampMin = 0.05, ClampMax = 1)) float Flow = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quebra e montes", meta = (DisplayName = "Atrito da bota, seco", ClampMin = 0.05, ClampMax = 2)) float BootDry = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quebra e montes", meta = (DisplayName = "Atrito da bota, molhado", ClampMin = 0.05, ClampMax = 2)) float BootWet = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quebra e montes", meta = (DisplayName = "Humidade mínima para agregar", ClampMin = 0, ClampMax = 0.39)) float GrainFilm = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quebra e montes", meta = (DisplayName = "Granular", ToolTip = "Sem ligante: as paredes escorrem em vez de caírem em placas.")) bool bGranular = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quebra e montes", meta = (DisplayName = "Quando partido torna-se")) ETerraSoil BreaksInto = ETerraSoil::Topsoil;
    // Values at moisture 0, 0.4 and 1.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, EditFixedSize, Category = "Quebra e montes", meta = (DisplayName = "Tamanhos (humidade 0, 0.4 e 1)")) TArray<FTerraGrainShares> Grains;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, EditFixedSize, Category = "Quebra e montes", meta = (DisplayName = "Velocidade que parte um torrão (m/s)")) TArray<float> SplitSpeed;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, EditFixedSize, Category = "Quebra e montes", meta = (DisplayName = "Ressalto")) TArray<float> Bounce;

    // Back to the values the game was made with.
    UFUNCTION(BlueprintCallable, Category = "Terra Bruta") void ResetTo(ETerraSoil Soil);
    void Read(const terra::SoilMaterial& M);
    terra::SoilMaterial ToCore() const;
};

USTRUCT(BlueprintType)
struct FTerraSoilState
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Estado", meta = (DisplayName = "Material")) ETerraSoil Soil = ETerraSoil::Topsoil;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Estado", meta = (DisplayName = "Humidade", ClampMin = 0, ClampMax = 1)) float Moisture = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Estado", meta = (DisplayName = "Compactação", ClampMin = 0, ClampMax = 1)) float Compaction = 0.f;
};

UCLASS(BlueprintType)
class TERRABRUTA_API UTerraSoilLibrary : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UTerraSoilLibrary();
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Materiais", meta = (DisplayName = "Materiais")) TMap<ETerraSoil, TObjectPtr<UTerraSoilMaterial>> Materials;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Materiais", meta = (DisplayName = "Exemplos de cada estado")) TMap<ETerraSoilCondition, FTerraSoilState> Conditions;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Materiais", meta = (DisplayName = "Terra húmida a partir da humidade", ClampMin = 0, ClampMax = 1)) float WetFrom = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Materiais", meta = (DisplayName = "Terra compactada a partir da compactação", ClampMin = 0, ClampMax = 1)) float PackedFrom = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regras gerais", meta = (DisplayName = "Dureza a partir da qual é rocha", ClampMin = 0.05, ClampMax = 1)) float RockHardness = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regras gerais", meta = (DisplayName = "Energia para partir rocha (J/m³)", ClampMin = 1000)) float FractureEnergy = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regras gerais", meta = (DisplayName = "Energia para arrancar solo (J/m³)", ClampMin = 1000)) float TearEnergy = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regras gerais", meta = (DisplayName = "Arranque: aumento com a compactação", ClampMin = 0)) float TearDense = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regras gerais", meta = (DisplayName = "Arranque: coesão que o duplica (Pa)", ClampMin = 1)) float TearCohesion = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regras gerais", meta = (DisplayName = "Atrito máximo (graus)", ClampMin = 10, ClampMax = 80)) float MaxFriction = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regras gerais", meta = (DisplayName = "Corte: aumento com a compactação", ClampMin = 0, ClampMax = 10)) float ToolDense = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regras gerais", meta = (DisplayName = "Corte: fator mínimo", ClampMin = 0.01, ClampMax = 1)) float ToolLoosest = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regras gerais", meta = (DisplayName = "Corte: fator máximo", ClampMin = 1, ClampMax = 10)) float ToolDensest = 0.f;

    // False, with the reason, if a material is missing or a value makes no sense.
    bool ToCore(terra::SoilModel& Out, FString& Why) const;
};

namespace TerraSoils
{
// Gives the Data Assets to the simulation. Call it before a terrain is created. Bad or missing assets: reported, and the
// values the game was made with stay.
TERRABRUTA_API bool Apply();
}