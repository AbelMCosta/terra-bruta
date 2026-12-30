// Versioned binary save: header (magic, version, size, CRC32) + payload, written through a temp file.
#include "Game/TerraGameSubsystem.h"

#include "Async/Async.h"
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
constexpr int32 Version = 3;          // 2: trees, rocks and chains. 3: concrete pipes. Raise it with every change of content; ApplySave keeps reading the older ones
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

// Temp file first; the previous save survives as .bak until the new one is in place. Runs on any thread.
bool Write(const FString& Dest, const TArray<uint8>& Payload)
{
    TArray<uint8> File;
    FMemoryWriter Head(File);
    uint32 FileMagic = Magic;
    int32 FileVersion = Version;
    int32 Size = Payload.Num();
    uint32 Crc = FCrc::MemCrc32(Payload.GetData(), Payload.Num());
    Head << FileMagic << FileVersion << Size << Crc;
    File.Append(Payload);
    const FString Tmp = Dest + TEXT(".tmp");
    IFileManager& Files = IFileManager::Get();
    bool bOk = FFileHelper::SaveArrayToFile(File, *Tmp);
    if (bOk && Files.FileExists(*Dest)) { bOk = Files.Move(*(Dest + TEXT(".bak")), *Dest, true); }
    return bOk && Files.Move(*Dest, *Tmp, true);
}
}

bool UTerraGameSubsystem::HasSave(int32 Slot) const
{
    const FString P = TerraSaveFormat::Path(Slot);
    return IFileManager::Get().FileExists(*P) || IFileManager::Get().FileExists(*(P + TEXT(".bak")));
}

int32 UTerraGameSubsystem::NewestSave() const
{
    int32 Newest = INDEX_NONE;
    FDateTime Latest = FDateTime::MinValue();
    for (int32 Slot = 0; Slot <= AutosaveSlot; ++Slot)
    {
        // A missing file has the lowest time; the copy counts when the save itself is gone.
        const FString P = TerraSaveFormat::Path(Slot);
        const FDateTime Time = FMath::Max(IFileManager::Get().GetTimeStamp(*P), IFileManager::Get().GetTimeStamp(*(P + TEXT(".bak"))));
        if (Time > Latest) { Latest = Time; Newest = Slot; }
    }
    return Newest;
}

bool UTerraGameSubsystem::SaveGame(int32 Slot, bool bBackground)
{
    if (!bSessionStarted || !Running()) { return false; }
    FinishSave(true);
    const double Began = FPlatformTime::Seconds();
    // The terrain is copied now and packed where the file is written.
    const auto Pack = World()->Terrain().SaveLater();
    const double Copied = FPlatformTime::Seconds();
    TArray<uint8> Rest;
    FMemoryWriter Ar(Rest);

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
    for (ATerraPlaceable* P : Placeables) { NumPlaced += P && P->Type != ETerraPlaceable::Washer ? 1 : 0; }
    Ar << NumPlaced;
    for (ATerraPlaceable* P : Placeables)
    {
        if (!P || P->Type == ETerraPlaceable::Washer) { continue; } // part of the yard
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

    UE_LOG(LogTerra, Display, TEXT("Save %d: game held %.1f ms, %.1f of it for the terrain"), Slot, (FPlatformTime::Seconds() - Began) * 1000.0, (Copied - Began) * 1000.0);
    const auto Finish = [Dest = TerraSaveFormat::Path(Slot), Pack, Rest = MoveTemp(Rest)]()
    {
        std::vector<uint8_t> Blob;
        Pack(Blob);
        TArray<uint8> Payload;
        Payload.Reserve(int32(Blob.size()) + Rest.Num() + 4);
        FMemoryWriter Head(Payload);
        int32 Size = int32(Blob.size());
        Head << Size;   // as an array of bytes, the way ApplySave reads it
        Payload.Append(Blob.data(), Size);
        Payload.Append(Rest);
        return TerraSaveFormat::Write(Dest, Payload);
    };
    if (bBackground)
    {
        // The game goes on meanwhile; FinishSave waits for it before any other save or load.
        Writing = Async(EAsyncExecution::Thread, Finish);
        return true;
    }
    const bool bOk = Finish();
    if (!bOk) { Notify(LOCTEXT("SaveFail", "Não foi possível guardar o jogo."), true); }
    return bOk;
}
void UTerraGameSubsystem::Deinitialize()
{
    if (Writing.IsValid()) { Writing.Wait(); }   // the next level may read this file
    Super::Deinitialize();
}

void UTerraGameSubsystem::FinishSave(bool bWait)
{
    if (!Writing.IsValid() || (!bWait && !Writing.IsReady())) { return; }
    const bool bOk = Writing.Get();
    Writing = TFuture<bool>();
    if (!bOk) { Notify(LOCTEXT("SaveFail", "Não foi possível guardar o jogo."), true); }
}

int32 UTerraGameSubsystem::ReadSave(const FString& Path, TArray<uint8>& OutPayload) const
{
    TArray<uint8> File;
    if (!IFileManager::Get().FileExists(*Path) || !FFileHelper::LoadFileToArray(File, *Path)) { return 0; }
    if (File.Num() < TerraSaveFormat::HeaderSize) { return 0; }
    FMemoryReader Head(File);
    uint32 Magic = 0, Crc = 0;
    int32 Version = 0, Size = 0;
    Head << Magic << Version << Size << Crc;
    if (Magic != TerraSaveFormat::Magic || Version < 1 || Size != File.Num() - TerraSaveFormat::HeaderSize
        || Crc != FCrc::MemCrc32(File.GetData() + TerraSaveFormat::HeaderSize, Size))
    {
        UE_LOG(LogTerra, Warning, TEXT("Damaged save %s"), *Path);
        return 0;
    }
    OutPayload.Reset();
    OutPayload.Append(File.GetData() + TerraSaveFormat::HeaderSize, Size);
    return Version;
}

bool UTerraGameSubsystem::LoadGame(int32 Slot)
{
    if (!bSessionStarted || !Running()) { return false; }
    FinishSave(true);
    const FString Base = TerraSaveFormat::Path(Slot);
    bool bNewer = false, bOldMap = false;
    for (const bool bCopy : { false, true })   // the previous save when the last one is damaged
    {
        TArray<uint8> Payload;
        const int32 Version = ReadSave(bCopy ? Base + TEXT(".bak") : Base, Payload);
        if (Version == 0) { continue; }
        if (Version > TerraSaveFormat::Version) { bNewer = true; continue; }
        if (ApplySave(Payload, Version))
        {
            FirstStep = INDEX_NONE;   // the guide is for a new game
            Notify(bCopy ? LOCTEXT("LoadedCopy", "O último jogo guardado não abriu. Foi carregada a cópia anterior.") : LOCTEXT("Loaded", "Jogo carregado."), bCopy);
            return true;
        }
        // The map changed since: the holes and heaps of that game would lie in the wrong places.
        TArray<uint8> Bytes;
        FMemoryReader Ar(Payload);
        Ar << Bytes;
        bOldMap = bOldMap || terra::IsOldTerrainSave(Bytes.GetData(), size_t(Bytes.Num()));
    }
    Notify(bNewer ? LOCTEXT("LoadNewer", "Este jogo guardado é de uma versão mais recente. Atualiza o jogo para o abrir.")
        : bOldMap ? LOCTEXT("LoadOld", "Este jogo guardado é de uma versão anterior do mapa e não pode ser aberto. Comece um jogo novo.")
        : LOCTEXT("LoadFail", "Não há jogo guardado válido nesse espaço."), true);
    return false;
}
bool UTerraGameSubsystem::ApplySave(const TArray<uint8>& Payload, int32 Version)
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
        if (Type == static_cast<uint8>(ETerraPlaceable::Stake) || Type >= static_cast<uint8>(ETerraPlaceable::Count)) { break; }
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
    if (Version >= 2) { Ar << PropBytes; }
    if (Version >= 2 && Props() && !Props()->LoadState(PropBytes)) { UE_LOG(LogTerra, Warning, TEXT("Props state rejected")); }

    AddWasher(); // after the trees and rocks, which it avoids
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
