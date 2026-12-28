#include "Game/TerraLanguage.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/PolyglotTextData.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TerraTypes.h"
#include "UI/TerraUiSettings.h"

namespace
{
// \u escapes: the names must not depend on how this file is saved.
const TerraLanguage::FLanguage kLanguages[] = {
    {TEXT("en"), TEXT("English")}, {TEXT("fr"), TEXT("Fran\u00e7ais")},
    {TEXT("es"), TEXT("Espa\u00f1ol")}, {TEXT("pt"), TEXT("Portugu\u00eas")}};
constexpr int32 kEnglish = 0;
const TCHAR* const kNative = TEXT("pt");   // the language of the texts in code
constexpr int64 kMaxFileBytes = 1024 * 1024;
constexpr int32 kMaxTextLength = 400;

int32 GCurrent = INDEX_NONE;

using FTexts = TMap<TPair<FString, FString>, FString>;   // (namespace, key) -> text

// Mods bring files from strangers: wrong types and overlong texts are left out.
bool Read(const FString& File, FTexts& Out)
{
    FString Text;
    TSharedPtr<FJsonObject> Root;
    const TSharedPtr<FJsonObject>* Spaces = nullptr;
    if (IFileManager::Get().FileSize(*File) > kMaxFileBytes || !FFileHelper::LoadFileToString(Text, *File)
        || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()
        || !Root->TryGetObjectField(TEXT("texts"), Spaces))
    {
        UE_LOG(LogTerra, Warning, TEXT("Language file ignored, not readable: %s"), *File);
        return false;
    }
    for (const auto& Space : (*Spaces)->Values)
    {
        const TSharedPtr<FJsonObject>* Entries = nullptr;
        if (!Space.Value.IsValid() || !Space.Value->TryGetObject(Entries)) { continue; }
        for (const auto& Entry : (*Entries)->Values)
        {
            FString S;
            if (Entry.Value.IsValid() && Entry.Value->TryGetString(S) && !S.IsEmpty() && S.Len() <= kMaxTextLength)
            {
                Out.Add({FString(*Space.Key), FString(*Entry.Key)}, S);
            }
        }
    }
    return true;
}

int32 Find(const FString& Code)
{
    for (int32 I = 0; I < UE_ARRAY_COUNT(kLanguages); ++I) { if (Code == kLanguages[I].Code) { return I; } }
    return INDEX_NONE;
}

void Register()
{
    const FString Data = FPaths::ProjectDir() / TEXT("Data/lang"), Mods = FPaths::ProjectDir() / TEXT("Mods");
    TArray<FString> ModNames;
    IFileManager::Get().FindFiles(ModNames, *(Mods / TEXT("*")), false, true);
    ModNames.Sort();

    FTexts Native;
    Read(Data / FString(kNative) + TEXT(".json"), Native);
    TMap<TPair<FString, FString>, FPolyglotTextData> All;
    for (const auto& T : Native)
    {
        All.Add(T.Key, FPolyglotTextData(ELocalizedTextSourceCategory::Game, T.Key.Key, T.Key.Value, T.Value, kNative));
    }
    for (const TerraLanguage::FLanguage& L : kLanguages)
    {
        const FString File = FString(L.Code) + TEXT(".json");
        FTexts Texts;
        if (Find(L.Code) != Find(kNative)) { Read(Data / File, Texts); }
        for (const FString& Mod : ModNames)
        {
            const FString ModFile = Mods / Mod / TEXT("lang") / File;
            if (FPaths::FileExists(ModFile)) { Read(ModFile, Texts); }
        }
        for (const auto& T : Texts)
        {
            if (FPolyglotTextData* P = All.Find(T.Key)) { P->AddLocalizedString(L.Code, T.Value); }
        }
    }
    TArray<FPolyglotTextData> List;
    All.GenerateValueArray(List);
    FTextLocalizationManager::Get().RegisterPolyglotTextData(List);
    UE_LOG(LogTerra, Display, TEXT("TERRA_LANG %d texts registered"), List.Num());
}
}

TArrayView<const TerraLanguage::FLanguage> TerraLanguage::All() { return MakeArrayView(kLanguages); }

bool TerraLanguage::IsChosen() { return Find(UTerraUiSettings::Get().Language) != INDEX_NONE; }

int32 TerraLanguage::Current() { return FMath::Max(GCurrent, 0); }

void TerraLanguage::Set(int32 Index, bool bSave)
{
    if (Index < 0 || Index >= UE_ARRAY_COUNT(kLanguages)) { return; }
    if (Index != GCurrent)
    {
        GCurrent = Index;
        FInternationalization::Get().SetCurrentLanguageAndLocale(kLanguages[Index].Code);
        FTextLocalizationManager::Get().WaitForAsyncTasks();   // the next screen must already be translated
    }
    if (bSave)
    {
        UTerraUiSettings* Prefs = GetMutableDefault<UTerraUiSettings>();
        Prefs->Language = kLanguages[Index].Code;
        Prefs->SaveConfig();
    }
}

void TerraLanguage::Start()
{
    if (GCurrent != INDEX_NONE) { return; }
    Register();
    FString Code;
    int32 Index = FParse::Value(FCommandLine::Get(), TEXT("TerraLang="), Code) ? Find(Code) : INDEX_NONE;
    if (Index == INDEX_NONE) { Index = Find(UTerraUiSettings::Get().Language); }
    if (Index == INDEX_NONE) { Index = Find(FInternationalization::Get().GetDefaultLanguage()->GetTwoLetterISOLanguageName()); }
    Set(Index == INDEX_NONE ? kEnglish : Index, false);
}
