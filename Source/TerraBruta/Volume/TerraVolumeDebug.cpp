#include "Volume/TerraVolumeDebug.h"

#include "Camera/PlayerCameraManager.h"
#include "CanvasItem.h"
#include "DrawDebugHelpers.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "TerraTypes.h"
#include "Volume/TerraVolumeActor.h"

namespace
{
constexpr int32 kViews = int32(ETerraVolumeView::Count);
int32 GShow[kViews] = {};
FAutoConsoleVariableRef CVars[kViews] = {
    {TEXT("terra.Volume.Chunks"), GShow[0], TEXT("Boxes round the chunks: grey untouched, orange dug, white just rebuilt")},
    {TEXT("terra.Volume.Sdf"), GShow[1], TEXT("A cut through the distance field in front of the camera")},
    {TEXT("terra.Volume.Surfaces"), GShow[2], TEXT("Triangles of the visible mesh, one colour a chunk")},
    {TEXT("terra.Volume.Collision"), GShow[3], TEXT("Triangles of the cooked collision shapes")},
    {TEXT("terra.Volume.Modified"), GShow[4], TEXT("Ground that edits have changed")},
    {TEXT("terra.Volume.Timing"), GShow[5], TEXT("How long each chunk took to rebuild")},
};
FLinearColor ChunkColor(int32 C) { return FLinearColor::MakeFromHSV8(uint8(C * 73), 190, 255); }
bool Has(uint32 Mask, ETerraVolumeView V) { return (Mask >> uint32(V) & 1u) != 0; }
}

bool UTerraVolumeDebug::IsOn(ETerraVolumeView View) { return GShow[int32(View)] != 0; }
void UTerraVolumeDebug::Set(ETerraVolumeView View, bool bOn) { CVars[int32(View)]->Set(bOn ? 1 : 0, ECVF_SetByConsole); }
const TCHAR* UTerraVolumeDebug::Label(ETerraVolumeView View)
{
    static const TCHAR* Names[kViews] = {TEXT("Chunks"), TEXT("Campo SDF"), TEXT("Superfícies"), TEXT("Colisões"), TEXT("Regiões modificadas"), TEXT("Tempo de reconstrução")};
    return Names[int32(View)];
}

UTerraVolumeDebug::UTerraVolumeDebug()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork; // after the swap and the camera
}

ATerraVolumeActor* UTerraVolumeDebug::Volume() const { return CastChecked<ATerraVolumeActor>(GetOwner()); }

void UTerraVolumeDebug::BeginPlay()
{
    Super::BeginPlay();
    Volume()->OnSwapped.AddWeakLambda(this, [this](const TArray<int32>& Chunks)
    {
        for (int32 C : Chunks)
        {
            if (Changed.IsValidIndex(C)) { Changed[C] = GetWorld()->GetTimeSeconds(); }
            if (Shown != 0) { Rebuild(C); }
        }
    });
}

UTerraVolumeMesh* UTerraVolumeDebug::NewMesh(bool bWire, const FLinearColor& Color)
{
    UTerraVolumeMesh* M = NewObject<UTerraVolumeMesh>(GetOwner(), NAME_None, RF_Transient);
    M->bWireframe = bWire;
    M->WireColor = Color;
    M->SetCastShadow(false);
    M->bAffectDynamicIndirectLighting = false;
    M->SetMaterial(0, GEngine->VertexColorViewModeMaterial_ColorOnly);
    M->SetupAttachment(GetOwner()->GetRootComponent());
    M->RegisterComponent();
    return M;
}

void UTerraVolumeDebug::TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Function)
{
    Super::TickComponent(Dt, Type, Function);
    if (!Volume()->IsRunning()) { return; }
    const int32 N = Volume()->Ground().ChunkCount();
    if (Changed.Num() != N) { Changed.Init(-100.0, N); }
    uint32 Want = 0;
    for (int32 V = 0; V < kViews; ++V) { Want |= GShow[V] != 0 ? 1u << V : 0u; }
    if (Want != Shown)
    {
        Shown = Want;
        if (Want != 0 && Lines.Num() == 0)
        {
            for (int32 C = 0; C < N; ++C)
            {
                Lines.Add(NewMesh(true, ChunkColor(C)));
                Solids.Add(NewMesh(true, FLinearColor(1.f, 0.05f, 0.6f)));
                Paint.Add(NewMesh(false, FLinearColor::White));
            }
        }
        Volume()->ShowGround(!Has(Shown, ETerraVolumeView::Modified) && !Has(Shown, ETerraVolumeView::Timing));
        for (int32 C = 0; C < Lines.Num(); ++C) { Rebuild(C); }
    }
    if (Has(Shown, ETerraVolumeView::Chunks)) { DrawChunks(); }
}

void UTerraVolumeDebug::Rebuild(int32 C)
{
    if (!Lines.IsValidIndex(C)) { return; }
    const FTerraVolumeJobPtr Job = Volume()->Built()[C];
    if (!Job) { return; }
    const terra::VolumeMesh& M = Job->Mesh;
    const auto Copy = [&M](float Lift)
    {
        FTerraVolumeOverlay O;
        for (const terra::VolumeVertex& V : M.vertices)
        {
            const FVector3f Normal(V.normal.x, V.normal.y, V.normal.z);
            O.Positions.Add(FVector3f(V.pos.x, V.pos.y, V.pos.z) * 100.f + Normal * Lift);
            O.Normals.Add(Normal);
        }
        for (size_t T = 0; T < M.triangles.size(); T += 3) { O.Indices.Append({M.triangles[T], M.triangles[T + 2], M.triangles[T + 1]}); }
        return O;
    };
    Lines[C]->SetBuffers(Has(Shown, ETerraVolumeView::Surfaces) ? TerraVolume::MakeBuffers(Copy(0.8f)) : nullptr);

    FTerraVolumeBuffersPtr Hull;
    const Chaos::FTriangleMeshImplicitObjectPtr& Shape = Volume()->Shape(C)->Shape();
    if (Has(Shown, ETerraVolumeView::Shapes) && Shape.IsValid())
    {
        FTerraVolumeOverlay O;
        const auto Add = [&](const auto& Triangles)
        {
            for (const auto& T : Triangles)
            {
                const FVector3f A(Shape->Particles().GetX(T[0])), B(Shape->Particles().GetX(T[1])), D(Shape->Particles().GetX(T[2]));
                const FVector3f Lift = FVector3f::CrossProduct(B - A, D - A).GetSafeNormal() * 1.6f;
                const uint32 First = uint32(O.Positions.Num());
                O.Positions.Append({A + Lift, B + Lift, D + Lift});
                O.Indices.Append({First, First + 2, First + 1});
            }
        };
        if (Shape->Elements().RequiresLargeIndices()) { Add(Shape->Elements().GetLargeIndexBuffer()); }
        else { Add(Shape->Elements().GetSmallIndexBuffer()); }
        Hull = TerraVolume::MakeBuffers(MoveTemp(O));
    }
    Solids[C]->SetBuffers(Hull);

    FTerraVolumeBuffersPtr Coat;
    const bool bTime = Has(Shown, ETerraVolumeView::Timing);
    if (bTime || Has(Shown, ETerraVolumeView::Modified))
    {
        FTerraVolumeOverlay O = Copy(2.5f);
        const float Ms = Job->MeshMs + Job->BufferMs + Job->CookMs;
        const FLinearColor Heat = FLinearColor::LerpUsingHSV(FLinearColor(0.05f, 0.55f, 0.15f), FLinearColor(1.f, 0.05f, 0.02f), FMath::Clamp(Ms / 2.f, 0.f, 1.f));
        for (int32 I = 0; I < O.Positions.Num(); ++I)
        {
            // A little shading, so that the shape of the ground can still be read; dark, as the exposure is set for daylight.
            const float Light = 0.12f + 0.2f * FMath::Max(0.f, O.Normals[I] | FVector3f(0.35f, 0.25f, 0.9f));
            const FLinearColor Color = bTime ? Heat : FMath::Lerp(FLinearColor(0.16f, 0.17f, 0.19f), FLinearColor(1.f, 0.32f, 0.02f), float(M.vertices[I].touched) / 255.f);
            O.Colors.Add((Color * Light).ToFColor(true));
        }
        Coat = TerraVolume::MakeBuffers(MoveTemp(O));
    }
    Paint[C]->SetBuffers(Coat);
}

void UTerraVolumeDebug::DrawChunks() const
{
#if ENABLE_DRAW_DEBUG
    const terra::VolumeField& F = Volume()->Ground();
    const double Time = GetWorld()->GetTimeSeconds();
    for (int32 C = 0; C < F.ChunkCount(); ++C)
    {
        const bool bNew = Time - Changed[C] < 0.25;
        if (!bNew && !F.ChunkModified(C) && !Volume()->Built()[C]->Buffers.IsValid()) { continue; } // only air or only ground
        terra::Vec3 Lo, Hi;
        F.ChunkBounds(C, Lo, Hi);
        const FBox Box = FBox(TerraUnits::ToUE(Lo), TerraUnits::ToUE(Hi)).ExpandBy(bNew ? -2.0 : F.ChunkModified(C) ? -4.0 : -6.0);
        const FColor Color = bNew ? FColor::White : F.ChunkModified(C) ? FColor(255, 130, 20) : FColor(90, 100, 110);
        DrawDebugBox(GetWorld(), Box.GetCenter(), Box.GetExtent(), Color, false, -1.f, 0, bNew ? 4.f : F.ChunkModified(C) ? 2.f : 1.f);
    }
#endif
}

// Upright, across the line of sight, over everything: blue air, brown ground, a line every quarter of a metre, white at zero.
void UTerraVolumeDebug::DrawSlice(UCanvas& Canvas) const
{
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager || !Volume()->IsRunning()) { return; }
    const terra::VolumeField& F = Volume()->Ground();
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation(), Look = PC->PlayerCameraManager->GetCameraRotation().Vector();
    const FVector Ahead = Look.GetSafeNormal2D(), Side(-Ahead.Y, Ahead.X, 0.0);
    const FVector Middle = Eye + Ahead * 450.0 + FVector(0.0, 0.0, 450.0 * FMath::Clamp(Look.Z / FMath::Max(0.2, Look.Size2D()), -1.0, 1.0));
    constexpr int32 W = 201, H = 121;
    constexpr double Step = 4.0; // cm
    TArray<FVector> At;
    TArray<FLinearColor> Colors;
    At.Reserve(W * H);
    Colors.Reserve(W * H);
    for (int32 Y = 0; Y < H; ++Y)
    {
        for (int32 X = 0; X < W; ++X)
        {
            const FVector P = Middle + Side * (Step * (X - W / 2)) + FVector(0.0, 0.0, Step * (Y - H / 2));
            const float D = F.Distance(TerraUnits::ToCore(P)), Far = FMath::Clamp(FMath::Abs(D) / F.Band(), 0.f, 1.f);
            const float Ring = FMath::Abs(FMath::Frac(FMath::Abs(D) / 0.25f + 0.5f) - 0.5f) * 0.25f;
            FLinearColor Color = D < 0.f ? FMath::Lerp(FLinearColor(0.75f, 0.35f, 0.08f), FLinearColor(0.10f, 0.03f, 0.01f), Far)
                                         : FMath::Lerp(FLinearColor(0.25f, 0.65f, 0.95f), FLinearColor(0.01f, 0.03f, 0.12f), Far);
            if (Far < 0.98f && Ring < 0.022f) { Color *= 0.4f; }
            if (FMath::Abs(D) < 0.03f) { Color = FLinearColor::White; }
            Color.A = 0.9f;
            At.Add(Canvas.Project(P));
            Colors.Add(Color);
        }
    }
    TArray<FCanvasUVTri> Triangles;
    Triangles.Reserve(W * H * 2);
    const auto Add = [&](int32 A, int32 B, int32 C)
    {
        if (At[A].Z <= 0.0 || At[B].Z <= 0.0 || At[C].Z <= 0.0) { return; } // behind the eye
        FCanvasUVTri& T = Triangles.AddDefaulted_GetRef();
        T.V0_Pos = FVector2D(At[A]); T.V1_Pos = FVector2D(At[B]); T.V2_Pos = FVector2D(At[C]);
        T.V0_Color = Colors[A]; T.V1_Color = Colors[B]; T.V2_Color = Colors[C];
    };
    for (int32 Y = 0; Y + 1 < H; ++Y)
    {
        for (int32 X = 0; X + 1 < W; ++X) { const int32 A = Y * W + X; Add(A, A + 1, A + W); Add(A + 1, A + W + 1, A + W); }
    }
    FCanvasTriangleItem Item(Triangles, GWhiteTexture);
    Item.BlendMode = SE_BLEND_Translucent;
    Canvas.DrawItem(Item);
}