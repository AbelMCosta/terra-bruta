#include "STerraCharEditor.h"

#include "TerraHUD.h"
#include "TerraTheme.h"

#include "Character/TerraCharacterPreview.h"
#include "Game/TerraGameSubsystem.h"

#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"

#define LOCTEXT_NAMESPACE "TerraCharEditor"

// Shows the render target of the preview actor; drag turns, wheel zooms.
class STerraPreviewView : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(STerraPreviewView) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs, ATerraCharacterPreview* InPreview)
    {
        Preview = InPreview;
        ForceVolatile(true);
        if (InPreview && InPreview->Target())
        {
            Target.Reset(InPreview->Target());
            Brush.SetResourceObject(Target.Get());
            Brush.ImageSize = FVector2D(Target->SizeX, Target->SizeY);
        }
    }

    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(560.0, 780.0); }

    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Culling, FSlateWindowElementList& Out,
        int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override
    {
        FTerraPainter P(Geo, Out, LayerId);
        const FVector2f Size = Geo.GetLocalSize();
        P.Box(FVector2f::ZeroVector, Size, TerraTheme::Ink);
        if (Target.IsValid() && Brush.ImageSize.X > 0 && Brush.ImageSize.Y > 0)
        {
            const FVector2f Image(Brush.ImageSize.X, Brush.ImageSize.Y);
            const FVector2f Drawn = Image * FMath::Min(Size.X / Image.X, Size.Y / Image.Y);
            // Capture targets carry no usable alpha.
            FSlateDrawElement::MakeBox(Out, ++P.Layer, Geo.ToPaintGeometry(Drawn, FSlateLayoutTransform((Size - Drawn) * 0.5f)),
                &Brush, ESlateDrawEffect::IgnoreTextureAlpha, FLinearColor::White);
        }
        P.Text(FVector2f(Size.X * 0.5f, Size.Y - 28.f), LOCTEXT("Help", "Arrastar / Q E / LB RB: rodar   |   Roda / + - / LT RT: zoom").ToString(),
            TerraTheme::Caption, TerraTheme::Text, false, 0.5f);
        return P.Layer;
    }

    virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override
    {
        return FReply::Handled().CaptureMouse(SharedThis(this));
    }
    virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override
    {
        return FReply::Handled().ReleaseMouseCapture();
    }
    virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent& Event) override
    {
        if (!HasMouseCapture())
        {
            return FReply::Unhandled();
        }
        if (Preview.IsValid())
        {
            Preview->Orbit(float(Event.GetCursorDelta().X) * 0.5f);
        }
        return FReply::Handled();
    }
    virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent& Event) override
    {
        if (Preview.IsValid())
        {
            Preview->Zoom(Event.GetWheelDelta());
        }
        return FReply::Handled();
    }

private:
    TWeakObjectPtr<ATerraCharacterPreview> Preview;
    TStrongObjectPtr<UTextureRenderTarget2D> Target;
    FSlateBrush Brush;
};

STerraCharEditor::~STerraCharEditor()
{
    ATerraCharacterPreview* Actor = Preview.Get();
    if (Actor && Actor->GetWorld() && !Actor->GetWorld()->bIsTearingDown)
    {
        Actor->Destroy();
    }
}

// A member of the look as one number, so that fields of every type can be told apart.
template <typename T>
static SIZE_T FieldId(T FTerraCharacterLook::*Field)
{
    static const FTerraCharacterLook Any;
    return SIZE_T(reinterpret_cast<const uint8*>(&(Any.*Field)) - reinterpret_cast<const uint8*>(&Any));
}

// 1 head, 0 whole body, -1 leave the camera where it is (the skin tone is judged on both).
static int32 About(SIZE_T Field)
{
    using L = FTerraCharacterLook;
    const SIZE_T Head[] = { FieldId(&L::Face), FieldId(&L::Hair), FieldId(&L::Beard), FieldId(&L::Helmet), FieldId(&L::Glasses),
        FieldId(&L::HairColor), FieldId(&L::EyeColor), FieldId(&L::HelmetColor) };
    for (const SIZE_T Member : Head)
    {
        if (Member == Field) { return 1; }
    }
    return Field == FieldId(&L::Skin) ? -1 : 0;
}
void STerraCharEditor::Look(SIZE_T Field)
{
    const int32 What = About(Field);
    if (What >= 0 && Preview.IsValid()) { Preview->ShowHead(What == 1); }
}

void STerraCharEditor::Watch(const TSharedRef<SWidget>& Row, SIZE_T Field)
{
    Rows.Emplace(Row, About(Field));
}

void STerraCharEditor::Tick(const FGeometry& Geo, const double CurrentTime, const float DeltaTime)
{
    STerraScreen::Tick(Geo, CurrentTime, DeltaTime);
    for (const TPair<TWeakPtr<SWidget>, int32>& Row : Rows)
    {
        const TSharedPtr<SWidget> Widget = Row.Key.Pin();
        if (!Widget || !(Widget->HasKeyboardFocus() || Widget->HasFocusedDescendants())) { continue; }
        if (FocusRow.Pin() != Widget)
        {
            FocusRow = Widget;
            if (Row.Value >= 0 && Preview.IsValid()) { Preview->ShowHead(Row.Value == 1); }
        }
        return;
    }
}

void STerraCharEditor::Changed()
{
    if (Preview.IsValid())
    {
        Preview->SetLook(Draft);
    }
}

void STerraCharEditor::SetColor(FColorField Field, const FLinearColor& Color)
{
    Draft.*Field = Color;
    Look(FieldId(Field));
    Changed();
}

void STerraCharEditor::Randomise()
{
    Draft.Body = uint8(Random.RandRange(0, 1));
    Draft.Face = uint8(Random.RandRange(0, 4));
    Draft.Height = FMath::GridSnap(Random.FRandRange(1.55f, 2.0f), 0.01f);
    Draft.Build = Random.FRand();
    Draft.Hair = uint8(Random.RandRange(0, 5));
    Draft.Beard = uint8(Random.RandRange(0, 3));
    Draft.Helmet = uint8(Random.RandRange(0, 3));
    Draft.Jacket = uint8(Random.RandRange(0, 3));
    Draft.Trousers = uint8(Random.RandRange(0, 2));
    Draft.Gloves = uint8(Random.RandRange(0, 2));
    Draft.Glasses = uint8(Random.RandRange(0, 2));
    for (const TPair<FColorField, TArray<FLinearColor>>& Palette : Palettes)
    {
        Draft.*Palette.Key = Palette.Value[Random.RandRange(0, Palette.Value.Num() - 1)];
    }
    Changed();
}

void STerraCharEditor::AddChoice(const TSharedRef<SVerticalBox>& List, const FText& Label, FChoiceField Field, const TArray<FText>& Names)
{
    TSharedPtr<STerraValueRow> Row;
    List->AddSlot().AutoHeight().Padding(0.f, TerraTheme::S1)
    [
        SAssignNew(Row, STerraValueRow)
        .Label(Label)
        .NumChoices(Names.Num())
        .Value_Lambda([this, Field]() { return float(Draft.*Field); })
        .ValueText_Lambda([this, Field, Names]() { return Names[FMath::Clamp<int32>(Draft.*Field, 0, Names.Num() - 1)]; })
        .OnSet_Lambda([this, Field](float V)
        {
            Draft.*Field = uint8(FMath::RoundToInt(V));
            // Each face comes with the build that suits it; the slider still changes it afterwards.
            if (Field == &FTerraCharacterLook::Face || Field == &FTerraCharacterLook::Body)
            {
                static const float Suits[2][5] = { { 0.5f, 0.5f, 0.75f, 0.5f, 0.2f }, { 0.5f, 0.25f, 0.75f, 0.5f, 0.5f } };
                Draft.Build = Suits[Draft.Body == 1 ? 1 : 0][FMath::Min<int32>(Draft.Face, 4)];
            }
            Look(FieldId(Field));
            Changed();
        })
    ];
    Watch(Row.ToSharedRef(), FieldId(Field));
    if (!FirstFocus.IsValid())
    {
        FirstFocus = Row;
    }
}

void STerraCharEditor::AddAmount(const TSharedRef<SVerticalBox>& List, const FText& Label, FFloatField Field, float Min, float Max, bool bMetres)
{
    TSharedPtr<STerraValueRow> Row;
    List->AddSlot().AutoHeight().Padding(0.f, TerraTheme::S1)
    [
        SAssignNew(Row, STerraValueRow)
        .Label(Label)
        .Step(0.01f / (Max - Min))
        .Value_Lambda([this, Field, Min, Max]() { return (Draft.*Field - Min) / (Max - Min); })
        .ValueText_Lambda([this, Field, bMetres]()
        {
            return bMetres ? FText::Format(INVTEXT("{0} m"), FText::AsNumber(Draft.*Field, &FNumberFormattingOptions().SetMinimumFractionalDigits(2).SetMaximumFractionalDigits(2)))
                           : FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Draft.*Field * 100.f)));
        })
        .OnSet_Lambda([this, Field, Min, Max](float V) { Draft.*Field = FMath::GridSnap(Min + V * (Max - Min), 0.01f); Look(FieldId(Field)); Changed(); })
    ];
    Watch(Row.ToSharedRef(), FieldId(Field));
}

void STerraCharEditor::AddColor(const TSharedRef<SVerticalBox>& List, const FText& Label, FColorField Field, const TArray<FLinearColor>& Swatches)
{
    Palettes.Add(TPair<FColorField, TArray<FLinearColor>>(Field, Swatches));

    List->AddSlot().AutoHeight().Padding(0.f, TerraTheme::S2, 0.f, 0.f)
    [
        TerraUi::Label(Label, TerraTheme::Body, TerraTheme::Text, true)
    ];

    const TSharedRef<SWrapBox> Wrap = SNew(SWrapBox).UseAllottedSize(true);
    for (const FLinearColor& Swatch : Swatches)
    {
        Wrap->AddSlot()
        [
            SNew(STerraButton)
            .OnPressed_Lambda([this, Field, Swatch]() { SetColor(Field, Swatch); })
            [
                // White frame and tick mark the chosen swatch.
                SNew(SBox).WidthOverride(26.f).HeightOverride(22.f)
                [
                    SNew(SBorder)
                    .BorderImage(TerraTheme::White())
                    .Padding(3.f)
                    .BorderBackgroundColor_Lambda([this, Field, Swatch]()
                    {
                        return FSlateColor((Draft.*Field).Equals(Swatch, 0.01f) ? FLinearColor::White : FLinearColor::Transparent);
                    })
                    [
                        SNew(SBorder)
                        .BorderImage(TerraTheme::White())
                        .BorderBackgroundColor(Swatch)
                        .HAlign(HAlign_Center)
                        .VAlign(VAlign_Center)
                        .Padding(0.f)
                        [
                            SNew(STextBlock)
                            .Font(TerraTheme::Font(TerraTheme::Caption, true))
                            .ShadowOffset(FVector2D(1.0, 1.0))
                            .ShadowColorAndOpacity(FLinearColor::Black)
                            .Text_Lambda([this, Field, Swatch]()
                            {
                                return (Draft.*Field).Equals(Swatch, 0.01f) ? FText::FromString(TEXT("x")) : FText::GetEmpty();
                            })
                        ]
                    ]
                ]
            ]
        ];
    }
    List->AddSlot().AutoHeight()[Wrap];
    Watch(Wrap, FieldId(Field));

    // Fine control. Hue is remembered because it cannot be recovered from a grey.
    const TSharedRef<FLinearColor> Hsv = MakeShared<FLinearColor>();
    const TSharedRef<bool> Open = MakeShared<bool>(false);
    List->AddSlot().AutoHeight().HAlign(HAlign_Left)
    [
        SNew(STerraButton)
        .FontSize(TerraTheme::Caption)
        .Label(LOCTEXT("Fine", "Ajuste fino"))
        .OnPressed_Lambda([this, Field, Hsv, Open]()
        {
            *Hsv = (Draft.*Field).LinearRGBToHSV();
            *Open = !*Open;
        })
    ];

    const TSharedRef<SVerticalBox> Sliders = SNew(SVerticalBox)
        .Visibility_Lambda([Open]() { return *Open ? EVisibility::Visible : EVisibility::Collapsed; });
    const FText Names[] = { LOCTEXT("Hue", "Matiz"), LOCTEXT("Sat", "Saturação"), LOCTEXT("Val", "Luminosidade") };
    for (int32 Channel = 0; Channel < 3; ++Channel)
    {
        const float Scale = Channel == 0 ? 360.f : 1.f;
        Sliders->AddSlot().AutoHeight().Padding(0.f, TerraTheme::S1)
        [
            SNew(STerraValueRow)
            .Label(Names[Channel])
            .Step(0.025f)
            .Value_Lambda([Hsv, Channel, Scale]() { return Hsv->Component(Channel) / Scale; })
            .ValueText_Lambda([Hsv, Channel, Scale]()
            {
                return FText::AsNumber(FMath::RoundToInt(Hsv->Component(Channel) / Scale * 100.f));
            })
            .OnSet_Lambda([this, Field, Hsv, Channel, Scale](float V)
            {
                Hsv->Component(Channel) = V * Scale;
                SetColor(Field, Hsv->HSVToLinearRGB());
            })
        ];
    }
    List->AddSlot().AutoHeight()[Sliders];
}

void STerraCharEditor::Construct(const FArguments& InArgs, ATerraHUD* InHud)
{
    Hud = InHud;
    Random.GenerateNewSeed();
    if (const UTerraGameSubsystem* Game = InHud->Game())
    {
        Draft = Game->PlayerLook;
    }

    if (UWorld* World = InHud->GetWorld())
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        // Far above the map so the world does not show in the capture.
        Preview = World->SpawnActor<ATerraCharacterPreview>(FVector(0.0, 0.0, 200000.0), FRotator::ZeroRotator, Params);
    }
    Changed();
    SAssignNew(View, STerraPreviewView, Preview.Get());

    const TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
    const auto Section = [&List](const FText& Name)
    {
        List->AddSlot().AutoHeight().Padding(0.f, TerraTheme::S3, 0.f, TerraTheme::S1)
        [
            TerraUi::Label(Name, TerraTheme::Head, TerraTheme::Accent, true)
        ];
    };
    const FText None = LOCTEXT("None", "Nenhum");

    Section(LOCTEXT("BodySection", "Corpo"));
    AddChoice(List, LOCTEXT("Body", "Tipo de corpo"), &FTerraCharacterLook::Body, { LOCTEXT("BodyA", "Tipo A"), LOCTEXT("BodyB", "Tipo B") });
    AddChoice(List, LOCTEXT("Face", "Rosto"), &FTerraCharacterLook::Face,
        { INVTEXT("1"), INVTEXT("2"), INVTEXT("3"), INVTEXT("4"), INVTEXT("5") });
    AddAmount(List, LOCTEXT("Height", "Altura"), &FTerraCharacterLook::Height, 1.55f, 2.05f, true);
    AddAmount(List, LOCTEXT("Build", "Constituição"), &FTerraCharacterLook::Build, 0.f, 1.f, false);
    AddColor(List, LOCTEXT("Skin", "Tom de pele"), &FTerraCharacterLook::Skin,
        { FLinearColor(0.80f, 0.55f, 0.42f), FLinearColor(0.70f, 0.45f, 0.30f), FLinearColor(0.55f, 0.33f, 0.22f),
          FLinearColor(0.38f, 0.21f, 0.12f), FLinearColor(0.20f, 0.10f, 0.055f), FLinearColor(0.08f, 0.04f, 0.022f) });

    Section(LOCTEXT("HeadSection", "Cabeça"));
    const TArray<FLinearColor> HairColors = { FLinearColor(0.01f, 0.008f, 0.006f), FLinearColor(0.05f, 0.03f, 0.02f),
        FLinearColor(0.18f, 0.08f, 0.025f), FLinearColor(0.55f, 0.35f, 0.10f), FLinearColor(0.35f, 0.07f, 0.015f), FLinearColor(0.45f, 0.45f, 0.44f) };
    AddChoice(List, LOCTEXT("Hair", "Cabelo"), &FTerraCharacterLook::Hair,
        { LOCTEXT("Bald", "Rapado"), LOCTEXT("Short", "Curto"), LOCTEXT("Medium", "Médio"), LOCTEXT("Long", "Comprido"),
          LOCTEXT("Tail", "Rabo de cavalo"), LOCTEXT("Curly", "Encaracolado") });
    AddColor(List, LOCTEXT("HairColor", "Cor do cabelo"), &FTerraCharacterLook::HairColor, HairColors);
    AddChoice(List, LOCTEXT("Beard", "Barba"), &FTerraCharacterLook::Beard,
        { None, LOCTEXT("Stubble", "Por fazer"), LOCTEXT("ShortBeard", "Curta"), LOCTEXT("FullBeard", "Cheia") });
    AddColor(List, LOCTEXT("Eyes", "Cor dos olhos"), &FTerraCharacterLook::EyeColor,
        { FLinearColor(0.12f, 0.07f, 0.03f), FLinearColor(0.04f, 0.02f, 0.01f), FLinearColor(0.05f, 0.15f, 0.35f),
          FLinearColor(0.06f, 0.20f, 0.08f), FLinearColor(0.20f, 0.22f, 0.24f) });
    AddChoice(List, LOCTEXT("Helmet", "Capacete"), &FTerraCharacterLook::Helmet,
        { None, LOCTEXT("HardHat", "De obra"), LOCTEXT("Cap", "Boné"), LOCTEXT("Moto", "Motocross") });

    const TArray<FLinearColor> Cloth = { FLinearColor(0.9f, 0.6f, 0.02f), FLinearColor(0.9f, 0.25f, 0.02f), FLinearColor(0.55f, 0.75f, 0.02f),
        FLinearColor(0.6f, 0.02f, 0.02f), FLinearColor(0.02f, 0.10f, 0.35f), FLinearColor(0.02f, 0.18f, 0.07f),
        FLinearColor(0.75f, 0.75f, 0.72f), FLinearColor(0.02f, 0.02f, 0.022f), FLinearColor(0.06f, 0.08f, 0.14f), FLinearColor(0.18f, 0.11f, 0.05f) };
    AddColor(List, LOCTEXT("HelmetColor", "Cor do capacete"), &FTerraCharacterLook::HelmetColor, Cloth);
    AddChoice(List, LOCTEXT("Glasses", "Óculos"), &FTerraCharacterLook::Glasses,
        { None, LOCTEXT("Safety", "De proteção"), LOCTEXT("Sun", "De sol") });

    Section(LOCTEXT("ClothSection", "Roupa"));
    AddChoice(List, LOCTEXT("Jacket", "Parte de cima"), &FTerraCharacterLook::Jacket,
        { LOCTEXT("TShirt", "T-shirt"), LOCTEXT("Vest", "Colete refletor"), LOCTEXT("Coat", "Casaco"), LOCTEXT("Overalls", "Fato-macaco") });
    AddColor(List, LOCTEXT("JacketColor", "Cor da parte de cima"), &FTerraCharacterLook::JacketColor, Cloth);
    AddChoice(List, LOCTEXT("Trousers", "Calças"), &FTerraCharacterLook::Trousers,
        { LOCTEXT("Jeans", "De ganga"), LOCTEXT("Work", "De trabalho"), LOCTEXT("Shorts", "Calções") });
    AddColor(List, LOCTEXT("TrousersColor", "Cor das calças"), &FTerraCharacterLook::TrousersColor, Cloth);
    AddChoice(List, LOCTEXT("Gloves", "Luvas"), &FTerraCharacterLook::Gloves,
        { None, LOCTEXT("WorkGloves", "De trabalho"), LOCTEXT("LeatherGloves", "De couro") });

    const auto Action = [](const FText& Label, const FSimpleDelegate& Do)
    {
        return SNew(STerraButton).Label(Label).OnPressed(Do);
    };
    const TSharedRef<SWidget> Body =
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, TerraTheme::S4, 0.f)
        [
            View.ToSharedRef()
        ]
        + SHorizontalBox::Slot().AutoWidth()
        [
            SNew(SBox).WidthOverride(520.f)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().FillHeight(1.f)
                [
                    SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::AnimatedScroll)
                    + SScrollBox::Slot()[List]
                ]
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, TerraTheme::S3, 0.f, 0.f)
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().FillWidth(1.f)
                    [
                        Action(LOCTEXT("Random", "Aleatório"), FSimpleDelegate::CreateLambda([this]() { Randomise(); }))
                    ]
                    + SHorizontalBox::Slot().FillWidth(1.f)
                    [
                        Action(LOCTEXT("Reset", "Repor"), FSimpleDelegate::CreateLambda([this]() { Draft = FTerraCharacterLook(); Changed(); }))
                    ]
                    + SHorizontalBox::Slot().FillWidth(1.f)
                    [
                        Action(LOCTEXT("Cancel", "Cancelar"), FSimpleDelegate::CreateLambda([this]()
                        {
                            if (ATerraHUD* Owner = Hud.Get()) { Owner->GoBack(); }
                        }))
                    ]
                    + SHorizontalBox::Slot().FillWidth(1.f)
                    [
                        Action(LOCTEXT("Apply", "Aplicar"), FSimpleDelegate::CreateLambda([this]()
                        {
                            ATerraHUD* Owner = Hud.Get();
                            if (!Owner) { return; }
                            if (UTerraGameSubsystem* Game = Owner->Game())
                            {
                                Game->PlayerLook = Draft;
                                Game->OnLookChanged.Broadcast();
                            }
                            Owner->GoBack();
                        }))
                    ]
                ]
            ]
        ];

    BuildFrame(InHud, LOCTEXT("Title", "PERSONAGEM"), Body, FVector2D(1500.0, 960.0));
}

FReply STerraCharEditor::OnKeyDown(const FGeometry& Geo, const FKeyEvent& Event)
{
    const FKey Key = Event.GetKey();
    if (ATerraCharacterPreview* Actor = Preview.Get())
    {
        if (Key == EKeys::Q || Key == EKeys::Gamepad_LeftShoulder) { Actor->Orbit(-15.f); return FReply::Handled(); }
        if (Key == EKeys::E || Key == EKeys::Gamepad_RightShoulder) { Actor->Orbit(15.f); return FReply::Handled(); }
        if (Key == EKeys::Add || Key == EKeys::Equals || Key == EKeys::Gamepad_RightTrigger) { Actor->Zoom(1.f); return FReply::Handled(); }
        if (Key == EKeys::Subtract || Key == EKeys::Hyphen || Key == EKeys::Gamepad_LeftTrigger) { Actor->Zoom(-1.f); return FReply::Handled(); }
    }
    return STerraScreen::OnKeyDown(Geo, Event);
}

FReply STerraCharEditor::OnAnalogValueChanged(const FGeometry& Geo, const FAnalogInputEvent& Event)
{
    ATerraCharacterPreview* Actor = Preview.Get();
    const float V = Event.GetAnalogValue();
    if (Actor && FMath::Abs(V) > 0.25f)
    {
        // Events arrive only when the stick moves, so each one is a small step.
        if (Event.GetKey() == EKeys::Gamepad_RightX) { Actor->Orbit(V * 4.f); return FReply::Handled(); }
        if (Event.GetKey() == EKeys::Gamepad_RightY) { Actor->Zoom(V * 0.15f); return FReply::Handled(); }
    }
    return STerraScreen::OnAnalogValueChanged(Geo, Event);
}

#undef LOCTEXT_NAMESPACE
