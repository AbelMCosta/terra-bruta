// Languages of the game. The texts in code are Portuguese; Data/lang/<code>.json holds the translations.
#pragma once

#include "CoreMinimal.h"

namespace TerraLanguage
{
struct FLanguage { const TCHAR* Code; const TCHAR* Name; };   // the name is written in the language itself

TArrayView<const FLanguage> All();
// Loads the translations and applies the language: -TerraLang=<code>, else the saved one, else the system's, else English.
// Safe to call again; only the first call does anything.
void Start();
bool IsChosen();          // false until the player has picked a language
int32 Current();          // index into All()
void Set(int32 Index, bool bSave);
}
