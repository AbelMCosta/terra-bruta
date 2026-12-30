// The keys the player can change: one table for the controls, the hints on the screen and the page that edits them.
// Gamepad buttons, the mouse levers and Esc are fixed. Saved as "Id=Key" in UTerraUiSettings::Keys.
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

enum class ETerraKey : uint8
{
    Pause, Use, Tow, Refuel, Shop, Missions, Map, Character, QuickSave, QuickLoad, HideGuide, Remove,   // always
    Forward, Back, Left, Right, View,                                                                   // on foot and in a machine
    Run, Crouch, CrouchToggle, Jump,                                                                    // on foot
    Brake, Hand, ToolUp, ToolDown, ToolLeft, ToolRight, ToolQ, ToolE, ToolZ, ToolC, Tool, Lights, Grade, TrimUp, TrimDown, TrimMore, TrimLess, // in a machine
    Confirm, Cancel, RotateLeft, RotateRight, Raise, Lower, BankLeft, BankRight,                        // placing, and stakes on foot
    Count
};

namespace TerraKeys
{
enum EWhere : uint8 { Foot = 1, Machine = 2, Always = Foot | Machine }; // two actions may share a key if they never listen together

FKey Get(ETerraKey Key);                    // EKeys::Invalid: none
FText Name(ETerraKey Key);                  // what it does
FText KeyName(const FKey& Key);
FText Label(ETerraKey Key);                 // name of its current key, for hints
const TCHAR* Id(ETerraKey Key);             // in the settings file
const TCHAR* Pad(ETerraKey Key);            // the fixed gamepad button, "" if none
int32 Group(ETerraKey Key);                 // 0 always, 1 moving, 2 on foot, 3 machine, 4 placing

bool Bindable(const FKey& Key);
TArray<ETerraKey> Clashes(ETerraKey Key, const FKey& With); // other actions that listen to With at the same time as Key
// Gives Key its new key and saves. The action that had it takes the old one if that is free there, otherwise it is left without.
void Assign(ETerraKey Key, const FKey& New);
void Reset();
FSimpleMulticastDelegate& Changed();
}