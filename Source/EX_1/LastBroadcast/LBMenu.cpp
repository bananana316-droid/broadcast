#include "LBFramework.h"
#include "LBHudPainter.h"
#include "UObject/ConstructorHelpers.h"

namespace LBMenu
{
using namespace LBHudPaint;

struct FChoice
{
    FName Id;
    const TCHAR* Label;
};

TConstArrayView<FChoice> Choices(const FString& Menu)
{
    static const FChoice Title[] = {
        { TEXT("New"), TEXT("새 게임") }, { TEXT("Continue"), TEXT("이어하기") },
        { TEXT("Settings"), TEXT("환경 설정") }, { TEXT("AskQuit"), TEXT("종료") }
    };
    static const FChoice Pause[] = {
        { TEXT("Resume"), TEXT("계속하기") }, { TEXT("Settings"), TEXT("환경 설정") },
        { TEXT("AskTitle"), TEXT("타이틀로") }
    };
    static const FChoice Failure[] = { { TEXT("Retry"), TEXT("다시 시도") }, { TEXT("Title"), TEXT("타이틀로") } };
    static const FChoice Complete[] = { { TEXT("New"), TEXT("새 게임") }, { TEXT("Title"), TEXT("타이틀로") } };
    static const FChoice Settings[] = {
        { TEXT("Volume"), TEXT("음량") }, { TEXT("Brightness"), TEXT("밝기") },
        { TEXT("FOV"), TEXT("시야각") }, { TEXT("Sensitivity"), TEXT("마우스 감도") },
        { TEXT("Subtitles"), TEXT("방송 자막") }, { TEXT("Back"), TEXT("돌아가기") }
    };
    static const FChoice Quit[] = { { TEXT("Back"), TEXT("취소") }, { TEXT("Quit"), TEXT("종료") } };
    static const FChoice Leave[] = { { TEXT("Back"), TEXT("취소") }, { TEXT("Title"), TEXT("타이틀로") } };
    static const FChoice StartOver[] = { { TEXT("Back"), TEXT("취소") }, { TEXT("StartOver"), TEXT("새 게임") } };
    if (Menu == TEXT("Title")) return Title;
    if (Menu == TEXT("Pause")) return Pause;
    if (Menu == TEXT("Failure")) return Failure;
    if (Menu == TEXT("Complete")) return Complete;
    if (Menu == TEXT("Settings")) return Settings;
    if (Menu == TEXT("ConfirmQuit")) return Quit;
    if (Menu == TEXT("ConfirmTitle")) return Leave;
    if (Menu == TEXT("ConfirmNew")) return StartOver;
    return {};
}

const TCHAR* CheckpointLabel(const ULBCheckpoint& Save)
{
    switch (Save.Stage)
    {
    case ELBStage::Explore: return TEXT("현관 잠김");
    case ELBStage::Objectives:
        return Save.CheckpointId == TEXT("C1") ? TEXT("전력 복구") : TEXT("교내 탐색");
    case ELBStage::Ready: return TEXT("방송실 복귀");
    case ELBStage::Escape: return TEXT("현관 개방");
    default: return TEXT("체크포인트");
    }
}

const TCHAR* SaveLabel(const ALBDirector& D)
{
    if (!D.TitleSave) return D.bSaveFilePresent ? TEXT("불러오기 불가") : TEXT("저장 기록 없음");
    return CheckpointLabel(*D.TitleSave);
}

bool IsEnabled(const ALBDirector& D, FName Id)
{
    if (Id == TEXT("Retry")) return D.Checkpoint != nullptr;
    return Id != TEXT("Continue") || D.TitleSave != nullptr;
}

struct FSlider
{
    float ULBPreferences::*Value;
    float Min, Max, Step;
};
constexpr FSlider Sliders[] = {
    { &ULBPreferences::Volume, 0.f, 1.f, .01f }, { &ULBPreferences::Brightness, .4f, 2.f, .1f },
    { &ULBPreferences::FOV, 65.f, 105.f, 1.f }, { &ULBPreferences::Sensitivity, .04f, .4f, .01f }
};

FString ValueText(int32 Index, float Value)
{
    switch (Index)
    {
    case 0: return FString::Printf(TEXT("%.0f%%"), Value * 100);
    case 1: return FString::Printf(TEXT("%.1f"), Value);
    case 2: return FString::Printf(TEXT("%.0f°"), Value);
    default: return FString::Printf(TEXT("%.2f"), Value);
    }
}

bool IsSubmenu(const FString& Menu)
{
    return Menu == TEXT("Settings") || Menu == TEXT("ConfirmTitle") || Menu == TEXT("ConfirmQuit") || Menu == TEXT("ConfirmNew");
}

UTexture2D* MakeShade(bool bTitle)
{
    // A cached gradient covers any aspect ratio. Never resize the corridor itself non-uniformly.
    constexpr int32 Width = 256;
    const int32 Height = bTitle ? 144 : 1;
    TArray<FColor> Pixels;
    Pixels.Reserve(Width * Height);
    auto Ramp = [](float T, float A, float B, float Low, float High)
    {
        return FMath::Lerp(Low, High, FMath::Clamp((T - A) / (B - A), 0.f, 1.f));
    };
    for (int32 Y = 0; Y < Height; ++Y)
    {
        const float V = (Y + .5f) / Height;
        const float Vertical = Ramp(V, 0, .17f, .36f, 0) + Ramp(V, .72f, 1, 0, .745f);
        for (int32 X = 0; X < Width; ++X)
        {
            const float U = (X + .5f) / Width;
            float Opacity;
            if (bTitle)
            {
                const float Horizontal = U < .21f ? Ramp(U, 0, .21f, 1, .95f)
                    : U < .41f ? Ramp(U, .21f, .41f, .95f, .62f)
                    : U < .63f ? Ramp(U, .41f, .63f, .62f, .07f) : Ramp(U, .63f, 1, .07f, .30f);
                Opacity = 1 - (1 - Vertical) * (1 - Horizontal);
            }
            else
            {
                const float Horizontal = U < .54f ? Ramp(U, 0, .54f, .35f, .39f) : Ramp(U, .54f, 1, .39f, .73f);
                Opacity = 1 - .796f * (1 - Horizontal);
            }
            Pixels.Add(FColor(11, 16, 13, FMath::RoundToInt(Opacity * 255)));
        }
    }
    return MakeOverlay(Width, Height, Pixels, TF_Bilinear, false);
}

void Corridor(const FHudPainter& P, UCanvas& Canvas, const UTexture2D* Image, FLinearColor Tint, float Zoom)
{
    P.Rect(0, 0, P.W, P.H, Color(0x0b100d));
    if (!Image || !Image->GetResource()) return;
    const float Aspect = float(Image->GetSizeX()) / FMath::Max(Image->GetSizeY(), 1);
    const float Width = FMath::Max(.81f * P.W, P.H * Aspect) * Zoom;
    const float Height = Width / Aspect;
    const float VanishingPoint = FMath::Max(.593f * P.W, .072f * P.W + 382.f);
    const float Left = VanishingPoint - Width * .5f;
    const float Top = (P.H - Height) * .5f;
    const float Start = FMath::Max(0.f, Left);
    FCanvasTileItem ImageTile(FVector2D(Start * P.Scale, 0), Image->GetResource(),
        FVector2D(P.W - Start, P.H) * P.Scale,
        FVector2D((Start - Left) / Width, -Top / Height), FVector2D((P.W - Left) / Width, (P.H - Top) / Height),
        Tint);
    ImageTile.BlendMode = SE_BLEND_Opaque;
    Canvas.DrawItem(ImageTile);
}

void FramedRect(const FHudPainter& P, float X, float Y, float W, float H, FLinearColor Border, FLinearColor Fill)
{
    // At fractional scales, a subpixel inset can erase a whole side of the outline.
    const float Stroke = FMath::Max(1.f, 1.f / P.Scale);
    P.BeveledRect(X, Y, W, H, Border, Stroke);
    P.Rect(X + Stroke, Y + Stroke, W - 2 * Stroke, H - 2 * Stroke, Fill);
}

void KeyCap(const FHudPainter& P, float X, float Y, float Width, const TCHAR* Label, FLinearColor Border, FLinearColor Fill)
{
    FramedRect(P, X, Y - 9.5f, Width, 19, Border, Fill);
    P.Text(Label, X + Width * .5f, Y, 11, Border, EFont::Mono, EAlign::Center);
}

void Title(const FHudPainter& P, float X, float Y, bool bFailure, bool bComplete)
{
    const FLinearColor Accent = bComplete ? Amber : Color(0xed7b68);
    P.Dot(X + 3, Y + 3, 6, Accent, true);
    float Rule = X + 14;
    if (bFailure || bComplete)
    {
        const FString Status = bFailure ? TEXT("게임 오버") : TEXT("게임 클리어");
        P.Text(Status, Rule, Y + 3, 14, Accent, EFont::Pixel);
        Rule += P.Width(Status, 14, EFont::Pixel) + 10;
    }
    for (int32 I = 0; I < 12; ++I) P.Rect(Rule + I * 4, Y + 2.5f, 4, 1, Color(0x937751, 1.f - I / 12.f));
    const TCHAR* Lines[] = {
        bFailure ? TEXT("방송이") : bComplete ? TEXT("퇴실") : TEXT("마지막"),
        bFailure ? TEXT("끊겼다") : bComplete ? TEXT("완료") : TEXT("방송")
    };
    for (int32 Line = 0; Line < 2; ++Line)
    {
        float Left = X;
        for (const TCHAR* Char = Lines[Line]; *Char; ++Char, Left += 71.f)
        {
            const FString Glyph = FString::Chr(*Char);
            const float Center = Y + 56 + 83 * Line;
            // Windows ships Batang as a regular face. Thicken the strokes like the preview's synthetic bold.
            P.Text(Glyph, Left, Center, 78, Color(0xf0ebd9), EFont::Batang);
            P.Text(Glyph, Left + 2, Center, 78, Color(0xf0ebd9), EFont::Batang);
            P.Text(Glyph, Left + 1, Center + 1, 78, Color(0xf0ebd9), EFont::Batang);
        }
    }
    const FLinearColor Edge = Color(0x908d7e), Fill = Color(0x0b100d), Label = Color(0xbab6a3);
    KeyCap(P, X, Y + 427.5f, 31, TEXT("↑ ↓"), Edge, Fill);
    P.Text(TEXT("선택"), X + 36, Y + 427, 11, Label);
    KeyCap(P, X + 72, Y + 427.5f, 44, TEXT("Enter"), Edge, Fill);
    P.Text(TEXT("확인"), X + 121, Y + 427, 11, Label);
}

void Panel(const FHudPainter& P, float X, float Y, float Height, const TCHAR* Label, bool bPause, bool bConfirm)
{
    for (int32 I = 5; I >= 1; --I)
    {
        const float R = 5.f * I;
        P.BeveledRect(X - R, Y + 14 - R, 320 + 2 * R, Height + 2 * R, Color(0x000000, .068f), 5);
    }
    P.BeveledRect(X, Y, 320, Height, Color(0x5a5d4e), 2);
    P.BeveledRect(X + 1, Y + 1, 318, Height - 2, Color(0x22281f));
    P.Rect(X + 4, Y + 6, 312, Height - 10, Color(0x171b16));
    P.BeveledRect(X, Y, 320, 3, Color(0xa88e60));
    P.Text(Label, X + 19, Y + 40, bConfirm ? 20.f : 27.f, Color(0xf0ebd9), EFont::Bold, EAlign::Left, false, .96f);
    P.Rect(X + 19, Y + 72, 282, 1, Color(0x45493c));
    if (bPause)
    {
        P.Rect(X + 289, Y + 34, 3, 13, Color(0xe2c491));
        P.Rect(X + 296, Y + 34, 3, 13, Color(0xe2c491));
    }
}
}

ALBHUD::ALBHUD()
{
    // Resolve the image with the HUD class, before the first paused frame.
    static ConstructorHelpers::FObjectFinder<UTexture2D> CorridorAsset(
        TEXT("/Game/LastBroadcast/UI/T_TitleCorridor.T_TitleCorridor"));
    TitleCorridor = CorridorAsset.Object;
}

void ALBHUD::OnMenuChanged(const FString& Previous, const FString& Current)
{
    if (LBMenu::IsSubmenu(Current)) ReturnItem = FocusedItem;
    FocusedItem = LBMenu::IsSubmenu(Previous) && !(Previous == TEXT("ConfirmTitle") && Current == TEXT("Title"))
        ? ReturnItem : 0;
    DraggedSetting = INDEX_NONE;
    LastPointer = FVector2D(-1, -1);
}

void ALBHUD::DragSetting(ALBDirector& D, float MouseX, bool bCommit)
{
    if (DraggedSetting == INDEX_NONE || SliderWidth <= 0) return;
    const LBMenu::FSlider& S = LBMenu::Sliders[DraggedSetting];
    const float Value = FMath::Lerp(S.Min, S.Max, FMath::Clamp((MouseX - SliderStart) / SliderWidth, 0.f, 1.f));
    float& Current = D.Preferences.Get()->*S.Value;
    const float Stepped = FMath::GridSnap(Value, S.Step);
    if (!FMath::IsNearlyEqual(Current, Stepped))
    {
        Current = Stepped;
        D.ApplyPreferences();
    }
    if (bCommit) DraggedSetting = INDEX_NONE;
}

void ALBHUD::ActivateMenuItem(ALBDirector& D, FName Action)
{
    if (Action == TEXT("Continue"))
    {
        if (!D.ContinueGame()) FocusedItem = 0;
        return;
    }
    D.MenuAction(Action);
}

void ALBHUD::NotifyHitBoxClick(FName Id)
{
    auto* PC = Cast<ALBController>(PlayerOwner);
    ALBDirector* D = PC ? PC->Director() : nullptr;
    if (!D || D->Menu.IsEmpty()) return;
    const auto Items = LBMenu::Choices(D->Menu);
    if (Items.IsEmpty()) { D->MenuAction(Id); return; }
    const int32 Index = Items.IndexOfByPredicate([Id](const LBMenu::FChoice& Item) { return Item.Id == Id; });
    if (Index == INDEX_NONE || !LBMenu::IsEnabled(*D, Id)) return;
    FocusedItem = Index;
    if (D->Menu == TEXT("Settings") && Index < UE_ARRAY_COUNT(LBMenu::Sliders))
    {
        float X, Y;
        if (PC->GetMousePosition(X, Y))
        {
            DraggedSetting = Index;
            DragSetting(*D, X, false);
        }
        return;
    }
    ActivateMenuItem(*D, Id);
}

bool ALBHUD::HandleMenuKey(ALBDirector& D, FKey Key)
{
    const auto Items = LBMenu::Choices(D.Menu);
    if (Items.IsEmpty()) return false;
    const bool bHorizontal = Key == EKeys::Left || Key == EKeys::Right;
    const int32 Direction = Key == EKeys::Up || Key == EKeys::Left ? -1 : 1;
    DraggedSetting = INDEX_NONE;
    if (!Items.IsValidIndex(FocusedItem) || !LBMenu::IsEnabled(D, Items[FocusedItem].Id))
        FocusedItem = LBMenu::IsEnabled(D, Items[0].Id) ? 0 : 1;
    if (D.Menu == TEXT("Settings") && FocusedItem < UE_ARRAY_COUNT(LBMenu::Sliders) && bHorizontal)
    {
        const auto& S = LBMenu::Sliders[FocusedItem];
        D.Preferences.Get()->*S.Value += Direction * S.Step;
        D.ApplyPreferences();
    }
    else if (Key == EKeys::Enter)
    {
        if (D.Menu != TEXT("Settings") || FocusedItem >= UE_ARRAY_COUNT(LBMenu::Sliders))
            ActivateMenuItem(D, Items[FocusedItem].Id);
        else FocusedItem = Items.Num() - 1;
    }
    else if (!bHorizontal || Items.Num() == 2)
    {
        for (int32 Step = 0; Step < Items.Num(); ++Step)
        {
            FocusedItem = (FocusedItem + Items.Num() + Direction) % Items.Num();
            if (LBMenu::IsEnabled(D, Items[FocusedItem].Id)) break;
        }
    }
    return true;
}

bool ALBHUD::DrawMenu(ALBDirector& D)
{
    using namespace LBMenu;
    const auto Items = Choices(D.Menu);
    if (Items.IsEmpty()) return false;
    if (Canvas->ClipX <= 0 || Canvas->ClipY <= 0 || !FSlateApplication::IsInitialized()) return true;
    const bool bTitle = D.Menu == TEXT("Title");
    const bool bFailure = D.Menu == TEXT("Failure");
    const bool bComplete = D.Menu == TEXT("Complete");
    const bool bResult = bFailure || bComplete;
    const bool bPause = D.Menu == TEXT("Pause");
    const bool bSettings = D.Menu == TEXT("Settings");
    const bool bNew = D.Menu == TEXT("ConfirmNew");
    const bool bLeave = D.Menu == TEXT("ConfirmTitle");
    const bool bConfirm = D.Menu == TEXT("ConfirmQuit") || bLeave || bNew;
    const bool bSchool = bPause || (IsSubmenu(D.Menu) && D.ReturnMenu == TEXT("Pause"));
    // Spend the spare vertical margins on larger labels and hit targets in short windows.
    const FHudPainter P(*Canvas, KoreanFont, 500.f, FMath::Clamp(Canvas->ClipY, 480.f, ReferenceHeight));
    if (bSchool)
    {
        DrawGameplayHUD(D);
        if (!PauseShade) PauseShade = MakeShade(false);
        P.Texture(PauseShade, FVector2D(1));
    }
    else
    {
        if (!TitleShade)
        {
            TitleShade = MakeShade(true);
            const FColor Lines[] = { FColor(3, 6, 4, 0), FColor(3, 6, 4, 0), FColor(3, 6, 4, 0), FColor(3, 6, 4, 25) };
            TitleLines = MakeOverlay(1, 4, Lines, TF_Nearest, true);
        }
        // Retain the title's vanishing point and scanlines in both cuts.
        FLinearColor Tint = bFailure ? FLinearColor(2.65f, .26f, .22f)
            : bComplete ? FLinearColor(2.05f, 1.f, .58f) : FLinearColor::White;
        Tint *= D.Preferences->Brightness;
        Tint.A = 1.f;
        Corridor(P, *Canvas, TitleCorridor, Tint, bFailure ? 1.38f : 1.f);
        P.Texture(TitleShade, FVector2D(1));
        P.Texture(TitleLines, FVector2D(1, P.H / 4));
    }
    if (bConfirm) P.Rect(0, 0, P.W, P.H, Color(0x090c09, .43f));

    float MX = 0, MY = 0;
    const bool bPointer = PlayerOwner && PlayerOwner->GetMousePosition(MX, MY);
    const bool bMoved = bPointer && LastPointer.X >= 0 && !LastPointer.Equals(FVector2D(MX, MY), .1f);
    if (bPointer) LastPointer = FVector2D(MX, MY);
    if (!Items.IsValidIndex(FocusedItem) || !IsEnabled(D, Items[FocusedItem].Id))
        FocusedItem = IsEnabled(D, Items[0].Id) ? 0 : 1;
    const auto Region = [&](int32 Index, float X, float Y, float W, float H)
    {
        AddHitBox(FVector2D(X, Y) * P.Scale, FVector2D(W, H) * P.Scale, Items[Index].Id, true, 2);
        const bool bOver = bPointer && MX >= X * P.Scale && MX < (X + W) * P.Scale
            && MY >= Y * P.Scale && MY < (Y + H) * P.Scale;
        if (bOver && bMoved && DraggedSetting == INDEX_NONE) FocusedItem = Index;
        return bOver;
    };
    const auto Action = [&](int32 Index, float X, float Y, float W, bool bEsc, bool bQuiet)
    {
        const bool bEnabled = IsEnabled(D, Items[Index].Id);
        const bool bHover = bEnabled && Region(Index, X, Y, W, 42);
        const bool bActive = FocusedItem == Index || bSettings;
        const FLinearColor Border = Color(!bEnabled ? 0x373b31 : bActive ? 0xf0d49a : bHover ? 0xa49068 : 0x4a4c3f);
        const FLinearColor Fill = !bEnabled ? Color(0x131811) : bActive ? Color(bHover ? 0xf0d29a : 0xdcc08a)
            : bHover ? Color(0x303327) : bQuiet ? (bTitle || bResult ? Color(0x121610) : Color(0x171b15)) : Color(0x1c211a);
        const FLinearColor Label = Color(!bEnabled ? 0x9a9b8c : bActive ? 0x211b12 : bQuiet ? 0xccc6b4 : 0xf0ebd9);
        if (bSettings && FocusedItem == Index) P.BeveledRect(X - 2, Y - 2, W + 4, 46, Color(0x937751));
        FramedRect(P, X, Y, W, 42, Border, Fill);
        P.Text(Items[Index].Label, X + 14, Y + 21, P.Scale < .9f ? 16 : 14, Label, bActive ? EFont::Bold : EFont::Regular);
        if (Items[Index].Id == TEXT("Continue"))
        {
            const FLinearColor Detail = bActive ? Color(0x483619) : bEnabled ? Color(0xd5bf92) : Label;
            P.Text(SaveLabel(D), X + W - (bActive ? 35 : 14), Y + 21, P.Scale < .9f ? 14 : 12, Detail, EFont::Regular, EAlign::Right);
        }
        if (bEsc) KeyCap(P, X + W - 46, Y + 21, 32, TEXT("Esc"), bActive ? Color(0x504332) : Label, Fill);
        else if ((bTitle || bResult) && bActive)
        {
            P.Line(X + W - 20, Y + 17, X + W - 16, Y + 21, 1.25f, Label);
            P.Line(X + W - 16, Y + 21, X + W - 20, Y + 25, 1.25f, Label);
        }
    };

    const float Left = P.W * .072f;
    if (bTitle || bResult)
    {
        const float Y = P.H * .5f - 220.f;
        Title(P, Left, Y, bFailure, bComplete);
        if (bResult)
        {
            FString Detail = TEXT("방송실에서는 아직 발소리가 들린다.");
            if (bFailure)
                Detail = D.Checkpoint ? FString::Printf(TEXT("마지막 저장 지점  ·  %s"), CheckpointLabel(*D.Checkpoint))
                                      : FString(TEXT("저장 기록 없음"));
            P.Text(Detail, Left, Y + 232, 15, Color(0xd5cfbb), EFont::Regular, EAlign::Left, true);
        }
        const float FirstRow = Y + (bResult ? 308 : 214);
        for (int32 I = 0; I < Items.Num(); ++I) Action(I, Left, FirstRow + I * 47, 268, false, I == Items.Num() - 1);
        return true;
    }

    const float X = bSchool ? (P.W < 610 ? (P.W - 320) * .5f : P.W * .938f - 320) : Left;
    const float Height = bPause ? 248.f : (bNew || bLeave) ? 190.f : bConfirm ? 154.f : 371.f;
    const float Y = (P.H - Height) * .5f;
    const TCHAR* Heading = bPause ? TEXT("일시 정지") : bSettings ? TEXT("환경 설정")
        : bNew ? TEXT("새 게임을 시작할까요?") : bLeave ? TEXT("타이틀로 돌아갈까요?") : TEXT("게임을 종료할까요?");
    Panel(P, X, Y, Height, Heading, bPause, bConfirm);
    if (bPause)
    {
        const FString Goal = D.Objective();
        if (!Goal.IsEmpty())
        {
            const float LeftEdge = P.W * .062f;
            const float Top = P.W >= 810 ? Y + 36 : Y - 96;
            const float Room = (P.W >= 810 ? X - 26 : P.W - LeftEdge) - LeftEdge;
            P.Text(TEXT("[현재 목표]"), LeftEdge, Top, 16, Amber, EFont::Pixel, EAlign::Left, true);
            TArray<FString> Lines;
            Goal.ParseIntoArrayLines(Lines);
            for (int32 I = 0; I < Lines.Num(); ++I)
            {
                const float Fit = FMath::Min(1.f, Room / FMath::Max(1.f, P.Width(Lines[I], 22, EFont::Pixel)));
                P.Text(Lines[I], LeftEdge, Top + 32 + 30 * I, 22, Ink, EFont::Pixel, EAlign::Left, true, Fit);
            }
        }
        for (int32 I = 0; I < Items.Num(); ++I) Action(I, X + 19, Y + 93 + I * 47, 282, I == 0, I == 2);
    }
    else if (bConfirm)
    {
        if (bNew || bLeave)
        {
            const TCHAR* Warning = bNew ? TEXT("다음 자동 저장 때 기존 기록을 덮어씁니다.")
                : D.Checkpoint ? TEXT("마지막 저장 이후의 진행은 사라집니다.") : TEXT("이번 플레이는 아직 저장되지 않았습니다.");
            P.Text(Warning, X + 19, Y + 100, 13, Color(0xd5bf92));
        }
        Action(0, X + 19, Y + Height - 61, 137, true, false);
        Action(1, X + 164, Y + Height - 61, 137, false, true);
    }
    else
    {
        SliderStart = (X + 26) * P.Scale;
        SliderWidth = 268 * P.Scale;
        if (DraggedSetting != INDEX_NONE)
        {
            if (bPointer) DragSetting(D, MX, !FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::LeftMouseButton));
            else DraggedSetting = INDEX_NONE;
        }
        const auto Accent = Color(0xe4c68e);
        for (int32 I = 0; I < UE_ARRAY_COUNT(Sliders); ++I)
        {
            const float Row = Y + 94 + 48 * I;
            Region(I, X + 19, Row + 9, 282, 24);
            const auto& S = Sliders[I];
            const float Value = D.Preferences.Get()->*S.Value;
            const float Fill = 268 * (Value - S.Min) / (S.Max - S.Min);
            P.Text(Items[I].Label, X + 19, Row, 13, FocusedItem == I ? Accent : Ink);
            P.Text(ValueText(I, Value), X + 301, Row, 12, Accent, EFont::Mono, EAlign::Right);
            P.Rect(X + 26, Row + 19, 268, 4, Color(0x53564a));
            P.Rect(X + 26, Row + 19, Fill, 4, Accent);
            if (FocusedItem == I) P.Dot(X + 26 + Fill, Row + 21, 17, Color(0x75664b));
            P.Dot(X + 26 + Fill, Row + 21, 13, Accent);
        }
        Region(4, X + 19, Y + 268, 282, 30);
        P.Text(Items[4].Label, X + 19, Y + 283, 13, FocusedItem == 4 ? Accent : Ink);
        P.BeveledRect(X + 284, Y + 274, 17, 17, Accent);
        if (D.Preferences->bSubtitles)
        {
            P.Line(X + 287, Y + 282, X + 291, Y + 286, 2, Color(0x211b12));
            P.Line(X + 291, Y + 286, X + 298, Y + 278, 2, Color(0x211b12));
        }
        else P.Rect(X + 285, Y + 275, 15, 15, Color(0x171b16));
        Action(5, X + 19, Y + 310, 282, true, false);
    }
    return true;
}
