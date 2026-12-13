#include "LBGameplayHUD.h"
#include "LBFramework.h"
#include "LBHudPainter.h"

using namespace LBHudPaint;

const TArray<LBGameplayHUD::FBroadcastZone>& LBGameplayHUD::BroadcastZones()
{
    static const TArray<FBroadcastZone> Zones = {
        { TEXT("Z01"), TEXT("교실 1") }, { TEXT("Z02"), TEXT("교실 2") }, { TEXT("Z03"), TEXT("자료실") }
    };
    return Zones;
}

bool LBGameplayHUD::IsBroadcastControl(const ALBDevice* Device)
{
    return Device && (Device->Kind == ELBDevice::ZoneSelect || Device->Kind == ELBDevice::RadioStart);
}

bool LBGameplayHUD::CanUseBroadcastShortcuts(const ALBDirector& Director)
{
    return Director.Player && Director.bPower && Director.Menu.IsEmpty() && Director.IsGameplay()
        && (Director.Stage == ELBStage::Objectives || Director.Stage == ELBStage::Ready)
        && IsBroadcastControl(Cast<ALBDevice>(Director.Player->FocusedActor()));
}

namespace
{
UTexture2D* MakeVignette()
{
    constexpr int32 Width = 256;
    constexpr int32 Height = 144;
    TArray<FColor> Pixels;
    Pixels.Reserve(Width * Height);
    for (int32 Y = 0; Y < Height; ++Y)
    {
        const float V = (Y + .5f) / Height;
        const float TopAlpha = V < .25f
            ? FMath::GetMappedRangeValueClamped(FVector2D(0, .25), FVector2D(.86, .30), V)
            : FMath::GetMappedRangeValueClamped(FVector2D(.25, .55), FVector2D(.30, 0), V);
        const float BottomAlpha = FMath::GetMappedRangeValueClamped(FVector2D(.55, 1), FVector2D(0, .57), V);
        const float VerticalAlpha = TopAlpha + BottomAlpha;
        for (int32 X = 0; X < Width; ++X)
        {
            const float U = (X + .5f) / Width;
            const float R = FVector2D((U - .5f) / .7071f, (V - .49f) / .7212f).Size();
            const float EdgeAlpha = R < .74f
                ? FMath::GetMappedRangeValueClamped(FVector2D(.29, .74), FVector2D(0, .34), R)
                : FMath::GetMappedRangeValueClamped(FVector2D(.74, 1), FVector2D(.34, .65), R);
            const float EdgeWeight = EdgeAlpha * (1.f - VerticalAlpha);
            const float Alpha = VerticalAlpha + EdgeWeight;
            FLinearColor Pixel = Alpha > 0
                ? (Color(0x080a08) * VerticalAlpha + Color(0x060907) * EdgeWeight) / Alpha
                : FLinearColor::Transparent;
            Pixel.A = Alpha;
            Pixels.Add(Pixel.ToFColorSRGB());
        }
    }
    return MakeOverlay(Width, Height, Pixels, TF_Bilinear, false);
}

void Recording(const FHudPainter& Hud, float Seconds)
{
    const FLinearColor White = Color(0xf1f1df);
    const int32 Whole = FMath::Max(0, FMath::FloorToInt(Seconds));
    const FString Clock = FString::Printf(TEXT("%02d:%02d:%02d"), (Whole / 3600) % 100, (Whole / 60) % 60, Whole % 60);
    Hud.Dot(48, 48, 14, Color(0xff563e, (Whole % 2) ? .70f : 1.f));
    Hud.Text(TEXT("REC"), 63, 48, 19, White, EFont::Pixel, EAlign::Left, true);
    const float Right = Hud.W - 41;
    Hud.Text(Clock, Right, 48, 19, White, EFont::Pixel, EAlign::Right, true);
    const float X = Right - Hud.Width(Clock, 19, EFont::Pixel) - 41;
    Hud.Rect(X, 40, 32, 17, White);
    Hud.Rect(X + 2, 42, 28, 13, Color(0x12140e));
    for (float Reel : { X + 9.f, X + 23.f })
    {
        Hud.Dot(Reel, 49, 11, White);
        Hud.Dot(Reel, 49, 8.5f, Color(0x12140e));
    }
}

void Interaction(const FHudPainter& Hud, const FString& Action)
{
    if (Action.IsEmpty()) return;
    const float X = Hud.W * .5f;
    const float Y = Hud.H * .5f;
    const FString Label = TEXT("[E] ") + Action;
    const float Width = Hud.Width(Label, 21, EFont::Pixel) + 20;
    Hud.Rect(X - 3.5f, Y - 3.5f, 7, 7, Color(0x141610, .75f));
    Hud.Rect(X - 2.5f, Y - 2.5f, 5, 5, Ink);
    Hud.Rect(X - Width * .5f, Y + 31, Width, 35, Color(0x11130e, .84f));
    Hud.Text(Label, X, Y + 48, 21, Ink, EFont::Pixel, EAlign::Center, true);
}

void BroadcastPanel(const FHudPainter& Hud, const ALBDirector& Director)
{
    const float X = Hud.W - 41 - 306;
    const float Y = Hud.H - 42 - 231;
    const bool bLive = !Director.PlayingZone.IsNone();
    const bool bCooling = Director.Cooldown > 0;
    const bool bBusy = bLive || bCooling;
    const FName Active = bLive ? Director.PlayingZone : Director.SelectedZone;
    const FLinearColor Status = Color(bLive ? 0xffa48d : bCooling ? 0xc3bdac : 0xd7c69f);
    const FLinearColor Led = Color(bLive ? 0xfb765f : bCooling ? 0x807d6f : 0xc5b78a);
    const FString Phase = bLive ? TEXT("송출 중") : bCooling ? TEXT("재사용 대기") : TEXT("송출 대기");

    for (int32 Step = 4; Step >= 1; --Step)
    {
        const float Spread = 4.f * Step;
        Hud.BeveledRect(X - Spread, Y + 9 - Spread, 306 + 2 * Spread, 231 + 2 * Spread, Color(0x000000, .07f), 6);
    }
    Hud.BeveledRect(X, Y, 306, 231, Color(0x565949), 2);
    Hud.BeveledRect(X + 1, Y + 1, 304, 229, Color(0x23271f));
    Hud.Rect(X + 4, Y + 4, 298, 223, Color(0x171a15));
    Hud.BeveledRect(X, Y, 306, 3, Color(0xa68e62));
    Hud.Text(TEXT("교내 방송"), X + 15, Y + 29, 13, Color(0xeee8d7), EFont::Pixel);
    Hud.Text(Phase, X + 291, Y + 29, 11, Status, EFont::Pixel, EAlign::Right);
    Hud.Dot(X + 291 - Hud.Width(Phase, 11, EFont::Pixel) - 8.5f, Y + 29, 5, Led, bLive);

    Hud.Rect(X + 15, Y + 52, 276, 118, Color(0x3e4437));
    Hud.Rect(X + 16, Y + 53, 274, 116, Color(0x0d100d));
    const auto& Zones = LBGameplayHUD::BroadcastZones();
    for (int32 Index = 0; Index < Zones.Num(); ++Index)
    {
        const bool bActive = Active == Zones[Index].Id;
        const float Row = Y + 57 + Index * 37;
        Hud.BeveledRect(X + 20, Row, 266, 34, Color(bActive ? 0xac8d59 : 0x1b2019));
        Hud.BeveledRect(X + 21, Row + 1, 264, 32, Color(bActive ? 0x342e20 : 0x1b2019));
        Hud.Text(FString::Printf(TEXT("%02d"), Index + 1), X + 29, Row + 17, 11, Color(0xc2c1ab), EFont::Pixel);
        Hud.Text(Zones[Index].Label, X + 51, Row + 17, 13, Color(bActive ? 0xffdfa6 : 0xe6e9dc), EFont::Pixel);
        Hud.Dot(X + 274, Row + 17, 6, bActive ? (bLive ? Led : Amber) : Color(0x929483), bActive);
        if (!bActive) Hud.Dot(X + 274, Row + 17, 4, Color(0x1b2019));
    }

    const float SendY = Y + 179;
    Hud.BeveledRect(X + 15, SendY, 276, 37, Color(bBusy ? 0x595747 : 0xf2d093));
    Hud.BeveledRect(X + 16, SendY + 1, 274, 35, Color(bBusy ? 0x292b23 : 0xdcc08a));
    const FLinearColor ButtonText = Color(bBusy ? 0xe0d8c3 : 0x241c0f);
    if (bCooling && !bLive)
    {
        const FString Label = TEXT("다음 방송까지");
        const int32 Seconds = FMath::CeilToInt(Director.Cooldown);
        const FString Time = FString::Printf(TEXT("%02d:%02d"), Seconds / 60, Seconds % 60);
        const float TextWidth = Hud.Width(Label, 13, EFont::Pixel);
        const float Left = X + 153 - (TextWidth + 7 + Hud.Width(Time, 13, EFont::Pixel)) * .5f;
        Hud.Text(Label, Left, SendY + 18.5f, 13, ButtonText, EFont::Pixel);
        Hud.Text(Time, Left + TextWidth + 7, SendY + 18.5f, 13, ButtonText, EFont::Pixel);
    }
    else
    {
        Hud.Text(bLive ? TEXT("방송 중") : TEXT("방송 시작"), X + 153, SendY + 18.5f, 13, ButtonText,
            EFont::Pixel, EAlign::Center);
    }
}

FString InteractionLabel(const AActor* Focus, bool bExitOpen)
{
    if (const auto* Door = Cast<ALBDoor>(Focus))
    {
        if (Door->bExternal && bExitOpen) return {};
        if (Door->bLocked) return Door->bExternal ? TEXT("현관 확인") : TEXT("문 확인");
        return Door->bOpen ? TEXT("문 닫기") : TEXT("문 열기");
    }
    const auto* Device = Cast<ALBDevice>(Focus);
    if (!Device) return {};
    switch (Device->Kind)
    {
    case ELBDevice::Note:
        return TEXT("단서 읽기");
    case ELBDevice::PowerPuzzle:
        return TEXT("배전반 열기");
    case ELBDevice::MiddlePuzzle:
        return Device->StableId == TEXT("MID_A") ? TEXT("자료 살펴보기") : TEXT("회로판 살펴보기");
    case ELBDevice::ExitConsole:
        return TEXT("길게 눌러 현관 개방");
    default:
        return {};
    }
}
}

void ALBHUD::DrawGameplayHUD(const ALBDirector& Director)
{
    if (Canvas->ClipX <= 0 || Canvas->ClipY <= 0 || !FSlateApplication::IsInitialized()) return;
    const FHudPainter Hud(*Canvas, KoreanFont);
    const bool bCinematic = Director.Stage == ELBStage::Intro || Director.Stage == ELBStage::Ending;
    if (!bCinematic)
    {
        if (!HudVignette) HudVignette = MakeVignette();
        if (!HudScanlines)
        {
            const FColor Scanline[] = { FColor(16, 22, 16, 0), FColor(16, 22, 16, 0), FColor(16, 22, 16, 0), FColor(16, 22, 16, 20) };
            HudScanlines = MakeOverlay(1, 4, Scanline, TF_Nearest, true);
        }
        Hud.Texture(HudVignette, FVector2D(1));
        Hud.Texture(HudScanlines, FVector2D(1, Hud.H / 4));
    }

    if (!Director.Menu.IsEmpty()) return;
    Recording(Hud, GetWorld()->GetTimeSeconds());
    if (const float Opacity = Director.ObjectiveNoticeOpacity(); Opacity > 0.f)
    {
        const FString Notice = TEXT("목표가 업데이트되었습니다");
        Hud.Text(Notice, 42, 81, 15, Color(0x0b0c08, .88f * Opacity), EFont::Pixel);
        Hud.Text(Notice, 41, 79, 15, Amber.CopyWithNewOpacity(Opacity), EFont::Pixel);
    }
    const bool bInteract = Director.Player && !Director.bCaptured && !bCinematic;
    const AActor* Focus = bInteract ? Director.Player->FocusedActor() : nullptr;
    const bool bRadio = Director.bPower && (Director.Stage == ELBStage::Objectives || Director.Stage == ELBStage::Ready)
        && LBGameplayHUD::IsBroadcastControl(Cast<ALBDevice>(Focus));


    if (bCinematic)
    {
        Hud.Text(TEXT("Space 건너뛰기"), Hud.W - 41, Hud.H - 49, 15, Ink, EFont::Pixel, EAlign::Right, true);
    }
    else if (bInteract)
    {
        if (bRadio) BroadcastPanel(Hud, Director);
        else if (bInteract && Director.Stage != ELBStage::PowerReveal) Interaction(Hud, InteractionLabel(Focus, Director.bExit));

        if (Director.Player->Stamina < .999f)
        {
            const float Right = Hud.W - 41;
            const float Bottom = Hud.H - (bRadio ? 298.f : 41.f);
            const float Fill = 11.f * FMath::Clamp(Director.Player->Stamina, 0.f, 1.f);
            Hud.Text(TEXT("지구력"), Right, Bottom - 33, 16, Ink, EFont::Pixel, EAlign::Right, true);
            for (int32 I = 0; I < 11; ++I)
            {
                const float X = Right - 130 + I * 12;
                Hud.Rect(X, Bottom - 16, 10, 16, Color(0x48463c, .86f));
                if (Fill > I) Hud.Rect(X, Bottom - 16, 10 * FMath::Min(1.f, Fill - I), 16,
                    Color(Fill < 2.5f ? 0xff8765 : 0xffc38a));
            }
        }
        if (Director.Stage == ELBStage::Unlocking)
        {
            const float Duration = FMath::Max(UE_SMALL_NUMBER, Director.Settings->UnlockTime);
            const float Progress = FMath::Clamp(Director.UnlockProgress / Duration, 0.f, 1.f);
            const FString Time = FString::Printf(TEXT("현관 개방  %.1f초"), FMath::Max(0.f, Duration - Director.UnlockProgress));
            Hud.Text(Time, Hud.W * .5f, Hud.H - 69, 16, Ink, EFont::Pixel, EAlign::Center, true);
            Hud.Rect(Hud.W * .5f - 100.f, Hud.H - 53, 200, 3, Color(0x131611, .86f));
            Hud.Rect(Hud.W * .5f - 100.f, Hud.H - 53, 200 * Progress, 3, Amber);
        }
    }

    const bool bSubtitle = Director.Preferences->bSubtitles && !Director.Subtitle.IsEmpty();
    const bool bToast = Director.ToastRemaining > 0 && !Director.Toast.IsEmpty() && Director.Menu.IsEmpty();
    if (bSubtitle || bToast)
    {
        const FString& Message = bSubtitle ? Director.Subtitle : Director.Toast;
        const float Y = Hud.H - (Director.Stage == ELBStage::Unlocking ? 95.f : 72.f);
        const float Room = Hud.W - (bRadio ? 430 : 380);
        const float Natural = Hud.Width(Message, 16, EFont::Pixel);
        const float Width = FMath::Min(Room, Natural) + 20;
        const float Center = bRadio ? 41 + Width * .5f : Hud.W * .5f;
        Hud.Rect(Center - Width * .5f, Y - 14, Width, 28, Color(0x151713, .88f));
        Hud.Text(Message, Center, Y, 16, Ink, EFont::Pixel, EAlign::Center, false,
            FMath::Min(1.f, Room / FMath::Max(1.f, Natural)));
    }
}
