#include "Volume/TerraVolumeGame.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "EngineUtils.h"
#include "Game/TerraEnvironment.h"
#include "Game/TerraLanguage.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Soil/TerraSoilAssets.h"
#include "TerraTypes.h"
#include "Volume/TerraVolumeActor.h"
#include "Volume/TerraVolumeDebug.h"
#include "Volume/TerraVolumeSettings.h"
#include "Volume/TerraVolumeTest.h"

#define LOCTEXT_NAMESPACE "TerraVolume"

namespace
{
enum EAct { ActMove, ActLook, ActJump, ActDig, ActDump, ActRam, ActTool, ActSave, ActLoad, ActLamp, ActView, ActCount = ActView + 6 };
FString SaveFile() { return FPaths::ProjectSavedDir() / TEXT("Volume/teste.tvol"); }
FString SoilName(int32 S) { return StaticEnum<ETerraSoil>()->GetDisplayNameTextByValue(S).ToString(); }
}

// ---------------------------------------------------------------- game mode

ATerraVolumeGameMode::ATerraVolumeGameMode()
{
    DefaultPawnClass = ATerraVolumeDigger::StaticClass();
    HUDClass = ATerraVolumeHud::StaticClass();
}

ATerraVolumeActor* ATerraVolumeGameMode::Volume(const UWorld* World)
{
    const ATerraVolumeGameMode* Mode = World ? World->GetAuthGameMode<ATerraVolumeGameMode>() : nullptr;
    return Mode && Mode->Ground && Mode->Ground->IsRunning() ? Mode->Ground.Get() : nullptr;
}

void ATerraVolumeGameMode::StartPlay()
{
    TerraLanguage::Start();
    Sky = GetWorld()->SpawnActor<ATerraEnvironment>();
    if (Sky) { Sky->Apply(11.7f, 0.f); }
    Ground = GetWorld()->SpawnActor<ATerraVolumeActor>();
    if (Ground) { Ground->Start(UTerraVolumeSettings::Get()); }
    Super::StartPlay();
    // The controller logged in before there was ground to stand on.
    if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { if (!PC->GetPawn()) { RestartPlayer(PC); } }
    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("TerraVolumeTest="), Folder)) { GetWorld()->SpawnActor<ATerraVolumeTest>(); }
}

void ATerraVolumeGameMode::RestartPlayer(AController* Player)
{
    const ATerraVolumeActor* V = Volume(GetWorld());
    if (V && Player) { RestartPlayerAtTransform(Player, FTransform(FRotator::ZeroRotator, V->SurfaceAt(-400.0, 0.0) + FVector(0.0, 0.0, 110.0))); }
}

// ---------------------------------------------------------------- digger

ATerraVolumeDigger::ATerraVolumeDigger()
{
    PrimaryActorTick.bCanEverTick = true;
    GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);
    Eye = CreateDefaultSubobject<UCameraComponent>(TEXT("Eye"));
    Eye->SetupAttachment(GetCapsuleComponent());
    Eye->SetRelativeLocation(FVector(0.0, 0.0, 72.0));
    Eye->bUsePawnControlRotation = true;
    Eye->SetFieldOfView(85.f);
    Lamp = CreateDefaultSubobject<USpotLightComponent>(TEXT("Lamp"));
    Lamp->SetupAttachment(Eye);
    Lamp->SetRelativeLocation(FVector(0.0, 14.0, 12.0));
    MakeLamp(*Lamp);
    UCharacterMovementComponent* Move = GetCharacterMovement();
    Move->MaxWalkSpeed = 420.f;
    Move->JumpZVelocity = 480.f;
    Move->AirControl = 0.3f;
    Move->SetWalkableFloorAngle(52.f);
    Move->MaxStepHeight = 45.f;
}

// The lamp on the helmet: lights a tunnel, does not show in daylight.
void ATerraVolumeDigger::MakeLamp(USpotLightComponent& L)
{
    L.SetMobility(EComponentMobility::Movable);
    L.SetIntensityUnits(ELightUnits::Candelas);
    L.SetIntensity(220.f);
    L.SetAttenuationRadius(1800.f);
    L.SetInnerConeAngle(18.f);
    L.SetOuterConeAngle(48.f);
    L.SetSourceRadius(4.f);
    L.SetUseTemperature(true);
    L.SetTemperature(4600.f);
}

void ATerraVolumeDigger::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    UEnhancedInputComponent* E = Cast<UEnhancedInputComponent>(Input);
    const APlayerController* PC = Cast<APlayerController>(GetController());
    if (!E || !PC || !PC->GetLocalPlayer()) { return; }
    Keys = NewObject<UInputMappingContext>(this);
    Actions.Reset();
    for (int32 I = 0; I < ActCount; ++I)
    {
        UInputAction* A = NewObject<UInputAction>(this);
        A->ValueType = I == ActMove || I == ActLook ? EInputActionValueType::Axis2D : EInputActionValueType::Boolean;
        Actions.Add(A);
    }
    const auto Key = [this](int32 Act, const FKey& K, bool bToY = false, bool bNegate = false)
    {
        FEnhancedActionKeyMapping& M = Keys->MapKey(Actions[Act], K);
        if (bToY) { M.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Keys)); }
        if (bNegate) { M.Modifiers.Add(NewObject<UInputModifierNegate>(Keys)); }
    };
    Key(ActMove, EKeys::W, true);
    Key(ActMove, EKeys::S, true, true);
    Key(ActMove, EKeys::D);
    Key(ActMove, EKeys::A, false, true);
    Key(ActLook, EKeys::Mouse2D);
    Key(ActJump, EKeys::SpaceBar);
    Key(ActDig, EKeys::LeftMouseButton);
    Key(ActDump, EKeys::RightMouseButton);
    Key(ActRam, EKeys::C);
    Key(ActTool, EKeys::Q);
    Key(ActSave, EKeys::K);
    Key(ActLoad, EKeys::L);
    Key(ActLamp, EKeys::F);
    const FKey Numbers[6] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six};
    for (int32 I = 0; I < 6; ++I) { Key(ActView + I, Numbers[I]); }
    if (UEnhancedInputLocalPlayerSubsystem* S = PC->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()) { S->AddMappingContext(Keys, 0); }

    using EWhen = ETriggerEvent;
    E->BindAction(Actions[ActMove], EWhen::Triggered, this, &ATerraVolumeDigger::OnMove);
    E->BindAction(Actions[ActLook], EWhen::Triggered, this, &ATerraVolumeDigger::OnLook);
    E->BindAction(Actions[ActJump], EWhen::Started, this, &ACharacter::Jump);
    E->BindAction(Actions[ActJump], EWhen::Completed, this, &ACharacter::StopJumping);
    const auto Hold = [&](int32 Act, bool* Flag)
    {
        E->BindActionValueLambda(Actions[Act], EWhen::Started, [Flag](const FInputActionValue&) { *Flag = true; });
        E->BindActionValueLambda(Actions[Act], EWhen::Completed, [Flag](const FInputActionValue&) { *Flag = false; });
    };
    Hold(ActDig, &bDigging);
    Hold(ActDump, &bDumping);
    Hold(ActRam, &bRamming);
    E->BindActionValueLambda(Actions[ActTool], EWhen::Started, [this](const FInputActionValue&) { Tool = (Tool + 1) % FMath::Max(1, UTerraVolumeSettings::Get().Tools.Num()); });
    E->BindAction(Actions[ActSave], EWhen::Started, this, &ATerraVolumeDigger::SaveNow);
    E->BindAction(Actions[ActLoad], EWhen::Started, this, &ATerraVolumeDigger::LoadNow);
    E->BindActionValueLambda(Actions[ActLamp], EWhen::Started, [this](const FInputActionValue&) { Lamp->ToggleVisibility(); });
    for (int32 I = 0; I < 6; ++I)
    {
        E->BindActionValueLambda(Actions[ActView + I], EWhen::Started, [I](const FInputActionValue&) { UTerraVolumeDebug::Set(ETerraVolumeView(I), !UTerraVolumeDebug::IsOn(ETerraVolumeView(I))); });
    }
}

void ATerraVolumeDigger::OnMove(const FInputActionValue& V)
{
    const FVector2D M = V.Get<FVector2D>();
    const FRotator Yaw(0.0, GetControlRotation().Yaw, 0.0);
    AddMovementInput(Yaw.RotateVector(FVector::ForwardVector), M.Y);
    AddMovementInput(Yaw.RotateVector(FVector::RightVector), M.X);
}
void ATerraVolumeDigger::OnLook(const FInputActionValue& V)
{
    const FVector2D M = V.Get<FVector2D>();
    AddControllerYawInput(M.X * 0.4f);
    AddControllerPitchInput(-M.Y * 0.4f);
}

void ATerraVolumeDigger::Tick(float Dt)
{
    Super::Tick(Dt);
    const double Time = GetWorld()->GetTimeSeconds();
    if (!(bDigging || bDumping || bRamming) || Time < NextUse || !ATerraVolumeGameMode::Volume(GetWorld())) { return; }
    const TArray<FTerraVolumeTool>& Tools = UTerraVolumeSettings::Get().Tools;
    NextUse = Time + (bDigging && Tools.IsValidIndex(Tool) ? Tools[Tool].Interval : 0.15);
    if (bDigging) { Dig(); }
    else if (bDumping) { Dump(); }
    else { Ram(); }
}

bool ATerraVolumeDigger::Aim(terra::TerrainHit& Hit) const
{
    const ATerraVolumeActor* V = ATerraVolumeGameMode::Volume(GetWorld());
    const TArray<FTerraVolumeTool>& Tools = UTerraVolumeSettings::Get().Tools;
    if (!V || !Tools.IsValidIndex(Tool)) { return false; }
    Hit = V->Ground().Raycast(TerraUnits::ToCore(Eye->GetComponentLocation()), TerraUnits::DirToCore(GetControlRotation().Vector()), Tools[Tool].Reach);
    return Hit.hit;
}

void ATerraVolumeDigger::Dig()
{
    const UTerraVolumeSettings& S = UTerraVolumeSettings::Get();
    terra::TerrainHit Hit;
    if (!Aim(Hit)) { return; }
    const FTerraVolumeTool& T = S.Tools[Tool];
    const float Room = S.CarryVolume > 0.f ? S.CarryVolume - Carried.Total() : 0.f;
    if (S.CarryVolume > 0.f && Room < 0.005f) { Say(LOCTEXT("Full", "Carga cheia: despeja com o botão direito.").ToString()); return; }
    const terra::Vec3 Look = TerraUnits::DirToCore(GetControlRotation().Vector());
    terra::VolumeBrush Brush = T.Shape == ETerraVolumeShape::Box
        ? terra::VolumeBrush::MakeBox(Hit.point + Look * (T.HalfSize.X * 0.4f), TerraUnits::ToCore(GetControlRotation().Quaternion()), terra::Vec3(T.HalfSize.X, T.HalfSize.Y, T.HalfSize.Z))
        : terra::VolumeBrush::MakeSphere(Hit.point + Look * (T.Radius * 0.3f), T.Radius);
    if (T.Shape == ETerraVolumeShape::Box) { Brush.radius = FMath::Min3(T.HalfSize.X, T.HalfSize.Y, T.HalfSize.Z) * 0.6f; } // no blade leaves a perfect corner
    LastDig = ATerraVolumeGameMode::Volume(GetWorld())->Dig(Brush, T.Pressure * 1000.f, Room);
    const float Had = Carried.Mass(), Got = LastDig.load.Mass();
    if (Had + Got > 0.f) { Carried.moisture = (Carried.moisture * Had + LastDig.load.moisture * Got) / (Had + Got); }
    for (int32 I = 0; I < terra::kSoilCount; ++I) { Carried.volume[I] += LastDig.load.volume[I]; }
    if (LastDig.blockedPa > 0.f && LastDig.mass < 1.0)
    {
        Say(FText::Format(LOCTEXT("TooHard", "{0}: duro demais para esta ferramenta ({1} MPa). Muda com Q."), FText::FromString(SoilName(int32(LastDig.blockedBy))),
            FText::AsNumber(FMath::RoundToFloat(LastDig.blockedPa / 1e5f) / 10.f)).ToString());
    }
}

void ATerraVolumeDigger::Dump()
{
    terra::TerrainHit Hit;
    const float Total = Carried.Total();
    if (Total < 1e-4f || !Aim(Hit)) { return; }
    const float Share = FMath::Min(1.f, UTerraVolumeSettings::Get().DumpVolume / Total);
    terra::SoilLoad Part = Carried;
    for (float& V : Part.volume) { V *= Share; }
    const terra::VolumeDump R = ATerraVolumeGameMode::Volume(GetWorld())->Dump(TerraUnits::ToUE(Hit.point + Hit.normal * 0.3f), Part);
    for (int32 I = 0; I < terra::kSoilCount; ++I) { Carried.volume[I] = FMath::Max(0.f, Carried.volume[I] - Part.volume[I] + R.left.volume[I]); }
}

void ATerraVolumeDigger::Ram()
{
    const UTerraVolumeSettings& S = UTerraVolumeSettings::Get();
    terra::TerrainHit Hit;
    if (Aim(Hit)) { ATerraVolumeGameMode::Volume(GetWorld())->Press(TerraUnits::ToUE(Hit.point), S.RamRadius, S.RamPressure * 1000.f); }
}

void ATerraVolumeDigger::Say(const FString& Text) { Said = Text; SaidUntil = GetWorld()->GetTimeSeconds() + 2.5; }

void ATerraVolumeDigger::SaveNow()
{
    const ATerraVolumeActor* V = ATerraVolumeGameMode::Volume(GetWorld());
    Say(V && V->SaveTo(SaveFile()) ? LOCTEXT("Saved", "Terreno guardado.").ToString() : LOCTEXT("NotSaved", "Não foi possível guardar o terreno.").ToString());
}
void ATerraVolumeDigger::LoadNow()
{
    ATerraVolumeActor* V = ATerraVolumeGameMode::Volume(GetWorld());
    FString Why;
    if (V && V->LoadFrom(SaveFile(), Why)) { Say(LOCTEXT("Loaded", "Terreno carregado.").ToString()); return; }
    UE_LOG(LogTerra, Warning, TEXT("Volume save refused: %s"), *Why);
    Say(LOCTEXT("NotLoaded", "Não há um terreno guardado que sirva aqui.").ToString());
}

// ---------------------------------------------------------------- display

float ATerraVolumeHud::Line(const FString& Text, float X, float Y, const FLinearColor& Color, float Scale)
{
    UFont* Font = GEngine->GetMediumFont();
    float W = 0.f, H = 0.f;
    const float Size = Scale * FMath::Max(1.f, Canvas->SizeY / 900.f);
    GetTextSize(Text, W, H, Font, Size);
    DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), X - 6.f, Y - 2.f, W + 12.f, H + 4.f);
    DrawText(Text, Color, X, Y, Font, Size);
    return Y + H + 5.f;
}

void ATerraVolumeHud::DrawHUD()
{
    Super::DrawHUD();
    const ATerraVolumeActor* V = ATerraVolumeGameMode::Volume(GetWorld());
    if (!V || !Canvas) { return; }
    FrameMs = FMath::Lerp(FrameMs, float(FApp::GetDeltaTime() * 1000.0), 0.05f);
    const FLinearColor White(0.95f, 0.95f, 0.92f), Warm(1.f, 0.72f, 0.3f), Dim(0.7f, 0.72f, 0.74f);
    const FTerraVolumeStats& S = V->Stats();
    const auto Tail = [](const TArray<float>& A) { return A.Num() > 0 ? A.Last() : 0.f; };
    if (UTerraVolumeDebug::IsOn(ETerraVolumeView::Field)) { V->FindComponentByClass<UTerraVolumeDebug>()->DrawSlice(*Canvas); }
    float Y = 16.f;
    for (int32 I = 0; I < int32(ETerraVolumeView::Count); ++I)
    {
        const ETerraVolumeView View = ETerraVolumeView(I);
        Y = Line(FString::Printf(TEXT("%d  %s"), I + 1, UTerraVolumeDebug::Label(View)), 18.f, Y, UTerraVolumeDebug::IsOn(View) ? Warm : Dim);
    }
    if (UTerraVolumeDebug::IsOn(ETerraVolumeView::Timing))
    {
        Y = Line(FString::Printf(TEXT("Imagem %.1f ms   edições %d   chunks refeitos %d   resgates %d"), FrameMs, S.Edits, S.Chunks, S.Rescues), 18.f, Y + 8.f, White);
        Y = Line(FString::Printf(TEXT("Último lote: %.1f ms da edição à troca; no jogo: edição %.2f, cópia %.2f, troca %.2f ms"), Tail(S.BatchMs), Tail(S.EditMs), Tail(S.SnapshotMs), Tail(S.SwapMs)), 18.f, Y, White);
        Y = Line(FString::Printf(TEXT("Por chunk, em segundo plano: malha %.2f, vértices %.2f, colisão %.2f ms"), Tail(S.MeshMs), Tail(S.BufferMs), Tail(S.CookMs)), 18.f, Y, White);
        Y = Line(TEXT("Cor: verde 0 ms ... vermelho 2 ms ou mais"), 18.f, Y, Dim);
    }
    if (UTerraVolumeDebug::IsOn(ETerraVolumeView::Chunks)) { Y = Line(TEXT("Cinzento: intacto   laranja: escavado   branco: acabado de refazer"), 18.f, Y + 4.f, Dim); }
    if (UTerraVolumeDebug::IsOn(ETerraVolumeView::Field)) { Y = Line(TEXT("Castanho: terra   azul: ar   branco: superfície   uma linha a cada 0,25 m"), 18.f, Y + 4.f, Dim); }
    if (UTerraVolumeDebug::IsOn(ETerraVolumeView::Modified)) { Y = Line(TEXT("Laranja: alterado   cinzento: intacto"), 18.f, Y + 4.f, Dim); }

    const ATerraVolumeDigger* Me = Cast<ATerraVolumeDigger>(GetOwningPawn());
    if (!Me || GetOwningPlayerController()->GetViewTarget() != Me) { return; }
    const float W = Canvas->SizeX, H = Canvas->SizeY, Row = 24.f * FMath::Max(1.f, H / 900.f);
    DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.8f), W * 0.5f - 1.5f, H * 0.5f - 1.5f, 3.f, 3.f);
    const TArray<FTerraVolumeTool>& Tools = UTerraVolumeSettings::Get().Tools;
    float B = H - Row * 4.f;
    if (Tools.IsValidIndex(Me->Tool)) { B = Line(FText::Format(LOCTEXT("ToolLine", "Ferramenta: {0}"), Tools[Me->Tool].Name).ToString(), 18.f, B, Warm); }
    FString Load;
    for (int32 I = 0; I < terra::kSoilCount; ++I) { if (Me->Carried.volume[I] > 0.005f) { Load += FString::Printf(TEXT("   %s %.2f m³"), *SoilName(I), Me->Carried.volume[I]); } }
    B = Line(FText::Format(LOCTEXT("LoadLine", "Carga: {0} kg{1}"), FText::AsNumber(FMath::RoundToInt(Me->Carried.Mass())), FText::FromString(Load)).ToString(), 18.f, B, White);
    Line(LOCTEXT("Help", "WASD andar   Rato esquerdo escavar   direito despejar   C compactar   Q ferramenta   F lanterna   K guardar   L carregar   1-6 vistas").ToString(), 18.f, B, Dim);
    if (GetWorld()->GetTimeSeconds() < Me->SaidUntil) { Line(Me->Said, W * 0.36f, H * 0.62f, Warm, 1.15f); }
}

#undef LOCTEXT_NAMESPACE