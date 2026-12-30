#include "UI/TerraKeys.h"

#include "TerraTypes.h"
#include "UI/TerraUiSettings.h"

#define LOCTEXT_NAMESPACE "TerraKeyNames"

namespace
{
using namespace TerraKeys;
constexpr int32 KeyCount = int32(ETerraKey::Count);
struct FSlot { const TCHAR* Id; FKey Default; uint8 Where; uint8 Group; const TCHAR* Pad; };

const FSlot& Slot(ETerraKey Key)
{
    static const FSlot Slots[KeyCount] = {
        { TEXT("Pause"), EKeys::P, Always, 0, TEXT("Start") },
        { TEXT("Use"), EKeys::F, Always, 0, TEXT("Y") },
        { TEXT("Tow"), EKeys::G, Always, 0, TEXT("") },
        { TEXT("Refuel"), EKeys::R, Always, 0, TEXT("") },
        { TEXT("Shop"), EKeys::B, Always, 0, TEXT("") },
        { TEXT("Missions"), EKeys::J, Always, 0, TEXT("") },
        { TEXT("Map"), EKeys::M, Always, 0, TEXT("Back") },
        { TEXT("Character"), EKeys::K, Always, 0, TEXT("") },
        { TEXT("QuickSave"), EKeys::F5, Always, 0, TEXT("") },
        { TEXT("QuickLoad"), EKeys::F9, Always, 0, TEXT("") },
        { TEXT("HideGuide"), EKeys::N, Always, 0, TEXT("") },
        { TEXT("Remove"), EKeys::Delete, Always, 0, TEXT("") },

        { TEXT("Forward"), EKeys::W, Always, 1, TEXT("LS / RT") },
        { TEXT("Back"), EKeys::S, Always, 1, TEXT("LS / LT") },
        { TEXT("Left"), EKeys::A, Always, 1, TEXT("LS") },
        { TEXT("Right"), EKeys::D, Always, 1, TEXT("LS") },
        { TEXT("View"), EKeys::V, Always, 1, TEXT("R3 / D-pad v") },

        { TEXT("Run"), EKeys::LeftShift, Foot, 2, TEXT("L3") },
        { TEXT("Crouch"), EKeys::LeftControl, Foot, 2, TEXT("") },
        { TEXT("CrouchToggle"), EKeys::C, Foot, 2, TEXT("B") },
        { TEXT("Jump"), EKeys::SpaceBar, Foot, 2, TEXT("A") },

        { TEXT("Brake"), EKeys::SpaceBar, Machine, 3, TEXT("B") },
        { TEXT("Hand"), EKeys::X, Machine, 3, TEXT("A") },
        { TEXT("ToolUp"), EKeys::Up, Machine, 3, TEXT("LB + RS") },
        { TEXT("ToolDown"), EKeys::Down, Machine, 3, TEXT("LB + RS") },
        { TEXT("ToolLeft"), EKeys::Left, Machine, 3, TEXT("LB + RS / LS") },
        { TEXT("ToolRight"), EKeys::Right, Machine, 3, TEXT("LB + RS / LS") },
        { TEXT("ToolQ"), EKeys::Q, Machine, 3, TEXT("RB + RS / LB + LS") },
        { TEXT("ToolE"), EKeys::E, Machine, 3, TEXT("RB + RS / LB + LS") },
        { TEXT("ToolZ"), EKeys::Z, Machine, 3, TEXT("RB + RS / LB + RS") },
        { TEXT("ToolC"), EKeys::C, Machine, 3, TEXT("RB + RS / LB + RS") },
        { TEXT("Tool"), EKeys::H, Machine, 3, TEXT("D-pad >") },
        { TEXT("Lights"), EKeys::L, Machine, 3, TEXT("D-pad ^") },
        { TEXT("Grade"), EKeys::T, Machine, 3, TEXT("D-pad <") },
        { TEXT("TrimUp"), EKeys::PageUp, Machine, 3, TEXT("") },
        { TEXT("TrimDown"), EKeys::PageDown, Machine, 3, TEXT("") },
        { TEXT("TrimMore"), EKeys::Home, Machine, 3, TEXT("") },
        { TEXT("TrimLess"), EKeys::End, Machine, 3, TEXT("") },

        { TEXT("Confirm"), EKeys::Enter, Foot, 4, TEXT("A") },
        { TEXT("Cancel"), EKeys::BackSpace, Foot, 4, TEXT("B") },
        { TEXT("RotateLeft"), EKeys::LeftBracket, Foot, 4, TEXT("D-pad <") },
        { TEXT("RotateRight"), EKeys::RightBracket, Foot, 4, TEXT("D-pad >") },
        { TEXT("Raise"), EKeys::PageUp, Foot, 4, TEXT("D-pad ^") },
        { TEXT("Lower"), EKeys::PageDown, Foot, 4, TEXT("D-pad v") },
        { TEXT("BankLeft"), EKeys::Comma, Foot, 4, TEXT("D-pad <") },
        { TEXT("BankRight"), EKeys::Period, Foot, 4, TEXT("D-pad >") },
    };
    return Slots[int32(Key)];
}

TArray<FKey>& Now()
{
    static TArray<FKey> Keys;
    if (Keys.Num() == 0)
    {
        for (int32 I = 0; I < KeyCount; ++I) { Keys.Add(Slot(ETerraKey(I)).Default); }
        for (const FString& Line : UTerraUiSettings::Get().Keys)
        {
            FString Id, KeyId;
            if (!Line.Split(TEXT("="), &Id, &KeyId)) { continue; }
            for (int32 I = 0; I < KeyCount; ++I)
            {
                if (Id != Slot(ETerraKey(I)).Id) { continue; }
                const FKey Read{ FName(*KeyId) };
                if (KeyId == TEXT("None")) { Keys[I] = EKeys::Invalid; }
                else if (Bindable(Read)) { Keys[I] = Read; }
                else { UE_LOG(LogTerra, Warning, TEXT("Settings: '%s' is not a usable key for %s; its default stays."), *KeyId, *Id); }
            }
        }
    }
    return Keys;
}

void Save()
{
    UTerraUiSettings* Prefs = GetMutableDefault<UTerraUiSettings>();
    Prefs->Keys.Reset();
    for (int32 I = 0; I < KeyCount; ++I)
    {
        const FKey& K = Now()[I];
        if (K != Slot(ETerraKey(I)).Default) { Prefs->Keys.Add(FString(Slot(ETerraKey(I)).Id) + TEXT("=") + (K.IsValid() ? K.ToString() : FString(TEXT("None")))); }
    }
    Prefs->SaveConfig();
    TerraKeys::Changed().Broadcast();
}
}

namespace TerraKeys
{
FKey Get(ETerraKey Key) { return Now()[int32(Key)]; }
const TCHAR* Id(ETerraKey Key) { return Slot(Key).Id; }
const TCHAR* Pad(ETerraKey Key) { return Slot(Key).Pad; }
int32 Group(ETerraKey Key) { return Slot(Key).Group; }
FText Label(ETerraKey Key) { return KeyName(Get(Key)); }
FSimpleMulticastDelegate& Changed() { static FSimpleMulticastDelegate D; return D; }

bool Bindable(const FKey& K)
{
    return K.IsValid() && K.IsBindableInBlueprints() && !K.IsGamepadKey() && !K.IsTouch() && !K.IsAxis1D() && !K.IsAxis2D() && !K.IsAxis3D() && K != EKeys::AnyKey
        && K != EKeys::Escape && K != EKeys::LeftMouseButton && K != EKeys::RightMouseButton && K != EKeys::Tilde && K != EKeys::LeftCommand && K != EKeys::RightCommand;
}

TArray<ETerraKey> Clashes(ETerraKey Key, const FKey& With)
{
    TArray<ETerraKey> Out;
    for (int32 I = 0; With.IsValid() && I < KeyCount; ++I)
    {
        if (I != int32(Key) && Now()[I] == With && (Slot(ETerraKey(I)).Where & Slot(Key).Where)) { Out.Add(ETerraKey(I)); }
    }
    return Out;
}

void Assign(ETerraKey Key, const FKey& New)
{
    if (!Bindable(New) || Get(Key) == New) { return; }
    const FKey Old = Get(Key);
    const TArray<ETerraKey> Lost = Clashes(Key, New);
    Now()[int32(Key)] = New;
    for (const ETerraKey Other : Lost) { Now()[int32(Other)] = EKeys::Invalid; }
    for (const ETerraKey Other : Lost) { if (Clashes(Other, Old).Num() == 0) { Now()[int32(Other)] = Old; } }
    Save();
}

void Reset()
{
    for (int32 I = 0; I < KeyCount; ++I) { Now()[I] = Slot(ETerraKey(I)).Default; }
    Save();
}

FText Name(ETerraKey Key)
{
    switch (Key)
    {
    case ETerraKey::Pause: return LOCTEXT("Pause", "Pausa (também Esc)");
    case ETerraKey::Use: return LOCTEXT("Use", "Entrar na máquina / sair");
    case ETerraKey::Tow: return LOCTEXT("Tow", "Prender / soltar a corrente de reboque");
    case ETerraKey::Refuel: return LOCTEXT("Refuel", "Abastecer a máquina");
    case ETerraKey::Shop: return LOCTEXT("Shop", "Loja");
    case ETerraKey::Missions: return LOCTEXT("Missions", "Missões");
    case ETerraKey::Map: return LOCTEXT("Map", "Mapa");
    case ETerraKey::Character: return LOCTEXT("Character", "Personagem");
    case ETerraKey::QuickSave: return LOCTEXT("QuickSave", "Gravação rápida");
    case ETerraKey::QuickLoad: return LOCTEXT("QuickLoad", "Carregar a gravação rápida");
    case ETerraKey::HideGuide: return LOCTEXT("HideGuide", "Esconder os primeiros passos");
    case ETerraKey::Remove: return LOCTEXT("Remove", "Remover o objeto apontado");
    case ETerraKey::Forward: return LOCTEXT("Forward", "Andar / avançar");
    case ETerraKey::Back: return LOCTEXT("Back", "Recuar / travar");
    case ETerraKey::Left: return LOCTEXT("Left", "Esquerda");
    case ETerraKey::Right: return LOCTEXT("Right", "Direita");
    case ETerraKey::View: return LOCTEXT("View", "Mudar a câmara");
    case ETerraKey::Run: return LOCTEXT("Run", "Correr; com estacas: mover todas");
    case ETerraKey::Crouch: return LOCTEXT("Crouch", "Agachar enquanto premida");
    case ETerraKey::CrouchToggle: return LOCTEXT("CrouchToggle", "Agachar / levantar");
    case ETerraKey::Jump: return LOCTEXT("Jump", "Saltar");
    case ETerraKey::Brake: return LOCTEXT("Brake", "Travão");
    case ETerraKey::Hand: return LOCTEXT("Hand", "Travão de mão");
    case ETerraKey::ToolUp: return LOCTEXT("ToolUp", "Lâmina, braços, lança ou caixa: subir");
    case ETerraKey::ToolDown: return LOCTEXT("ToolDown", "Lâmina, braços, lança ou caixa: descer");
    case ETerraKey::ToolLeft: return LOCTEXT("ToolLeft", "Inclinar a lâmina, recolher balde ou braço");
    case ETerraKey::ToolRight: return LOCTEXT("ToolRight", "Inclinar a lâmina, despejar, estender braço");
    case ETerraKey::ToolQ: return LOCTEXT("ToolQ", "Rodar a cabina, corte da lâmina, reboque: -");
    case ETerraKey::ToolE: return LOCTEXT("ToolE", "Rodar a cabina, corte da lâmina, reboque: +");
    case ETerraKey::ToolZ: return LOCTEXT("ToolZ", "Escarificador: subir; escavadora: fechar balde");
    case ETerraKey::ToolC: return LOCTEXT("ToolC", "Escarificador: descer; escavadora: abrir balde");
    case ETerraKey::Tool: return LOCTEXT("Tool", "Engate, vibração ou martelo");
    case ETerraKey::Lights: return LOCTEXT("Lights", "Luzes");
    case ETerraKey::Grade: return LOCTEXT("Grade", "Nivelamento automático");
    case ETerraKey::TrimUp: return LOCTEXT("TrimUp", "Nivelamento: mais alto");
    case ETerraKey::TrimDown: return LOCTEXT("TrimDown", "Nivelamento: mais baixo");
    case ETerraKey::TrimMore: return LOCTEXT("TrimMore", "Nivelamento: mais rampa");
    case ETerraKey::TrimLess: return LOCTEXT("TrimLess", "Nivelamento: menos rampa");
    case ETerraKey::Confirm: return LOCTEXT("Confirm", "Colocar (também botão esquerdo do rato)");
    case ETerraKey::Cancel: return LOCTEXT("Cancel", "Desistir (também botão direito do rato)");
    case ETerraKey::RotateLeft: return LOCTEXT("RotateLeft", "Rodar à esquerda");
    case ETerraKey::RotateRight: return LOCTEXT("RotateRight", "Rodar à direita");
    case ETerraKey::Raise: return LOCTEXT("Raise", "Subir o objeto ou a estaca");
    case ETerraKey::Lower: return LOCTEXT("Lower", "Descer o objeto ou a estaca");
    case ETerraKey::BankLeft: return LOCTEXT("BankLeft", "Inclinar a estaca à esquerda");
    case ETerraKey::BankRight: return LOCTEXT("BankRight", "Inclinar a estaca à direita");
    default: return FText::GetEmpty();
    }
}

FText KeyName(const FKey& K)
{
    if (!K.IsValid()) { return LOCTEXT("NoKey", "sem tecla"); }
    if (K == EKeys::SpaceBar) { return LOCTEXT("Space", "Espaço"); }
    if (K == EKeys::Up) { return LOCTEXT("ArrowUp", "Seta cima"); }
    if (K == EKeys::Down) { return LOCTEXT("ArrowDown", "Seta baixo"); }
    if (K == EKeys::Left) { return LOCTEXT("ArrowLeft", "Seta esq."); }
    if (K == EKeys::Right) { return LOCTEXT("ArrowRight", "Seta dir."); }
    if (K == EKeys::LeftShift) { return LOCTEXT("ShiftLeft", "Shift esq."); }
    if (K == EKeys::RightShift) { return LOCTEXT("ShiftRight", "Shift dir."); }
    if (K == EKeys::LeftControl) { return LOCTEXT("CtrlLeft", "Ctrl esq."); }
    if (K == EKeys::RightControl) { return LOCTEXT("CtrlRight", "Ctrl dir."); }
    if (K == EKeys::MiddleMouseButton) { return LOCTEXT("MouseMiddle", "Rato: meio"); }
    if (K == EKeys::ThumbMouseButton) { return LOCTEXT("Mouse4", "Rato 4"); }
    if (K == EKeys::ThumbMouseButton2) { return LOCTEXT("Mouse5", "Rato 5"); }
    // The same in the four languages.
    static const TMap<FKey, const TCHAR*> Short = { { EKeys::PageUp, TEXT("PgUp") }, { EKeys::PageDown, TEXT("PgDn") }, { EKeys::Delete, TEXT("Del") }, { EKeys::Insert, TEXT("Ins") },
        { EKeys::Home, TEXT("Home") }, { EKeys::End, TEXT("End") }, { EKeys::Enter, TEXT("Enter") }, { EKeys::BackSpace, TEXT("Backspace") }, { EKeys::Tab, TEXT("Tab") }, { EKeys::CapsLock, TEXT("Caps Lock") },
        { EKeys::LeftAlt, TEXT("Alt") }, { EKeys::RightAlt, TEXT("Alt Gr") }, { EKeys::LeftBracket, TEXT("[") }, { EKeys::RightBracket, TEXT("]") }, { EKeys::Comma, TEXT(",") }, { EKeys::Period, TEXT(".") } };
    if (const TCHAR* const* Found = Short.Find(K)) { return FText::AsCultureInvariant(FString(*Found)); }
    return K.GetDisplayName(false);
}
}

#undef LOCTEXT_NAMESPACE