#include "Input/TerraDevices.h"

#include "TerraTypes.h"

namespace TerraDevices
{
namespace
{
TArray<FDevice> Found, Fake;
bool bPretend = false;
}
TArray<FDevice>& Pretend() { bPretend = true; return Fake; }
const TArray<FDevice>& All() { return bPretend ? Fake : Found; }
}

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include "Windows/HideWindowsPlatformTypes.h"

namespace TerraDevices
{
namespace
{
constexpr LONG kRange = 10000;
enum EEffect { Spring, Damper, Push, Effects };

struct FOpen
{
    IDirectInputDevice8W* Device = nullptr;
    IDirectInputEffect* Effect[Effects] = {};
    float Sent[Effects] = { -9.f, -9.f, -9.f };
    float First[Axes] = {};
    bool bKnown = false, bHeld = false;
    double Retry = 0.0;
};

IDirectInput8W* Input = nullptr;
TArray<FOpen> Opened; // beside Found
void* Owner = nullptr;
uint32 Plugged = MAX_uint32;
double NextLook = 0.0;
float Want[Effects] = {};

void Release(FOpen& O)
{
    for (IDirectInputEffect*& E : O.Effect) { if (E) { E->Release(); E = nullptr; } }
    if (O.Device) { O.Device->Unacquire(); O.Device->Release(); O.Device = nullptr; }
}

// Xbox pads show up here as well. Their names among the raw devices contain "IG_" (Microsoft's own way to tell).
TSet<uint32> XboxPads()
{
    TSet<uint32> Out;
    UINT Num = 0;
    if (GetRawInputDeviceList(nullptr, &Num, sizeof(RAWINPUTDEVICELIST)) != 0 || Num == 0) { return Out; }
    TArray<RAWINPUTDEVICELIST> List;
    List.SetNumZeroed(Num);
    const UINT Got = GetRawInputDeviceList(List.GetData(), &Num, sizeof(RAWINPUTDEVICELIST));
    if (Got == UINT(-1)) { return Out; }
    for (UINT I = 0; I < Got; ++I)
    {
        if (List[I].dwType != RIM_TYPEHID) { continue; }
        WCHAR Name[512] = {};
        UINT Size = 511;
        RID_DEVICE_INFO Info = {};
        UINT InfoSize = Info.cbSize = sizeof(Info);
        if (GetRawInputDeviceInfoW(List[I].hDevice, RIDI_DEVICENAME, Name, &Size) == UINT(-1) || !wcsstr(Name, L"IG_")) { continue; }
        if (GetRawInputDeviceInfoW(List[I].hDevice, RIDI_DEVICEINFO, &Info, &InfoSize) == UINT(-1)) { continue; }
        Out.Add(MAKELONG(Info.hid.dwVendorId, Info.hid.dwProductId));
    }
    return Out;
}

BOOL CALLBACK Collect(const DIDEVICEINSTANCEW* D, void* To)
{
    static_cast<TArray<DIDEVICEINSTANCEW>*>(To)->Add(*D);
    return DIENUM_CONTINUE;
}

void MakeEffects(FOpen& O)
{
    const GUID* const Kind[Effects] = { &GUID_Spring, &GUID_Damper, &GUID_ConstantForce };
    for (int32 I = 0; I < Effects; ++I)
    {
        DWORD Axis = DIJOFS_X;
        LONG Along = 0;
        DICONDITION Condition = {};
        DICONSTANTFORCE Constant = {};
        DIEFFECT E = {};
        E.dwSize = sizeof(E);
        E.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS;
        E.dwDuration = INFINITE;
        E.dwGain = DI_FFNOMINALMAX;
        E.dwTriggerButton = DIEB_NOTRIGGER;
        E.cAxes = 1;
        E.rgdwAxes = &Axis;
        E.rglDirection = &Along;
        E.cbTypeSpecificParams = I == Push ? sizeof(Constant) : sizeof(Condition);
        E.lpvTypeSpecificParams = I == Push ? static_cast<void*>(&Constant) : &Condition;
        if (FAILED(O.Device->CreateEffect(*Kind[I], &E, &O.Effect[I], nullptr))) { O.Effect[I] = nullptr; } // not every wheel has all three
        O.Sent[I] = -9.f;
    }
}

void Look(HWND Window)
{
    for (FOpen& O : Opened) { Release(O); }
    Opened.Reset();
    Found.Reset();
    if (!Input && FAILED(DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W, reinterpret_cast<void**>(&Input), nullptr)))
    {
        Input = nullptr;
        UE_LOG(LogTerra, Warning, TEXT("DirectInput is not available: no steering wheels or joysticks."));
        return;
    }
    TArray<DIDEVICEINSTANCEW> List;
    Input->EnumDevices(DI8DEVCLASS_GAMECTRL, &Collect, &List, DIEDFL_ATTACHEDONLY);
    const TSet<uint32> Pads = XboxPads();
    // Two joysticks of one model differ in nothing but their instance: always in the same order.
    List.Sort([](const DIDEVICEINSTANCEW& A, const DIDEVICEINSTANCEW& B) { return FMemory::Memcmp(&A.guidInstance, &B.guidInstance, sizeof(GUID)) < 0; });
    for (const DIDEVICEINSTANCEW& D : List)
    {
        if (Pads.Contains(D.guidProduct.Data1)) { continue; }
        FOpen O;
        if (FAILED(Input->CreateDevice(D.guidInstance, &O.Device, nullptr))) { continue; }
        DIDEVCAPS Caps = {};
        Caps.dwSize = sizeof(Caps);
        const uint32 Kind = GET_DIDEVICE_TYPE(D.dwDevType);
        FDevice N;
        N.bForce = SUCCEEDED(O.Device->GetCapabilities(&Caps)) && (Caps.dwFlags & DIDC_FORCEFEEDBACK) != 0 && Kind == DI8DEVTYPE_DRIVING;
        const uint32 Sort = GET_DIDEVICE_SUBTYPE(D.dwDevType); // pedals of their own say they are for driving, too
        N.bWheel = Kind == DI8DEVTYPE_DRIVING && Sort != DI8DEVTYPEDRIVING_COMBINEDPEDALS && Sort != DI8DEVTYPEDRIVING_DUALPEDALS && Sort != DI8DEVTYPEDRIVING_THREEPEDALS;
        N.bStick = Kind == DI8DEVTYPE_JOYSTICK || Kind == DI8DEVTYPE_FLIGHT || Kind == DI8DEVTYPE_1STPERSON;
        N.Maker = LOWORD(D.guidProduct.Data1);
        N.Name = FString(D.tszProductName).TrimStartAndEnd().Replace(TEXT("|"), TEXT(" "));
        N.Id = FString::Printf(TEXT("%08x"), uint32(D.guidProduct.Data1));
        int32 Same = 1;
        for (const FDevice& F : Found) { Same += F.Id == N.Id || F.Id.StartsWith(N.Id + TEXT("#")); }
        if (Same > 1) { N.Id += FString::Printf(TEXT("#%d"), Same); }
        bool bOk = SUCCEEDED(O.Device->SetDataFormat(&c_dfDIJoystick2));
        // Force needs the wheel for itself, and only while the game is in front.
        bOk = bOk && SUCCEEDED(O.Device->SetCooperativeLevel(Window, N.bForce ? DISCL_EXCLUSIVE | DISCL_FOREGROUND : DISCL_NONEXCLUSIVE | DISCL_BACKGROUND));
        if (!bOk) { UE_LOG(LogTerra, Warning, TEXT("Controller not usable: %s"), *N.Name); Release(O); continue; }
        DIPROPRANGE Range = {};
        Range.diph.dwSize = sizeof(Range);
        Range.diph.dwHeaderSize = sizeof(DIPROPHEADER);
        Range.diph.dwHow = DIPH_DEVICE;
        Range.lMin = -kRange;
        Range.lMax = kRange;
        O.Device->SetProperty(DIPROP_RANGE, &Range.diph);
        DIPROPDWORD Off = {};
        Off.diph.dwSize = sizeof(Off);
        Off.diph.dwHeaderSize = sizeof(DIPROPHEADER);
        Off.diph.dwHow = DIPH_DEVICE;
        O.Device->SetProperty(DIPROP_DEADZONE, &Off.diph); // ours is in TerraWheel
        if (N.bForce) { Off.dwData = DIPROPAUTOCENTER_OFF; O.Device->SetProperty(DIPROP_AUTOCENTER, &Off.diph); }
        UE_LOG(LogTerra, Display, TEXT("Controller found: %s (%s)%s"), *N.Name, *N.Id, N.bForce ? TEXT(", with force") : TEXT(""));
        Found.Add(N);
        Opened.Add(O);
    }
    UE_LOG(LogTerra, Display, TEXT("Wheels and joysticks: %d of %d game controllers"), Found.Num(), List.Num());
}

void Send(FOpen& O)
{
    for (int32 I = 0; I < Effects; ++I)
    {
        if (!O.Effect[I] || FMath::Abs(Want[I] - O.Sent[I]) < 0.015f) { continue; } // spares the wheel's own small processor
        const LONG Power = LONG(Want[I] * DI_FFNOMINALMAX);
        DICONDITION Condition = {};
        Condition.lPositiveCoefficient = Condition.lNegativeCoefficient = Power;
        Condition.dwPositiveSaturation = Condition.dwNegativeSaturation = DI_FFNOMINALMAX;
        DICONSTANTFORCE Constant = { Power };
        DIEFFECT E = {};
        E.dwSize = sizeof(E);
        E.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS;
        E.cbTypeSpecificParams = I == Push ? sizeof(Constant) : sizeof(Condition);
        E.lpvTypeSpecificParams = I == Push ? static_cast<void*>(&Constant) : &Condition;
        if (SUCCEEDED(O.Effect[I]->SetParameters(&E, DIEP_TYPESPECIFICPARAMS | DIEP_START))) { O.Sent[I] = Want[I]; }
    }
}

void Read(FDevice& D, FOpen& O, bool bForeground)
{
    const auto Rest = [&D] { FMemory::Memzero(D.bDown); }; // the axes stay where they were; nobody drives in the background
    const double Now = FPlatformTime::Seconds();
    if (!bForeground) { Rest(); O.bHeld = O.bHeld && !D.bForce; return; }
    if (!O.bHeld)
    {
        if (Now < O.Retry) { return; }
        O.Retry = Now + 0.5;
        if (FAILED(O.Device->Acquire())) { Rest(); return; }
        O.bHeld = true;
        if (D.bForce && !O.Effect[Spring] && !O.Effect[Damper] && !O.Effect[Push]) { MakeEffects(O); }
        for (float& S : O.Sent) { S = -9.f; }
    }
    O.Device->Poll();
    DIJOYSTATE2 S = {};
    if (FAILED(O.Device->GetDeviceState(sizeof(S), &S))) { O.bHeld = false; Rest(); return; }
    const LONG Raw[Axes] = { S.lX, S.lY, S.lZ, S.lRx, S.lRy, S.lRz, S.rglSlider[0], S.rglSlider[1] };
    for (int32 I = 0; I < Axes; ++I)
    {
        D.Axis[I] = FMath::Clamp(float(Raw[I]) / float(kRange), -1.f, 1.f);
        if (!O.bKnown) { O.First[I] = D.Axis[I]; }
        D.bLive[I] |= D.Axis[I] != O.First[I];
    }
    O.bKnown = true;
    for (int32 I = 0; I < Hats; ++I) { D.bDown[I] = (S.rgbButtons[I] & 0x80) != 0; }
    const DWORD Hat = S.rgdwPOV[0]; // hundredths of a degree from the top, clockwise
    const bool bHat = LOWORD(Hat) != 0xFFFF;
    D.bDown[Hats] = bHat && (Hat >= 31500 || Hat <= 4500);
    D.bDown[Hats + 1] = bHat && Hat >= 4500 && Hat <= 13500;
    D.bDown[Hats + 2] = bHat && Hat >= 13500 && Hat <= 22500;
    D.bDown[Hats + 3] = bHat && Hat >= 22500 && Hat <= 31500;
    if (D.bForce) { Send(O); }
}
}

void Update(void* Window, bool bForeground)
{
    if (bPretend || !Window) { return; }
    const double Now = FPlatformTime::Seconds();
    if (Now >= NextLook)
    {
        // Counting is quick; opening the devices is not, so only when something was plugged in or out.
        NextLook = Now + 2.0;
        UINT Num = 0;
        GetRawInputDeviceList(nullptr, &Num, sizeof(RAWINPUTDEVICELIST));
        if (Num != Plugged || Window != Owner)
        {
            Plugged = Num;
            Owner = Window;
            Look(static_cast<HWND>(Window));
        }
    }
    for (int32 I = 0; I < Found.Num(); ++I) { Read(Found[I], Opened[I], bForeground); }
}

void Close()
{
    for (FOpen& O : Opened) { Release(O); }
    Opened.Reset();
    Found.Reset();
    if (Input) { Input->Release(); Input = nullptr; }
    Owner = nullptr;
    Plugged = MAX_uint32;
    NextLook = 0.0;
}

void Feel(float InSpring, float InDamper, float InPush)
{
    Want[Spring] = FMath::Clamp(InSpring, 0.f, 1.f);
    Want[Damper] = FMath::Clamp(InDamper, 0.f, 1.f);
    Want[Push] = FMath::Clamp(InPush, -1.f, 1.f);
}
}
#else
namespace TerraDevices
{
void Update(void*, bool) {}
void Close() {}
void Feel(float, float, float) {}
}
#endif