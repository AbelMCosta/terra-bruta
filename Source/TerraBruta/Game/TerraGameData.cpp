#include "Game/TerraGameData.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
constexpr int32 kFormat = 1;
constexpr int64 kMaxFileBytes = 1024 * 1024;

struct FSlot { const TCHAR* Id; ETerraVehicle Vehicle; }; // Vehicle = Count: not a machine
const FSlot kSlots[] = {
    {TEXT("Dozer"), ETerraVehicle::Dozer}, {TEXT("Loader"), ETerraVehicle::WheelLoader},
    {TEXT("Excavator"), ETerraVehicle::Excavator}, {TEXT("Truck"), ETerraVehicle::ArticulatedTruck},
    {TEXT("Compactor"), ETerraVehicle::Compactor}, {TEXT("Bike"), ETerraVehicle::DirtBike},
    {TEXT("Trailer"), ETerraVehicle::Trailer}, {TEXT("Conveyor"), ETerraVehicle::Count},
    {TEXT("Crusher"), ETerraVehicle::Count}, {TEXT("Pump"), ETerraVehicle::Count}, {TEXT("Culvert"), ETerraVehicle::Count}, {TEXT("Stake"), ETerraVehicle::Count}};
const TCHAR* const kSoilIds[terra::kSoilCount] = {
    TEXT("Topsoil"), TEXT("Sand"), TEXT("Clay"), TEXT("Gravel"), TEXT("Mud"), TEXT("Bedrock"),
    TEXT("CoalOre"), TEXT("IronOre"), TEXT("CopperOre"), TEXT("GoldOre"), TEXT("Rubble")};

// Files come from other people: every value is checked and limited, a bad one is reported and ignored.
// The text stays translatable: Data/lang/*.json, section "TerraItems". A text changed by a mod is shown as the mod wrote it.
void ReadText(const FJsonObject& O, const FString& Id, const TCHAR* Key, int32 MaxLength, FText& Out)
{
    FString S;
    if (O.TryGetStringField(Key, S) && !S.TrimStartAndEnd().IsEmpty()) { Out = FText::AsLocalizable_Advanced(TEXT("TerraItems"), Id + TEXT(".") + Key, S.TrimStartAndEnd().Left(MaxLength)); }
}

void ReadAmount(const FJsonObject& O, const TCHAR* Key, double Max, double& Out)
{
    double V = 0.0;
    if (O.TryGetNumberField(Key, V) && FMath::IsFinite(V)) { Out = FMath::Clamp(V, 0.0, Max); }
}

bool Apply(FTerraGameData& Data, const FString& File)
{
    FString Text;
    TSharedPtr<FJsonObject> Root;
    if (IFileManager::Get().FileSize(*File) > kMaxFileBytes || !FFileHelper::LoadFileToString(Text, *File)
        || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
    {
        UE_LOG(LogTerra, Warning, TEXT("Game data ignored, not readable: %s"), *File);
        return false;
    }
    double Format = 0.0;
    if (!Root->TryGetNumberField(TEXT("format"), Format) || int32(Format) != kFormat)
    {
        UE_LOG(LogTerra, Warning, TEXT("Game data ignored, needs \"format\": %d: %s"), kFormat, *File);
        return false;
    }
    const TSharedPtr<FJsonObject>* Section = nullptr;
    if (Root->TryGetObjectField(TEXT("shop"), Section))
    {
        for (const auto& Entry : (*Section)->Values)
        {
            const FString Id(*Entry.Key);
            const TSharedPtr<FJsonObject>* Fields = nullptr;
            FTerraShopItem* Item = Data.Shop.FindByPredicate([&Id](const FTerraShopItem& I) { return I.Id.ToString() == Id; });
            if (!Item || !Entry.Value.IsValid() || !Entry.Value->TryGetObject(Fields))
            {
                UE_LOG(LogTerra, Warning, TEXT("Unknown shop item \"%s\" in %s"), *Id, *File);
                continue;
            }
            ReadText(**Fields, Id, TEXT("name"), 40, Item->Name);
            ReadText(**Fields, Id, TEXT("description"), 160, Item->Description);
            double Price = Item->Price, Tank = Item->TankCost;
            ReadAmount(**Fields, TEXT("price"), 1.e7, Price);
            ReadAmount(**Fields, TEXT("tank_cost"), 1.e5, Tank);
            Item->Price = FMath::RoundToInt32(Price);
            Item->TankCost = FMath::RoundToInt32(Tank);
        }
    }
    if (Root->TryGetObjectField(TEXT("price_per_tonne"), Section))
    {
        for (int32 S = 0; S < terra::kSoilCount; ++S) { ReadAmount(**Section, kSoilIds[S], 1.e5, Data.PricePerTonne[S]); }
    }
    UE_LOG(LogTerra, Display, TEXT("Game data loaded: %s"), *File);
    return true;
}

FTerraGameData LoadAll()
{
    FTerraGameData Data;
    for (const FSlot& Slot : kSlots)
    {
        FTerraShopItem& I = Data.Shop.AddDefaulted_GetRef();
        I.Id = Slot.Id;
        I.Name = FText::FromString(Slot.Id); // stays only if the data file is missing
        I.bIsVehicle = Slot.Vehicle != ETerraVehicle::Count;
        if (I.bIsVehicle) { I.Vehicle = Slot.Vehicle; }
    }
    if (!Apply(Data, FPaths::ProjectDir() / TEXT("Data/game.json")))
    {
        UE_LOG(LogTerra, Error, TEXT("Data/game.json is missing or broken: names and prices are not available"));
    }
    const FString Mods = FPaths::ProjectDir() / TEXT("Mods");
    TArray<FString> Names;
    IFileManager::Get().FindFiles(Names, *(Mods / TEXT("*")), false, true);
    Names.Sort();
    for (const FString& Name : Names)
    {
        const FString File = Mods / Name / TEXT("game.json");
        if (FPaths::FileExists(File)) { Apply(Data, File); }
    }
    return Data;
}
}

const FTerraShopItem* FTerraGameData::Find(ETerraVehicle Vehicle) const
{
    return Shop.FindByPredicate([Vehicle](const FTerraShopItem& I) { return I.bIsVehicle && I.Vehicle == Vehicle; });
}

const FTerraGameData& FTerraGameData::Get()
{
    static const FTerraGameData Data = LoadAll();
    return Data;
}
