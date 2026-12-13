#include "LBFramework.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

namespace
{
constexpr float ChaseGain = .16f;
constexpr float ChaseFadeSeconds = .35f;
}

void ALBDirector::LoadAudioPalette()
{
    if (AudioPalette) return;
    AudioPalette = LoadObject<ULBAudioPalette>(nullptr,
        TEXT("/Game/LastBroadcast/Audio/Provided/DA_AudioPalette.DA_AudioPalette"));
    if (!AudioPalette)
    {
        UE_LOG(LogTemp, Error, TEXT("LB_AUDIO Could not load DA_AudioPalette. Check LastBroadcast/Audio/Provided."));
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("LB_AUDIO %s steps=%s enemy_steps=%d door=%s lure=%s chase=%s opening=%s"),
        *GetNameSafe(AudioPalette), *GetNameSafe(AudioPalette->PlayerStep), AudioPalette->EnemySteps.Num(),
        *GetNameSafe(AudioPalette->WoodenDoor), *GetNameSafe(AudioPalette->RadioLure),
        *GetNameSafe(AudioPalette->ChaseLoop), *GetNameSafe(AudioPalette->OpeningAtmosphere));
}

UAudioComponent* ALBDirector::StartAudioTrack(USoundBase* Sound, float Gain, float FadeSeconds, bool bUiSound)
{
    if (!Sound || bTestMode || !Preferences) return nullptr;
    UAudioComponent* Track = UGameplayStatics::CreateSound2D(this, Sound, Preferences->Volume * Gain);
    if (!Track) return nullptr;
    Track->bIsUISound = bUiSound;
    AudioVoices.Add(FLBAudioVoice{Track, Gain});
    if (FadeSeconds > 0) Track->FadeIn(FadeSeconds, 1.f);
    else Track->Play();
    return Track;
}

void ALBDirector::FadeAudioTrack(TObjectPtr<UAudioComponent>& Track, float Seconds)
{
    if (IsValid(Track) && Track->IsPlaying()) Track->FadeOut(Seconds, 0.f);
    Track = nullptr;
}

void ALBDirector::SetAmbience(USoundBase* Sound, float Gain)
{
    FadeAudioTrack(AmbientAudio, .65f);
    AmbientAudio = StartAudioTrack(Sound, Gain, .65f);
}

void ALBDirector::UpdateChaseAudio(float DeltaSeconds)
{
    if (bTestMode || !AudioPalette || !AudioPalette->ChaseLoop) return;
    const bool bChasing = IsEnemyActive()
        && (Enemy->State == ELBEnemyState::Chase || Enemy->State == ELBEnemyState::FinalChase);
    if (!IsValid(ChaseAudio) || !ChaseAudio->IsPlaying())
    {
        ChaseAudio = nullptr;
        ChaseFadeRemaining = 0.f;
        if (!bChasing || !Preferences || Preferences->Volume <= 0.f) return;
        ChaseAudio = StartAudioTrack(AudioPalette->ChaseLoop, ChaseGain, ChaseFadeSeconds);
        if (IsValid(ChaseAudio)) EnemyAudioVoices.Add(ChaseAudio);
        return;
    }
    if (bChasing)
    {
        if (ChaseFadeRemaining > 0.f) ChaseAudio->AdjustVolume(.15f, 1.f);
        ChaseFadeRemaining = 0.f;
    }
    else if (ChaseFadeRemaining <= 0.f)
    {
        // A fade to exactly zero schedules a stop on the audio thread. Keep it
        // reversible until the unpaused game clock reaches the end of the fade.
        ChaseAudio->AdjustVolume(ChaseFadeSeconds, .001f);
        ChaseFadeRemaining = ChaseFadeSeconds;
    }
    else
    {
        ChaseFadeRemaining = FMath::Max(0.f, ChaseFadeRemaining - DeltaSeconds);
        if (ChaseFadeRemaining <= 0.f)
        {
            ChaseAudio->Stop();
            ChaseAudio = nullptr;
        }
    }
}

USoundBase* ALBDirector::NextEnemyFootstep()
{
    if (!AudioPalette || AudioPalette->EnemySteps.IsEmpty()) return Settings->Footstep;
    const auto& Steps = AudioPalette->EnemySteps;
    const int32 Index = EnemyFootstepIndex % Steps.Num();
    EnemyFootstepIndex = (Index + 1) % Steps.Num();
    return Steps[Index] ? Steps[Index].Get() : Settings->Footstep.Get();
}

void ALBDirector::SetIndoorAmbience()
{
    // Use a low wind bed indoors so footsteps and the school announcement remain intelligible.
    SetAmbience(AudioPalette && AudioPalette->OutdoorWind ? AudioPalette->OutdoorWind.Get() : Settings->Hum.Get(), .14f);
}

USoundBase* ALBDirector::EnemyAlert() const
{
    return AudioPalette && AudioPalette->EnemyDetected ? AudioPalette->EnemyDetected.Get() : Settings->Warning.Get();
}
