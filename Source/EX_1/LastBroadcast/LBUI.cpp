#include "LBFramework.h"
#include "LBGameplayHUD.h"
#include "Camera/CameraComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "Fonts/CompositeFont.h"
#include "UnrealClient.h"
#include "HAL/FileManager.h"
#include "Components/InputComponent.h"
#include "GameFramework/PlayerInput.h"

ALBDirector* ALBController::Director() const { if (const auto* P = Cast<ALBPlayer>(GetPawn()))return P->Director;return nullptr; }
void ALBController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ALBController::EscapeKey).bExecuteWhenPaused = true;
    InputComponent->BindKey(EKeys::Enter, IE_Pressed, this, &ALBController::EnterKey).bExecuteWhenPaused = true;
    InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ALBController::SpaceKey).bExecuteWhenPaused = true;
    for (const FKey& Key : { EKeys::Up, EKeys::Down, EKeys::Left, EKeys::Right })
    {
        for (EInputEvent Event : { IE_Pressed, IE_Repeat })
        {
            FInputKeyBinding Binding(FInputChord(Key), Event);
            Binding.bExecuteWhenPaused = true;
            Binding.KeyDelegate.GetDelegateForManualSet().BindUObject(this, &ALBController::MenuKey, Key);
            InputComponent->KeyBindings.Add(MoveTemp(Binding));
        }
    }
    const FKey ZoneKeys[] = { EKeys::One, EKeys::Two, EKeys::Three };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(ZoneKeys); ++Index)
    {
        FInputKeyBinding Binding(FInputChord(ZoneKeys[Index]), IE_Pressed);
        Binding.KeyDelegate.GetDelegateForManualSet().BindUObject(this, &ALBController::SelectBroadcastZone, Index);
        InputComponent->KeyBindings.Add(MoveTemp(Binding));
    }
#if !UE_BUILD_SHIPPING
    if (PlayerInput)PlayerInput->DebugExecBindings.RemoveAll([](const FKeyBind& Binding) {return Binding.Key == EKeys::F9;});
    InputComponent->BindKey(EKeys::F8, IE_Pressed, this, &ALBController::DebugKey).bExecuteWhenPaused = true;
    InputComponent->BindKey(EKeys::F9, IE_Pressed, this, &ALBController::EnemyDebugKey).bExecuteWhenPaused = true;
#endif
}
void ALBController::EscapeKey() { if (auto* D = Director())D->PauseMenu(); }
void ALBController::MenuKey(FKey Key)
{
    if (ALBDirector* D = Director())
        if (ALBHUD* HUD = Cast<ALBHUD>(GetHUD())) HUD->HandleMenuKey(*D, Key);
}
void ALBController::EnterKey()
{
    if (auto* D = Director())
    {
        if (ALBHUD* HUD = Cast<ALBHUD>(GetHUD()); HUD && HUD->HandleMenuKey(*D, EKeys::Enter)) return;
        if (D->Menu == TEXT("Complete"))D->StartNewGame();
        else if (D->Menu == TEXT("Failure"))D->RestoreCheckpoint();
        else if (D->Menu == TEXT("Note"))D->CloseModal();
        else if (LBGameplayHUD::CanUseBroadcastShortcuts(*D))
        {
            FString Reason;
            if (!D->TryStartBroadcast(D->SelectedZone, Reason)) D->Notify(Reason);
        }
    }
}
void ALBController::SelectBroadcastZone(int32 Index)
{
    ALBDirector* D = Director();
    const auto& Zones = LBGameplayHUD::BroadcastZones();
    if (!D || !Zones.IsValidIndex(Index) || !LBGameplayHUD::CanUseBroadcastShortcuts(*D)) return;
    if (ALBDevice* Control = D->FindDevice(Zones[Index].Id, ELBDevice::ZoneSelect)) D->Use(Control);
}
void ALBController::SpaceKey() { if (auto* D = Director(); D && D->Menu.IsEmpty())D->SkipCinematic(); }
void ALBController::DebugKey()
{
#if !UE_BUILD_SHIPPING
    if (auto* D = Director())D->bDebug = !D->bDebug;
#endif
}
void ALBController::LBStatus()
{
    if (auto* D = Director())UE_LOG(LogTemp, Display, TEXT("LB_STATUS stage=%s power=%d exit=%d solved=%d cooldown=%.3f progress=%.3f enemy_enabled=%d enemy=%s"), *UEnum::GetValueAsString(D->Stage), D->bPower, D->bExit, D->Solved.Num(), D->Cooldown, D->UnlockProgress, D->IsDebugEnemyEnabled(), D->Enemy ? *UEnum::GetValueAsString(D->Enemy->State) : TEXT("none"));
}
void ALBController::EnemyDebugKey()
{
#if !UE_BUILD_SHIPPING
    if (auto* D = Director())if (D->bDebug)D->SetDebugEnemyEnabled(!D->IsDebugEnemyEnabled());
#endif
}
void ALBController::LBEnemy(int32 Enabled)
{
#if !UE_BUILD_SHIPPING
    if (auto* D = Director())
    {
        if (Enabled != 0 && Enabled != 1) { D->Notify(TEXT("사용법: LBEnemy 0 (끄기) / LBEnemy 1 (켜기)"));return; }
        D->SetDebugEnemyEnabled(Enabled == 1);
    }
#endif
}
void ALBController::LBTest()
{
#if !UE_BUILD_SHIPPING
    if (auto* D = Director())D->RunFunctionalTests();
#endif
}
void ALBController::LBSolve(FName PuzzleId)
{
#if !UE_BUILD_SHIPPING
    if (auto* D = Director())if (D->PrototypePuzzlesEnabled())D->OnPuzzleSolved(PuzzleId);
#endif
}
void ALBController::LBTeleport(FName LocationId)
{
#if !UE_BUILD_SHIPPING
    if (auto* D = Director())if (D->Player)
    {
        FVector P = D->IntroSpawn;FRotator R(0, -90, 0);
        if (LocationId == TEXT("power")) { P = FVector(-1730, -850, 96);R.Yaw = 180; }
        if (LocationId == TEXT("radio")) { P = FVector(2350, 960, 96);R.Yaw = -90; }
        if (LocationId == TEXT("archive")) { P = FVector(-1400, 360, 96);R.Yaw = 180; }
        if (LocationId == TEXT("class1")) { P = FVector(360, -1210, 96);R.Yaw = 0; }
        if (LocationId == TEXT("class2")) { P = FVector(1420, -1210, 96);R.Yaw = -90; }
        if (LocationId == TEXT("guide")) { P = FVector(900, -80, 96);R.Yaw = -90; }
        if (LocationId == TEXT("console")) { P = FVector(2630, 1140, 96);R.Yaw = 0; }
        if (LocationId == TEXT("exit")) { P = FVector(1700, 1900, 96);R.Yaw = 90; }
        D->Player->SetActorLocation(P);SetControlRotation(R);
    }
#endif
}
void ALBController::LBPhoto(const FString& Name)
{
#if !UE_BUILD_SHIPPING
    const FString Dir = FPaths::ProjectSavedDir() / TEXT("LastBroadcast/Screenshots");
    IFileManager::Get().MakeDirectory(*Dir, true);
    FScreenshotRequest::RequestScreenshot(Dir / (FPaths::MakeValidFileName(Name) + TEXT(".png")), true, false);
#endif
}
void ALBController::LBWalk(float Seconds)
{
#if !UE_BUILD_SHIPPING
    if (auto* D = Director())if (D->Player)D->Player->DevWalkRemaining = FMath::Clamp(Seconds, 0.f, 10.f);
#endif
}

void ALBHUD::Rect(float X, float Y, float W, float H, FLinearColor C) { DrawRect(C, X * UI, Y * UI, W * UI, H * UI); }
void ALBHUD::Text(const FString& V, float X, float Y, float Size, FLinearColor C) { DrawText(V, C, X * UI, Y * UI, KoreanFont, Size / 48.f * UI, false); }
void ALBHUD::Wrapped(const FString& V, float X, float& Y, float Width, float Size, FLinearColor Color)
{
    FString Line;float Used = 0;
    for (TCHAR Ch : V)
    {
        float Advance = Ch < 128 ? Size * .55f : Size;
        if (Ch == '\n' || Used + Advance > Width) { Text(Line, X, Y, Size, Color);Y += Size * 1.65f;Line.Empty();Used = 0;if (Ch == '\n')continue; }
        Line.AppendChar(Ch);Used += Advance;
    }
    if (!Line.IsEmpty()) { Text(Line, X, Y, Size, Color);Y += Size * 1.65f; }
}
void ALBHUD::DrawHUD()
{
    Super::DrawHUD();if (!Canvas)return;
    const ALBPlayer* OwningPlayer = Cast<ALBPlayer>(GetOwningPawn());
    ALBDirector* D = OwningPlayer ? OwningPlayer->Director.Get() : nullptr;if (!D)return;
    if (!KoreanFont)
    {
        KoreanFont = NewObject<UFont>(this);KoreanFont->FontCacheType = EFontCacheType::Runtime;KoreanFont->LegacyFontSize = 48;
        KoreanFont->GetMutableInternalCompositeFont().DefaultTypeface.Fonts.Emplace(TEXT("Regular"), FPaths::ProjectContentDir() / TEXT("LastBroadcast/Fonts/DroidSansFallback.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    }
    UI = FMath::Max(.5f, Canvas->ClipY / 900.f);float W = Canvas->ClipX / UI, H = 900;
    const FLinearColor Muted(.55f, .65f, .62f), Cream(.86f, .9f, .83f), Green(.48f, .8f, .63f);
    const bool bMenuDrawn = DrawMenu(*D);
    const bool bGameplayHud = D->Menu.IsEmpty() || D->Menu == TEXT("Puzzle");
    if (bGameplayHud && D->Stage != ELBStage::Complete) DrawGameplayHUD(*D);
    if (!bMenuDrawn && D->bCaptured)Rect(0, 0, W, H, FLinearColor(0, 0, 0, D->CaptureFade()));
    if (!bMenuDrawn && D->Stage == ELBStage::Ending && (D->StageTime < 1 || D->StageTime>5))Rect(0, 0, W, H, FLinearColor(0, 0, 0, D->StageTime < 1 ? D->StageTime : FMath::Clamp((D->StageTime - 5) / 2, 0.f, 1.f)));
    if (!bMenuDrawn && (D->Menu == TEXT("Note") || D->Menu == TEXT("Puzzle")))
    {
        Rect(0, 0, W, H, FLinearColor(0, 0, 0, .7f));
        DrawPuzzleOrNote(*D);
    }
    if (!bMenuDrawn && !D->Menu.IsEmpty() && D->Menu != TEXT("Puzzle") && D->ToastRemaining > 0 && !D->Toast.IsEmpty())
    {
        Rect(26, H - 100, FMath::Min(950.f, W - 52), 65, FLinearColor(.01f, .04f, .035f, .98f));
        float Y = H - 88;Wrapped(D->Toast, 42, Y, FMath::Min(918.f, W - 84), 16, Cream);
    }
#if !UE_BUILD_SHIPPING
    if (D->bDebug)
    {
        Rect(W - 510, H - 200, 495, 180, FLinearColor(0, 0, 0, .9f));
        Text(UEnum::GetValueAsString(D->Stage), W - 495, H - 187, 14, Green);
        Text(FString::Printf(TEXT("PWR %d  EXIT %d  SOLVED %d  CD %.2f"), D->bPower, D->bExit, D->Solved.Num(), D->Cooldown), W - 495, H - 159, 14);
        Text(D->IsDebugEnemyEnabled() ? TEXT("적 ON  [F9 끄기]") : TEXT("적 OFF  [F9 켜기]"), W - 495, H - 131, 18, D->IsDebugEnemyEnabled() ? Green : FLinearColor(1, .45f, .2f));
        Text(D->Enemy ? UEnum::GetValueAsString(D->Enemy->State) : TEXT("No enemy"), W - 495, H - 99, 14);
        Text(TEXT("F8 숨기기 · 콘솔 LBEnemy 0 / LBEnemy 1"), W - 495, H - 67, 12, Muted);
        Text(TEXT("적 재활성화 시 1초 유예 · 체크포인트 재시작에도 설정 유지"), W - 495, H - 44, 12, Muted);
    }
    else if (!D->IsDebugEnemyEnabled())
    {
        Rect(W - 300, 112, 275, 42, FLinearColor(0, 0, 0, .9f));
        Text(TEXT("DEBUG · 적 OFF  [F8 설정]"), W - 285, 122, 16, FLinearColor(1, .45f, .2f));
    }
#endif
}
