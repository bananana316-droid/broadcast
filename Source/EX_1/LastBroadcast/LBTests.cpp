#include "LBFramework.h"
#include "Camera/CameraComponent.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerInput.h"

void ALBDirector::RunFunctionalTests()
{
#if !UE_BUILD_SHIPPING
    if(!bTestMode)
    {
        Notify(TEXT("회귀 검증은 별도 -LBFunctionalTest 실행에서만 지원한다。"));return;
    }
    int32 Passed=0,Failed=0;FString Report=TEXT("{\n  \"suite\": \"LastBroadcast.RealMapRegression\",\n  \"checks\": [\n");
    auto Check=[&](const TCHAR* Name,bool bPass)
    {
        UE_LOG(LogTemp,Display,TEXT("LB_CHECK %s %s"),bPass?TEXT("PASS"):TEXT("FAIL"),Name);
        Report+=FString::Printf(TEXT("    {\"name\":\"%s\",\"passed\":%s},\n"),Name,bPass?TEXT("true"):TEXT("false"));
        if(bPass)++Passed;else ++Failed;
    };
    Check(TEXT("map.player_and_enemy_and_settings"),Player&&Enemy&&Settings);
    if(!Player||!Enemy||!Settings){FPlatformMisc::RequestExitWithStatus(false,1);return;}
    auto ResetMid=[&]()
    {
        StartNewGame();BeginEntrance();StageTime=1.1f;SkipCinematic();OnPuzzleSolved(TEXT("P01"));Tick(Settings->RevealTime+.01f);
    };
    auto AimAtConsole=[&]()
    {
        Player->SetActorLocation(FVector(2630,1140,96));Player->SetActorRotation(FRotator::ZeroRotator);
        if(Player->Controller)Player->Controller->SetControlRotation(FRotator::ZeroRotator);
        Player->GetFirstPersonCameraComponent()->SetWorldRotation(FRotator::ZeroRotator);
    };
    auto CompleteMid=[&](){OnPuzzleSolved(TEXT("MID_A"));OnPuzzleSolved(TEXT("MID_B"));};
    auto OpenExit=[&](){AimAtConsole();Player->InteractPressed();Tick(Settings->UnlockTime+.01f);};

    StartNewGame();BeginEntrance();Tick(1.1f);float Before=StageTime;BeginEntrance();
    Check(TEXT("01.entrance_fires_once"),Stage==ELBStage::Intro&&FMath::IsNearlyEqual(Before,StageTime));
    SkipCinematic();
    Check(TEXT("02.skip_commits_locked_entrance_and_C0"),Stage==ELBStage::Explore&&Checkpoint&&Checkpoint->CheckpointId==TEXT("C0")&&CompletedEvents.Contains(TEXT("Intro")));
    FString Reason;
    bool bStarted=TryStartBroadcast(TEXT("Z01"),Reason);Use(FindDevice(TEXT("MID_A"),ELBDevice::MiddlePuzzle));
    Check(TEXT("03.power_gate_rejects_devices_without_spending_cooldown"),!bStarted&&Cooldown==0&&Solved.IsEmpty());
    OnPuzzleSolved(TEXT("P01"));Tick(.8f);Before=StageTime;OnPuzzleSolved(TEXT("P01"));
    Check(TEXT("04.power_success_is_idempotent"),bPower&&Solved.Num()==1&&Stage==ELBStage::PowerReveal&&FMath::IsNearlyEqual(Before,StageTime));
    Tick(Settings->RevealTime);Check(TEXT("04b.reveal_finishes_in_C1"),Stage==ELBStage::Objectives&&Checkpoint->CheckpointId==TEXT("C1"));
    bStarted=TryStartBroadcast(TEXT("Z01"),Reason);bool bUnlocked=TryBeginExitUnlock(Reason);
    Check(TEXT("05.radio_available_before_exit_objectives"),bStarted&&!bUnlocked&&!bExit);
    int32 Serial=BroadcastSerial;FName Frozen=PlayingZone;
    SelectedZone=TEXT("Z02");bool bOther1=TryStartBroadcast(TEXT("Z02"),Reason);bool bOther2=TryStartBroadcast(TEXT("Z03"),Reason);
    Check(TEXT("06.shared_cooldown_and_frozen_broadcast_target"),!bOther1&&!bOther2&&BroadcastSerial==Serial&&PlayingZone==Frozen&&Cooldown==Settings->RadioCooldown);
    for(FName Zone:{FName(TEXT("Z01")),FName(TEXT("Z02")),FName(TEXT("Z03"))})
    {
        Tick(Settings->RadioCooldown+.01f);ALBDevice* Speaker=FindDevice(Zone,ELBDevice::Speaker);
        Enemy->ResetEnemy(FTransform(FRotator::ZeroRotator,EnemyStart),ELBEnemyState::Patrol);
        bStarted=TryStartBroadcast(Zone,Reason);
        Check(*(TEXT("07.speaker_origin.")+Zone.ToString()),Speaker&&bStarted&&PlayingZone==Zone&&Enemy->Target.Equals(Speaker->InvestigationPoint,.1f));
    }
    ResetMid();Player->SetActorLocation(FVector(1830,-420,96));Enemy->ResetEnemy(FTransform(FRotator(0,0,0),FVector(1500,-420,0)),ELBEnemyState::Patrol);Enemy->Tick(.01f);
    Check(TEXT("08a.actual_sight_enters_chase"),Enemy->HasSight()&&Enemy->State==ELBEnemyState::Chase);
    FVector Visual=Enemy->Target;TryStartBroadcast(TEXT("Z01"),Reason);
    Check(TEXT("08b.visual_priority_survives_broadcast"),Enemy->State==ELBEnemyState::Chase&&Enemy->Target.Equals(Visual,.1f));
    float CD=Cooldown;PauseMenu();Tick(9.f);
    Check(TEXT("09.pause_freezes_cooldown"),UGameplayStatics::IsGamePaused(this)&&FMath::IsNearlyEqual(CD,Cooldown));
    PauseMenu();Check(TEXT("09b.resume_preserves_cooldown"),!UGameplayStatics::IsGamePaused(this)&&FMath::IsNearlyEqual(CD,Cooldown));
    ResetMid();CompleteMid();AimAtConsole();
    Check(TEXT("10a.console_is_reachable_by_real_focus_trace"),Player->FocusedActor()==FindDevice(TEXT("EXIT_CONSOLE"),ELBDevice::ExitConsole));
    Player->InteractPressed();Tick(2.f);Player->InteractReleased();
    Check(TEXT("10b.release_resets_all_unlock_progress"),Stage==ELBStage::Ready&&UnlockProgress==0);
    Player->InteractPressed();Tick(.5f);Player->GetFirstPersonCameraComponent()->SetWorldRotation(FRotator(0,180,0));Tick(.1f);
    Check(TEXT("10c.look_away_cancels_unlock"),Stage==ELBStage::Ready&&UnlockProgress==0);
    AimAtConsole();Player->InteractPressed();Tick(.5f);PauseMenu();PauseMenu();Tick(1.f);
    Check(TEXT("11.pause_requires_new_interact_press"),Stage==ELBStage::Ready&&UnlockProgress==0&&!Player->bInteractHeld);
    const FVector EnemyBeforeOpen=Enemy->GetActorLocation();
    OpenExit();ULBCheckpoint* ExitCheckpoint=Checkpoint;ConfirmExitOpened();
    Check(TEXT("12.exit_unlock_commits_once_and_saves_C3"),Stage==ELBStage::Escape&&bExit&&Checkpoint==ExitCheckpoint&&Checkpoint->CheckpointId==TEXT("C3"));
    bool bClosed=false;for(ALBDoor* Door:Doors)if(Door->bExternal)bClosed=Door->bLocked||!Door->bOpen;
    Check(TEXT("12b.external_door_is_physically_open_and_unlocked"),!bClosed);
    Check(TEXT("22.exit_immediately_locks_player_target_without_relocation"),Enemy->State==ELBEnemyState::FinalChase&&Enemy->Target.Equals(Player->GetActorLocation(),.1f)&&Enemy->GetActorLocation().Equals(EnemyBeforeOpen,.1f));
    const FVector BeforeImmediateMove=Enemy->GetActorLocation();
    for(int I=0;I<5;++I)Enemy->Tick(.05f);
    Check(TEXT("22b.final_chase_starts_without_discovery_wait"),FVector::Dist2D(BeforeImmediateMove,Enemy->GetActorLocation())>1);
    const FVector PlayerTarget=Enemy->Target;
    Enemy->Hear(FVector(-1450,900,0),99,GetWorld()->TimeSeconds+1000.f);
    Check(TEXT("23.final_chase_ignores_new_hearing_stimuli"),Enemy->State==ELBEnemyState::FinalChase&&Enemy->Target.Equals(PlayerTarget,.1f));
    bool bEscapeRadio=TryStartBroadcast(TEXT("Z03"),Reason);
    Check(TEXT("23b.escape_radio_cannot_redirect_enemy"),!bEscapeRadio&&Enemy->State==ELBEnemyState::FinalChase);
    Player->SetActorLocation(FVector(1420,-1210,96));
    Enemy->ResetEnemy(FTransform(FRotator(0,90,0),FVector(-1820,1220,0)),ELBEnemyState::Patrol);
    Enemy->Tick(.1f);
    Check(TEXT("24.final_chase_updates_unseen_player_position"),!Enemy->HasSight()&&Enemy->State==ELBEnemyState::FinalChase&&Enemy->Target.Equals(Player->GetActorLocation(),.1f));
    // Keep the player out of sight for the entire nine seconds, even at the
    // faster escape speed. Check the target and state on every simulated tick.
    bool bTrackedUnseen = true;
    for(int I=0;I<90;++I)
    {
        if (FVector::Dist2D(Enemy->GetActorLocation(), Player->GetActorLocation()) < Settings->SightRange + 150.f)
            Player->SetActorLocation(Player->GetActorLocation().X > 0 ? FVector(-1820,1220,96) : FVector(1420,-1210,96));
        Enemy->Tick(.1f);
        bTrackedUnseen &= !bCaptured && !Enemy->bSeesPlayer && Enemy->State==ELBEnemyState::FinalChase
            && Enemy->Target.Equals(Player->GetActorLocation(),.1f) && GetThreatStrength()>0.f;
    }
    Check(TEXT("24b.lost_sight_never_returns_final_chase_to_search_or_patrol"),bTrackedUnseen);
    RestoreCheckpoint();Grace=0;
    Enemy->SetActorLocation(FVector(590,-1000,0));Player->SetActorLocation(FVector(640,-1000,96));Enemy->Tick(.01f);
    Check(TEXT("25.final_chase_cannot_capture_through_partition_wall"),!bCaptured&&Enemy->State==ELBEnemyState::FinalChase);
    const FVector RunStart(385,-420,0);
    Player->SetActorLocation(FVector(810,-420,96));
    Enemy->ResetEnemy(FTransform(FRotator::ZeroRotator,RunStart),ELBEnemyState::Patrol);
    Enemy->Tick(.05f);
    Check(TEXT("25b.double_escape_speed"),FMath::IsNearlyEqual(FVector::Dist2D(RunStart,Enemy->GetActorLocation()),2.0*Settings->ChaseSpeed*.05, .01));
    ResetMid();
    Player->SetActorLocation(FVector(810,-420,96));
    Enemy->ResetEnemy(FTransform(FRotator::ZeroRotator,RunStart),ELBEnemyState::Chase);
    Enemy->Tick(.05f);
    Check(TEXT("25c.normal_speed_and_detection"),FMath::IsNearlyEqual(FVector::Dist2D(RunStart,Enemy->GetActorLocation()),Settings->ChaseSpeed*.05,.01)&&GetThreatStrength()==1.f);
    Player->Controller->SetControlRotation(FRotator::ZeroRotator);
    Enemy->SetActorLocation(FVector(757,-420,0));Enemy->Tick(.01f);
    FMinimalViewInfo CaughtView;
    Player->CalcCamera(.01f,CaughtView);
    Check(TEXT("25d.rear_capture_turns_camera"),bCaptured&&CaughtView.Rotation.Vector().X<-.8&&GetThreatStrength()==0.f);
    ResetMid();OnPuzzleSolved(TEXT("MID_A"));Capture();Tick(1.1f);RestoreCheckpoint();
    Check(TEXT("13.partial_objectives_survive_capture"),Stage==ELBStage::Objectives&&bPower&&Solved.Contains(TEXT("MID_A"))&&!Solved.Contains(TEXT("MID_B"))&&Cooldown==0&&!bCaptured);
    Grace=0;OnPuzzleSolved(TEXT("MID_B"));OpenExit();Capture();Tick(1.1f);RestoreCheckpoint();
    Check(TEXT("14.final_capture_restores_open_exit_without_repeating_puzzles"),Stage==ELBStage::Escape&&bExit&&AllObjectivesComplete()&&Grace>0&&Enemy->State==ELBEnemyState::FinalChase&&Enemy->Target.Equals(Player->GetActorLocation(),.1f));
    const FVector BeforeGrace=Enemy->GetActorLocation();Enemy->Tick(.25f);
    Check(TEXT("14b.final_retry_keeps_one_second_grace"),Enemy->GetActorLocation().Equals(BeforeGrace,.1f));
    Tick(1.01f);for(int I=0;I<5;++I)Enemy->Tick(.05f);
    Check(TEXT("14c.final_retry_resumes_player_chase_after_grace"),Enemy->State==ELBEnemyState::FinalChase&&FVector::Dist2D(BeforeGrace,Enemy->GetActorLocation())>1);
    Player->SetActorLocation(FVector(1700,1760,96));Tick(.1f);
    Check(TEXT("15.inside_entrance_is_not_escape"),Stage==ELBStage::Escape&&!bSucceeded);
    Player->SetActorLocation(FVector(1700,2140,96));Tick(.1f);Capture();
    Check(TEXT("16.escape_result_wins_over_late_capture"),bSucceeded&&!bCaptured&&Stage==ELBStage::Ending);
    Tick(Settings->EndingTime+.1f);Check(TEXT("16b.ending_reaches_completion"),Stage==ELBStage::Complete&&Menu==TEXT("Complete"));

    bool OriginalPrototype=Settings->bEnablePrototypePuzzles,OriginalReady=Settings->bPuzzleContentReady;
    TArray<FName> OriginalRequired=Settings->RequiredPuzzleIds;
    Settings->bEnablePrototypePuzzles=false;Settings->bPuzzleContentReady=false;Settings->RequiredPuzzleIds.Reset();
    Check(TEXT("17.empty_unconfigured_puzzle_list_never_auto_completes"),!AllObjectivesComplete());
    Settings->bEnablePrototypePuzzles=OriginalPrototype;Settings->bPuzzleContentReady=OriginalReady;Settings->RequiredPuzzleIds=OriginalRequired;
    ResetMid();Player->SetActorLocation(FVector(1700,2180,96));
    for(FName Zone:{FName(TEXT("Z01")),FName(TEXT("Z02")),FName(TEXT("Z03"))})
    {
        ALBDevice* Speaker=FindDevice(Zone,ELBDevice::Speaker);
        Enemy->ResetEnemy(FTransform(FRotator(0,-90,0),FVector(1830,1220,0)),ELBEnemyState::Investigate);
        bool bRoute=Speaker&&Enemy->FindRoute(Speaker->InvestigationPoint);
        Check(*(TEXT("18.route_exists.")+Zone.ToString()),bRoute);
        if(Speaker)
        {
            Enemy->Target=Speaker->InvestigationPoint;Enemy->State=ELBEnemyState::Investigate;
            for(int I=0;I<1800&&FVector::Dist2D(Enemy->GetActorLocation(),Speaker->InvestigationPoint)>60;++I)Enemy->Tick(.05f);
            Check(*(TEXT("19.enemy_physically_reaches_room.")+Zone.ToString()),FVector::Dist2D(Enemy->GetActorLocation(),Speaker->InvestigationPoint)<=60);
        }
    }
    // Actual wall and closed-door visibility checks in the classroom boundary.
    ResetMid();Player->SetActorLocation(FVector(300,-720,96));Enemy->ResetEnemy(FTransform(FRotator(0,-90,0),FVector(300,-430,0)),ELBEnemyState::Patrol);
    ALBDoor* SightDoor=nullptr;for(ALBDoor* Door:Doors)if(Door->DoorId==TEXT("D_C1_B"))SightDoor=Door;
    if(SightDoor)
    {
        SightDoor->SetOpen(false,true);
        GetWorld()->SendAllEndOfFrameUpdates();
        UE_LOG(LogTemp,Display,TEXT("LB_DOOR_PROBE world=%s rotation=%s scale=%s collision=%d visibility=%d"),*SightDoor->Leaf->GetComponentLocation().ToString(),*SightDoor->Leaf->GetComponentRotation().ToString(),*SightDoor->Leaf->GetComponentScale().ToString(),(int32)SightDoor->Leaf->GetCollisionEnabled(),(int32)SightDoor->Leaf->GetCollisionResponseToChannel(ECC_Visibility));
        Check(TEXT("20.closed_door_blocks_sight"),!Enemy->HasSight());
        SightDoor->SetOpen(true,true);Check(TEXT("20b.open_door_allows_sight"),Enemy->HasSight());
    }
    ResetMid();OnPuzzleSolved(TEXT("MID_A"));ULBCheckpoint* Saved=Checkpoint;Checkpoint=nullptr;ContinueGame();
    Check(TEXT("21.disk_checkpoint_round_trip"),Checkpoint&&Checkpoint!=Saved&&Solved.Contains(TEXT("MID_A"))&&bPower);

    // Debug suppression must survive every normal activation path, without
    // bypassing progression gates or changing the saved gameplay state.
    bDebug=false;SetDebugEnemyEnabled(false);
    Check(TEXT("26.enemy_toggle_requires_debug_mode"),IsDebugEnemyEnabled());
    bDebug=true;SetDebugEnemyEnabled(false);
    const FVector DisabledLocation=Enemy->GetActorLocation(),DisabledTarget=Enemy->Target;
    Player->SetActorLocation(DisabledLocation+FVector(0,0,96));Grace=0;
    Enemy->Hear(FVector(1900,1200,0),99,GetWorld()->TimeSeconds+1000);
    Enemy->Tick(10.f);Capture();
    Check(TEXT("27.disabled_enemy_cannot_move_see_hear_or_capture"),!IsEnemyActive()&&!bCaptured&&!Enemy->HasSight()&&Enemy->State==ELBEnemyState::Inactive&&Enemy->IsHidden()&&!Enemy->GetActorEnableCollision()&&Enemy->GetRoute().IsEmpty()&&Enemy->GetActorLocation().Equals(DisabledLocation,.1f)&&Enemy->Target.Equals(DisabledTarget,.1f));
    ALBController* DebugController=Cast<ALBController>(Player->Controller);
    Check(TEXT("28b.engine_exec_bindings_cannot_consume_enemy_toggle_key"),DebugController&&DebugController->PlayerInput&&!DebugController->PlayerInput->DebugExecBindings.ContainsByPredicate([](const FKeyBind& Binding){return Binding.Key==EKeys::F9;}));
    bDebug=false;
    if(DebugController){DebugController->EnemyDebugKey();DebugController->LBEnemy(1);}
    Check(TEXT("28.hidden_debug_panel_blocks_key_and_console_changes"),DebugController&&!IsDebugEnemyEnabled());
    bDebug=true;SetMenu(TEXT("Pause"));
    if(DebugController)DebugController->EnemyDebugKey();
    Check(TEXT("29.toggle_works_while_paused_without_resuming_game"),IsDebugEnemyEnabled()&&UGameplayStatics::IsGamePaused(this)&&Menu==TEXT("Pause")&&Grace>=1.f);
    if(DebugController)DebugController->LBEnemy(0);
    Check(TEXT("29b.console_can_disable_while_paused"),!IsDebugEnemyEnabled()&&UGameplayStatics::IsGamePaused(this));
    if(DebugController)DebugController->LBEnemy(2);
    Check(TEXT("29c.invalid_console_value_keeps_current_state"),!IsDebugEnemyEnabled());

    StartNewGame();BeginEntrance();StageTime=1.1f;SkipCinematic();OnPuzzleSolved(TEXT("P01"));
    Check(TEXT("30.power_reveal_respects_enemy_off"),bPower&&Stage==ELBStage::PowerReveal&&!IsDebugEnemyEnabled()&&Enemy->IsHidden());
    Tick(Settings->RevealTime+.01f);
    Check(TEXT("30b.reveal_completion_cannot_reactivate_disabled_enemy"),Stage==ELBStage::Objectives&&Checkpoint->CheckpointId==TEXT("C1")&&Enemy->State==ELBEnemyState::Inactive&&Enemy->IsHidden());
    bool bAllDebugBroadcasts=true;
    for(FName Zone:{FName(TEXT("Z01")),FName(TEXT("Z02")),FName(TEXT("Z03"))})
    {
        bAllDebugBroadcasts=TryStartBroadcast(Zone,Reason)&&bAllDebugBroadcasts;
        Tick(1.f);bAllDebugBroadcasts=bAllDebugBroadcasts&&Cooldown>0&&Cooldown<Settings->RadioCooldown;
        Tick(Settings->RadioCooldown);
    }
    Check(TEXT("31.all_broadcast_zones_and_cooldown_work_with_enemy_off"),bAllDebugBroadcasts&&!IsDebugEnemyEnabled()&&Enemy->State==ELBEnemyState::Inactive&&Enemy->IsHidden());
    CompleteMid();OpenExit();Enemy->Tick(.1f);
    Check(TEXT("32.exit_opens_without_reactivating_disabled_enemy"),bExit&&AllObjectivesComplete()&&Stage==ELBStage::Escape&&Checkpoint->CheckpointId==TEXT("C3")&&Enemy->State==ELBEnemyState::Inactive&&Enemy->IsHidden());
    RestoreCheckpoint();
    Check(TEXT("33.C3_retry_preserves_enemy_off"),Stage==ELBStage::Escape&&bExit&&!IsDebugEnemyEnabled()&&Enemy->State==ELBEnemyState::Inactive&&Enemy->IsHidden());
    Checkpoint=nullptr;const bool bDebugContinued=ContinueGame();
    Check(TEXT("33b.disk_continue_preserves_session_override"),bDebugContinued&&Stage==ELBStage::Escape&&!IsDebugEnemyEnabled()&&Enemy->IsHidden());
    const FVector BeforeDebugResume=Enemy->GetActorLocation();
    if(DebugController)DebugController->LBEnemy(1);
    Enemy->Tick(.25f);
    Check(TEXT("34.reenable_final_chase_keeps_position_and_grants_grace"),IsDebugEnemyEnabled()&&Enemy->State==ELBEnemyState::FinalChase&&!Enemy->IsHidden()&&Enemy->GetActorEnableCollision()&&Enemy->Target.Equals(Player->GetActorLocation(),.1f)&&Grace>=1.f&&Enemy->GetActorLocation().Equals(BeforeDebugResume,.1f));
    Tick(1.01f);for(int I=0;I<5;++I)Enemy->Tick(.05f);
    Check(TEXT("34b.reenabled_final_chase_moves_after_grace"),Enemy->State==ELBEnemyState::FinalChase&&FVector::Dist2D(BeforeDebugResume,Enemy->GetActorLocation())>1);
    SetDebugEnemyEnabled(false);Player->SetActorLocation(FVector(1700,2140,96));Tick(.1f);Capture();
    Check(TEXT("35.enemy_off_run_reaches_escape_ending"),bSucceeded&&!bCaptured&&Stage==ELBStage::Ending);
    SetDebugEnemyEnabled(true);Enemy->Tick(.1f);
    Check(TEXT("35b.reenabling_after_success_does_not_resurrect_enemy"),Enemy->IsHidden()&&!IsEnemyActive()&&!bCaptured);
    Tick(Settings->EndingTime+.1f);
    Check(TEXT("35c.enemy_off_run_reaches_complete_menu"),Stage==ELBStage::Complete&&Menu==TEXT("Complete"));
    SetDebugEnemyEnabled(false);StartNewGame();
    Check(TEXT("36.new_game_preserves_session_override"),Stage==ELBStage::Outside&&!IsDebugEnemyEnabled()&&Enemy->IsHidden());
    SetDebugEnemyEnabled(true);
    Check(TEXT("36b.reenable_before_power_does_not_spawn_enemy_early"),IsDebugEnemyEnabled()&&!IsEnemyActive()&&Enemy->State==ELBEnemyState::Inactive&&Enemy->IsHidden());
    ResetMid();const FVector BeforeNormalResume=Enemy->GetActorLocation();
    SetDebugEnemyEnabled(false);SetDebugEnemyEnabled(true);
    Check(TEXT("37.normal_reenable_resumes_patrol_at_current_position"),Enemy->State==ELBEnemyState::Patrol&&!Enemy->IsHidden()&&Enemy->GetActorLocation().Equals(BeforeNormalResume,.1f)&&Grace>=1.f);
    Grace=0;Capture();SetDebugEnemyEnabled(false);SetDebugEnemyEnabled(true);
    Check(TEXT("38.reenable_cannot_cancel_captured_result"),bCaptured&&!IsEnemyActive()&&Enemy->IsHidden());
    bDebug=false;

    // Exercise the same title transitions as keyboard and mouse input, using only the automation slot.
    ResetMid();
    MenuAction(TEXT("Title"));
    MenuAction(TEXT("New"));
    Check(TEXT("39.new_game_protects_an_existing_save"),Menu==TEXT("ConfirmNew")&&UGameplayStatics::IsGamePaused(this));
    PauseMenu();
    Check(TEXT("39b.cancel_new_game_returns_to_title"),Menu==TEXT("Title")&&UGameplayStatics::IsGamePaused(this));
    Check(TEXT("39c.continue_restores_power_checkpoint"),ContinueGame()&&Checkpoint&&Checkpoint->CheckpointId==TEXT("C1")
        &&Stage==ELBStage::Objectives&&bPower&&!bExit&&Menu.IsEmpty()&&!UGameplayStatics::IsGamePaused(this));
    CompleteMid();
    MenuAction(TEXT("Title"));
    Check(TEXT("40.continue_ready_checkpoint"),ContinueGame()&&Stage==ELBStage::Ready&&AllObjectivesComplete());
    OpenExit();
    PauseMenu();
    MenuAction(TEXT("AskTitle"));
    MenuAction(TEXT("Title"));
    Check(TEXT("41.continue_escape_with_pursuit"),ContinueGame()&&Stage==ELBStage::Escape&&bExit
        &&Enemy->State==ELBEnemyState::FinalChase&&Grace>0&&Menu.IsEmpty());
    MenuAction(TEXT("Title"));
    ULBCheckpoint* InvalidSave=NewObject<ULBCheckpoint>(this);
    InvalidSave->CheckpointId=TEXT("C3");
    InvalidSave->Stage=ELBStage::Escape;
    const bool bWroteInvalid=UGameplayStatics::SaveGameToSlot(InvalidSave,SaveSlot,0);
    Check(TEXT("42.refuse_escape_checkpoint_with_locked_exit"),bWroteInvalid&&!ContinueGame()
        &&Menu==TEXT("Title")&&UGameplayStatics::IsGamePaused(this));
    UGameplayStatics::DeleteGameInSlot(SaveSlot,0);
    MenuAction(TEXT("Title"));
    MenuAction(TEXT("New"));
    Check(TEXT("43.fresh_game_does_not_prompt"),Menu.IsEmpty()&&Stage==ELBStage::Outside&&!UGameplayStatics::IsGamePaused(this));

    // Walk the actual escape route, including the first off-grid turn by each
    // doorway. A path array alone does not show whether the guard can move.
    auto CanFinishChase = [&](FVector From, FVector To, float Step)
    {
        ResetMid();
        CompleteMid();
        OpenExit();
        if (!bExit || Stage != ELBStage::Escape) return false;
        Player->SetActorLocation(To + FVector(0,0,96));
        Enemy->ResetEnemy(FTransform(FRotator::ZeroRotator, From), ELBEnemyState::Patrol);
        float Still = 0.f;
        for (float T = 0; T < 30.f && !bCaptured; T += Step)
        {
            const FVector Old = Enemy->GetActorLocation();
            Enemy->Tick(Step);
            const FVector Now = Enemy->GetActorLocation();
            if (!Now.Equals(Old, .01f) && !Enemy->ClearPath(Old, Now)) return false;
            Still = Now.Equals(Old, .01f) ? Still + Step : 0.f;
            if (Still > 1.25f) return false;
        }
        return bCaptured && FVector::Dist2D(Enemy->GetActorLocation(), To) < 57;
    };
    Check(TEXT("44.chase_turns_into_office"), CanFinishChase(FVector(-300,-420,0), FVector(900,0,0), .05f));
    Check(TEXT("45.chase_crosses_archive_south_door"), CanFinishChase(FVector(2110,1010,0), FVector(-1450,900,0), .05f));
    Check(TEXT("46.chase_reaches_player_beside_wall"), CanFinishChase(FVector(-300,-420,0), FVector(-1955,-420,0), 1.f / 60.f));
    Check(TEXT("47.chase_through_entrance_at_long_frame"), CanFinishChase(FVector(-300,-420,0), FVector(1700,1750,0), .1f));

    ResetMid();
    Player->SetActorLocation(FVector(1700,2180,96));
    Enemy->ResetEnemy(FTransform(FRotator::ZeroRotator, EnemyStart), ELBEnemyState::Patrol);
    TArray<FVector> Pending = Enemy->PatrolPoints;
    for (int32 Frame = 0; Frame < 3200 && !Pending.IsEmpty(); ++Frame)
    {
        Enemy->Tick(.05f);
        Pending.RemoveAll([&](const FVector& Point) { return FVector::DistSquared2D(Point, Enemy->GetActorLocation()) < 45 * 45; });
    }
    Check(TEXT("48.patrol_visits_entire_circuit"), !Enemy->PatrolPoints.IsEmpty() && Pending.IsEmpty() && !bCaptured);
    Check(TEXT("49.locked_exit_rejects_direct_route"), !Enemy->FindRoute(Player->GetActorLocation()));
    if (SightDoor)
    {
        SightDoor->SetOpen(false, true);
        Check(TEXT("50.closed_door_still_blocks_capture"), !Enemy->ClearPath(FVector(300,-574,0), FVector(300,-626,0), true));
    }
    // Standing flush against the inside of the locked entrance must not grant
    // immunity. A pursuer can still reach the player from the same hallway.
    Player->SetActorLocation(FVector(1700,1959,96));
    Enemy->ResetEnemy(FTransform(FRotator(0,90,0), FVector(1700,1660,0)), ELBEnemyState::Patrol);
    for (int32 Frame = 0; Frame < 100 && !bCaptured; ++Frame) Enemy->Tick(.05f);
    Check(TEXT("51.chase_reaches_inside_of_locked_exit"), bCaptured && !bExit && Enemy->GetActorLocation().Y < 2000);
    UGameplayStatics::DeleteGameInSlot(SaveSlot,0);
    Report.RemoveFromEnd(TEXT(",\n"));Report+=FString::Printf(TEXT("\n  ],\n  \"passed\":%d,\n  \"failed\":%d\n}\n"),Passed,Failed);
    FString Dir=FPaths::ProjectSavedDir()/TEXT("LastBroadcast");IFileManager::Get().MakeDirectory(*Dir,true);
    FFileHelper::SaveStringToFile(Report,*(Dir/TEXT("functional_report.json")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp,Display,TEXT("LB_TESTS_COMPLETE passed=%d failed=%d"),Passed,Failed);
    FPlatformMisc::RequestExitWithStatus(false,Failed?1:0);
#endif
}
