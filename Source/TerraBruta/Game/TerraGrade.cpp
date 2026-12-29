#include "Game/TerraGrade.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "TerraTypes.h"
#include "UObject/ConstructorHelpers.h"

namespace TerraGradeLine
{
int32 Place(const TArray<FTransform>& Stakes, const FVector& New)
{
    const int32 N = Stakes.Num();
    if (N < 2) { return N; }
    const auto To = [&](int32 I) { return FVector::Dist2D(Stakes[I].GetLocation(), New); };
    int32 Best = N;
    double Least = To(N - 1);
    if (To(0) < Least) { Least = To(0); Best = 0; }
    for (int32 I = 0; I + 1 < N; ++I)
    {
        const double Detour = To(I) + To(I + 1) - FVector::Dist2D(Stakes[I].GetLocation(), Stakes[I + 1].GetLocation());
        if (Detour < Least) { Least = Detour; Best = I + 1; }
    }
    return Best;
}

void Build(const TArray<FTransform>& Stakes, TArray<FTerraGradePoint>& Out)
{
    Out.Reset();
    const int32 N = Stakes.Num();
    if (N < 2) { return; }
    auto P = [&Stakes, N](int32 I) { return FVector3f(Stakes[FMath::Clamp(I, 0, N - 1)].GetLocation() * 0.01); };
    auto B = [&Stakes](int32 I) { return FMath::DegreesToRadians(float(Stakes[I].Rotator().Roll)); };
    for (int32 I = 0; I + 1 < N; ++I)
    {
        const FVector3f P0 = P(I - 1), P1 = P(I), P2 = P(I + 1), P3 = P(I + 2);
        const int32 Steps = FMath::Clamp(FMath::CeilToInt32((P2 - P1).Size() / 0.5f), 1, 2000);
        // Tangents weighted by the distance between stakes: with equal weights a short stretch beside a long one looped and dipped.
        const float D0 = (P1 - P0).Size(), D1 = FMath::Max((P2 - P1).Size(), 0.01f), D2 = (P3 - P2).Size();
        FVector3f M1 = D0 < 0.01f ? (P2 - P1) * 0.5f : ((P1 - P0) * (D1 / D0) + (P2 - P1) * (D0 / D1)) * (D1 / (D0 + D1));
        FVector3f M2 = D2 < 0.01f ? (P2 - P1) * 0.5f : ((P2 - P1) * (D2 / D1) + (P3 - P2) * (D1 / D2)) * (D1 / (D1 + D2));
        // Between two stakes the road is never higher or lower than both of them.
        const float Rise = P2.Z - P1.Z;
        const auto Limit = [](float M, float Here, float Next) { return Here * Next <= 0.f ? 0.f : FMath::Sign(Here) * FMath::Min3(FMath::Abs(M), 3.f * FMath::Abs(Here), 3.f * FMath::Abs(Next)); };
        if (D0 >= 0.01f) { M1.Z = Limit(M1.Z, Rise, (P1.Z - P0.Z) * (D1 / D0)); }
        if (D2 >= 0.01f) { M2.Z = Limit(M2.Z, Rise, (P3.Z - P2.Z) * (D1 / D2)); }
        for (int32 S = 0; S < Steps + (I + 2 == N ? 1 : 0); ++S)
        {
            const float T = float(S) / Steps, T2 = T * T, T3 = T2 * T;
            FTerraGradePoint G;
            G.Pos = P1 * (2.f * T3 - 3.f * T2 + 1.f) + M1 * (T3 - 2.f * T2 + T) + P2 * (3.f * T2 - 2.f * T3) + M2 * (T3 - T2);
            G.Bank = FMath::Lerp(B(I), B(I + 1), FMath::SmoothStep(0.f, 1.f, T));
            Out.Add(G);
        }
    }
}

void BuildArea(const TArray<FTransform>& Stakes, TArray<FTerraGradePoint>& Line, TArray<FTerraGradeTriangle>& Out)
{
    constexpr double MostApart = 35.0;                        // m between two stakes of one area
    const double LeastAngle = FMath::DegreesToRadians(12.0);  // flatter than this they stand in a row
    Out.Reset();
    TArray<FVector2D> P;
    TArray<int32> Of;
    for (int32 I = 0; I < Stakes.Num(); ++I)
    {
        const FVector2D Q = FVector2D(Stakes[I].GetLocation()) * 0.01;
        if (FMath::Abs(Stakes[I].Rotator().Roll) > 0.5 || P.ContainsByPredicate([&Q](const FVector2D& O) { return FVector2D::Distance(O, Q) < 0.3; })) { continue; }
        P.Add(Q);
        Of.Add(I);
    }
    const int32 N = P.Num();
    if (N < 3) { return; }
    // Delaunay triangles, stake by stake (Bowyer and Watson), inside one triangle that holds them all.
    const FVector2D Middle = P[0];
    P.Append({ Middle + FVector2D(-3e6, -2e6), Middle + FVector2D(3e6, -2e6), Middle + FVector2D(0.0, 4e6) });
    struct FTri { int32 V[3]; };
    TArray<FTri> Tris = { { { N, N + 1, N + 2 } } };
    const auto Cross = [](const FVector2D& A, const FVector2D& B) { return A.X * B.Y - A.Y * B.X; };
    for (int32 I = 0; I < N; ++I)
    {
        TArray<TPair<int32, int32>> Hole;
        for (int32 K = Tris.Num() - 1; K >= 0; --K)
        {
            const FTri T = Tris[K]; // anticlockwise
            const FVector2D A = P[T.V[0]] - P[I], B = P[T.V[1]] - P[I], C = P[T.V[2]] - P[I];
            if (A.SizeSquared() * Cross(B, C) - B.SizeSquared() * Cross(A, C) + C.SizeSquared() * Cross(A, B) <= 0.0) { continue; }
            for (int32 E = 0; E < 3; ++E)
            {
                const TPair<int32, int32> Edge(T.V[E], T.V[(E + 1) % 3]);
                if (Hole.RemoveSingle(TPair<int32, int32>(Edge.Value, Edge.Key)) == 0) { Hole.Add(Edge); }
            }
            Tris.RemoveAt(K);
        }
        for (const TPair<int32, int32>& E : Hole) { Tris.Add({ { E.Key, E.Value, I } }); }
    }
    TArray<int32> Group;
    for (int32 I = 0; I < Stakes.Num(); ++I) { Group.Add(I); }
    TArray<bool> In;
    In.Init(false, Stakes.Num());
    for (const FTri& T : Tris)
    {
        if (T.V[0] >= N || T.V[1] >= N || T.V[2] >= N) { continue; }
        bool bGood = true;
        for (int32 E = 0; E < 3; ++E)
        {
            const FVector2D A = P[T.V[(E + 1) % 3]] - P[T.V[E]], B = P[T.V[(E + 2) % 3]] - P[T.V[E]];
            bGood &= A.Size() <= MostApart && FMath::Atan2(FMath::Abs(Cross(A, B)), FVector2D::DotProduct(A, B)) >= LeastAngle;
        }
        if (!bGood) { continue; }
        FTerraGradeTriangle& G = Out.AddDefaulted_GetRef();
        for (int32 E = 0; E < 3; ++E)
        {
            G.Stake[E] = Of[T.V[E]];
            G.P[E] = FVector3f(Stakes[G.Stake[E]].GetLocation() * 0.01);
            In[G.Stake[E]] = true;
        }
        for (int32 E = 1; E < 3; ++E)
        {
            const int32 From = Group[G.Stake[E]], To = Group[G.Stake[0]];
            for (int32& X : Group) { if (X == From) { X = To; } }
        }
    }
    // The line keeps its points for the missions, but between two stakes of one area it does not decide the height.
    int32 Next = 0;
    for (FTerraGradePoint& G : Line)
    {
        while (Next + 1 < Stakes.Num() && FVector3f::Dist(G.Pos, FVector3f(Stakes[Next + 1].GetLocation() * 0.01)) < 1e-3f) { ++Next; }
        G.bArea = Next + 1 < Stakes.Num() && In[Next] && In[Next + 1] && Group[Next] == Group[Next + 1];
    }
}

bool SampleArea(const TArray<FTerraGradeTriangle>& Area, const terra::Vec3& Where, terra::Vec3& OutPoint, terra::Vec3& OutNormal)
{
    const FVector2f Q(Where.x, Where.y);
    float Best = FMath::Square(HalfWidth);
    bool bNear = false;
    for (const FTerraGradeTriangle& T : Area)
    {
        const FVector2f A(T.P[0]), B(T.P[1]), C(T.P[2]);
        const float Whole = FVector2f::CrossProduct(B - A, C - A);
        const float U = FVector2f::CrossProduct(B - Q, C - Q) / Whole, V = FVector2f::CrossProduct(C - Q, A - Q) / Whole, W = 1.f - U - V;
        if (U >= 0.f && V >= 0.f && W >= 0.f)
        {
            const FVector3f N = FVector3f::CrossProduct(T.P[1] - T.P[0], T.P[2] - T.P[0]).GetSafeNormal();
            OutPoint = terra::Vec3(Where.x, Where.y, U * T.P[0].Z + V * T.P[1].Z + W * T.P[2].Z);
            OutNormal = terra::Vec3(N.X, N.Y, N.Z);
            return true;
        }
        for (int32 E = 0; E < 3; ++E) // beyond the edge: level outwards from its nearest point
        {
            const FVector3f F = T.P[E], G = T.P[(E + 1) % 3];
            const FVector2f D = FVector2f(G) - FVector2f(F);
            const float S = FMath::Clamp(FVector2f::DotProduct(Q - FVector2f(F), D) / D.SizeSquared(), 0.f, 1.f);
            const float Away = (Q - FVector2f(F) - D * S).SizeSquared();
            if (Away >= Best) { continue; }
            Best = Away;
            bNear = true;
            const FVector2f Slope = D * ((G.Z - F.Z) / D.SizeSquared());
            const FVector3f N = FVector3f(-Slope.X, -Slope.Y, 1.f).GetSafeNormal();
            OutPoint = terra::Vec3(Where.x, Where.y, FMath::Lerp(F.Z, G.Z, S));
            OutNormal = terra::Vec3(N.X, N.Y, N.Z);
        }
    }
    return bNear;
}

bool Sample(const TArray<FTerraGradePoint>& Line, const terra::Vec3& Where, terra::Vec3& OutPoint, terra::Vec3& OutNormal)
{
    int32 Best = INDEX_NONE;
    float BestDist = FMath::Square(HalfWidth + 2.f);
    float BestT = 0.f;
    const FVector2f Q(Where.x, Where.y);
    for (int32 I = 0; I + 1 < Line.Num(); ++I)
    {
        if (Line[I].bArea) { continue; }
        const FVector2f A(Line[I].Pos.X, Line[I].Pos.Y), B(Line[I + 1].Pos.X, Line[I + 1].Pos.Y);
        const FVector2f AB = B - A;
        const float T = FMath::Clamp(FVector2f::DotProduct(Q - A, AB) / FMath::Max(AB.SizeSquared(), 1e-6f), 0.f, 1.f);
        const float D = (Q - (A + AB * T)).SizeSquared();
        if (D < BestDist) { BestDist = D; Best = I; BestT = T; }
    }
    if (Best == INDEX_NONE) { return false; }
    const FTerraGradePoint& A = Line[Best];
    const FTerraGradePoint& B = Line[Best + 1];
    const FVector3f Centre = FMath::Lerp(A.Pos, B.Pos, BestT);
    const FVector3f Tangent = (B.Pos - A.Pos).GetSafeNormal();
    const FVector3f Right = FVector3f::CrossProduct(FVector3f::UpVector, Tangent).GetSafeNormal();
    const float Slope = -FMath::Tan(FMath::Lerp(A.Bank, B.Bank, BestT));
    const float Lateral = (Q.X - Centre.X) * Right.X + (Q.Y - Centre.Y) * Right.Y;
    const FVector3f Across = Right + FVector3f(0.f, 0.f, Slope);
    const FVector3f Normal = FVector3f::CrossProduct(Tangent, Across).GetSafeNormal();
    OutPoint = terra::Vec3(Where.x, Where.y, Centre.Z + Lateral * Slope);
    OutNormal = terra::Vec3(Normal.X, Normal.Y, Normal.Z);
    return true;
}
} // namespace TerraGradeLine

ATerraGradeActor::ATerraGradeActor()
{
    Surface = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Surface"));
    SetRootComponent(Surface);
    Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Surface->SetCastShadow(false);
    Posts = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Posts"));
    Posts->SetupAttachment(Surface);
    Posts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Posts->SetStaticMesh(CubeAsset.Object);
}

void ATerraGradeActor::SetStakes(const TArray<FTransform>& Stakes)
{
    TerraGradeLine::Build(Stakes, Line);
    TerraGradeLine::BuildArea(Stakes, Line, Area);
    AreaTiles.Reset();
    if (Area.Num() > 0)
    {
        FBox2f Box(ForceInit);
        for (const FTerraGradeTriangle& T : Area) { for (const FVector3f& P : T.P) { Box += FVector2f(P); } }
        Box = Box.ExpandBy(TerraGradeLine::HalfWidth);
        const float Step = FMath::Max(1.f, FMath::Sqrt(Box.GetArea() / 6000.f));
        for (float Y = FMath::CeilToFloat(Box.Min.Y / Step) * Step; Y <= Box.Max.Y; Y += Step)
        {
            for (float X = FMath::CeilToFloat(Box.Min.X / Step) * Step; X <= Box.Max.X; X += Step)
            {
                terra::Vec3 P, N;
                if (TerraGradeLine::SampleArea(Area, terra::Vec3(X, Y, 0.f), P, N)) { AreaTiles.Add({ FVector3f(P.x, P.y, P.z), FVector3f(N.x, N.y, N.z) }); }
            }
        }
    }
    Posts->ClearInstances();
    for (const FTransform& S : Stakes)
    {
        // The stake point is the road surface; the post stands on it.
        Posts->AddInstance(FTransform(S.GetRotation(), S.GetLocation() + FVector(0, 0, 60), FVector(0.08, 0.08, 1.2)), true);
    }
}

void ATerraGradeActor::Redraw(const terra::ITerrain& Terrain)
{
    if (Colours.Num() == 0)
    {
        UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
        const FLinearColor C[4] = { FLinearColor(0.8f, 0.04f, 0.02f), FLinearColor(0.02f, 0.15f, 0.9f), FLinearColor(0.03f, 0.7f, 0.08f), FLinearColor(1.f, 0.6f, 0.01f) };
        for (int32 I = 0; Base && I < 4; ++I)
        {
            UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
            M->SetVectorParameterValue(TEXT("Color"), C[I]);
            Colours.Add(M);
        }
        if (UMaterialInstanceDynamic* M = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr)
        {
            M->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.22f, 0.01f)); // survey orange
            Posts->SetMaterial(0, M);
        }
    }
    Surface->ClearAllMeshSections();
    TArray<FVector> Verts[4];
    TArray<int32> Tris[4];
    constexpr int32 Lanes = 7;
    // A square is only its outline, so the soil shows through. The line widens with distance from the eye, to stay about
    // 3 pixels wide at 1080p instead of fading into the grass: 1.8 cm up to 6 m, 9 cm from 32 m on.
    FVector Eye = FVector::ZeroVector;
    FRotator Look;
    const APlayerController* Player = GetWorld()->GetFirstPlayerController();
    if (Player) { Player->GetPlayerViewPoint(Eye, Look); }
    const auto AddSquare = [&Verts, &Tris, &Eye, Player](int32 K, const FVector& C, const FVector& X, const FVector& Y)
    {
        const double Width = Player ? FMath::Clamp(FVector::Dist(Eye, C) * 0.0028, 1.8, 9.0) : 2.0; // cm
        const double In = 1.0 - Width / 18.0;
        const int32 First = Verts[K].Num();
        Verts[K].Append({ C - X - Y, C + X - Y, C + X + Y, C - X + Y, C + (-X - Y) * In, C + (X - Y) * In, C + (X + Y) * In, C + (-X + Y) * In });
        for (int32 E = 0; E < 4; ++E)
        {
            const int32 A = First + E, B = First + (E + 1) % 4;
            // Both windings: visible from above and below.
            Tris[K].Append({ A, B, A + 4, B, B + 4, A + 4, A, A + 4, B, B, A + 4, B + 4 });
        }
    };
    for (const FTerraAreaTile& A : AreaTiles)
    {
        const float Error = Terrain.HeightAt(A.Pos.X, A.Pos.Y) - A.Pos.Z;
        const int32 K = Error > 0.05f ? 0 : (Error < -0.05f ? 1 : 2);
        const FVector C = FVector(A.Pos) * 100.0 + FVector(0.0, 0.0, 4.0);
        const FVector X = FVector(1.f, 0.f, -A.Normal.X / A.Normal.Z) * 18.0, Y = FVector(0.f, 1.f, -A.Normal.Y / A.Normal.Z) * 18.0;
        AddSquare(K, C, X, Y);
    }
    for (int32 I = 0; I + 1 < Line.Num(); I += 2)
    {
        if (Line[I].bArea) { continue; }
        const FVector3f Centre = Line[I].Pos;
        const FVector3f Tangent = (Line[I + 1].Pos - Centre).GetSafeNormal();
        const FVector3f Right = FVector3f::CrossProduct(FVector3f::UpVector, Tangent).GetSafeNormal();
        const float Slope = -FMath::Tan(Line[I].Bank);
        for (int32 L = 0; L < Lanes; ++L)
        {
            const float S = FMath::Lerp(-TerraGradeLine::HalfWidth, TerraGradeLine::HalfWidth, float(L) / (Lanes - 1));
            const FVector3f P = Centre + Right * S + FVector3f(0.f, 0.f, S * Slope + 0.04f);
            terra::Vec3 Point, Normal;
            if (TerraGradeLine::SampleArea(Area, terra::Vec3(P.X, P.Y, 0.f), Point, Normal)) { continue; }
            const float Error = Terrain.HeightAt(P.X, P.Y) - (P.Z - 0.04f);
            const int32 K = Error > 0.05f ? 0 : (Error < -0.05f ? 1 : (Unfinished.IsValidIndex(I / 4) && Unfinished[I / 4] ? 3 : 2));
            // Small separate squares so the soil stays visible between them.
            AddSquare(K, FVector(P) * 100.0, FVector(Tangent) * 18.0, FVector(Right) * 18.0);
        }
    }
    for (int32 K = 0; K < 4; ++K)
    {
        if (Verts[K].Num() == 0) { continue; }
        TArray<FVector> Normals;
        Normals.Init(FVector::UpVector, Verts[K].Num());
        Surface->CreateMeshSection_LinearColor(K, Verts[K], Tris[K], Normals, TArray<FVector2D>(),
                                               TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
        if (Colours.IsValidIndex(K)) { Surface->SetMaterial(K, Colours[K]); }
    }
}
