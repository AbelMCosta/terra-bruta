#include "Vehicles/TerraVehicleMeshes.h"

#include "Async/Async.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "TerraWorldSubsystem.h"
#include "Vehicles/TerraVehicleParts.h"

namespace
{
constexpr int32 NumSlots = TerraMatCount + 2; // mesh kit materials, soil load, smoke
constexpr int32 ShoeKinds = 6;               // looks of the track shoe, repeated along the chain
constexpr float Far[2] = { 30.f, 80.f };      // m, where the simpler meshes take over
constexpr float Cells[2] = { 5.f, 14.f };     // cm
constexpr float MotoFar[2] = { 12.f, 40.f }, MotoCells[2] = { 1.6f, 5.f }; // the bike is small and made of small parts

struct FLodSet
{
    TArray<FMeshDescription> Lods;
    TArray<int32> Slots;
    float Radius = 100.f;
    bool bMoto = false;
};

// Merges the vertices of a piece that share a cell and face the same way; what collapses disappears.
FTerraMesh Simplify(const FTerraMesh& In, float Cell)
{
    FTerraMesh Out;
    for (int32 M = 0; M < TerraMatCount; ++M)
    {
        const FTerraVehSection& S = In.Sections[M];
        FTerraVehSection& D = Out.Sections[M];
        TMap<TTuple<FIntVector, int32>, int32> Seen;
        TArray<int32> Map, Count;
        Map.Reserve(S.Pos.Num());
        for (int32 I = 0; I < S.Pos.Num(); ++I)
        {
            const FVector& N = S.Nrm[I];
            const FVector A = N.GetAbs();
            const int32 Axis = A.X > A.Y ? (A.X > A.Z ? 0 : 2) : (A.Y > A.Z ? 1 : 2);
            const int32 Side = Axis * 2 + (N[Axis] < 0.0 ? 1 : 0) + 8 * (ETerraMat(M) == ETerraMat::Mud ? 0 : int32(S.Col[I].A));
            const FIntVector Box(FMath::FloorToInt32(S.Pos[I].X / Cell), FMath::FloorToInt32(S.Pos[I].Y / Cell), FMath::FloorToInt32(S.Pos[I].Z / Cell));
            int32& Id = Seen.FindOrAdd(MakeTuple(Box, Side), INDEX_NONE);
            if (Id == INDEX_NONE)
            {
                Id = D.Pos.Add(S.Pos[I]);
                D.Nrm.Add(N);
                D.UV.Add(S.UV[I]);
                D.Col.Add(S.Col[I]);
                D.Tan.Add(S.Tan[I]);
                Count.Add(1);
            }
            else
            {
                D.Pos[Id] += S.Pos[I];
                D.Nrm[Id] += N;
                ++Count[Id];
            }
            Map.Add(Id);
        }
        for (int32 I = 0; I < D.Pos.Num(); ++I) { D.Pos[I] /= double(Count[I]); D.Nrm[I] = D.Nrm[I].GetSafeNormal(1.e-8, FVector::UpVector); }
        for (int32 I = 0; I + 2 < S.Tri.Num(); I += 3)
        {
            const int32 A = Map[S.Tri[I]], B = Map[S.Tri[I + 1]], C = Map[S.Tri[I + 2]];
            if (A != B && B != C && A != C) { D.Tri.Append({ A, B, C }); }
        }
    }
    return Out;
}

FMeshDescription Describe(const TArray<const FTerraMesh*>& Meshes, const TArray<int32>& Slots)
{
    FMeshDescription D;
    FStaticMeshAttributes At(D);
    At.Register();
    TVertexAttributesRef<FVector3f> Pos = At.GetVertexPositions();
    TVertexInstanceAttributesRef<FVector3f> Nrm = At.GetVertexInstanceNormals(), Tan = At.GetVertexInstanceTangents();
    TVertexInstanceAttributesRef<float> Sign = At.GetVertexInstanceBinormalSigns();
    TVertexInstanceAttributesRef<FVector2f> UV = At.GetVertexInstanceUVs();
    TVertexInstanceAttributesRef<FVector4f> Col = At.GetVertexInstanceColors();
    TPolygonGroupAttributesRef<FName> Names = At.GetPolygonGroupMaterialSlotNames();
    TArray<FVertexInstanceID> Id;
    for (int32 Slot : Slots)
    {
        const FPolygonGroupID Group = D.CreatePolygonGroup();
        Names[Group] = FName(TEXT("Slot"), Slot + 1);
        for (const FTerraMesh* M : Meshes)
        {
            const FTerraVehSection& S = M->Sections[Slot];
            Id.Reset();
            for (int32 I = 0; I < S.Pos.Num(); ++I)
            {
                const FVertexID V = D.CreateVertex();
                Pos[V] = FVector3f(S.Pos[I]);
                const FVertexInstanceID K = D.CreateVertexInstance(V);
                Nrm[K] = FVector3f(S.Nrm[I]);
                Tan[K] = FVector3f(S.Tan[I].TangentX);
                Sign[K] = S.Tan[I].bFlipTangentY ? -1.f : 1.f;
                UV.Set(K, 0, FVector2f(S.UV[I]));
                // The builder encodes to sRGB again, so decoding here keeps the bytes as they are.
                const FLinearColor C(S.Col[I]);
                Col[K] = FVector4f(C.R, C.G, C.B, C.A);
                Id.Add(K);
            }
            for (int32 I = 0; I + 2 < S.Tri.Num(); I += 3)
            {
                const FVertexInstanceID T[3] = { Id[S.Tri[I]], Id[S.Tri[I + 1]], Id[S.Tri[I + 2]] };
                D.CreateTriangle(Group, MakeArrayView(T, 3));
            }
        }
    }
    return D;
}

FLodSet MakeLods(const FTerraMesh& Mesh, const FTerraMesh* Detail, bool bMoto)
{
    FLodSet R;
    R.bMoto = bMoto;
    FBox Box(ForceInit);
    for (int32 M = 0; M < TerraMatCount; ++M)
    {
        if (Mesh.Sections[M].Tri.Num() > 0 || (Detail && Detail->Sections[M].Tri.Num() > 0)) { R.Slots.Add(M); }
        for (const FVector& P : Mesh.Sections[M].Pos) { Box += P; }
    }
    if (Box.IsValid) { R.Radius = float(Box.GetExtent().Size()); }
    TArray<const FTerraMesh*> Near = { &Mesh };
    if (Detail) { Near.Add(Detail); } // bolts and hoses only close up
    R.Lods.Add(Describe(Near, R.Slots));
    for (float Cell : bMoto ? MotoCells : Cells)
    {
        const FTerraMesh Less = Simplify(Mesh, Cell);
        if (Less.NumTriangles() == 0) { break; }
        R.Lods.Add(Describe({ &Less }, R.Slots));
    }
    return R;
}

// Barrel along +X from its eye; the rod is one metre long and scaled; the eye sits on the far pin.
void BuildRam(const FTerraRam& R, FTerraMesh& Barrel, FTerraMesh& Rod, FTerraMesh& Eye)
{
    const float Q = R.Radius * 1.18f;
    Barrel.GroundZ = Rod.GroundZ = Eye.GroundZ = 1.2f;
    Barrel.Mat = ETerraMat::Paint;
    Barrel.Cylinder(FVector3f(0.05f, 0.f, 0.f), FVector3f(R.Barrel, 0.f, 0.f), Q, 24, 0.008f);
    Barrel.Mat = ETerraMat::Frame;
    Barrel.Cylinder(FVector3f(0.f, -Q * 0.7f, 0.f), FVector3f(0.f, Q * 0.7f, 0.f), Q * 0.95f, 20);
    Barrel.Cylinder(FVector3f(R.Barrel - 0.075f, 0.f, 0.f), FVector3f(R.Barrel + 0.012f, 0.f, 0.f), Q * 1.14f, 24, 0.008f);
    Barrel.Mat = ETerraMat::Steel;
    for (int32 K = 0; K < 8; ++K)
    {
        const float A = 2.f * UE_PI * float(K) / 8.f;
        const FVector3f B(R.Barrel + 0.010f, FMath::Cos(A) * Q * 0.94f, FMath::Sin(A) * Q * 0.94f);
        Barrel.Cylinder(B, B + FVector3f(0.010f, 0.f, 0.f), Q * 0.11f, 6, 0.001f);
    }
    Barrel.Tube({ FVector3f(0.10f, 0.f, Q * 0.9f), FVector3f(0.11f, 0.f, Q * 1.35f), FVector3f(0.16f, 0.f, Q * 1.42f), FVector3f(R.Barrel - 0.13f, 0.f, Q * 1.42f), FVector3f(R.Barrel - 0.09f, 0.f, Q * 0.95f) }, 0.010f, 8);
    Barrel.Weld(FVector3f(0.056f, 0.f, Q), FVector3f(0.056f, Q, 0.f), 0.005f);
    Rod.Mat = ETerraMat::Chrome;
    Rod.Cylinder(FVector3f(0.f, 0.f, 0.f), FVector3f(1.f, 0.f, 0.f), Q * 0.56f, 24, 0.f);
    Eye.Mat = ETerraMat::Frame;
    Eye.Cylinder(FVector3f(0.f, -Q * 0.7f, 0.f), FVector3f(0.f, Q * 0.7f, 0.f), Q * 0.95f, 20);
    Eye.Cylinder(FVector3f(-Q * 1.7f, 0.f, 0.f), FVector3f(-Q * 0.5f, 0.f, 0.f), Q * 0.68f, 18, 0.006f);
}
}

struct UTerraVehicleMeshes::FJob
{
    TFuture<TArray<FLodSet>> Work; // parts, rams, levers, then track shoes
    TArray<FLodSet> Ready;
    int32 Next = 0, Parts = 0, Rams = 0, Levers = 0;
    bool bTaken = false;
};

void UTerraVehicleMeshes::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    constexpr int32 Types = int32(ETerraVehicle::Count);
    Sets.SetNum(Types);
    Materials.SetNum(NumSlots);
    Looked.Init(false, NumSlots);
    for (int32 I = 0; I < Types; ++I)
    {
        TSharedPtr<FJob> Job = MakeShared<FJob>();
        Job->Work = Async(EAsyncExecution::ThreadPool, [I]
        {
            const FTerraVehicleModel& Model = TerraVehicleModel(ETerraVehicle(I));
            TArray<FLodSet> Out;
            for (const TUniquePtr<FTerraPartMesh>& P : Model.Parts) { Out.Add(MakeLods(P->Mesh, &P->Detail, Model.bMoto)); }
            for (const FTerraRam& R : Model.Rams)
            {
                FTerraMesh M[3];
                switch (R.Style)
                {
                case ETerraRam::Shock: TerraParts::Shock(M[0], M[1], M[2]); break;
                case ETerraRam::Hose: TerraParts::FreeHose(M[0], M[1], M[2]); break;
                default: BuildRam(R, M[0], M[1], M[2]); break;
                }
                if (Model.bMoto) { for (FTerraMesh& One : M) { One.Finish(); } }
                for (const FTerraMesh& One : M) { Out.Add(MakeLods(One, nullptr, Model.bMoto)); }
            }
            for (const TUniquePtr<FTerraLever>& L : Model.Levers) { Out.Add(MakeLods(L->Mesh, nullptr, Model.bMoto)); }
            for (int32 K = 0; Model.Track.bUsed && K < ShoeKinds; ++K)
            {
                FTerraMesh Shoe = TerraTrackShoe(ETerraVehicle(I));
                for (FTerraVehSection& S : Shoe.Sections)
                {
                    for (FVector2D& U : S.UV) { U.X += 0.37 * K; }
                    for (FColor& C : S.Col) { C.A = uint8(K * 73 + 41); }
                }
                Out.Add(MakeLods(Shoe, nullptr, false));
            }
            if (Model.bMoto) { Out.Add(MakeLods(TerraTrackShoe(ETerraVehicle(I)), nullptr, true)); }
            return Out;
        });
        Jobs.Add(Job);
    }
    bPreparing = true;
}

void UTerraVehicleMeshes::Deinitialize()
{
    for (TSharedPtr<FJob>& Job : Jobs) { if (Job && !Job->bTaken) { Job->Work.Wait(); } }
    Jobs.Reset();
    bPreparing = false;
    Super::Deinitialize();
}

TStatId UTerraVehicleMeshes::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraVehicleMeshes, STATGROUP_Tickables); }

void UTerraVehicleMeshes::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const double Start = FPlatformTime::Seconds();
    auto Spent = [Start] { return float(1000.0 * (FPlatformTime::Seconds() - Start)); };
    bool bLeft = false;
    for (int32 I = 0; I < NumSlots && Spent() < 3.f; ++I) { Material(I); MotoMaterial(I); }
    for (int32 I = 0; I < Jobs.Num(); ++I)
    {
        if (!Jobs[I]) { continue; }
        bLeft = true;
        if (!Jobs[I]->bTaken && !Jobs[I]->Work.IsReady()) { continue; }
        while (Spent() < 3.f && Step(I)) {}
        if (Spent() >= 3.f) { break; }
    }
    Worst = FMath::Max(Worst, Spent());
    Total += Spent();
    if (bLeft || Looked.Contains(false)) { return; }
    bPreparing = false;
    UE_LOG(LogTerra, Log, TEXT("Vehicle meshes ready: %.0f ms spread over the first frames, at most %.1f ms in one."), Total, Worst);
}

bool UTerraVehicleMeshes::Step(int32 Type)
{
    TSharedPtr<FJob> Job = Jobs[Type];
    if (!Job) { return false; }
    if (!Job->bTaken)
    {
        Job->Ready = Job->Work.Consume(); // waits when a machine is wanted before the worker is done
        Job->bTaken = true;
        Job->Parts = TerraVehicleModel(ETerraVehicle(Type)).Parts.Num();
        Job->Rams = TerraVehicleModel(ETerraVehicle(Type)).Rams.Num() * 3;
        Job->Levers = TerraVehicleModel(ETerraVehicle(Type)).Levers.Num();
    }
    if (Job->Next >= Job->Ready.Num()) { Jobs[Type].Reset(); return false; }
    FLodSet& L = Job->Ready[Job->Next];
    UStaticMesh* Mesh = NewObject<UStaticMesh>(this, NAME_None, RF_Transient);
    TArray<FStaticMaterial> Slots;
    for (int32 S : L.Slots)
    {
        FStaticMaterial M(Material(S), FName(TEXT("Slot"), S + 1));
#if WITH_EDITORONLY_DATA
        M.ImportedMaterialSlotName = M.MaterialSlotName;
#endif
        Slots.Add(M);
    }
    Mesh->SetStaticMaterials(Slots);
    TArray<const FMeshDescription*> Lods;
    for (FMeshDescription& D : L.Lods)
    {
        // An opaque stand-in for glass would blind the driver: leave the panes out instead.
        constexpr int32 Glass = int32(ETerraMat::Glass);
        const int32 G = L.Slots.IndexOfByKey(Glass);
        if (G != INDEX_NONE && Material(Glass) && !IsTranslucentBlendMode(Material(Glass)->GetBlendMode()))
        {
            TArray<FTriangleID> Panes;
            for (FTriangleID T : D.GetPolygonGroupTriangles(FPolygonGroupID(G))) { Panes.Add(T); }
            D.DeleteTriangles(Panes);
        }
        Lods.Add(&D);
    }
    UStaticMesh::FBuildMeshDescriptionsParams Params;
    Params.bFastBuild = true;
    Params.bCommitMeshDescription = false;
    Params.bMarkPackageDirty = false;
    Params.PerLODOverrides.SetNum(Lods.Num());
    for (UStaticMesh::FBuildMeshDescriptionsLODParams& P : Params.PerLODOverrides) { P.bUseFullPrecisionUVs = true; } // metres
    Mesh->BuildFromMeshDescriptions(Lods, Params);
    if (FStaticMeshRenderData* Data = Mesh->GetRenderData())
    {
        // Screen size of the part at the distances where the simpler meshes take over (90 degrees wide, 16:9).
        Data->ScreenSize[0].Default = 100.f;
        for (int32 I = 1; I < Lods.Num(); ++I) { Data->ScreenSize[I].Default = 1.78f * L.Radius / ((L.bMoto ? MotoFar : Far)[I - 1] * 100.f); }
    }
    FTerraVehicleMeshSet& Set = Sets[Type];
    (Job->Next < Job->Parts ? Set.Parts : Job->Next < Job->Parts + Job->Rams ? Set.Rams : Job->Next < Job->Parts + Job->Rams + Job->Levers ? Set.Levers : Set.Shoes).Add(Mesh);
    L.Lods.Empty();
    ++Job->Next;
    return true;
}

const FTerraVehicleMeshSet& UTerraVehicleMeshes::Meshes(ETerraVehicle Type)
{
    const int32 I = FMath::Clamp(int32(Type), 0, Sets.Num() - 1);
    while (Step(I)) {}
    return Sets[I];
}

int32 UTerraVehicleMeshes::SlotOf(const UStaticMesh& Mesh, int32 Index) { return Mesh.GetStaticMaterials()[Index].MaterialSlotName.GetNumber() - 1; }

UMaterialInterface* UTerraVehicleMeshes::Material(int32 Slot)
{
    if (Looked[Slot]) { return Materials[Slot]; }
    Looked[Slot] = true;
    static const TCHAR* Names[NumSlots] = { TEXT("M_VehPaint"), TEXT("M_VehFrame"), TEXT("M_VehSteel"), TEXT("M_VehRubber"), TEXT("M_VehGlass"), TEXT("M_VehChrome"),
                                            TEXT("M_VehInterior"), TEXT("M_VehLamp"), TEXT("M_VehBrakeLamp"), TEXT("M_VehAccent"), TEXT("M_VehSoil"), TEXT("M_VehSoil"), TEXT("M_VehSmoke") };
    const FString Path = FString::Printf(TEXT("/Game/Terra/Vehicles/%s.%s"), Names[Slot], Names[Slot]);
    UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
    if (!M)
    {
        UE_LOG(LogTerra, Warning, TEXT("Vehicle material %s is missing; plain fallback used."), *Path);
        if (Slot != NumSlots - 1) { M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")); }
    }
    Materials[Slot] = M;
    return M;
}

UMaterialInterface* UTerraVehicleMeshes::MotoMaterial(int32 Slot)
{
    const TCHAR* Name = nullptr;
    switch (ETerraMat(Slot))
    {
    case ETerraMat::Paint: Name = TEXT("M_BikePlastic"); break;
    case ETerraMat::Accent: Name = TEXT("M_BikeWhite"); break;
    case ETerraMat::Frame: Name = TEXT("M_BikeAlloy"); break;
    case ETerraMat::Steel: Name = TEXT("M_BikeCast"); break;
    case ETerraMat::BrakeLamp: Name = TEXT("M_BikeAnodised"); break;
    default: return Material(Slot);
    }
    MotoMaterials.SetNum(NumSlots);
    if (!MotoMaterials[Slot])
    {
        const FString Path = FString::Printf(TEXT("/Game/Terra/Vehicles/%s.%s"), Name, Name);
        MotoMaterials[Slot] = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
        if (!MotoMaterials[Slot])
        {
            UE_LOG(LogTerra, Warning, TEXT("Bike material %s is missing; that of the machines is used."), *Path);
            MotoMaterials[Slot] = Material(Slot);
        }
    }
    return MotoMaterials[Slot];
}
