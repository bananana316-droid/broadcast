#include "LBFramework.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/LightComponent.h"
#include "Engine/Light.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

FLBPuzzleRuntime GPuzzleRuntime;

void FLBPuzzleRuntime::Reset(FName PuzzleId)
{
    if (PuzzleId == TEXT("P01"))
    {
        for (int32 i = 0; i < 5; ++i) P01_Nodes[i] = false;
    }
    else if (PuzzleId == TEXT("MID_A"))
    {
        for (int32 i = 0; i < 5; ++i) MIDA_Selected[i] = false;
        MIDA_MaxValue = ComputeKnapsackDP();
    }
    else if (PuzzleId == TEXT("MID_B"))
    {
        for (int32 r = 0; r < 4; ++r)
            for (int32 c = 0; c < 4; ++c)
                MIDB_Visited[r][c] = false;

        MIDB_PathStack.Reset();
        MIDB_PathStack.Add(FIntPoint(0, 0));
        MIDB_Visited[0][0] = true;

        bool TempVis[4][4] = {};
        CheckBacktrackSolvable(0, 0, TempVis);
    }
}

int32 FLBPuzzleRuntime::ComputeKnapsackDP() const
{
    int32 DP[6][Capacity + 1] = {};

    for (int32 i = 1; i <= 5; ++i)
    {
        for (int32 w = 0; w <= Capacity; ++w)
        {
            if (Weights[i - 1] <= w)
                DP[i][w] = FMath::Max(DP[i - 1][w], DP[i - 1][w - Weights[i - 1]] + Values[i - 1]);
            else
                DP[i][w] = DP[i - 1][w];
        }
    }
    return DP[5][Capacity];
}

bool FLBPuzzleRuntime::CheckBacktrackSolvable(int32 R, int32 C, bool Vis[4][4]) const
{
    if (R < 0 || R >= 4 || C < 0 || C >= 4) return false;
    if (MIDB_Grid[R][C] == 1 || MIDB_Grid[R][C] == 2 || Vis[R][C]) return false;
    if (MIDB_Grid[R][C] == 3) return true;

    Vis[R][C] = true;
    const int32 DR[4] = { -1, 1, 0, 0 };
    const int32 DC[4] = { 0, 0, -1, 1 };
    for (int32 i = 0; i < 4; ++i)
    {
        if (CheckBacktrackSolvable(R + DR[i], C + DC[i], Vis)) return true;
    }
    return false;
}

ALBDirector::ALBDirector()
{
    PrimaryActorTick.bCanEverTick = true;
    Settings = CreateDefaultSubobject<ULBSettings>(TEXT("DefaultTuning"));
    IntroSpawn = FVector(1700, 1740, 96);
    ExitRespawn = FVector(2340, 1100, 96);
    EnemyStart = FVector(-300, -420, 0);
    EndingCamera = FVector(2600, 1300, 180);
    EndingRotation = FRotator(-8, -135, 0);
}
void ALBDirector::BeginPlay()
{
    Super::BeginPlay();
    if (!Settings)Settings = NewObject<ULBSettings>(this);
    LoadAudioPalette();
    for (TActorIterator<ALBDevice> It(GetWorld());It;++It)Devices.Add(*It);
    for (TActorIterator<ALBDoor> It(GetWorld());It;++It)Doors.Add(*It);
    for (TActorIterator<ALBEnemy> It(GetWorld());It;++It) { Enemy = *It;Enemy->Director = this;break; }
    Player = Cast<ALBPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
    if (Player)Player->Director = this;
    Preferences = Cast<ULBPreferences>(UGameplayStatics::LoadGameFromSlot(TEXT("LastBroadcast_Preferences"), 0));
    if (!Preferences)Preferences = NewObject<ULBPreferences>(this);
    bTestMode = FParse::Param(FCommandLine::Get(), TEXT("LBFunctionalTest"));
    // LastBroadcast/UI is always cooked. Keep this filter local to the gameplay camera.
    if (!IsRunningDedicatedServer())
    {
        UMaterialInterface* Preset = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/LastBroadcast/UI/MI_LB_ShadowPrint.MI_LB_ShadowPrint"));
#if WITH_EDITOR
        // Resolve the shader once at startup, before a fresh editor can show its fallback pass.
        if (Preset && FApp::CanEverRender()) Preset->EnsureIsComplete();
#endif
        if (Preset)
        {
            ShadowPrint = UMaterialInstanceDynamic::Create(Preset, this);
            BaseGrain = ShadowPrint->K2_GetScalarParameterValue(TEXT("GrainStrength"));
            BaseStreak = ShadowPrint->K2_GetScalarParameterValue(TEXT("StreakStrength"));
        }
    }
    if (bTestMode)SaveSlot = TEXT("LastBroadcast_Automation_Isolated");
    else if (FParse::Param(FCommandLine::Get(), TEXT("LBVisualTest")))SaveSlot = TEXT("LastBroadcast_Visual_Isolated");
    ApplyPreferences(); RefreshWorld();
    if (Enemy)Enemy->BuildNavigation();
    if (bTestMode) { Menu.Empty(); GetWorldTimerManager().SetTimerForNextTick(this, &ALBDirector::RunFunctionalTests); }
    else SetMenu(TEXT("Title"));
}
bool ALBDirector::PrototypePuzzlesEnabled() const
{
#if UE_BUILD_SHIPPING
    return false;
#else
    return Settings->bEnablePrototypePuzzles;
#endif
}
bool ALBDirector::AllObjectivesComplete() const
{
    if (!Settings->bPuzzleContentReady && !PrototypePuzzlesEnabled())return false;
    if (Settings->RequiredPuzzleIds.IsEmpty())return Settings->bPuzzleContentReady;
    for (FName Id : Settings->RequiredPuzzleIds)if (!Solved.Contains(Id))return false;
    return true;
}
bool ALBDirector::IsGameplay() const
{
    return !bCaptured && !bSucceeded && (Menu.IsEmpty() || Menu == TEXT("Puzzle"));
}
bool ALBDirector::IsEnemyActive() const
{
    return IsDebugEnemyEnabled() && Enemy && Player && IsGameplay() && (Stage == ELBStage::Objectives || Stage == ELBStage::Ready || Stage == ELBStage::Unlocking || Stage == ELBStage::Escape);
}
bool ALBDirector::IsDebugEnemyEnabled() const
{
#if UE_BUILD_SHIPPING
    return true;
#else
    return !bDebugEnemyDisabled;
#endif
}
void ALBDirector::SetDebugEnemyEnabled(bool bEnabled)
{
#if !UE_BUILD_SHIPPING
    if (!bDebug) { Notify(TEXT("먼저 F8로 디버그 모드를 켜세요。"));return; }
    if (bEnabled == IsDebugEnemyEnabled())return;
    bDebugEnemyDisabled = !bEnabled;
    for (auto Voice : EnemyAudioVoices)if (Voice.IsValid())Voice->Stop();
    EnemyAudioVoices.Reset();
    ChaseAudio = nullptr;
    ChaseFadeRemaining = 0.f;
    const bool bCanResume = bEnabled && bPower && !bCaptured && !bSucceeded &&
        (Stage == ELBStage::Objectives || Stage == ELBStage::Ready || Stage == ELBStage::Unlocking || Stage == ELBStage::Escape);
    if (Enemy)
    {
        Enemy->ResetEnemy(Enemy->GetActorTransform(), bCanResume ? ELBEnemyState::Patrol : ELBEnemyState::Inactive);
        if (bEnabled && Stage == ELBStage::PowerReveal)Enemy->SetActorHiddenInGame(false);
        if (bCanResume)
        {
            Grace = FMath::Max(Grace, 1.f);
            if (Stage == ELBStage::Escape && bExit)Enemy->BeginFinalChase();
        }
    }
    Notify(bEnabled ? TEXT("[DEBUG] 적 ON · 재개 시 1초 유예") : TEXT("[DEBUG] 적 OFF · 게임 진행 테스트 중"), 4);
    UE_LOG(LogTemp, Display, TEXT("LB_DEBUG_ENEMY enabled=%d stage=%s"), bEnabled, *UEnum::GetValueAsString(Stage));
#endif
}
void ALBDirector::SetStage(ELBStage NewStage)
{
    Stage = NewStage;StageTime = 0;
    UpdateObjectiveNotice();
    RefreshShadowPrint();
    OnStageChanged.Broadcast(Stage);
    UE_LOG(LogTemp, Display, TEXT("LB_STAGE %s"), *UEnum::GetValueAsString(Stage));
}
void ALBDirector::Notify(const FString& Text, float Seconds) { Toast = Text;ToastRemaining = Seconds; }
void ALBDirector::SetMenu(const FString& NewMenu)
{
    if (NewMenu == TEXT("Title")) RefreshTitleSave();
    else TitleSave = nullptr;
    if (Stage == ELBStage::Unlocking)CancelExitUnlock();
    if (Player) { Player->bInteractHeld = false;Player->GetCharacterMovement()->StopMovementImmediately(); }
    if (Menu == TEXT("Settings") && Menu != NewMenu) ApplyPreferences(true);
    if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
        if (ALBHUD* HUD = Cast<ALBHUD>(PC->GetHUD())) HUD->OnMenuChanged(Menu, NewMenu);
    Menu = NewMenu;
    RefreshShadowPrint();
    const bool bFreeze = !Menu.IsEmpty() && Menu != TEXT("Puzzle");
    UGameplayStatics::SetGamePaused(this, bFreeze);
    for (const FLBAudioVoice& Voice : AudioVoices)
        if (auto* Component = Voice.Component.Get()) Component->SetPaused(bFreeze);
    if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
    {
        PC->bShowMouseCursor = !Menu.IsEmpty();PC->bEnableClickEvents = !Menu.IsEmpty();PC->bEnableMouseOverEvents = !Menu.IsEmpty();
        if (Menu.IsEmpty()) { FInputModeGameOnly Mode;PC->SetInputMode(Mode); }
        else { FInputModeGameAndUI Mode;Mode.SetHideCursorDuringCapture(false);PC->SetInputMode(Mode); }
    }
}
void ALBDirector::ResetAudio()
{
    for (const FLBAudioVoice& Voice : AudioVoices)
        if (auto* Component = Voice.Component.Get()) Component->Stop();
    AudioVoices.Reset();RadioAudio = nullptr;AmbientAudio = nullptr;
    OpeningAudio = nullptr;
    ChaseAudio = nullptr;
    ChaseFadeRemaining = 0.f;
    EnemyFootstepIndex = 0;
    EnemyAudioVoices.Reset();
    RadioRemaining = 0;PlayingZone = NAME_None;
}
UAudioComponent* ALBDirector::PlaySound(USoundBase* Sound, FVector Position, float Volume, bool bSpatial)
{
    if (!Sound || bTestMode || !Preferences) return nullptr;
    const float Gain = Volume * Preferences->Volume;
    UAudioComponent* Voice = bSpatial
        ? UGameplayStatics::SpawnSoundAtLocation(this, Sound, Position, FRotator::ZeroRotator, Gain)
        : UGameplayStatics::SpawnSound2D(this, Sound, Gain);
    if (Voice) AudioVoices.Add(FLBAudioVoice{Voice, Volume});
    return Voice;
}
void ALBDirector::PlayEnemySound(USoundBase* Sound, FVector Position, float Volume, bool bSpatial)
{
    if (!Sound || !IsDebugEnemyEnabled()) return;
    EnemyAudioVoices.RemoveAll([](const TWeakObjectPtr<UAudioComponent>& Voice) {return !Voice.IsValid();});
    if (Sound == EnemyAlert())
    {
        for (const auto& Voice : EnemyAudioVoices)
            if (Voice->GetSound() == Sound && Voice->IsPlaying()) return;
    }
    if (auto* Voice = PlaySound(Sound, Position, Volume, bSpatial)) EnemyAudioVoices.Add(Voice);
}
void ALBDirector::SetThreatStrength(float Strength)
{
    Strength = FMath::Clamp(Strength, 0.f, 1.f);
    if (ThreatStrength == Strength) return;
    ThreatStrength = Strength;
    if (ShadowPrint)
    {
        ShadowPrint->SetScalarParameterValue(TEXT("GrainStrength"), BaseGrain * (1.f + 5.f * Strength));
        ShadowPrint->SetScalarParameterValue(TEXT("StreakStrength"), BaseStreak * (1.f + 4.f * Strength));
    }
}

void ALBDirector::UpdateThreatFeedback(bool bDetected, float DT)
{
    // A single jolt on detection, then a lighter tremor until sight is lost.
    // Brief occlusion at a doorway must not restart the jolt on every frame.
    if (!bDetected)
        SetThreatStrength(FMath::Max(0.f, ThreatStrength - DT * 2.5f));
    else if (ThreatStrength == 0.f)
        SetThreatStrength(1.f);
    else
        SetThreatStrength(FMath::Max(.25f, ThreatStrength - DT * 1.1f));
}

void ALBDirector::RefreshShadowPrint()
{
    if (!Player || !ShadowPrint) return;
    UCameraComponent* Camera = Player->GetFirstPersonCameraComponent();
    if (!Camera) return;
    const bool bPlay = (Menu.IsEmpty() || Menu == TEXT("Puzzle"))
        && Stage != ELBStage::Intro && Stage != ELBStage::Ending && Stage != ELBStage::Complete;
    if (bPlay) Camera->AddOrUpdateBlendable(ShadowPrint.Get());
    else Camera->RemoveBlendable(ShadowPrint.Get());
}

void ALBDirector::ApplyPreferences(bool bSave)
{
    Preferences->Volume = FMath::Clamp(Preferences->Volume, 0.f, 1.f);
    Preferences->Brightness = FMath::Clamp(Preferences->Brightness, .4f, 2.f);
    Preferences->FOV = FMath::Clamp(Preferences->FOV, 65.f, 105.f);
    Preferences->Sensitivity = FMath::Clamp(Preferences->Sensitivity, .04f, .4f);
    if (Player)
    {
        auto* Camera = Player->GetFirstPersonCameraComponent();
        Camera->SetFieldOfView(Preferences->FOV); Camera->PostProcessBlendWeight = 1;
        Camera->PostProcessSettings.bOverride_AutoExposureBias = true;
        Camera->PostProcessSettings.AutoExposureBias = FMath::Log2(Preferences->Brightness);
        RefreshShadowPrint();
    }
    for (const FLBAudioVoice& Voice : AudioVoices)
        if (auto* Component = Voice.Component.Get()) Component->SetVolumeMultiplier(Preferences->Volume * Voice.Gain);
    if (bSave)UGameplayStatics::SaveGameToSlot(Preferences, TEXT("LastBroadcast_Preferences"), 0);
}
void ALBDirector::StartNewGame()
{
    LoadAudioPalette();
    ResetAudio();bCaptured = false;bSucceeded = false;bIntroVoicePlayed = false;bEndView = false;bIntroLightsCut = false;
    if (IsValid(EndCameraActor)) { EndCameraActor->Destroy();EndCameraActor = nullptr; }
    Solved.Reset();CompletedEvents.Reset();Checkpoint = nullptr;SelectedZone = NAME_None;UnlockProgress = 0;Cooldown = 0;Grace = 0;
    bPower = false;bExit = false;FailureTime = -1;Subtitle.Empty();Toast.Empty();ToastRemaining = 0;RecordedSteps.Reset();
    SetStage(ELBStage::Outside);
    if (Player)
    {
        Player->SetActorLocation(FVector(1700, 2180, 96));Player->ResetTransient();
        if (auto* PC = Cast<APlayerController>(Player->Controller)) { PC->SetControlRotation(FRotator(0, -90, 0));PC->SetViewTarget(Player); }
    }
    if (Enemy)Enemy->ResetEnemy(FTransform(FRotator(0, 0, 0), EnemyStart), ELBEnemyState::Inactive);
    for (ALBDoor* Door : Doors)Door->ResetDoor();
    RefreshWorld();SetMenu(TEXT(""));ApplyPreferences();
    if (AudioPalette && AudioPalette->OutdoorWind) SetAmbience(AudioPalette->OutdoorWind, .34f);
    else SetAmbience(Settings->Hum, .18f);
    if (AudioPalette) OpeningAudio = StartAudioTrack(AudioPalette->OpeningAtmosphere, .27f, .8f);
    Notify(TEXT("WASD 이동   E 조사   Shift 달리기   F 손전등   Esc 일시 정지"), 5);
}
void ALBDirector::BeginEntrance()
{
    if (Stage != ELBStage::Outside || bCaptured)return;
    SetStage(ELBStage::Intro);Player->GetCharacterMovement()->StopMovementImmediately();Player->bInteractHeld = false;
    if (AudioPalette && AudioPalette->OutdoorWind) SetAmbience(nullptr, 0.f);
    for (ALBDoor* Door : Doors)if (Door->bExternal) { Door->SetOpen(false);Door->bLocked = true; }
}
void ALBDirector::FinishIntro()
{
    if (Stage != ELBStage::Intro)return;
    CompletedEvents.AddUnique(TEXT("Intro"));Subtitle.Empty();SetStage(ELBStage::Explore);RefreshWorld();
    FadeAudioTrack(OpeningAudio, .65f);
    SetIndoorAmbience();
    SaveCheckpoint(TEXT("C0"), IntroSpawn, FRotator(0, -90, 0));Player->bInteractHeld = false;
    Notify(TEXT("현관문이 잠겼다."), 2);
}
void ALBDirector::FinishReveal()
{
    if (Stage != ELBStage::PowerReveal)return;
    CompletedEvents.AddUnique(TEXT("PowerReveal"));SetStage(ELBStage::Objectives);
    if (Enemy)Enemy->ResetEnemy(Enemy->GetActorTransform(), ELBEnemyState::Patrol);
    SaveCheckpoint(TEXT("C1"), PowerRespawn, FRotator(0, 90, 0));
}
void ALBDirector::SkipCinematic()
{
    if (StageTime < 1)return;
    if (Stage == ELBStage::Intro)
    {
        for (const FLBAudioVoice& Voice : AudioVoices)
            if (auto* Component = Voice.Component.Get(); Component && Component != AmbientAudio) Component->Stop();
        FinishIntro();
    }
    else if (Stage == ELBStage::Ending)FinishEnding();
}
ALBDevice* ALBDirector::FindDevice(FName Id, ELBDevice Kind) const
{
    for (ALBDevice* D : Devices)if (D && D->StableId == Id && D->Kind == Kind)return D;
    return nullptr;
}
void ALBDirector::Use(AActor* Actor)
{
    if (!Actor || !IsGameplay() || Stage == ELBStage::Intro || Stage == ELBStage::PowerReveal || Stage == ELBStage::Ending || Stage == ELBStage::Complete)return;
    if (ALBDoor* Door = Cast<ALBDoor>(Actor)) { Door->Use();return; }
    ALBDevice* D = Cast<ALBDevice>(Actor);if (!D)return;
    if (D->Kind == ELBDevice::Note)
    {
        ModalTitle = D->DisplayName;
        ModalText = D->NoteText;
        if (D->StableId == TEXT("POWER_CLUE"))
        {
            CompletedEvents.AddUnique(TEXT("PowerClueRead"));
            ModalTitle = TEXT("시설 당직 일지");
            ModalText = TEXT("현관 비상 개방 장치와 교내 방송은 같은 전원을 쓴다.\n\n구관 정전 시 배전실에서 차단기 두 개만 올릴 것.\n전선 여섯 줄 모두에 불이 들어와야 한다.\n양 끝 중 한쪽만 켜져 있으면 된다.");
        }
        else if (D->StableId == TEXT("RADIO_GUIDE"))
        {
            CompletedEvents.AddUnique(TEXT("RadioGuideRead"));
            ModalTitle = TEXT("방송부 인수인계");
            ModalText = FString::Printf(TEXT("방송실 조작대를 바라보고 숫자 키로 장소를 고른다.\n1   교실 1       2   교실 2       3   자료실\n\nEnter를 누르면 그곳에서 종이 울린다.\n다음 방송까지는 어느 곳이든 %d초가 걸린다.\n\n그건 소리를 따라간다. 이미 눈이 마주쳤다면 늦었다."), FMath::CeilToInt(Settings->RadioCooldown));
        }
        UpdateObjectiveNotice();
        ToastRemaining = 0;
        SetMenu(TEXT("Note"));return;
    }
    if (D->bRequiresPower && !bPower) { Notify(TEXT("전력 복구 필요"));return; }
    switch (D->Kind)
    {
    case ELBDevice::PowerPuzzle:
    case ELBDevice::MiddlePuzzle:
        if (Solved.Contains(D->StableId)) { Notify(TEXT("이미 완료한 장치다。"));return; }
        if (D->Kind == ELBDevice::PowerPuzzle && Stage != ELBStage::Explore)return;
        if (D->Kind == ELBDevice::MiddlePuzzle && Stage != ELBStage::Objectives && Stage != ELBStage::Ready)return;
        for (FName Id : D->Prerequisites)if (!Solved.Contains(Id)) { Notify(TEXT("먼저 해결할 작업이 남아 있다。"));return; }
        ActivePuzzle = D->StableId;
        ToastRemaining = 0;
        ModalTitle = D->DisplayName;
        ModalText.Empty();
        GPuzzleRuntime.Reset(ActivePuzzle);
        SetMenu(TEXT("Puzzle"));break;
    case ELBDevice::ZoneSelect:
        if (Stage == ELBStage::Objectives || Stage == ELBStage::Ready) { SelectedZone = D->StableId;Notify(D->DisplayName + TEXT(" 선택"), 1.5f); }break;
    case ELBDevice::RadioStart:
    { FString Reason;if (!TryStartBroadcast(SelectedZone, Reason))Notify(Reason); }break;
    case ELBDevice::ExitConsole:
    { FString Reason;if (!TryBeginExitUnlock(Reason))Notify(Reason); }break;
    default:break;
    }
}
void ALBDirector::OnPuzzleSolved(FName Id)
{
    if (!IsGameplay() || Solved.Contains(Id))return;
    const bool bPowerPuzzle = Id == TEXT("P01");
    if (bPowerPuzzle && Stage != ELBStage::Explore)return;
    if (!bPowerPuzzle && (Stage != ELBStage::Objectives && Stage != ELBStage::Ready))return;
    ALBDevice* D = FindDevice(Id, bPowerPuzzle ? ELBDevice::PowerPuzzle : ELBDevice::MiddlePuzzle);
    if (!D)return;
    if (D->bRequiresPower && !bPower)return;
    for (FName Prerequisite : D->Prerequisites)if (!Solved.Contains(Prerequisite))return;
    Solved.Add(Id);D->SetSolvedVisual(true);ActivePuzzle = NAME_None;
    if (Menu == TEXT("Puzzle"))SetMenu(TEXT(""));
    if (bPowerPuzzle)
    {
        bPower = true;SetStage(ELBStage::PowerReveal);RefreshWorld();
        if (Enemy) { Enemy->SetActorHiddenInGame(!IsDebugEnemyEnabled());Enemy->State = ELBEnemyState::Inactive; }
        // The first appearance is heard everywhere at twice the previous reveal gain.
        PlayEnemySound(MonsterRecallSound(), EnemyStart, 1.14f, false);Notify(TEXT("전기가 들어왔다."), 2);
    }
    else
    {
        SetStage(AllObjectivesComplete() ? ELBStage::Ready : ELBStage::Objectives);
        FVector Spawn = D->InvestigationPoint;Spawn.Z = 96;
        SaveCheckpoint(TEXT("C2"), Spawn, FRotator(0, (D->GetActorLocation() - Spawn).Rotation().Yaw, 0));
        Notify(Id == TEXT("MID_A") ? TEXT("자료를 챙겼다.") : TEXT("회로가 연결됐다."), 2);
    }
}
USoundBase* ALBDirector::MonsterRecallSound() const
{
    // S_RadioLure is the legacy asset name for monster-recall-sfx.wav.
    if (AudioPalette && AudioPalette->RadioLure) return AudioPalette->RadioLure.Get();
    return LoadObject<USoundBase>(nullptr, TEXT("/Game/LastBroadcast/Audio/Provided/S_RadioLure.S_RadioLure"));
}
bool ALBDirector::TryStartBroadcast(FName ZoneId, FString& Reason)
{
    if (!bPower) { Reason = TEXT("전력 복구 필요");return false; }
    if (!IsGameplay() || !Menu.IsEmpty() || (Stage != ELBStage::Objectives && Stage != ELBStage::Ready)) { Reason = TEXT("지금은 방송할 수 없다。");return false; }
    if (ZoneId.IsNone()) { Reason = TEXT("방송할 구역을 선택하세요");return false; }
    ALBDevice* Speaker = FindDevice(ZoneId, ELBDevice::Speaker);
    USoundBase* Chime = Settings->Chime.Get();
    if (!Speaker || !Chime) { Reason = TEXT("방송 장치 연결 오류");UE_LOG(LogTemp, Error, TEXT("LB_RADIO missing speaker/audio"));return false; }
    if (Cooldown > 0 || RadioRemaining > 0) { Reason = FString::Printf(TEXT("방송 재사용까지 %d초"), FMath::CeilToInt(Cooldown));return false; }
    RadioAudio = PlaySound(Chime, Speaker->GetActorLocation(), .62f);
    if (!bTestMode && !RadioAudio) { Reason = TEXT("방송 재생 실패");return false; }
    PlayingZone = ZoneId;Cooldown = Settings->RadioCooldown;RadioRemaining = 3;BroadcastSerial++;
    if (Enemy)Enemy->Hear(Speaker->InvestigationPoint, 2, GetWorld()->TimeSeconds);
    Notify(Speaker->DisplayName + TEXT(" 방송 중"), 2);
    UE_LOG(LogTemp, Display, TEXT("LB_RADIO serial=%d zone=%s cooldown=%.2f origin=%s"), BroadcastSerial, *ZoneId.ToString(), Cooldown, *Speaker->GetActorLocation().ToString());
    return true;
}
bool ALBDirector::TryBeginExitUnlock(FString& Reason)
{
    if (!bPower) { Reason = TEXT("전력 복구 필요");return false; }
    if (!AllObjectivesComplete()) { Reason = TEXT("현관 개방을 위한 작업이 남아 있다");return false; }
    if (Stage != ELBStage::Ready || !IsGameplay() || !Menu.IsEmpty()) { Reason = TEXT("지금은 개방할 수 없다。");return false; }
    if (!Player || !Cast<ALBDevice>(Player->FocusedActor()) || Cast<ALBDevice>(Player->FocusedActor())->Kind != ELBDevice::ExitConsole) { Reason = TEXT("콘솔을 가까이에서 바라보자。");return false; }
    UnlockProgress = 0;SetStage(ELBStage::Unlocking);return true;
}
void ALBDirector::CancelExitUnlock()
{
    if (Stage != ELBStage::Unlocking)return;
    UnlockProgress = 0;SetStage(ELBStage::Ready);
    if (Player)Player->bInteractHeld = false;
    Notify(TEXT("조작이 중단되었다. 처음부터 다시 시도하자"), 2);
}
void ALBDirector::ConfirmExitOpened()
{
    if (Stage != ELBStage::Unlocking || bExit || bCaptured || bSucceeded)return;
    bExit = true;UnlockProgress = Settings->UnlockTime;SetStage(ELBStage::Escape);EscapeElapsed = 0;RecordedSteps.Reset();
    if (Player)Player->bInteractHeld = false;
    if (RadioAudio)RadioAudio->Stop();RadioRemaining = 0;PlayingZone = NAME_None;
    RefreshWorld();SaveCheckpoint(TEXT("C3"), ExitRespawn, FRotator(0, 180, 0));
    if (Enemy)Enemy->BeginFinalChase();
    // A single console confirmation leaves the chase and its directional footsteps clear.
    PlaySound(AudioPalette && AudioPalette->PuzzleClick ? AudioPalette->PuzzleClick.Get() : Settings->Alarm.Get(),
        ExitRespawn, .85f, false);
    Notify(TEXT("현관 잠금이 풀렸다."), 2);
}
void ALBDirector::ConfirmEscape()
{
    if (Stage != ELBStage::Escape || !bExit || bCaptured || bSucceeded)return;
    bSucceeded = true;SetStage(ELBStage::Ending);ResetAudio();Subtitle.Empty();
    SetThreatStrength(0.f);
    if (AudioPalette) SetAmbience(AudioPalette->OutdoorWind, .24f);
    if (Enemy) { Enemy->State = ELBEnemyState::Stopped;Enemy->SetActorHiddenInGame(true); }
    if (Player)Player->GetCharacterMovement()->StopMovementImmediately();
    EndCameraActor = GetWorld()->SpawnActor<ACameraActor>(EndingCamera, EndingRotation);
    if (auto* Camera = Cast<ACameraActor>(EndCameraActor.Get()))Camera->GetCameraComponent()->SetFieldOfView(70);
    bEndView = false;PlaybackIndex = 0;EndStepTime = 0;
}
void ALBDirector::FinishEnding()
{
    if (Stage != ELBStage::Ending)return;
    ResetAudio();
    SetStage(ELBStage::Complete);SetMenu(TEXT("Complete"));
    if (AudioPalette) StartAudioTrack(AudioPalette->GameClear, .53f, 0.f, true);
}
void ALBDirector::Capture()
{
    if (bCaptured || bSucceeded || !IsEnemyActive() || Grace > 0)return;
    CancelExitUnlock();bCaptured = true;FailureTime = 0;
    SetThreatStrength(0.f);
    if (Enemy)Enemy->State = ELBEnemyState::Stopped;
    if (Menu == TEXT("Puzzle")) CloseModal();
    Player->bInteractHeld = false;
    Player->GetCharacterMovement()->StopMovementImmediately();
    Player->FaceCaptor();
    ResetAudio();PlaySound(EnemyAlert(), Player ? Player->GetActorLocation() : GetActorLocation(), .85f, false);
    UE_LOG(LogTemp, Display, TEXT("LB_CAPTURE checkpoint=%s"), Checkpoint ? *Checkpoint->CheckpointId.ToString() : TEXT("none"));
}
void ALBDirector::SaveCheckpoint(FName Id, FVector Spawn, FRotator Facing)
{
    Checkpoint = NewObject<ULBCheckpoint>(this);Checkpoint->CheckpointId = Id;Checkpoint->Stage = Stage;
    Checkpoint->bPower = bPower;Checkpoint->bExit = bExit;Checkpoint->Solved = Solved;Checkpoint->CompletedEvents = CompletedEvents;
    Checkpoint->PlayerTransform = FTransform(Facing, Spawn);
    Checkpoint->EnemyTransform = FTransform(FRotator(0, 0, 0), Id == TEXT("C3") ? FVector(1830, 400, 0) : EnemyStart);
    if (!UGameplayStatics::SaveGameToSlot(Checkpoint, SaveSlot, 0))Notify(TEXT("체크포인트 저장에 실패했다. 현재 세션에서는 재시작할 수 있다。"), 5);
}
void ALBDirector::RefreshTitleSave()
{
    // Read only on entering the title or selecting Continue, never in the render loop.
    TitleSave = nullptr;
    bSaveFilePresent = UGameplayStatics::DoesSaveGameExist(SaveSlot, 0);
    if (!bSaveFilePresent) return;
    ULBCheckpoint* Loaded = Cast<ULBCheckpoint>(UGameplayStatics::LoadGameFromSlot(SaveSlot, 0));
    if (!Loaded || Loaded->DataVersion != 2 || Loaded->CheckpointId.IsNone()
        || !Loaded->PlayerTransform.IsValid() || !Loaded->EnemyTransform.IsValid()) return;

    // Only these stages have a stable spawn and a way forward after loading.
    const bool bExplore = Loaded->Stage == ELBStage::Explore;
    const bool bEscape = Loaded->Stage == ELBStage::Escape;
    const bool bPowered = Loaded->Stage == ELBStage::Objectives || Loaded->Stage == ELBStage::Ready || bEscape;
    if ((!bExplore && !bPowered) || Loaded->bPower != bPowered || Loaded->bExit != bEscape) return;
    TitleSave = Loaded;
}
bool ALBDirector::ContinueGame()
{
    RefreshTitleSave();
    if (!TitleSave)
    {
        return false;
    }
    Checkpoint = TitleSave;
    RestoreCheckpoint();
    return true;
}
void ALBDirector::RestoreCheckpoint()
{
    if (!Checkpoint)return;
    LoadAudioPalette();
    ResetAudio();UnlockProgress = 0;Cooldown = 0;SelectedZone = NAME_None;ActivePuzzle = NAME_None;
    bCaptured = false;bSucceeded = false;FailureTime = -1;Grace = 1;Toast.Empty();Subtitle.Empty();
    bPower = Checkpoint->bPower;bExit = Checkpoint->bExit;Solved = Checkpoint->Solved;CompletedEvents = Checkpoint->CompletedEvents;
    SetStage(Checkpoint->Stage);
    ObjectiveNoticeRemaining = 0.f;
    if (Player)
    {
        Player->SetActorTransform(Checkpoint->PlayerTransform);Player->ResetTransient();
        if (auto* PC = Cast<APlayerController>(Player->Controller)) { PC->SetControlRotation(Checkpoint->PlayerTransform.Rotator());PC->SetViewTarget(Player); }
    }
    for (ALBDoor* Door : Doors)Door->ResetDoor();
    if (Enemy)Enemy->ResetEnemy(Checkpoint->EnemyTransform, bPower ? ELBEnemyState::Patrol : ELBEnemyState::Inactive);
    RefreshWorld();SetMenu(TEXT(""));ApplyPreferences();
    if (Stage == ELBStage::Escape)
    {
        EscapeElapsed = 0;RecordedSteps.Reset();
        if (Enemy)Enemy->BeginFinalChase();
    }
    SetIndoorAmbience();
}
void ALBDirector::RefreshWorld()
{
    const bool bLightsOn = bPower || Stage == ELBStage::Outside || (Stage == ELBStage::Intro && StageTime < 1);
    for (TActorIterator<ALight> It(GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(TEXT("LB_Power"))) continue;
        ULightComponent* Light = It->GetLightComponent();
        if (!Light) continue;
        // Checkpoints and new games can refresh the same lights repeatedly.
        const float Original = OriginalPowerIntensity.FindOrAdd(Light, Light->Intensity);
        Light->SetIntensity(bPower ? Original * .25f : Original);
        Light->SetVisibility(bLightsOn);
    }
    for (ALBDevice* D : Devices)if (D->Kind == ELBDevice::PowerPuzzle || D->Kind == ELBDevice::MiddlePuzzle)D->SetSolvedVisual(Solved.Contains(D->StableId));
    for (ALBDoor* D : Doors)if (D->bExternal)
    {
        D->bLocked = false;D->SetOpenSilently(Stage == ELBStage::Outside || bExit);D->bLocked = Stage != ELBStage::Outside && !bExit;
    }
}
void ALBDirector::HandlePlayerStep()
{
    if (!Player)return;
    USoundBase* Step = AudioPalette && AudioPalette->PlayerStep ? AudioPalette->PlayerStep.Get() : Settings->Footstep.Get();
    PlaySound(Step, Player->GetActorLocation(), Player->bSprinting ? .9f : .65f, false);
    if (Stage == ELBStage::Escape)RecordedSteps.Add(EscapeElapsed);
    if (Player->bSprinting && Enemy && FVector::Dist2D(Player->GetActorLocation(), Enemy->GetActorLocation()) <= Settings->SprintHearingRange)
        Enemy->Hear(Player->GetActorLocation() - FVector(0, 0, 96), 1, GetWorld()->TimeSeconds);
}
void ALBDirector::PauseMenu()
{
    if (Menu.IsEmpty() && (Stage == ELBStage::Intro || Stage == ELBStage::Ending)) { SkipCinematic();return; }
    if (Menu == TEXT("Note") || Menu == TEXT("Puzzle")) { CloseModal();return; }
    if (Menu == TEXT("Settings") || Menu == TEXT("ConfirmTitle") || Menu == TEXT("ConfirmQuit") || Menu == TEXT("ConfirmNew"))
    {
        SetMenu(ReturnMenu);
        return;
    }
    if (Menu == TEXT("Pause")) { SetMenu(TEXT(""));return; }
    if (Menu.IsEmpty() && !bCaptured && !bSucceeded)SetMenu(TEXT("Pause"));
}
void ALBDirector::CloseModal() { ActivePuzzle = NAME_None;ModalText.Empty();ToastRemaining = 0;SetMenu(TEXT("")); }
void ALBDirector::MenuAction(FName Action)
{
    if (Action == TEXT("New"))
    {
        if (Menu == TEXT("Title") && UGameplayStatics::DoesSaveGameExist(SaveSlot, 0))
        {
            ReturnMenu = Menu;
            SetMenu(TEXT("ConfirmNew"));
        }
        else if (Menu == TEXT("Title") || Menu == TEXT("Complete")) StartNewGame();
        return;
    }
    if (Action == TEXT("StartOver") && Menu == TEXT("ConfirmNew")) { StartNewGame();return; }
    if (Action == TEXT("Continue")) { ContinueGame();return; }
    if (Action == TEXT("Resume")) { SetMenu(TEXT(""));return; }
    if (Action == TEXT("Retry")) { RestoreCheckpoint();return; }
    if (Action == TEXT("Title")) { ResetAudio();SetMenu(TEXT("Title"));return; }
    if (Action == TEXT("AskQuit") && Menu == TEXT("Title")) { ReturnMenu = Menu;SetMenu(TEXT("ConfirmQuit"));return; }
    if (Action == TEXT("AskTitle") && Menu == TEXT("Pause")) { ReturnMenu = Menu;SetMenu(TEXT("ConfirmTitle"));return; }
    if (Action == TEXT("Settings")) { ReturnMenu = Menu;SetMenu(TEXT("Settings"));return; }
    if (Action == TEXT("Back")) { SetMenu(ReturnMenu);return; }
    if (Action == TEXT("Close")) { CloseModal();return; }
    if (Action == TEXT("Solve")) { if (Menu == TEXT("Puzzle") && PrototypePuzzlesEnabled())OnPuzzleSolved(ActivePuzzle);return; }
    if (Menu == TEXT("Puzzle"))
    {
        const FString ActStr = Action.ToString();
        const auto PlayClick = [this]()
        {
            ToastRemaining = 0;
            if (AudioPalette) PlaySound(AudioPalette->PuzzleClick, GetActorLocation(), .72f, false);
        };
        // [P01] 배전실 - 정점 커버 스위치 토글 및 판정
        if (ActivePuzzle == TEXT("P01") && ActStr.StartsWith(TEXT("P01_Node")))
        {
            int32 Idx = FCString::Atoi(*ActStr.Right(1));
            if (Idx >= 0 && Idx < 5)
            {
                PlayClick();
                GPuzzleRuntime.P01_Nodes[Idx] = !GPuzzleRuntime.P01_Nodes[Idx];
                int32 Covered = 0, ActiveCnt = 0;
                for (int32 e = 0; e < 6; ++e)
                    if (GPuzzleRuntime.Powered(e)) Covered++;
                for (int32 n = 0; n < 5; ++n)
                    if (GPuzzleRuntime.P01_Nodes[n]) ActiveCnt++;

                if (Covered == 6 && ActiveCnt <= 2)
                {
                    OnPuzzleSolved(TEXT("P01"));
                }
            }
            return;
        }
        // [MID_A] 자료실 - 0/1 배낭 DP 아이템 선택 및 판정
        if (ActivePuzzle == TEXT("MID_A") && ActStr.StartsWith(TEXT("MIDA_Item")))
        {
            int32 Idx = FCString::Atoi(*ActStr.Right(1));
            if (Idx >= 0 && Idx < 5)
            {
                PlayClick();
                GPuzzleRuntime.MIDA_Selected[Idx] = !GPuzzleRuntime.MIDA_Selected[Idx];
                const FIntPoint Bag = GPuzzleRuntime.BagTotals();
                if (Bag.X <= FLBPuzzleRuntime::Capacity && Bag.Y >= GPuzzleRuntime.MIDA_MaxValue)
                {
                    OnPuzzleSolved(TEXT("MID_A"));
                }
            }
            return;
        }
        // [MID_B] 교실 1 - 백트래킹 경로 이동 및 되돌아가기
        if (ActivePuzzle == TEXT("MID_B"))
        {
            if (ActStr == TEXT("MIDB_Backtrack"))
            {
                PlayClick();
                if (GPuzzleRuntime.MIDB_PathStack.Num() > 1)
                {
                    FIntPoint Popped = GPuzzleRuntime.MIDB_PathStack.Pop();
                    GPuzzleRuntime.MIDB_Visited[Popped.X][Popped.Y] = false;
                }
                return;
            }
            if (ActStr == TEXT("MIDB_Reset"))
            {
                PlayClick();
                GPuzzleRuntime.Reset(TEXT("MID_B"));
                return;
            }
            if (ActStr.StartsWith(TEXT("MIDB_Cell_")))
            {
                int32 R = FCString::Atoi(*ActStr.Mid(10, 1));
                int32 C = FCString::Atoi(*ActStr.Mid(12, 1));
                if (R >= 0 && R < 4 && C >= 0 && C < 4 && GPuzzleRuntime.MIDB_PathStack.Num() > 0)
                {
                    PlayClick();
                    FIntPoint Head = GPuzzleRuntime.MIDB_PathStack.Last();
                    int32 Dist = FMath::Abs(R - Head.X) + FMath::Abs(C - Head.Y);
                    if (Dist != 1) { Notify(TEXT("옆 칸만 연결할 수 있습니다."), 2.f); return; }

                    int32 CellType = GPuzzleRuntime.MIDB_Grid[R][C];
                    if (CellType == 1 || CellType == 2)
                    {
                        Notify(TEXT("끊어진 칸입니다. 우회하세요."), 2.f);
                        return;
                    }
                    if (GPuzzleRuntime.MIDB_Visited[R][C])
                    {
                        if (GPuzzleRuntime.MIDB_PathStack.Num() >= 2 && GPuzzleRuntime.MIDB_PathStack[GPuzzleRuntime.MIDB_PathStack.Num() - 2] == FIntPoint(R, C))
                        {
                            FIntPoint Popped = GPuzzleRuntime.MIDB_PathStack.Pop();
                            GPuzzleRuntime.MIDB_Visited[Popped.X][Popped.Y] = false;
                        }
                        return;
                    }

                    GPuzzleRuntime.MIDB_PathStack.Add(FIntPoint(R, C));
                    GPuzzleRuntime.MIDB_Visited[R][C] = true;

                    if (CellType == 3)
                    {
                        OnPuzzleSolved(TEXT("MID_B"));
                    }
                }
                return;
            }
        }
    }
    if (Action == TEXT("Quit")) { if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))PC->ConsoleCommand(TEXT("quit"));return; }
    const FString A = Action.ToString();const float Direction = A.EndsWith(TEXT("Plus")) ? 1.f : -1.f;
    if (A.StartsWith(TEXT("Volume")))Preferences->Volume += Direction * .1f;
    if (A.StartsWith(TEXT("Brightness")))Preferences->Brightness += Direction * .1f;
    if (A.StartsWith(TEXT("FOV")))Preferences->FOV += Direction * 5;
    if (A.StartsWith(TEXT("Sensitivity")))Preferences->Sensitivity += Direction * .02f;
    if (A == TEXT("Subtitles"))Preferences->bSubtitles = !Preferences->bSubtitles;
    ApplyPreferences(true);
}
FString ALBDirector::Objective() const
{
    switch (Stage)
    {
    case ELBStage::Outside:return TEXT("학교 구관 안으로 들어가자");
    case ELBStage::Intro:return TEXT("닫힌 현관");
    case ELBStage::Explore:return CompletedEvents.Contains(TEXT("PowerClueRead"))
        ? TEXT("배전실에서 전력을 복구하자") : TEXT("교실 1에서 정전의 단서를 찾자");
    case ELBStage::PowerReveal:return TEXT("복도에서 무언가 움직인다");
    case ELBStage::Objectives:
        if (!CompletedEvents.Contains(TEXT("RadioGuideRead")))return TEXT("교무실에서 방송 장치의 사용법을 확인하자");
        {
            TArray<FString> Targets;
            for (FName Id : Settings->RequiredPuzzleIds)
            {
                if (Solved.Contains(Id)) continue;
                if (Id == TEXT("MID_A")) Targets.Add(TEXT("자료실에서 자료 챙기기"));
                else if (Id == TEXT("MID_B")) Targets.Add(TEXT("교실 1에서 회로 연결하기"));
                else if (ALBDevice* Device = FindDevice(Id, ELBDevice::MiddlePuzzle)) Targets.Add(Device->DisplayName);
            }
            return FString::Join(Targets, TEXT("\n"));
        }
    case ELBStage::Ready:return TEXT("방송실에서 현관을 개방하자");
    case ELBStage::Unlocking:return TEXT("E를 계속 누르고 콘솔을 바라보자");
    case ELBStage::Escape:return TEXT("현관으로 탈출하자");
    default:return TEXT("");
    }
}
namespace
{
constexpr float ObjectiveFadeIn = .3f;
constexpr float ObjectiveFadeOut = .6f;
constexpr float ObjectiveNoticeTime = ObjectiveFadeIn + 1.7f + ObjectiveFadeOut;
}

void ALBDirector::UpdateObjectiveNotice()
{
    // Only compare actual objectives, not cinematic captions or the hold-E prompt.
    // A note or one solved puzzle can change the objective without changing stages.
    if (Stage == ELBStage::Intro || Stage == ELBStage::PowerReveal || Stage == ELBStage::Unlocking)
    {
        ObjectiveNoticeRemaining = 0.f;
        return;
    }
    const FString Current = Objective();
    if (Stage == ELBStage::Outside || Current.IsEmpty())
        ObjectiveNoticeRemaining = 0.f;
    else if (Current != LastObjective)
        ObjectiveNoticeRemaining = ObjectiveNoticeTime;
    LastObjective = Current;
}

float ALBDirector::ObjectiveNoticeOpacity() const
{
    if (ObjectiveNoticeRemaining <= 0.f || !Menu.IsEmpty() || bCaptured || bSucceeded) return 0.f;
    return FMath::SmoothStep(0.f, ObjectiveFadeIn, ObjectiveNoticeTime - ObjectiveNoticeRemaining)
        * FMath::SmoothStep(0.f, ObjectiveFadeOut, ObjectiveNoticeRemaining);
}

void ALBDirector::Tick(float DT)
{
    Super::Tick(DT);
    if (!Player) { Player = Cast<ALBPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));if (Player) { Player->Director = this;ApplyPreferences(); } }
    if (!Menu.IsEmpty() && Menu != TEXT("Puzzle"))return;
    if (bCaptured)
    {
        FailureTime += DT;
        if (FailureTime >= 1)SetMenu(TEXT("Failure"));
        return;
    }
    if (Menu.IsEmpty()) ObjectiveNoticeRemaining = FMath::Max(0.f, ObjectiveNoticeRemaining - DT);
    StageTime += DT;Grace = FMath::Max(0.f, Grace - DT);ToastRemaining = FMath::Max(0.f, ToastRemaining - DT);
    Cooldown = FMath::Max(0.f, Cooldown - DT);RadioRemaining = FMath::Max(0.f, RadioRemaining - DT);
    if (RadioRemaining <= 0)PlayingZone = NAME_None;
    AudioVoices.RemoveAll([](const FLBAudioVoice& Voice) {return !Voice.Component.IsValid();});
    if (!Player)return;
    UpdateChaseAudio(DT);
    if (Stage == ELBStage::Outside || Stage == ELBStage::Escape)
    {
        const ELBDevice Kind = Stage == ELBStage::Outside ? ELBDevice::EntranceTrigger : ELBDevice::EscapeTrigger;
        for (ALBDevice* D : Devices)if (D->Kind == Kind)
        {
            FVector Delta = Player->GetActorLocation() - D->GetActorLocation();
            if (FMath::Abs(Delta.X) <= D->TriggerExtent.X && FMath::Abs(Delta.Y) <= D->TriggerExtent.Y && FMath::Abs(Delta.Z) <= D->TriggerExtent.Z)
            {
                if (Kind == ELBDevice::EntranceTrigger)BeginEntrance();else ConfirmEscape();break;
            }
        }
    }
    if (Stage == ELBStage::Intro)
    {
        if (StageTime >= 1 && !bIntroLightsCut)
        {
            bIntroLightsCut = true;
            RefreshWorld();
            if (AudioPalette) PlaySound(AudioPalette->FlashlightSwitch, IntroSpawn, 1.3f, false);
        }
        if (StageTime >= 3 && !bIntroVoicePlayed) { bIntroVoicePlayed = true;PlaySound(Settings->IntroVoice, IntroSpawn, .9f, false); }
        Subtitle = StageTime >= 3 && StageTime < Settings->IntroTime - 1 ? TEXT("[교내 방송] 아직 퇴실하지 않은 학생은 방송실로 오세요。") : TEXT("");
        if (StageTime >= Settings->IntroTime)FinishIntro();
    }
    else if (Stage == ELBStage::PowerReveal && StageTime >= Settings->RevealTime)FinishReveal();
    else if (Stage == ELBStage::Unlocking)
    {
        ALBDevice* Focus = Cast<ALBDevice>(Player->FocusedActor());
        if (!Player->bInteractHeld || !Focus || Focus->Kind != ELBDevice::ExitConsole || !Menu.IsEmpty())CancelExitUnlock();
        else { UnlockProgress += DT;if (UnlockProgress >= Settings->UnlockTime)ConfirmExitOpened(); }
    }
    else if (Stage == ELBStage::Escape)
    {
        EscapeElapsed += DT;
    }
    else if (Stage == ELBStage::Ending)
    {
        if (StageTime >= 1 && !bEndView)
        {
            bEndView = true;
            if (Enemy)
            {
                // Use the actual cinematic camera transform: placed directors can
                // override EndingCamera, so a saved checkpoint may be off-screen.
                const FVector CameraLocation = IsValid(EndCameraActor) ?
                    EndCameraActor->GetActorLocation() : EndingCamera;
                const FVector CameraForward = IsValid(EndCameraActor) ?
                    EndCameraActor->GetActorForwardVector() : EndingRotation.Vector();
                const FVector OriginalEnemyLocation = Enemy->GetActorLocation();
                FVector GuardLocation = OriginalEnemyLocation;
                bool bFoundClearShot = false;
                FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(LBEndingGuardShot), true);
                TraceParams.AddIgnoredActor(this);
                TraceParams.AddIgnoredActor(Enemy);
                if (Player) TraceParams.AddIgnoredActor(Player);

                // Pick the nearest unobstructed point on the camera's sightline.
                // This keeps the guard visible even when the map uses an overridden
                // camera placement, and avoids placing it behind a nearby wall.
                for (const float Distance : { 400.f, 550.f, 750.f, 950.f })
                {
                    const FVector AimPoint = CameraLocation + CameraForward * Distance;
                    FVector Candidate(AimPoint.X, AimPoint.Y, OriginalEnemyLocation.Z);
                    const FVector GuardCenter = Candidate + FVector(0, 0, 150.f);
                    FHitResult Hit;
                    if (!GetWorld()->LineTraceSingleByChannel(Hit, CameraLocation, GuardCenter, ECC_Visibility, TraceParams))
                    {
                        GuardLocation = Candidate;
                        bFoundClearShot = true;
                        break;
                    }
                }
                if (!bFoundClearShot)
                {
                    const FVector AimPoint = CameraLocation + CameraForward * 350.f;
                    GuardLocation = FVector(AimPoint.X, AimPoint.Y, OriginalEnemyLocation.Z);
                }
                Enemy->SetActorLocation(GuardLocation);
                FRotator GuardFacing = (CameraLocation - GuardLocation).Rotation();
                GuardFacing.Pitch = 0.f;GuardFacing.Roll = 0.f;
                Enemy->SetActorRotation(GuardFacing);
                Enemy->State = ELBEnemyState::Stopped;
                Enemy->SetActorHiddenInGame(false);
            }
            if (auto* PC = UGameplayStatics::GetPlayerController(this, 0))PC->SetViewTarget(EndCameraActor);
        }
        if (StageTime >= 1 && StageTime < 5)
        {
            const float Last = RecordedSteps.IsEmpty() ? 0 : RecordedSteps.Last();
            while (PlaybackIndex < RecordedSteps.Num() && RecordedSteps[PlaybackIndex] < Last - 3.7f)++PlaybackIndex;
            float At = PlaybackIndex < RecordedSteps.Num() ? RecordedSteps[PlaybackIndex] - FMath::Max(0.f, Last - 3.7f) : 100.f;
            if (StageTime - 1 >= At) { PlaySound(NextEnemyFootstep(), EndingCamera, 1.2f);++PlaybackIndex; }
            if (RecordedSteps.IsEmpty()) { EndStepTime -= DT;if (EndStepTime <= 0) { PlaySound(NextEnemyFootstep(), EndingCamera, 1.2f);EndStepTime = .5f; } }
        }
        if (StageTime >= Settings->EndingTime)FinishEnding();
    }
}

ALBGameMode::ALBGameMode() { DefaultPawnClass = ALBPlayer::StaticClass();PlayerControllerClass = ALBController::StaticClass();HUDClass = ALBHUD::StaticClass(); }
