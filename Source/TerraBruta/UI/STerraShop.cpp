#include "STerraShop.h"

#include "TerraHUD.h"
#include "TerraTheme.h"

#include "Game/TerraGameSubsystem.h"
#include "Vehicles/TerraVehicleActor.h"

#include "GameFramework/PlayerController.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "TerraShop"

namespace
{
ATerraVehicleActor* CurrentMachine(ATerraHUD* Hud)
{
    const APlayerController* PC = Hud ? Hud->GetOwningPlayerController() : nullptr;
    return PC ? Cast<ATerraVehicleActor>(PC->GetPawn()) : nullptr;
}
}

FText STerraShop::Blocker(int32 Price, bool bIsVehicle) const
{
    const ATerraHUD* Owner = Hud.Get();
    const UTerraGameSubsystem* Game = Owner ? Owner->Game() : nullptr;
    if (!Game)
    {
        return LOCTEXT("Closed", "Loja indisponível");
    }
    if (bIsVehicle && Game->NumMachines() >= UTerraGameSubsystem::MaxMachines)
    {
        return LOCTEXT("Fleet", "Parque cheio: venda uma máquina primeiro");
    }
    const int32 Total = Price + (bIsVehicle ? Game->DeliveryFee() : 0);
    if (Game->Money() < Total)
    {
        return FText::Format(LOCTEXT("Missing", "Faltam {0}"), TerraTheme::Money(Total - Game->Money()));
    }
    return FText::GetEmpty();
}

void STerraShop::Purchase(FName Id, bool bIsVehicle)
{
    ATerraHUD* Owner = Hud.Get();
    UTerraGameSubsystem* Game = Owner ? Owner->Game() : nullptr;
    if (!Game)
    {
        return;
    }
    if (!Game->Buy(Id))
    {
        Game->Notify(LOCTEXT("BuyFail", "Compra não efetuada."), true);
    }
    else if (!bIsVehicle)
    {
        Owner->CloseAll(); // equipment is placed in the world
    }
}

void STerraShop::Construct(const FArguments& InArgs, ATerraHUD* InHud)
{
    Hud = InHud;
    const UTerraGameSubsystem* Game = InHud->Game();
    const TSharedRef<SWrapBox> Cards = SNew(SWrapBox).UseAllottedSize(true);

    if (Game)
    {
        for (const FTerraShopItem& Item : Game->Shop())
        {
            const FName Id = Item.Id;
            const int32 Price = Item.Price;
            const bool bVehicle = Item.bIsVehicle;
            const FText Fee = bVehicle ? FText::Format(LOCTEXT("Fee", "+ {0} de entrega no estaleiro"), TerraTheme::Money(Game->DeliveryFee()))
                                       : LOCTEXT("Place", "Montagem no local à sua escolha");
            const FText ItemName = Item.Name;
            TSharedPtr<STerraButton> Buy;
            Cards->AddSlot().Padding(TerraTheme::S2)
            [
                SNew(SBox).WidthOverride(360.f).HeightOverride(270.f)
                [
                    SNew(SBorder).BorderImage(TerraTheme::CardBrush()).Padding(TerraTheme::S3)
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight()
                        [
                            TerraUi::Label(Item.Name, TerraTheme::Head, TerraTheme::Text, true, true)
                        ]
                        + SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, TerraTheme::S2)
                        [
                            TerraUi::Label(Item.Description, TerraTheme::Caption, TerraTheme::Dim, false, true)
                        ]
                        + SVerticalBox::Slot().AutoHeight()
                        [
                            TerraUi::Label(TerraTheme::Money(Price), TerraTheme::Title, TerraTheme::Accent, true)
                        ]
                        + SVerticalBox::Slot().AutoHeight()
                        [
                            TerraUi::Label(Fee, TerraTheme::Caption, TerraTheme::Text)
                        ]
                        + SVerticalBox::Slot().AutoHeight()
                        [
                            SNew(STextBlock)
                            .Font(TerraTheme::Font(TerraTheme::Caption, true))
                            .ColorAndOpacity(TerraTheme::Bad)
                            .Text_Lambda([this, Price, bVehicle]()
                            {
                                const FText Why = Blocker(Price, bVehicle);
                                return Why.IsEmpty() ? Why : FText::Format(LOCTEXT("Why", "! {0}"), Why);
                            })
                        ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0.f, TerraTheme::S2, 0.f, 0.f)
                        [
                            // Stays focusable when blocked so gamepad users can read every card.
                            SAssignNew(Buy, STerraButton)
                            .Label_Lambda([this, Price, bVehicle]()
                            {
                                return Blocker(Price, bVehicle).IsEmpty() ? LOCTEXT("Buy", "Comprar") : LOCTEXT("No", "Indisponível");
                            })
                            .OnPressed_Lambda([this, Id, Price, bVehicle, ItemName]()
                            {
                                if (!Blocker(Price, bVehicle).IsEmpty()) { return; }
                                Confirm(FText::Format(LOCTEXT("Sure", "Comprar {0}?"), ItemName),
                                    FSimpleDelegate::CreateLambda([this, Id, bVehicle]() { Purchase(Id, bVehicle); }));
                            })
                        ]
                    ]
                ]
            ];
            if (!FirstFocus.IsValid())
            {
                FirstFocus = Buy->FocusTarget();
            }
        }
    }

    // Services for the machine the player is sitting in.
    const TSharedRef<SHorizontalBox> Services = SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
        [
            SNew(STextBlock)
            .Font(TerraTheme::Font(TerraTheme::Head, true))
            .ColorAndOpacity(TerraTheme::Text)
            .Text_Lambda([this]()
            {
                const UTerraGameSubsystem* Sub = Hud.IsValid() ? Hud->Game() : nullptr;
                return Sub ? FText::Format(LOCTEXT("Balance", "Saldo: {0}   |   Máquinas: {1}/{2}"), TerraTheme::Money(Sub->Money()),
                    Sub->NumMachines(), UTerraGameSubsystem::MaxMachines) : FText::GetEmpty();
            })
        ];
    if (ATerraVehicleActor* Machine = CurrentMachine(InHud))
    {
        const TWeakObjectPtr<ATerraVehicleActor> Weak(Machine);
        Services->AddSlot().AutoWidth()
        [
            SNew(STerraButton).Label(LOCTEXT("Refuel", "Reabastecer esta máquina"))
            .OnPressed_Lambda([this, Weak]()
            {
                UTerraGameSubsystem* Sub = Hud.IsValid() ? Hud->Game() : nullptr;
                if (Sub && Weak.IsValid()) { Sub->Refuel(Weak.Get()); }
            })
        ];
        Services->AddSlot().AutoWidth().Padding(TerraTheme::S2, 0.f, 0.f, 0.f)
        [
            SNew(STerraButton)
            .Label(FText::Format(LOCTEXT("Sell", "Vender esta máquina ({0})"), TerraTheme::Money(Game ? Game->ResaleValue(Machine) : 0)))
            .OnPressed_Lambda([this, Weak]()
            {
                Confirm(LOCTEXT("SureSell", "Vender a máquina em que está sentado?"), FSimpleDelegate::CreateLambda([this, Weak]()
                {
                    ATerraHUD* Owner = Hud.Get();
                    UTerraGameSubsystem* Sub = Owner ? Owner->Game() : nullptr;
                    if (Sub && Weak.IsValid() && Sub->SellVehicle(Weak.Get()))
                    {
                        Owner->CloseAll();
                    }
                }));
            })
        ];
    }

    const TSharedRef<SWidget> Body =
        SNew(SVerticalBox)
        + SVerticalBox::Slot().FillHeight(1.f)
        [
            SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::AnimatedScroll)
            + SScrollBox::Slot()[Cards]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, TerraTheme::S3, 0.f, 0.f)
        [
            Services
        ];

    BuildFrame(InHud, LOCTEXT("ShopTitle", "LOJA DE MÁQUINAS"), Body, FVector2D(1200.0, 900.0));
}

uint32 STerraMissions::StateSignature() const
{
    const UTerraGameSubsystem* Game = Hud.IsValid() ? Hud->Game() : nullptr;
    uint32 Value = 0;
    if (Game)
    {
        for (const FTerraMission& Mission : Game->Missions())
        {
            Value = Value * 31 + uint32(Mission.State) + 1;
        }
    }
    return Value;
}

void STerraMissions::Construct(const FArguments& InArgs, ATerraHUD* InHud)
{
    Hud = InHud;
    SAssignNew(List, SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::AnimatedScroll);
    Rebuild();
    BuildFrame(InHud, LOCTEXT("MissionsTitle", "TRABALHOS"), List.ToSharedRef(), FVector2D(900.0, 860.0));
}

void STerraMissions::Refresh()
{
    if (StateSignature() != Signature)
    {
        CloseConfirm();
        Rebuild();
        TerraUi::Focus(FirstFocus);
    }
}

void STerraMissions::Rebuild()
{
    Signature = StateSignature();
    FirstFocus.Reset();
    List->ClearChildren();

    const UTerraGameSubsystem* Game = Hud.IsValid() ? Hud->Game() : nullptr;
    if (!Game)
    {
        return;
    }
    const int32 Count = Game->Missions().Num();
    for (int32 Index = 0; Index < Count; ++Index)
    {
        const FTerraMission& Mission = Game->Missions()[Index];
        const FName Id = Mission.Id;
        const ETerraMissionState State = Mission.State;
        const FText Status = State == ETerraMissionState::Completed ? LOCTEXT("Done", "[x] Concluído")
            : (State == ETerraMissionState::Active ? LOCTEXT("Active", "[>] Em curso") : LOCTEXT("Open", "[ ] Disponível"));

        TSharedPtr<STerraButton> Button;
        List->AddSlot().Padding(0.f, TerraTheme::S1)
        [
            SNew(SBorder).BorderImage(TerraTheme::CardBrush()).Padding(TerraTheme::S3)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1.f)
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()
                    [
                        TerraUi::Label(Mission.Title, TerraTheme::Head, TerraTheme::Text, true, true)
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, TerraTheme::S1)
                    [
                        TerraUi::Label(Mission.Description, TerraTheme::Caption, TerraTheme::Dim, false, true)
                    ]
                    + SVerticalBox::Slot().AutoHeight()
                    [
                        TerraUi::Label(FText::Format(LOCTEXT("Line", "{0}   |   Prémio: {1}"), Status, TerraTheme::Money(Mission.Reward)),
                            TerraTheme::Body, State == ETerraMissionState::Completed ? TerraTheme::Good : TerraTheme::Accent, true)
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, TerraTheme::S1)
                    [
                        SNew(SProgressBar)
                        .Visibility(State == ETerraMissionState::Active ? EVisibility::Visible : EVisibility::Collapsed)
                        .FillColorAndOpacity(TerraTheme::Good)
                        .Percent_Lambda([this, Index]() -> TOptional<float>
                        {
                            const UTerraGameSubsystem* Sub = Hud.IsValid() ? Hud->Game() : nullptr;
                            return Sub && Sub->Missions().IsValidIndex(Index) ? Sub->Missions()[Index].Progress : 0.f;
                        })
                    ]
                ]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(TerraTheme::S3, 0.f, 0.f, 0.f)
                [
                    SNew(SBox).WidthOverride(170.f)
                    [
                        SAssignNew(Button, STerraButton)
                        .Label(State == ETerraMissionState::Available ? LOCTEXT("Start", "Iniciar") : Status)
                        .OnPressed_Lambda([this, Id, State]()
                        {
                            UTerraGameSubsystem* Sub = Hud.IsValid() ? Hud->Game() : nullptr;
                            if (Sub && State == ETerraMissionState::Available && !Sub->StartMission(Id))
                            {
                                Sub->Notify(LOCTEXT("StartFail", "Não é possível iniciar este trabalho agora."), true);
                            }
                            Refresh();
                        })
                    ]
                ]
            ]
        ];
        if (!FirstFocus.IsValid())
        {
            FirstFocus = Button->FocusTarget();
        }
    }
}

#undef LOCTEXT_NAMESPACE
