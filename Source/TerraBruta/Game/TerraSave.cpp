// Versioned binary save: header (magic, version, size, CRC32) + payload, written through a temp file.
#include "Game/TerraGameSubsystem.h"

#include "Character/TerraCharacter.h"
#include "Engine/World.h"
#include "Game/TerraGrade.h"
#include "Game/TerraPlaceables.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Physics/TerraPropsActor.h"
#include "TerraWorldSubsystem.h"
#include "Terrain/TerrainView.h"
#include "Vehicles/TerraVehicleActor.h"

#define LOCTEXT_NAMESPACE "TerraSave"

namespace TerraSaveFormat
{
constexpr uint32 Magic = 0x53564254;   // "TBVS"
constexpr int32 Version = 2;          // 2: trees, rocks and chains
constexpr int32 HeaderSize = 16;

FString Path(int32 Slot) { return FPaths::ProjectSavedDir() / TEXT("SaveGames") / FString::Printf(TEXT("terra_%d.tbs"), Slot); }

void Look(FArchive& Ar, FTerraCharacterLook& L)
{
    Ar << L.Body << L.Height << L.Build << L.Skin << L.Hair << L.HairColor << L.Beard << L.EyeColor;
    // The face shares a byte with the glasses: games saved before it existed load with the first face.
    uint8 GlassesFace = uint8(L.Glasses | (L.Face << 4));
    Ar << L.Helmet << L.HelmetColor << L.Jacket << L.JacketColor << L.Trousers << L.TrousersColor << L.Gloves << GlassesFace;
    if (Ar.IsLoading())
    {
        L.Glasses = FMath::Min<uint8>(GlassesFace & 15, 2);
        L.Face = FMath::Min<uint8>(GlassesFace >> 4, 4);
    }
}
}

bool UTerraGameSubsystem::HasSave(int32 Slot) const
{
    const FString P = TerraSaveFormat::Path(Slot);
    return IFileManager::Get().FileExists(*P) || IFileManager::Get().FileExists(*(P + TEXT(".bak")));
}

bool UTerraGameSubsystem::SaveGame(int32 Slot)
{
    if (!bSessionStarted || !Running()) { return false; }
    TArray<uint8> Payload;
    FMemoryWriter Ar(Payload);

    std::vector<uint8_t> Blob;
    World()->Terrain().Save(Blob);
    TArray<uint8> Bytes;
    Bytes.Append(Blob.data(), int32(Blob.size()));
    Ar << Bytes;

    Ar << Balance << SaleCarry << OreSoldKg << CrushedM3 << Hours << Rain << BestLap;
    TerraSaveFormat::Look(Ar, PlayerLook);

    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    FVector PlayerPos = Pawn ? Pawn->GetActorLocation() : PoiLocation(terra::MapPoi::Depot);
    float PlayerYaw = Pawn ? float(Pawn->GetActorRotation().Yaw) : 0.f;

    TArray<ATerraVehicleActor*> List;
    for (const TWeakObjectPtr<ATerraVehicleActor>& V : World()->Vehicles())
    {
        if (V.IsValid() && V->Core()) { List.Add(V.Get()); }
    }
    int32 Driven = List.IndexOfByKey(Cast<ATerraVehicleActor>(Pawn));
    Ar << PlayerPos << PlayerYaw << Driven;

    int32 Num = List.Num();
    Ar << Num;
    for (ATerraVehicleActor* V : List)
    {
        uint8 Type = static_cast<uint8>(V->VehicleType);
        FTransform Model = TerraUnits::ToUE(V->Core()->ModelTransform());
        float Fuel = V->Core()->Telemetry().fuel;
        bool bMission = MissionVehicles.Contains(V);
        const FLinearColor* Paint = Paints.Find(V);
        bool bPainted = Paint != nullptr;
        FLinearColor Color = Paint ? *Paint : FLinearColor::White;
        std::vector<uint8_t> State;
        V->Core()->Save(State);
        TArray<uint8> StateBytes;
        StateBytes.Append(State.data(), int32(State.size()));
        Ar << Type << Model << Fuel << bMission << bPainted << Color << StateBytes;
    }

    Ar << Stakes;

    int32 NumPlaced = 0;
    for (ATerraPlaceable* P : Placeables) { NumPlaced += P ? 1 : 0; }
    Ar << NumPlaced;
    for (ATerraPlaceable* P : Placeables)
    {
        if (!P) { continue; }
        uint8 Type = static_cast<uint8>(P->Type);
        bool bFixed = P->bFixed;
        FTransform Where = P->GetActorTransform();
        Ar << Type << bFixed << Where;
        P->SerializeContents(Ar);
    }

    int32 NumMissions = MissionList.Num();
    Ar << NumMissions;
    for (int32 I = 0; I < NumMissions; ++I)
    {
        FTerraMission& M = MissionList[I];
        FTerraMissionData& D = MissionData[I];
        FString Id = M.Id.ToString();
        uint8 State = static_cast<uint8>(M.State);
        Ar << Id << State << M.Progress << M.Reward << M.Location;
        Ar << D.Baseline << D.Timer << D.Step << D.Points << D.Values;
    }

    TArray<uint8> PropBytes;
    if (Props()) { Props()->SaveState(PropBytes); }
    Ar << PropBytes;

    TArray<uint8> File;
    FMemoryWriter Head(File);
    uint32 Magic = TerraSaveFormat::Magic;
    int32 Version = TerraSaveFormat::Version;
    int32 Size = Payload.Num();
    uint32 Crc = FCrc::MemCrc32(Payload.GetData(), Payload.Num());
    Head << Magic << Version << Size << Crc;
    File.Append(Payload);

    // Temp file first; the previous save survives as .bak until the new one is in place.
    const FString Dest = TerraSaveFormat::Path(Slot);
    const FString Tmp = Dest + TEXT(".tmp");
    IFileManager& Files = IFileManager::Get();
    bool bOk = FFileHelper::SaveArrayToFile(File, *Tmp);
    if (bOk && Files.FileExists(*Dest)) { bOk = Files.Move(*(Dest + TEXT(".bak")), *Dest, true); }
    bOk = bOk && Files.Move(*Dest, *Tmp, true);
    if (!bOk) { Notify(LOCTEXT("SaveFail", "Não foi possível guardar o jogo."), true); }
    return bOk;
}

bool UTerraGameSubsystem::ReadSave(int32 Slot, TArray<uint8>& OutPayload) const
{
    const FString Base = TerraSaveFormat::Path(Slot);
    for (const FString& Path : { Base, Base + TEXT(".bak") })
    {
        TArray<uint8> File;
        if (!IFileManager::Get().FileExists(*Path) || !FFileHelper::LoadFileToArray(File, *Path)) { continue; }
        if (File.Num() < TerraSaveFormat::HeaderSize) { continue; }
        FMemoryReader Head(File);
        uint32 Magic = 0, Crc = 0;
        int32 Version = 0, Size = 0;
        Head << Magic << Version << Size << Crc;
        if (Magic != TerraSaveFormat::Magic || Version != TerraSaveFormat::Version
            || Size != File.Num() - TerraSaveFormat::HeaderSize
            || Crc != FCrc::MemCrc32(File.GetData() + TerraSaveFormat::HeaderSize, Size))
        {
            UE_LOG(LogTerra, Warning, TEXT("Rejected save %s"), *Path);
            continue;
        }
        OutPayload.Reset();
        OutPayload.Append(File.GetData() + TerraSaveFormat::HeaderSize, Size);
        return true;
    }
    return false;
}

bool UTerraGameSubsystem::LoadGame(int32 Slot)
{
    if (!bSessionStarted || !Running()) { return false; }
    TArray<uint8> Payload;
    const bool bRead = ReadSave(Slot, Payload);
    if (!bRead || !ApplySave(Payload))
    {
        // The map changed since: the holes and heaps of that game would lie in the wrong places.
        TArray<uint8> Bytes;
        if (bRead) { FMemoryReader Ar(Payload); Ar << Bytes; }
        if (terra::IsOldTerrainSave(Bytes.GetData(), size_t(Bytes.Num())))
        {
            Notify(LOCTEXT("LoadOld", "Este jogo guardado é de uma versão anterior do mapa e não pode ser aberto. Comece um jogo novo."), true);
            return false;
        }
        Notify(LOCTEXT("LoadFail", "Não há jogo guardado válido nesse espaço."), true);
        return false;
    }
    Notify(LOCTEXT("Loaded", "Jogo carregado."));
    return true;
}

bool UTerraGameSubsystem::ApplySave(const TArray<uint8>& Payload)
{
    FMemoryReader Ar(Payload);
    TArray<uint8> Bytes;
    Ar << Bytes;
    // The terrain rejects bad data without changing, so nothing else is touched in that case.
    if (Ar.IsError() || !World()->Terrain().Load(Bytes.GetData(), size_t(Bytes.Num()))) { return false; }

    CancelPlacement();
    if (TowRope != 0 && Props()) { Props()->DetachRope(TowRope); }
    TowRope = 0;

    Ar << Balance << SaleCarry << OreSoldKg << CrushedM3 << Hours << Rain << BestLap;
    TerraSaveFormat::Look(Ar, PlayerLook);
    FVector PlayerPos = FVector::ZeroVector;
    float PlayerYaw = 0.f;
    int32 Driven = INDEX_NONE;
    Ar << PlayerPos << PlayerYaw << Driven;

    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    TArray<TWeakObjectPtr<ATerraVehicleActor>> Old = World()->Vehicles();
    for (const TWeakObjectPtr<ATerraVehicleActor>& V : Old) { DestroyVehicle(V.Get()); }
    MissionVehicles.Reset();
    if (ATerraCharacter* C = Character.Get())
    {
        if (PC) { PC->UnPossess(); }
        C->Destroy();
    }

    int32 Num = 0;
    Ar << Num;
    TArray<ATerraVehicleActor*> Spawned;
    for (int32 I = 0; I < Num && I < 64 && !Ar.IsError(); ++I)
    {
        uint8 Type = 0;
        FTransform Model;
        float Fuel = 1.f;
        bool bMission = false, bPainted = false;
        FLinearColor Color;
        TArray<uint8> State;
        Ar << Type << Model << Fuel << bMission << bPainted << Color << State;
        ATerraVehicleActor* V = Type < static_cast<uint8>(ETerraVehicle::Count)
            ? World()->SpawnVehicle(static_cast<ETerraVehicle>(Type), Model.GetLocation(), float(Model.Rotator().Yaw)) : nullptr;
        Spawned.Add(V);
        if (!V || !V->Core()) { continue; }
        V->Core()->Teleport(TerraUnits::ToCore(Model));
        if (!V->Core()->Restore(State.GetData(), size_t(State.Num()))) { UE_LOG(LogTerra, Warning, TEXT("Vehicle state rejected")); }
        V->Core()->SetFuel(Fuel);
        if (bMission) { MissionVehicles.Add(V); }
        if (bPainted) { PaintVehicle(V, Color); }
    }

    TArray<FTransform> SavedStakes;
    Ar << SavedStakes;
    Stakes = SavedStakes;
    if (Grade) { Grade->SetStakes(Stakes); Grade->Redraw(World()->Terrain()); }

    for (ATerraPlaceable* P : Placeables) { if (P) { P->Destroy(); } }
    Placeables.Reset();
    Ar << Num;
    for (int32 I = 0; I < Num && I < 1024 && !Ar.IsError(); ++I)
    {
        uint8 Type = 0;
        bool bFixed = false;
        FTransform Where;
        Ar << Type << bFixed << Where;
        if (Type >= static_cast<uint8>(ETerraPlaceable::Stake)) { break; }
        if (ATerraPlaceable* P = SpawnPlaceable(Type, Where, bFixed))
        {
            P->SerializeContents(Ar);
            Placeables.Add(P);
        }
    }

    BuildMissions();
    Ar << Num;
    for (int32 I = 0; I < Num && I < 64 && !Ar.IsError(); ++I)
    {
        FString Id;
        uint8 State = 0;
        float Progress = 0.f;
        int32 Reward = 0;
        FVector Location = FVector::ZeroVector;
        FTerraMissionData D;
        Ar << Id << State << Progress << Reward << Location;
        Ar << D.Baseline << D.Timer << D.Step << D.Points << D.Values;
        const int32 K = MissionList.IndexOfByPredicate([&Id](const FTerraMission& M) { return M.Id.ToString() == Id; });
        if (K == INDEX_NONE || State > static_cast<uint8>(ETerraMissionState::Completed)) { continue; }
        MissionList[K].State = static_cast<ETerraMissionState>(State);
        MissionList[K].Progress = Progress;
        MissionList[K].Reward = Reward;
        MissionList[K].Location = Location;
        MissionData[K] = D;
    }
    // Last: chains look for the vehicles, which are back in place by now.
    TArray<uint8> PropBytes;
    Ar << PropBytes;
    if (Props() && !Props()->LoadState(PropBytes)) { UE_LOG(LogTerra, Warning, TEXT("Props state rejected")); }

    RaceClock = -1.f;
    SetWeather(Rain);

    ATerraCharacter* C = SpawnCharacter(PC, PlayerPos, PlayerYaw);
    if (C && Spawned.IsValidIndex(Driven) && Spawned[Driven] && Spawned[Driven]->Enter(C)) { C->SetSeated(Spawned[Driven]); }

    OnMoney.Broadcast(Balance);
    OnLookChanged.Broadcast();
    OnMissionsChanged.Broadcast();
    return !Ar.IsError();
}

#undef LOCTEXT_NAMESPACE
