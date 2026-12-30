#include "Input/TerraWheel.h"

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/TerraGameSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformApplicationMisc.h"
#include "TerraTypes.h"
#include "UI/TerraHUD.h"
#include "UI/TerraUiSettings.h"
#include "Widgets/SWindow.h"

#define LOCTEXT_NAMESPACE "TerraWheel"

namespace TerraWheel
{
namespace
{
constexpr int32 AxisNum = int32(ETerraAxis::Count);
const TCHAR* const AxisIds[AxisNum] = { TEXT("Axis.Steer"), TEXT("Axis.Gas"), TEXT("Axis.Brake"), TEXT("Axis.A"), TEXT("Axis.B"), TEXT("Axis.C"), TEXT("Axis.D") };
struct FAll { FAxis Axis[AxisNum]; FButton Button[Buttons]; };
bool bBack = false;
uint64 Heard = 0, Driven = 0;

FString ButtonId(int32 B) { return FString::Printf(TEXT("Button.%s"), B == ReverseSwitch ? TEXT("ReverseSwitch") : B == ReverseHeld ? TEXT("ReverseHeld") : TerraKeys::Id(ETerraKey(B))); }

FAll& Now()
{
    static FAll All;
    static bool bRead = false;
    if (bRead) { return All; }
    bRead = true;
    // "Axis.Gas=c24f046d|1|1|-1", "Button.Use=c24f046d|3". Written by hand or by a friend: what makes no sense is left out.
    for (const FString& Line : UTerraUiSettings::Get().Devices)
    {
        FString Id, Rest;
        TArray<FString> Part;
        if (!Line.Split(TEXT("="), &Id, &Rest) || Rest.ParseIntoArray(Part, TEXT("|")) < 2 || !Part[1].IsNumeric()) { continue; }
        const int32 N = FCString::Atoi(*Part[1]);
        for (int32 I = 0; I < AxisNum; ++I)
        {
            if (Id != AxisIds[I] || Part.Num() != 4 || N < 0 || N >= TerraDevices::Axes) { continue; }
            const float R = FCString::Atof(*Part[2]), F = FCString::Atof(*Part[3]);
            if (FMath::Abs(R) <= 1.f && FMath::Abs(F) <= 1.f && FMath::Abs(F - R) > 0.2f) { All.Axis[I] = { Part[0], N, R, F }; }
        }
        for (int32 I = 0; I < Buttons; ++I) { if (Id == ButtonId(I) && N >= 0 && N < TerraDevices::Buttons) { All.Button[I] = { Part[0], N }; } }
    }
    return All;
}

void Save()
{
    UTerraUiSettings* Prefs = GetMutableDefault<UTerraUiSettings>();
    Prefs->Devices.Reset();
    for (int32 I = 0; I < AxisNum; ++I)
    {
        const FAxis& A = Now().Axis[I];
        if (A.IsSet()) { Prefs->Devices.Add(FString::Printf(TEXT("%s=%s|%d|%g|%g"), AxisIds[I], *A.Device, A.Axis, A.Rest, A.Full)); }
    }
    for (int32 I = 0; I < Buttons; ++I)
    {
        const FButton& B = Now().Button[I];
        if (B.IsSet()) { Prefs->Devices.Add(FString::Printf(TEXT("%s=%s|%d"), *ButtonId(I), *B.Device, B.Button)); }
    }
    Prefs->SaveConfig();
}

const TerraDevices::FDevice* Find(const FString& Id)
{
    return Id.IsEmpty() ? nullptr : TerraDevices::All().FindByPredicate([&Id](const TerraDevices::FDevice& D) { return D.Id == Id; });
}

bool Used(const FString& Id)
{
    for (const FAxis& A : Now().Axis) { if (A.Device == Id && A.IsSet()) { return true; } }
    for (const FButton& B : Now().Button) { if (B.Device == Id && B.IsSet()) { return true; } }
    return false;
}

// Something to start with. Only Logitech's pedals are known well enough to guess them; the page asks for the others.
bool Start(const TerraDevices::FDevice& D)
{
    bool bAny = false;
    const auto Give = [&](ETerraAxis A, int32 Axis, float Rest, float Full)
    {
        FAxis& To = Now().Axis[int32(A)];
        if (!To.IsSet()) { To = { D.Id, Axis, Rest, Full }; bAny = true; }
    };
    if (D.bWheel)
    {
        Give(ETerraAxis::Steer, 0, 0.f, 1.f);
        if (D.Maker == 0x046D) { Give(ETerraAxis::Gas, 1, 1.f, -1.f); Give(ETerraAxis::Brake, 5, 1.f, -1.f); }
    }
    else if (D.bStick)
    {
        const bool bSecond = Now().Axis[int32(ETerraAxis::LeverA)].IsSet();
        Give(bSecond ? ETerraAxis::LeverC : ETerraAxis::LeverB, 0, 0.f, 1.f);
        Give(bSecond ? ETerraAxis::LeverD : ETerraAxis::LeverA, 1, 0.f, 1.f); // pulled back: up
    }
    return bAny;
}

bool Down(int32 B)
{
    const FButton& At = Now().Button[B];
    const TerraDevices::FDevice* D = At.IsSet() ? Find(At.Device) : nullptr;
    return D && D->bDown[At.Button];
}
}

const FAxis& Get(ETerraAxis A) { return Now().Axis[int32(A)]; }
const FButton& GetButton(int32 B) { return Now().Button[B]; }
void Set(ETerraAxis A, const FAxis& To) { Now().Axis[int32(A)] = To; Save(); }

void SetButton(int32 B, const FButton& To)
{
    for (FButton& Other : Now().Button) { if (To.IsSet() && Other.Device == To.Device && Other.Button == To.Button) { Other = FButton(); } }
    Now().Button[B] = To;
    Save();
}

void Reset()
{
    Now() = FAll();
    bBack = false;
    for (const TerraDevices::FDevice& D : TerraDevices::All()) { Start(D); }
    Save();
}

FText Name(ETerraAxis A)
{
    switch (A)
    {
    case ETerraAxis::Steer: return LOCTEXT("Steer", "Direção");
    case ETerraAxis::Gas: return LOCTEXT("Gas", "Acelerador");
    case ETerraAxis::Brake: return LOCTEXT("Brake", "Travão");
    case ETerraAxis::LeverA: return LOCTEXT("LeverA", "Lâmina, braços, lança ou caixa");
    case ETerraAxis::LeverB: return LOCTEXT("LeverB", "Inclinar a lâmina, balde, braço da escavadora");
    case ETerraAxis::LeverC: return LOCTEXT("LeverC", "Rodar a cabina, corte da lâmina, reboque");
    default: return LOCTEXT("LeverD", "Escarificador, balde da escavadora");
    }
}

FText Ask(ETerraAxis A)
{
    switch (A)
    {
    case ETerraAxis::Steer: return LOCTEXT("AskSteer", "Roda o volante para a direita...");
    case ETerraAxis::Gas: return LOCTEXT("AskGas", "Carrega no acelerador até ao fundo...");
    case ETerraAxis::Brake: return LOCTEXT("AskBrake", "Carrega no travão até ao fundo...");
    case ETerraAxis::LeverA: return LOCTEXT("AskA", "Move a alavanca no sentido de subir...");
    case ETerraAxis::LeverB: return LOCTEXT("AskB", "Move a alavanca no sentido de despejar ou estender...");
    case ETerraAxis::LeverC: return LOCTEXT("AskC", "Move a alavanca no sentido de rodar à direita...");
    default: return LOCTEXT("AskD", "Move a alavanca no sentido de abrir ou descer...");
    }
}

FText ButtonName(int32 B)
{
    if (B == ReverseSwitch) { return LOCTEXT("ReverseSwitch", "Marcha-atrás: liga e desliga"); }
    if (B == ReverseHeld) { return LOCTEXT("ReverseHeld", "Marcha-atrás enquanto premido (caixa de velocidades)"); }
    return TerraKeys::Name(ETerraKey(B));
}

FText Where(const FString& Id, const FText& Part)
{
    const TerraDevices::FDevice* D = Find(Id);
    return D ? FText::Format(LOCTEXT("Where", "{0}: {1}"), FText::AsCultureInvariant(D->Name.Left(24)), Part) : FText::Format(LOCTEXT("Away", "desligado: {0}"), Part);
}
FText Where(const FAxis& A)
{
    static const TCHAR* const Names[TerraDevices::Axes] = { TEXT("X"), TEXT("Y"), TEXT("Z"), TEXT("Rx"), TEXT("Ry"), TEXT("Rz"), TEXT("S1"), TEXT("S2") };
    return A.IsSet() ? Where(A.Device, FText::Format(LOCTEXT("Axis", "eixo {0}"), FText::AsCultureInvariant(FString(Names[A.Axis])))) : LOCTEXT("None", "sem comando");
}
FText Where(const FButton& B)
{
    if (!B.IsSet()) { return LOCTEXT("None", "sem comando"); }
    const FText Hat[] = { LOCTEXT("HatUp", "cruz cima"), LOCTEXT("HatRight", "cruz dir."), LOCTEXT("HatDown", "cruz baixo"), LOCTEXT("HatLeft", "cruz esq.") };
    return Where(B.Device, B.Button >= TerraDevices::Hats ? Hat[B.Button - TerraDevices::Hats] : FText::Format(LOCTEXT("Button", "botão {0}"), B.Button + 1));
}

float Value(ETerraAxis Which)
{
    const FAxis& A = Get(Which);
    const TerraDevices::FDevice* D = A.IsSet() ? Find(A.Device) : nullptr;
    if (!D || !D->bLive[A.Axis]) { return 0.f; }
    const bool bPedal = Which == ETerraAxis::Gas || Which == ETerraAxis::Brake;
    const float Dead = bPedal ? 0.03f : Which == ETerraAxis::Steer ? 0.008f : 0.06f; // a wheel must answer at once, a worn stick must rest
    const float V = FMath::Clamp((D->Axis[A.Axis] - A.Rest) / (A.Full - A.Rest), bPedal ? 0.f : -1.f, 1.f);
    const float Out = FMath::Sign(V) * FMath::Max(0.f, FMath::Abs(V) - Dead) / (1.f - Dead);
    return Which == ETerraAxis::Steer ? FMath::Sign(Out) * FMath::Pow(FMath::Abs(Out), FMath::Clamp(UTerraUiSettings::Get().WheelCurve, 1.f, 3.f)) : Out;
}

bool Reversing() { return bBack || Down(ReverseHeld); }
void Listen() { Heard = GFrameCounter; }

void Drive(float Speed, float RollRate, bool bTracked)
{
    Driven = GFrameCounter;
    const float Power = FMath::Clamp(UTerraUiSettings::Get().WheelForce, 0.f, 1.f), V = FMath::Abs(Speed);
    // Rolling tyres pull straight, more the faster they go; standing ones only resist. Levers of a tracked machine just come back.
    const float Spring = bTracked ? 0.25f : 0.08f + 0.6f * FMath::Min(V / 9.f, 1.f);
    const float Damper = bTracked ? 0.15f : 0.2f + 0.45f * (1.f - FMath::Min(V / 2.5f, 1.f));
    static float Push = 0.f;
    Push = FMath::Lerp(Push, FMath::Clamp(RollRate * 0.45f, -0.35f, 0.35f), 0.35f); // ruts and stones
    TerraDevices::Feel(Spring * Power, Damper * Power, Push * Power);
}
}
using namespace TerraWheel;

bool UTerraWheelSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    const UWorld* W = Cast<UWorld>(Outer);
    return Super::ShouldCreateSubsystem(Outer) && W && W->IsGameWorld() && FSlateApplication::IsInitialized();
}

void UTerraWheelSubsystem::Deinitialize()
{
    TerraDevices::Feel(0.f, 0.f, 0.f);
    TerraDevices::Close();
    Super::Deinitialize();
}

void UTerraWheelSubsystem::Press(APlayerController& PC, int32 B, bool bDown)
{
    if (B == ReverseHeld) { return; } // asked for when needed
    if (B == ReverseSwitch)
    {
        if (!bDown) { return; }
        bBack = !bBack;
        if (UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>()) { Game->Notify(bBack ? LOCTEXT("ReverseOn", "Marcha-atrás engatada.") : LOCTEXT("ReverseOff", "Marcha à frente engatada.")); }
        return;
    }
    if (bDown)
    {
        const ATerraHUD* Hud = PC.GetHUD<ATerraHUD>();
        Sent[B] = TerraKeys::Get(ETerraKey(B));
        bToMenu[B] = Hud && Hud->IsMenuOpen();
        if (bToMenu[B] && ETerraKey(B) == ETerraKey::Pause) { Sent[B] = EKeys::Escape; }
    }
    if (!Sent[B].IsValid()) { return; }
    if (!bToMenu[B]) { PC.InputKey(FInputKeyEventArgs::CreateSimulated(Sent[B], bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f)); }
    else if (!Sent[B].IsMouseButton())
    {
        const uint32* Code = nullptr;
        const uint32* Char = nullptr;
        FInputKeyManager::Get().GetCodesFromKey(Sent[B], Code, Char);
        const FKeyEvent E(Sent[B], FModifierKeysState(), 0, false, Char ? *Char : 0, Code ? *Code : 0);
        if (bDown) { FSlateApplication::Get().ProcessKeyDownEvent(E); } else { FSlateApplication::Get().ProcessKeyUpEvent(E); }
    }
    if (!bDown) { Sent[B] = EKeys::Invalid; }
}

void UTerraWheelSubsystem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const UGameViewportClient* View = GetWorld()->GetGameViewport();
    const TSharedPtr<SWindow> Window = View ? View->GetWindow() : nullptr;
    const bool bFront = FPlatformApplicationMisc::IsThisApplicationForeground();
    TerraDevices::Update(Window.IsValid() && Window->GetNativeWindow().IsValid() ? Window->GetNativeWindow()->GetOSWindowHandle() : nullptr, bFront);
    if (GFrameCounter > Driven + 2) { TerraDevices::Feel(0.f, 0.1f * UTerraUiSettings::Get().WheelForce, 0.f); }

    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerInput) { return; }
    for (const TerraDevices::FDevice& D : TerraDevices::All())
    {
        if (Greeted.Contains(D.Id)) { continue; }
        Greeted.Add(D.Id);
        if (Used(D.Id) || !(D.bWheel || D.bStick)) { continue; }
        const bool bGuessed = Start(D);
        if (bGuessed) { Save(); }
        UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
        if (Game) { Game->Notify(FText::Format(LOCTEXT("Found", "Encontrado: {0}. Define os comandos na pausa, em \"Volante e joysticks\"."), FText::AsCultureInvariant(D.Name))); }
    }
    const bool bQuiet = GFrameCounter <= Heard + 2;
    for (int32 B = 0; B < Buttons; ++B)
    {
        const bool bNow = Down(B);
        if (bNow == bWas[B]) { continue; }
        bWas[B] = bNow;
        if (!bNow || !bQuiet) { Press(*PC, B, bNow); }
    }
}

#undef LOCTEXT_NAMESPACE