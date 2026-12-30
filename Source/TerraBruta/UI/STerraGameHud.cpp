#include "STerraGameHud.h"

#include "TerraHUD.h"
#include "TerraTheme.h"
#include "TerraUiSettings.h"

#include "Character/TerraCharacter.h"
#include "Game/TerraGameSubsystem.h"
#include "TerraWorldSubsystem.h"
#include "Vehicles/TerraVehicleActor.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UI/TerraKeys.h"

#define LOCTEXT_NAMESPACE "TerraGameHud"

namespace
{
FString Percent(float Fraction)
{
    return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Fraction * 100.f));
}
}

void STerraGameHud::Construct(const FArguments& InArgs)
{
    Hud = InArgs._Hud;
    SetVisibility(EVisibility::HitTestInvisible);
    ForceVolatile(true);
}

void STerraGameHud::Tick(const FGeometry& Geo, const double CurrentTime, const float DeltaTime)
{
    ATerraHUD* Owner = Hud.Get();
    if (!Owner)
    {
        return;
    }
    const double Now = FPlatformTime::Seconds();

    if (UTerraGameSubsystem* Game = Owner->Game())
    {
        const int32 Money = Game->Money();
        if (bMoneySeen && Money != LastMoney)
        {
            MoneyDelta = Money - LastMoney;
            MoneyDeltaUntil = Now + 2.5;
        }
        LastMoney = Money;
        bMoneySeen = true;
    }

    // Four notices on screen; the rest wait and start their timer when shown.
    TArray<FTerraNotice>& Notices = Owner->Notices();
    Notices.RemoveAll([Now](const FTerraNotice& N) { return N.ExpireAt > 0.0 && N.ExpireAt < Now; });
    for (int32 i = 0; i < FMath::Min(4, Notices.Num()); ++i)
    {
        if (Notices[i].ExpireAt <= 0.0)
        {
            Notices[i].ExpireAt = Now + (Notices[i].bWarning ? 7.0 : 5.0);
        }
    }

    const APlayerController* PC = Owner->GetOwningPlayerController();
    const ATerraVehicleActor* Vehicle = PC ? Cast<ATerraVehicleActor>(PC->GetPawn()) : nullptr;
    if (Vehicle && Vehicle->Core())
    {
        RpmPeak = FMath::Max(RpmPeak, Vehicle->Core()->Telemetry().rpm);
    }
    else
    {
        RpmPeak = 0.f;
    }
}

int32 STerraGameHud::OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Culling, FSlateWindowElementList& Out,
    int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
    ATerraHUD* Owner = Hud.Get();
    if (!Owner || Owner->IsMenuOpen())
    {
        return LayerId;
    }
    APlayerController* PC = Owner->GetOwningPlayerController();
    if (!PC)
    {
        return LayerId;
    }

    FTerraPainter P(Geo, Out, LayerId);
    const FVector2f Size = Geo.GetLocalSize();
    // On very wide screens the instruments stay within a 21:9 area around the centre.
    const float Width = FMath::Min(Size.X, Size.Y * 2.2f);
    const float Left = (Size.X - Width) * 0.5f + TerraTheme::S4;
    const float Right = (Size.X + Width) * 0.5f - TerraTheme::S4;

    PaintDelivery(P, Size);
    PaintMissions(P, Size, Left, Right);
    PaintNotices(P, Size.X * 0.5f);

    if (UTerraGameSubsystem* Game = Owner->Game())
    {
        // In a cab the display of the machine is on the right, also when looking down: the money goes to the left.
        const ATerraVehicleActor* Seated = Cast<ATerraVehicleActor>(PC->GetPawn());
        const float Edge = Seated && Seated->IsCabView() ? Left + 230.f : Right;
        P.Box(FVector2f(Edge - 230.f, 24.f), FVector2f(230.f, 62.f), FLinearColor::White, TerraTheme::PanelBrush());
        P.Text(FVector2f(Edge - 14.f, 28.f), TerraTheme::Money(Game->Money()).ToString(), TerraTheme::Head, TerraTheme::Text, true, 1.f);
        const float Hours = Game->TimeOfDay();
        P.Text(FVector2f(Edge - 14.f, 60.f), FString::Printf(TEXT("%02d:%02d"), int32(Hours) % 24, int32(FMath::Frac(Hours) * 60.f)),
            TerraTheme::Caption, TerraTheme::Dim, false, 1.f);
        if (FPlatformTime::Seconds() < MoneyDeltaUntil)
        {
            P.Text(FVector2f(Edge - 214.f, 60.f), (MoneyDelta > 0 ? TEXT("+ ") : TEXT("- ")) + TerraTheme::Money(FMath::Abs(MoneyDelta)).ToString(),
                TerraTheme::Caption, MoneyDelta > 0 ? TerraTheme::Good : TerraTheme::Bad, true);
        }
    }

    if (UTerraGameSubsystem* Game = Owner->Game())
    {
        if (Game->IsPlacing())
        {
            const FText Hint = Game->PlacingHint();
            P.Box(FVector2f(Size.X * 0.5f - 300.f, Size.Y * 0.64f), FVector2f(600.f, 44.f), FLinearColor::White, TerraTheme::PanelBrush());
            P.Text(FVector2f(Size.X * 0.5f, Size.Y * 0.64f + 10.f),
                (Hint.IsEmpty() ? LOCTEXT("Placing", "A posicionar equipamento: rode, ajuste e confirme") : Hint).ToString(), TerraTheme::Body, TerraTheme::Accent, true, 0.5f);
        }
        else if (Game->GradeStakes().IsValidIndex(Game->AimedStake))
        {
            const float Above = Game->StakeAboveGround(Game->AimedStake);
            const FTransform& Stake = Game->GradeStakes()[Game->AimedStake];
            FNumberFormattingOptions Metres;
            Metres.SetMinimumFractionalDigits(2).SetMaximumFractionalDigits(2).SetAlwaysSign(true);
            const FText Height = FText::AsNumber(FMath::RoundToInt32(Above * 100.f) / 100.0, &Metres);
            // An arrow over the stake that the keys will move.
            FVector2D Pixel;
            int32 W = 0, H = 0;
            PC->GetViewportSize(W, H);
            if (W > 0 && H > 0 && PC->ProjectWorldLocationToScreen(Stake.GetLocation() + FVector(0.f, 0.f, FMath::Max(125.f, 25.f - Above * 100.f)), Pixel))
            {
                const FVector2f Tip(float(Pixel.X) / W * Size.X, float(Pixel.Y) / H * Size.Y);
                P.Line(Tip + FVector2f(-14.f, -16.f), Tip, TerraTheme::Accent, 5.f);
                P.Line(Tip + FVector2f(14.f, -16.f), Tip, TerraTheme::Accent, 5.f);
            }
            const FText Bank = FText::AsNumber(FMath::RoundToInt32(Stake.Rotator().Roll));
            P.Box(FVector2f(Size.X * 0.5f - 400.f, Size.Y * 0.61f), FVector2f(800.f, 68.f), FLinearColor::White, TerraTheme::PanelBrush());
            P.Text(FVector2f(Size.X * 0.5f, Size.Y * 0.61f + 8.f), FText::Format(LOCTEXT("StakeState", "Estaca: {0} m em relação ao solo  ·  inclinação {1}°"), Height, Bank).ToString(), TerraTheme::Body, TerraTheme::Accent, true, 0.5f);
            P.Text(FVector2f(Size.X * 0.5f, Size.Y * 0.61f + 38.f), FText::Format(LOCTEXT("StakeKeys", "[{0} / {1}] altura   [{2} / {3}] inclinação   [{4}] mover todas   [{5}] remover"), TerraKeys::Label(ETerraKey::Raise), TerraKeys::Label(ETerraKey::Lower),
                TerraKeys::Label(ETerraKey::BankLeft), TerraKeys::Label(ETerraKey::BankRight), TerraKeys::Label(ETerraKey::Run), TerraKeys::Label(ETerraKey::Remove)).ToString(), TerraTheme::Caption, TerraTheme::Text, false, 0.5f);
        }
        if (Game->RaceTime() >= 0.f)
        {
            const FString Best = Game->BestTime() > 0.f ? FString::Printf(TEXT("   |   melhor %.2f s"), Game->BestTime()) : FString();
            P.Text(FVector2f(Size.X * 0.5f, Size.Y * 0.22f), FString::Printf(TEXT("%.2f s"), Game->RaceTime()) + Best,
                TerraTheme::Title, TerraTheme::Text, true, 0.5f);
        }
    }

    if (ATerraVehicleActor* Vehicle = Cast<ATerraVehicleActor>(PC->GetPawn()))
    {
        PaintMachine(P, Vehicle, Size, Left, Right);
    }
    else if (const ATerraCharacter* Walker = Cast<ATerraCharacter>(PC->GetPawn()))
    {
        if (const ATerraVehicleActor* Near = Walker->NearestVehicle())
        {
            const FText Prompt = FText::Format(LOCTEXT("Enter", "[{0}]  /  Y (comando): entrar em {1}"), TerraKeys::Label(ETerraKey::Use), TerraTheme::VehicleName(Near->VehicleType));
            P.Box(FVector2f(Size.X * 0.5f - 260.f, Size.Y * 0.72f), FVector2f(520.f, 44.f), FLinearColor::White, TerraTheme::PanelBrush());
            P.Text(FVector2f(Size.X * 0.5f, Size.Y * 0.72f + 10.f), Prompt.ToString(), TerraTheme::Body, TerraTheme::Text, true, 0.5f);
        }
    }
    return P.Layer;
}

void STerraGameHud::PaintDelivery(FTerraPainter& P, const FVector2f& Size) const
{
    const ATerraHUD* Owner = Hud.Get();
    const APlayerController* PC = Owner ? Owner->GetOwningPlayerController() : nullptr;
    const UTerraGameSubsystem* Game = Owner ? Owner->Game() : nullptr;
    const ATerraVehicleActor* Machine = Game ? Game->LastDelivered() : nullptr;
    if (!PC || !Machine) { return; }

    FVector Eye;
    FRotator Look;
    PC->GetPlayerViewPoint(Eye, Look);
    const FVector Top = Machine->GetActorLocation() + FVector(0.f, 0.f, 420.f);
    int32 W = 0, H = 0;
    PC->GetViewportSize(W, H);
    if (W <= 0 || H <= 0) { return; }
    FVector2D Pixel;
    FVector2f At;
    const bool bAhead = PC->ProjectWorldLocationToScreen(Top, Pixel);
    if (bAhead) { At = FVector2f(float(Pixel.X) / W * Size.X, float(Pixel.Y) / H * Size.Y); }
    else
    {
        // Behind the camera: at the side the player has to turn to.
        const float Side = float(FVector::DotProduct(Top - Eye, FRotationMatrix(Look).GetUnitAxis(EAxis::Y)));
        At = FVector2f(Side >= 0.f ? Size.X : 0.f, Size.Y * 0.5f);
    }
    // Outside the picture the arrow points to the side; below the money panel and the notices in any case.
    const float Turn = At.X < 170.f ? -1.f : (At.X > Size.X - 170.f ? 1.f : 0.f);
    At.X = FMath::Clamp(At.X, 190.f, Size.X - 190.f);
    At.Y = FMath::Clamp(At.Y, 190.f, Size.Y * 0.6f);
    const FString Name = TerraTheme::VehicleName(Machine->VehicleType).ToString();
    P.Box(At - FVector2f(150.f, 58.f), FVector2f(300.f, 44.f), FLinearColor::White, TerraTheme::PanelBrush());
    P.Text(At - FVector2f(0.f, 50.f), FString::Printf(TEXT("%s   %d m"), *Name, FMath::RoundToInt32(FVector::Dist(Eye, Machine->GetActorLocation()) * 0.01)),
        TerraTheme::Body, TerraTheme::Accent, true, 0.5f);
    const FVector2f Tip = Turn == 0.f ? At : At + FVector2f(Turn * 176.f, -36.f);
    const FVector2f Back = Turn == 0.f ? FVector2f(0.f, -12.f) : FVector2f(-Turn * 12.f, 0.f), Wide = Turn == 0.f ? FVector2f(12.f, 0.f) : FVector2f(0.f, 14.f);
    P.Line(Tip + Back - Wide, Tip, TerraTheme::Accent, 4.f);
    P.Line(Tip + Back + Wide, Tip, TerraTheme::Accent, 4.f);
}
void STerraGameHud::PaintNotices(FTerraPainter& P, float Centre) const
{
    const ATerraHUD* Owner = Hud.Get();
    if (!Owner)
    {
        return;
    }
    const TArray<FTerraNotice>& Notices = const_cast<ATerraHUD*>(Owner)->Notices();
    float Y = 24.f;
    for (int32 i = 0; i < FMath::Min(4, Notices.Num()); ++i)
    {
        const FTerraNotice& N = Notices[i];
        const float Half = FMath::Max(300.f, float(N.Text.ToString().Len()) * 4.9f + 24.f); // long notices get a wider box
        P.Box(FVector2f(Centre - Half, Y), FVector2f(2.f * Half, 36.f), FLinearColor::White, TerraTheme::PanelBrush());
        P.Box(FVector2f(Centre - Half, Y), FVector2f(N.bWarning ? 10.f : 4.f, 36.f), N.bWarning ? TerraTheme::Bad : TerraTheme::Accent);
        const FString Line = N.bWarning ? TEXT("!  ") + N.Text.ToString() : N.Text.ToString();
        P.Text(FVector2f(Centre, Y + 8.f), Line, TerraTheme::Body, TerraTheme::Text, N.bWarning, 0.5f);
        Y += 42.f;
    }
}

void STerraGameHud::PaintMissions(FTerraPainter& P, const FVector2f& Size, float Left, float Right) const
{
    ATerraHUD* Owner = Hud.Get();
    UTerraGameSubsystem* Game = Owner ? Owner->Game() : nullptr;
    APlayerController* PC = Owner ? Owner->GetOwningPlayerController() : nullptr;
    if (!Game || !PC)
    {
        return;
    }

    int32 ViewX = 0, ViewY = 0;
    PC->GetViewportSize(ViewX, ViewY);
    FVector CameraPos;
    FRotator CameraRot;
    PC->GetPlayerViewPoint(CameraPos, CameraRot);
    const bool bImperial = UTerraUiSettings::Get().bImperial;

    const ATerraVehicleActor* Seated = Cast<ATerraVehicleActor>(PC->GetPawn());
    float Y = !Seated || !Seated->IsCabView() ? 24.f : Seated->VehicleType == ETerraVehicle::Dozer ? 294.f : 226.f; // below what stands there in a cab
    if (const FText Step = Game->FirstStepText(); !Step.IsEmpty())
    {
        TArray<FString> Lines;
        Step.ToString().ParseIntoArrayLines(Lines);
        P.Box(FVector2f(Left, Y), FVector2f(410.f, 44.f + 20.f * Lines.Num()), FLinearColor::White, TerraTheme::PanelBrush());
        P.Text(FVector2f(Left + 12.f, Y + 6.f), FText::Format(LOCTEXT("FirstSteps", "Primeiros passos {0} / {1}"), FText::AsNumber(Game->FirstStep + 1), FText::AsNumber(UTerraGameSubsystem::FirstSteps)).ToString(), TerraTheme::Body, TerraTheme::Accent, true);
        P.Text(FVector2f(Left + 398.f, Y + 9.f), FText::Format(LOCTEXT("HideGuide", "{0}: esconder"), TerraKeys::Label(ETerraKey::HideGuide)).ToString(), TerraTheme::Caption, TerraTheme::Dim, false, 1.f);
        for (int32 L = 0; L < Lines.Num(); ++L) { P.Text(FVector2f(Left + 12.f, Y + 32.f + 20.f * L), Lines[L], TerraTheme::Caption, TerraTheme::Text); }
        Y += 50.f + 20.f * Lines.Num();
    }
    int32 Shown = 0;
    for (const FTerraMission& Mission : Game->Missions())
    {
        if (Mission.State != ETerraMissionState::Active)
        {
            continue;
        }
        if (Shown++ < 3)
        {
            TArray<FString> Lines;
            Mission.Objective.ToString().ParseIntoArrayLines(Lines);
            const float More = 18.f * FMath::Max(0, Lines.Num() - 1);
            P.Box(FVector2f(Left, Y), FVector2f(410.f, 76.f + More), FLinearColor::White, TerraTheme::PanelBrush());
            P.Text(FVector2f(Left + 12.f, Y + 6.f), Mission.Title.ToString(), TerraTheme::Body, TerraTheme::Accent, true);
            for (int32 L = 0; L < Lines.Num(); ++L) { P.Text(FVector2f(Left + 12.f, Y + 30.f + 18.f * L), Lines[L], TerraTheme::Caption, L == 0 ? TerraTheme::Text : TerraTheme::Accent); }
            Y += More;
            P.Bar(FVector2f(Left + 12.f, Y + 58.f), FVector2f(330.f, 8.f), Mission.Progress, TerraTheme::Good);
            P.Text(FVector2f(Left + 398.f, Y + 52.f), Percent(Mission.Progress), TerraTheme::Caption, TerraTheme::Text, false, 1.f);
            Y += 82.f;
        }

        if (Mission.Location.IsZero() || ViewX <= 0 || ViewY <= 0)
        {
            continue;
        }
        const FVector Local = CameraRot.UnrotateVector(Mission.Location - CameraPos); // X ahead, Y right, Z up
        const float MarginX = 60.f, MarginY = 110.f;
        FVector2D Screen = FVector2D::ZeroVector;
        FVector2f At;
        bool bOnScreen = Local.X > 0.0 && PC->ProjectWorldLocationToScreen(Mission.Location, Screen, false);
        if (bOnScreen)
        {
            At = FVector2f(float(Screen.X) * Size.X / ViewX, float(Screen.Y) * Size.Y / ViewY);
            bOnScreen = At.X >= Left && At.X <= Right && At.Y >= MarginY && At.Y <= Size.Y - MarginY;
        }
        if (!bOnScreen)
        {
            // Off screen or behind: push to the edge in the direction of the target.
            FVector2f Dir(float(Local.Y), float(-Local.Z));
            Dir = Dir.IsNearlyZero() ? FVector2f(0.f, 1.f) : Dir.GetSafeNormal();
            const FVector2f Half((Right - Left) * 0.5f - MarginX, Size.Y * 0.5f - MarginY);
            const float Reach = FMath::Min(Half.X / FMath::Max(0.001f, FMath::Abs(Dir.X)), Half.Y / FMath::Max(0.001f, FMath::Abs(Dir.Y)));
            At = Size * 0.5f + Dir * Reach;
            // Arrow head pointing outwards.
            const FVector2f Side(-Dir.Y, Dir.X);
            const FVector2f Tip = At + Dir * 30.f;
            P.Line(Tip, At + Dir * 16.f + Side * 10.f, TerraTheme::Accent, 3.f);
            P.Line(Tip, At + Dir * 16.f - Side * 10.f, TerraTheme::Accent, 3.f);
        }
        TArray<FVector2f> Diamond = { At + FVector2f(0.f, -12.f), At + FVector2f(12.f, 0.f), At + FVector2f(0.f, 12.f), At + FVector2f(-12.f, 0.f), At + FVector2f(0.f, -12.f) };
        P.Poly(Diamond, TerraTheme::Accent, 3.f);
        const float Metres = float(FVector::Dist(Mission.Location, PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : CameraPos) / 100.0);
        P.Text(At + FVector2f(0.f, 14.f), TerraTheme::Distance(Metres, bImperial).ToString(), TerraTheme::Caption, TerraTheme::Text, true, 0.5f);
    }
}

void STerraGameHud::PaintMachine(FTerraPainter& P, ATerraVehicleActor* Vehicle, const FVector2f& Size, float Left, float Right) const
{
    terra::IVehicle* Core = Vehicle->Core();
    ATerraHUD* Owner = Hud.Get();
    UWorld* World = Owner ? Owner->GetWorld() : nullptr;
    if (!Core || !World)
    {
        return;
    }
    const terra::VehicleTelemetry T = Core->Telemetry();
    const ETerraVehicle Type = Vehicle->VehicleType;
    const bool bImperial = UTerraUiSettings::Get().bImperial;
    const bool bBike = Type == ETerraVehicle::DirtBike;
    const bool bTool = Type == ETerraVehicle::Dozer || Type == ETerraVehicle::WheelLoader || Type == ETerraVehicle::Excavator;
    const bool bCarries = Type == ETerraVehicle::WheelLoader || Type == ETerraVehicle::Excavator || Type == ETerraVehicle::ArticulatedTruck;
    const bool bHydraulic = bTool || Type == ETerraVehicle::ArticulatedTruck;

    // In the cab the instruments and the display of the machine show all this. The bike, whose small screen is below the view, keeps a slim strip.
    const bool bCab = Vehicle->IsCabView();
    const FVector2f C(Size.X * 0.5f, bCab ? Size.Y + 4.f : Size.Y - 130.f);
    if (bCab && Type == ETerraVehicle::DirtBike)
    {
        const FVector2f S(Size.X * 0.5f - 190.f, Size.Y - 46.f);
        P.Box(S, FVector2f(380.f, 34.f), FLinearColor::White, TerraTheme::PanelBrush());
        const FString Gear = T.gear < 0 ? TEXT("R") : (T.gear == 0 ? TEXT("N") : FString::FromInt(T.gear));
        P.Text(S + FVector2f(14.f, 7.f), TerraTheme::Speed(T.speed, bImperial).ToString() + TEXT(" ") + TerraTheme::SpeedUnit(bImperial).ToString() + TEXT("   ") + Gear, TerraTheme::Body, TerraTheme::Text, true);
        P.Text(S + FVector2f(366.f, 9.f), LOCTEXT("Fuel", "Combustível ").ToString() + Percent(T.fuel), TerraTheme::Caption, T.fuel < 0.15f ? TerraTheme::Bad : TerraTheme::Text, false, 1.f);
    }
    else if (!bCab)
    {
        // Drive cluster, bottom centre.
        P.Box(C + FVector2f(-190.f, -120.f), FVector2f(380.f, 226.f), FLinearColor::White, TerraTheme::PanelBrush());
        const float MaxRpm = FMath::Max(RpmPeak, bBike ? 11000.f : 2400.f); // telemetry has no redline
        const float RpmFraction = FMath::Clamp(T.rpm / MaxRpm, 0.f, 1.f);
        P.Arc(C, 100.f, 150.f, 390.f, TerraTheme::Edge, 10.f);
        P.Arc(C, 100.f, 354.f, 390.f, TerraTheme::Bad, 3.f);
        if (RpmFraction > 0.001f)
        {
            P.Arc(C, 100.f, 150.f, 150.f + 240.f * RpmFraction, RpmFraction > 0.85f ? TerraTheme::Bad : TerraTheme::Accent, 8.f);
        }
        P.Text(C + FVector2f(0.f, -62.f), TerraTheme::Speed(T.speed, bImperial).ToString(), TerraTheme::Display, TerraTheme::Text, true, 0.5f);
        P.Text(C + FVector2f(0.f, 8.f), TerraTheme::SpeedUnit(bImperial).ToString(), TerraTheme::Caption, TerraTheme::Dim, false, 0.5f);
        const FString Gear = T.gear < 0 ? TEXT("R") : (T.gear == 0 ? TEXT("N") : FString::FromInt(T.gear));
        P.Text(C + FVector2f(0.f, 28.f), Gear, TerraTheme::Title, TerraTheme::Accent, true, 0.5f);
        P.Text(C + FVector2f(-175.f, 56.f), FString::Printf(TEXT("%d rpm"), FMath::RoundToInt(T.rpm)), TerraTheme::Caption, TerraTheme::Text);
        P.Text(C + FVector2f(175.f, 56.f), LOCTEXT("Fuel", "Combustível ").ToString() + Percent(T.fuel), TerraTheme::Caption, TerraTheme::Text, false, 1.f);
        P.Bar(C + FVector2f(45.f, 82.f), FVector2f(130.f, 7.f), T.fuel, T.fuel < 0.15f ? TerraTheme::Bad : TerraTheme::Good);
        P.Text(C + FVector2f(-175.f, 78.f), TerraTheme::VehicleName(Type).ToString(), TerraTheme::Caption, TerraTheme::Dim);
    }

    // Warnings, stacked above the cluster.
    TArray<FText> Warnings;
    if (!T.engineRunning) { Warnings.Add(LOCTEXT("EngineOff", "MOTOR PARADO")); }
    if (T.fuel < 0.15f) { Warnings.Add(LOCTEXT("LowFuel", "COMBUSTÍVEL BAIXO")); }
    if (FMath::Abs(T.slip) > 0.3f) { Warnings.Add(LOCTEXT("Slip", "PATINAGEM")); }
    if (!bBike && (FMath::Abs(T.roll) > 0.42f || FMath::Abs(T.pitch) > 0.55f)) { Warnings.Add(LOCTEXT("Tip", "RISCO DE CAPOTAMENTO")); }
    float WarnY = C.Y - 154.f;
    for (const FText& Warning : Warnings)
    {
        P.Box(FVector2f(C.X - 160.f, WarnY), FVector2f(320.f, 28.f), TerraTheme::Bad);
        P.Text(FVector2f(C.X, WarnY + 4.f), TEXT("!  ") + Warning.ToString() + TEXT("  !"), TerraTheme::Body, FLinearColor::White, true, 0.5f);
        WarnY -= 32.f;
    }

    // Tool panel, bottom right.
    float Y = Size.Y - 30.f;
    const float X = Right - 300.f;
    const auto Gauge = [&P, X, &Y](const FText& Name, const FString& Value, float Fraction, const FLinearColor& Color)
    {
        Y -= 46.f;
        P.Box(FVector2f(X, Y), FVector2f(300.f, 42.f), FLinearColor::White, TerraTheme::PanelBrush());
        P.Text(FVector2f(X + 10.f, Y + 5.f), Name.ToString(), TerraTheme::Caption, TerraTheme::Text);
        P.Text(FVector2f(X + 290.f, Y + 5.f), Value, TerraTheme::Caption, TerraTheme::Text, true, 1.f);
        P.Bar(FVector2f(X + 10.f, Y + 28.f), FVector2f(280.f, 7.f), Fraction, Color);
    };
    if (bHydraulic && !bCab)
    {
        const bool bStall = T.hydraulicPressure > 0.95f;
        Gauge(bStall ? LOCTEXT("Stall", "! Hidráulico no limite") : LOCTEXT("Hydraulic", "Pressão hidráulica"),
            Percent(T.hydraulicPressure), T.hydraulicPressure, bStall ? TerraTheme::Bad : TerraTheme::Accent);
    }
    if (bCarries && !bCab)
    {
        Gauge(LOCTEXT("Load", "Carga"), TerraTheme::Mass(T.loadMass, bImperial).ToString() + TEXT("  |  ") + Percent(T.loadFraction),
            T.loadFraction, T.loadFraction > 1.f ? TerraTheme::Bad : TerraTheme::Good);
    }
    if (bTool && !bCab)
    {
        Gauge(Type == ETerraVehicle::Dozer ? LOCTEXT("Blade", "Força na lâmina") : LOCTEXT("Tool", "Força na ferramenta"),
            FString::Printf(TEXT("%d kN"), FMath::RoundToInt(T.bladeForce / 1000.f)), T.bladeForce / 250000.f, TerraTheme::Accent);
    }

    // Automatic levelling of the blade: always in sight, with its key.
    if (Type == ETerraVehicle::Dozer)
    {
        const bool bOn = Vehicle->IsAutoGrade(), bIdle = Vehicle->GradingState().bWaiting || Vehicle->GradingState().Ease > 0.02f;
        const FLinearColor Lamp = !bOn ? TerraTheme::Edge : bIdle ? TerraTheme::Accent : TerraTheme::Good;
        const FVector2f At = bCab ? FVector2f(Left, 226.f) : FVector2f(X, Y - 66.f);
        P.Box(At, FVector2f(300.f, 62.f), FLinearColor::White, TerraTheme::PanelBrush());
        P.Box(At, FVector2f(8.f, 62.f), Lamp);
        P.Text(At + FVector2f(18.f, 6.f), FText::Format(LOCTEXT("AutoLevel", "Nivelamento [{0}]"), TerraKeys::Label(ETerraKey::Grade)).ToString(), TerraTheme::Caption, TerraTheme::Text);
        P.Text(At + FVector2f(290.f, 4.f), Vehicle->GradingWord().ToString(), TerraTheme::Body, bOn ? Lamp : TerraTheme::Dim, true, 1.f);
        P.Text(At + FVector2f(18.f, 36.f), Vehicle->GradingNote().ToString(), TerraTheme::Caption, bOn ? TerraTheme::Text : TerraTheme::Dim);
    }

    // Inclinometer and ground, bottom left; in a cab only the ground, at the top, clear of the hands and the display.
    const FVector2f I(Left + 75.f, Size.Y - 105.f);
    P.Box(bCab ? FVector2f(Left, 92.f) : FVector2f(Left, Size.Y - 196.f), bCab ? FVector2f(230.f, 128.f) : FVector2f(360.f, 172.f), FLinearColor::White, TerraTheme::PanelBrush());
    if (!bCab)
    {
    P.Arc(I, 55.f, 0.f, 360.f, TerraTheme::Edge, 3.f);
    const FVector2f Along(FMath::Cos(-T.roll), FMath::Sin(-T.roll));
    const FVector2f Offset(0.f, FMath::Clamp(T.pitch * 60.f, -40.f, 40.f));
    P.Line(I + Offset - Along * 36.f, I + Offset + Along * 36.f, TerraTheme::Accent, 3.f);
    P.Line(I + FVector2f(-12.f, 0.f), I + FVector2f(12.f, 0.f), TerraTheme::Text, 2.f);
    P.Line(I + FVector2f(0.f, -6.f), I, TerraTheme::Text, 2.f);
    P.Text(FVector2f(I.X, I.Y + 60.f), FString::Printf(TEXT("I %d°  |  L %d°"), FMath::RoundToInt(FMath::RadiansToDegrees(T.pitch)),
        FMath::RoundToInt(FMath::RadiansToDegrees(T.roll))), TerraTheme::Caption, TerraTheme::Text, false, 0.5f);
    }

    UTerraWorldSubsystem* Sim = World->GetSubsystem<UTerraWorldSubsystem>();
    if (!Sim || !Sim->IsRunning())
    {
        return;
    }
    const FVector Location = Vehicle->GetActorLocation();
    const terra::TerrainSample Ground = Sim->Terrain().Sample(float(Location.X * 0.01), float(Location.Y * 0.01));
    const float GX = bCab ? Left + 14.f : Left + 150.f;
    float GY = bCab ? 98.f : Size.Y - 186.f;
    P.Text(FVector2f(GX, GY), LOCTEXT("Ground", "SOLO").ToString(), TerraTheme::Caption, TerraTheme::Dim, true);
    P.Box(FVector2f(GX, GY + 24.f), FVector2f(14.f, 14.f), TerraTheme::SoilColor(Ground.soil));
    P.Text(FVector2f(GX + 22.f, GY + 20.f), TerraTheme::GroundName(Ground).ToString(), TerraTheme::Body, TerraTheme::Text, true);
    P.Text(FVector2f(GX, GY + 46.f), LOCTEXT("Moist", "Humidade ").ToString() + Percent(Ground.moisture), TerraTheme::Caption, TerraTheme::Text);
    P.Bar(FVector2f(GX, GY + 68.f), FVector2f(190.f, 6.f), Ground.moisture, TerraTheme::Water);
    P.Text(FVector2f(GX, GY + 80.f), LOCTEXT("Compaction", "Compactação ").ToString() + Percent(Ground.compaction), TerraTheme::Caption, TerraTheme::Text);
    P.Bar(FVector2f(GX, GY + 102.f), FVector2f(190.f, 6.f), Ground.compaction, TerraTheme::Good);
    if (Ground.waterDepth > 0.02f)
    {
        P.Text(FVector2f(GX, GY + 116.f), FText::Format(LOCTEXT("Puddle", "Água: {0} cm"), FMath::RoundToInt(Ground.waterDepth * 100.f)).ToString(),
            TerraTheme::Caption, TerraTheme::Text, true);
    }

    // Grade indicator: ground just ahead of the dozer against the staked design.
    UTerraGameSubsystem* Game = Owner->Game();
    if (Type != ETerraVehicle::Dozer || !Game || bCab)
    {
        return;
    }
    // Three metres ahead of the model origin, where the blade works.
    const FVector Ahead = Location + Vehicle->GetActorForwardVector() * 300.0;
    terra::Vec3 Probe = TerraUnits::ToCore(Ahead);
    Probe.z = Sim->Terrain().HeightAt(Probe.x, Probe.y);
    terra::Vec3 Point, Normal;
    if (!Game->SampleGrade(Probe, Point, Normal) || Normal.z < 0.1f)
    {
        return;
    }
    const float Design = Point.z - (Normal.x * (Probe.x - Point.x) + Normal.y * (Probe.y - Point.y)) / Normal.z;
    const float Error = Probe.z - Design; // metres
    const FVector2f G(Size.X * 0.5f + 230.f, Size.Y - 250.f);
    P.Box(G, FVector2f(130.f, 226.f), FLinearColor::White, TerraTheme::PanelBrush());
    P.Text(G + FVector2f(65.f, 8.f), LOCTEXT("Grade", "COTA").ToString(), TerraTheme::Caption, TerraTheme::Dim, true, 0.5f);
    const float Mid = G.Y + 115.f;
    P.Line(FVector2f(G.X + 20.f, Mid), FVector2f(G.X + 110.f, Mid), TerraTheme::Text, 2.f);
    const float Marker = Mid - FMath::Clamp(Error / 0.5f, -1.f, 1.f) * 70.f;
    const bool bOnGrade = FMath::Abs(Error) < 0.05f;
    P.Box(FVector2f(G.X + 45.f, Marker - 5.f), FVector2f(40.f, 10.f), bOnGrade ? TerraTheme::Good : TerraTheme::Accent);
    const FText Word = bOnGrade ? LOCTEXT("OnGrade", "NA COTA") : (Error > 0.f ? LOCTEXT("Cut", "CORTAR") : LOCTEXT("Fill", "ATERRAR"));
    P.Text(G + FVector2f(65.f, 190.f), Word.ToString(), TerraTheme::Body, TerraTheme::Text, true, 0.5f);
    P.Text(G + FVector2f(65.f, 28.f), FString::Printf(TEXT("%+d cm"), FMath::RoundToInt(Error * 100.f)), TerraTheme::Body, TerraTheme::Text, true, 0.5f);
}

#undef LOCTEXT_NAMESPACE
