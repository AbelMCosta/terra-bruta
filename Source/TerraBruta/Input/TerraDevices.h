// Steering wheels, pedals, joysticks and button boxes of any brand, read through DirectInput. Xbox pads are left to the engine.
// What the axes and buttons do is decided in Input/TerraWheel.h.
#pragma once

#include "CoreMinimal.h"

namespace TerraDevices
{
constexpr int32 Axes = 8;                  // X Y Z Rx Ry Rz, slider 1, slider 2
constexpr int32 Hats = 128, Buttons = 132; // the last four: hat up, right, down, left

struct FDevice
{
    FString Id;             // the same at every port and after a restart
    FString Name;
    uint16 Maker = 0;       // USB vendor
    bool bWheel = false, bStick = false, bForce = false;
    float Axis[Axes] = {};  // -1..1
    bool bLive[Axes] = {};  // has moved: until then many wheels report the middle for a pedal nobody touches
    bool bDown[Buttons] = {};
};

// Once a frame. Looks for new devices by itself; Window is the game's, for the force of the wheel.
void Update(void* Window, bool bForeground);
void Close();
const TArray<FDevice>& All();
// The feel of the wheels, each 0..1 but Push -1..1: pull to the middle, resistance, sideways push.
void Feel(float Spring, float Damper, float Push);
// Tests: these devices stand in for the real ones.
TArray<FDevice>& Pretend();
}