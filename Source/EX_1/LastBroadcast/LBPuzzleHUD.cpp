#include "LBFramework.h"
#include "LBHudPainter.h"

using namespace LBHudPaint;

void ALBHUD::DrawPuzzleOrNote(const ALBDirector& D)
{
    if (Canvas->ClipX <= 0 || Canvas->ClipY <= 0 || !FSlateApplication::IsInitialized()) return;
    const FHudPainter P(*Canvas, KoreanFont, 744.f, FMath::Clamp(Canvas->ClipY, 480.f, 540.f));
    const float L = FMath::RoundToFloat((P.W - 680) * .5f);
    const float T = FMath::RoundToFloat((P.H - 434) * .5f);
    const auto& State = GPuzzleRuntime;
    float MX = -1, MY = -1;
    if (PlayerOwner) PlayerOwner->GetMousePosition(MX, MY);
    const auto Hit = [&](FName Id, float X, float Y, float W, float H)
    {
        AddHitBox(FVector2D(L+X,T+Y) * P.Scale, FVector2D(W,H) * P.Scale, Id, true, 1);
        return MX / P.Scale >= L+X && MX / P.Scale < L+X+W && MY / P.Scale >= T+Y && MY / P.Scale < T+Y+H;
    };
    const auto Label = [&](const FString& S, float X, float Y, float Size, uint32 Tint, EAlign Align = EAlign::Left)
    {
        P.Text(S, L+X, T+Y, Size, Color(Tint), EFont::Pixel, Align);
    };
    const auto Box = [&](float X, float Y, float W, float H, uint32 RGB, float Opacity = 1.f)
    {
        P.Rect(L+X, T+Y, W, H, Color(RGB, Opacity));
    };
    const auto Lamp = [&](float X, float Y, float Size, uint32 Tint, bool bGlow = false)
    {
        P.Dot(L+X, T+Y, Size, Color(Tint), bGlow);
    };
    const auto Stroke = [&](float X, float Y, float X2, float Y2, float Width, uint32 Tint)
    {
        P.Line(L+X, T+Y, L+X2, T+Y2, Width, Color(Tint));
    };

    constexpr uint32 Ivory = 0xf2e9cd, Gold = 0xffc15d, Night = 0x141813, Mint = 0xb0e5a7;
    constexpr uint32 Pen = 0x342f24, Red = 0x933523;
    const bool bNote = D.Menu == TEXT("Note");
    const bool bPaper = bNote || D.ActivePuzzle == TEXT("MID_A");
    const bool bWire = D.ActivePuzzle == TEXT("P01");
    const bool bGrid = D.ActivePuzzle == TEXT("MID_B");
    const uint32 Accent = bWire ? Gold : Mint;
    const bool bExitHover = Hit(TEXT("Close"), 535, 19, 118, 36);
    Box(-5, 9, 690, 435, 0x050603, .74f);
    if (bPaper)
    {
        Box(-4, 4, 685, 434, 0x887658);
        Box(0, 0, 680, 434, 0xded2b1);
        Box(7, 0, 2, 434, 0xf5e9c9);
        Box(11, 0, 1, 434, 0xa39472);
        Box(35, 9, 1, 415, Red, .47f);
        for (int32 I = 0; I < 7; ++I)
        {
            Lamp(22, 34 + 61*I, 13, 0xf7eacd);
            Lamp(22, 33 + 61*I, 10, 0x27241b);
        }
        Box(52, 24, 82, 28, Red);
        Box(54, 26, 78, 24, 0xded2b1);
        Label(bNote ? TEXT("교내 기록") : TEXT("자료실"), 93, 38, 16, Red, EAlign::Center);
        Label(bNote ? D.ModalTitle : FString(TEXT("문서 반출 대장")), 150, 37, 24, Pen);
    }
    else
    {
        P.BeveledRect(L-2, T-2, 684, 441, Color(0x12120f), 5);
        P.BeveledRect(L, T, 680, 434, Color(bWire ? 0x6a6859 : 0x495749), 4);
        Box(4, 3, 672, 1, 0xffedc3, .46f);
        Box(6, 6, 668, 422, bWire ? 0x313129 : 0x182821);
        Box(8, 8, 664, 53, 0x161913);
        for (float X : {15.f, 665.f})
        {
            for (float Y : {15.f,419.f})
            {
                Lamp(X, Y+1, 10, 0x080906);
                Lamp(X, Y, 8, 0x938d76);
                Stroke(X-2,Y+2,X+2,Y-2,1.5f,Night);
            }
        }
        Lamp(39, 36, 9, Accent, true);
        Label(bWire ? TEXT("배전실   /   비상 전원") : TEXT("교실 1   /   잠금 회로"), 56, 35, 22, Ivory);
    }
    Box(535, 19, 118, 36, bPaper ? Pen : Ivory, bExitHover ? .26f : .08f);
    Label(TEXT("닫기  [Esc]"), 594, 37, 15, bPaper ? Pen : Ivory, EAlign::Center);

    if (bNote)
    {
        TArray<FString> Lines;
        D.ModalText.ParseIntoArrayLines(Lines, false);
        const float Step = FMath::Min(40.f, 334.f / FMath::Max(1, Lines.Num()));
        const float Size = FMath::Min(18.f, Step * .8f);
        Box(52, 76, 601, 2, Pen);
        for (int32 I = 0; I < Lines.Num(); ++I)
        {
            const float Y = 78 + (I + .5f) * Step;
            Box(52, Y + Step * .5f, 601, 1, 0x998e74);
            const float Fit = FMath::Min(1.f, 584.f / FMath::Max(1.f, P.Width(Lines[I], Size, EFont::Pixel)));
            P.Text(Lines[I], L+60, T+Y, Size, Color(Pen), EFont::Pixel, EAlign::Left, false, Fit);
        }
    }
    else if (bWire)
    {
        Label(TEXT("차단기 두 개로 전선 여섯 줄을 모두 켜세요."), 33, 86, 18, Ivory);
        Box(28, 110, 624, 251, 0x797765);
        Box(29, 111, 622, 249, 0x161a16);
        for (int32 I = 0; I < 21; ++I)
        {
            Box(40+30*I, 119, 1, 233, 0x242823);
        }
        for (int32 I = 0; I < 8; ++I) Box(36, 130+30*I, 608, 1, 0x242823);
        // The two bus switches flank three branches. Every lamp is tied to one actual circuit.
        const FVector2D Nodes[] = {{340,155},{118,235},{340,235},{562,235},{340,315}};
        int32 Lit = 0, On = 0;
        for (int32 Wire = 0; Wire < 6; ++Wire)
        {
            const FVector2D A = Nodes[State.Circuits[Wire][0]];
            const FVector2D B = Nodes[State.Circuits[Wire][1]];
            const FVector2D Mid = (A+B)*.5;
            const bool bLit = State.Powered(Wire);
            Lit += bLit;
            Stroke(A.X,A.Y,B.X,B.Y,9,0x090c09);
            Stroke(A.X,A.Y,B.X,B.Y,5,bLit ? 0xd88930 : 0x565950);
            Stroke(A.X,A.Y,B.X,B.Y,2,bLit ? 0xffdf87 : 0x7a7c6c);
            Lamp(Mid.X,Mid.Y,21,0x090d09);
            Lamp(Mid.X,Mid.Y,16,0x746d51);
            Lamp(Mid.X,Mid.Y,12,bLit ? 0xffcf57 : 0x302e24,bLit);
            if (bLit) Lamp(Mid.X-1,Mid.Y-1,6,0xfff6c4);
        }
        for (int32 I = 0; I < 5; ++I)
        {
            const float X = Nodes[I].X, Y = Nodes[I].Y;
            const bool bOn = State.P01_Nodes[I];
            On += bOn;
            const bool bOver = Hit(FName(*FString::Printf(TEXT("P01_Node%d"), I)), X-55, Y-29, 110, 58);
            Box(X-55,Y-28,110,59,0x070907);
            Box(X-54,Y-27,108,54,bOver ? Ivory : bOn ? Gold : 0x777565);
            Box(X-52,Y-25,104,50,bOn ? 0x524028 : 0x34342c);
            Box(X-44,Y-19,30,39,0x100f0c);
            const float Top = Y+(bOn ? -17 : 0);
            Box(X-42,Top,26,17,bOn ? Gold : 0xc2bda6);
            Box(X-41,Top+1,24,2,Ivory);
            Box(X-40,Top+13,22,2,0x7c694b);
            Label(FString::Printf(TEXT("%02d"), I+1),X+17,Y-9,15,0xbfbba8,EAlign::Center);
            Label(bOn ? TEXT("켜짐") : TEXT("꺼짐"),X+17,Y+10,16,bOn ? Gold : Ivory,EAlign::Center);
        }
        Label(FString::Printf(TEXT("전선   %d / 6"), Lit), 33, 393, 18, Gold);
        Label(FString::Printf(TEXT("차단기   %d / 2"), On), 199, 393, 18, On > 2 ? 0xff9073 : Ivory);
        Label(On > 2 ? TEXT("과부하! 차단기를 내려 주세요.") : TEXT("다시 누르면 꺼집니다."), 647, 393, 16,
            On > 2 ? 0xff9073 : 0xcfc9b0,EAlign::Right);
    }
    else if (bPaper)
    {
        const FIntPoint Sum = State.BagTotals();
        const bool bHeavy = Sum.X > State.Capacity;
        Label(FString::Printf(TEXT("%dkg을 넘지 않게 중요도 %d점의 자료를 담으세요."), State.Capacity, State.MIDA_MaxValue), 52, 79, 18, Pen);
        Box(52,103,601,2,Pen);
        Label(TEXT("자료명"), 101, 122, 15, Pen);
        Label(TEXT("무게"), 374, 122, 15, Pen, EAlign::Center);
        Label(TEXT("중요도"), 469, 122, 15, Pen, EAlign::Center);
        Label(TEXT("가방"), 588, 122, 15, Pen, EAlign::Center);
        const TCHAR* Names[] = {TEXT("교장실 보안 서류함"),TEXT("방송 녹음 테이프 상자"),TEXT("구관 배선 도면철"),TEXT("야간 순찰 일지"),TEXT("방송부 출석부")};
        for (int32 I = 0; I < 5; ++I)
        {
            const float Y = 139+I*42;
            const bool bIn = State.MIDA_Selected[I];
            const bool bOver = Hit(FName(*FString::Printf(TEXT("MIDA_Item%d"), I)),52,Y,601,42);
            if (bIn || bOver) Box(52,Y,601,42,bIn ? 0xb7bd91 : 0xf7e9c0);
            Box(52,Y,601,1,0x82775d);
            Box(62,Y+12,18,18,Pen);
            Box(64,Y+14,14,14,0xeee3c5);
            if (bIn)
            {
                Stroke(65,Y+19,71,Y+25,3,Red);
                Stroke(71,Y+25,82,Y+10,3,Red);
            }
            Label(Names[I],101,Y+21,17,Pen);
            Label(FString::Printf(TEXT("%d kg"),State.Weights[I]),374,Y+21,17,Pen,EAlign::Center);
            Label(FString::Printf(TEXT("%d점"),State.Values[I]),469,Y+21,17,Pen,EAlign::Center);
            Box(545,Y+7,86,28,bIn ? Red : Pen,bOver || bIn ? 1.f : .13f);
            Label(bIn ? TEXT("빼기") : TEXT("담기"),588,Y+21,16,bOver || bIn ? Ivory : Pen,EAlign::Center);
        }
        Box(52,349,601,2,Pen);
        Label(FString::Printf(TEXT("무게   %d / %d kg"),Sum.X,State.Capacity),62,380,19,bHeavy ? Red : Pen);
        Label(FString::Printf(TEXT("중요도   %d / %d점"),Sum.Y,State.MIDA_MaxValue),640,380,19,Pen,EAlign::Right);
        Label(bHeavy ? TEXT("무게 초과! 자료를 빼 주세요.") : TEXT("자료를 누르면 가방에 넣거나 뺄 수 있습니다."),62,409,15,bHeavy ? Red : 0x58503e);
    }
    else if (bGrid)
    {
        Label(TEXT("불이 켜진 칸에서 상하좌우로 한 칸씩 출구까지 이으세요."), 33, 86, 18, Ivory);
        const FIntPoint Head = State.MIDB_PathStack.IsEmpty() ? FIntPoint(0,0) : State.MIDB_PathStack.Last();
        const auto Position = [](const FIntPoint& Cell) {return FVector2D(79 + Cell.Y*72, 153 + Cell.X*72);};
        Box(34,109,306,304,0x4c6050);
        Box(36,111,302,300,0x0a120f);
        int32 Choices = 0;
        for (int32 Row = 0; Row < 4; ++Row)
        {
            for (int32 Col = 0; Col < 4; ++Col)
            {
                const FIntPoint Cell(Row, Col);
                const FVector2D At = Position(Cell);
                const float X = At.X, Y = At.Y;
                const int32 Type = State.MIDB_Grid[Row][Col];
                const bool bWall = Type == 1 || Type == 2, bTarget = Type == 3;
                const bool bUsed = State.MIDB_Visited[Row][Col];
                const bool bNext = !bWall && !bUsed && FMath::Abs(Head.X-Row)+FMath::Abs(Head.Y-Col) == 1;
                const bool bOver = Hit(FName(*FString::Printf(TEXT("MIDB_Cell_%d_%d"), Row, Col)),X-32,Y-32,64,64);
                Choices += bNext;
                Box(X-32,Y-32,64,64,bOver ? Ivory : bTarget ? Gold : bNext ? Mint : 0x424f43);
                Box(X-30,Y-30,60,60,bWall ? 0x222623 : bUsed ? 0x384230 : bNext ? 0x284336 : 0x15251f);
                if (bWall)
                {
                    for (int32 I=0; I<6; ++I) Box(X-26,Y-26+I*10,52,2,0x323530);
                    const uint32 Mark = Type == 2 ? 0xf08769 : 0x888a7a;
                    Stroke(X-10,Y-10,X+10,Y+10,4,Mark);
                    Stroke(X+10,Y-10,X-10,Y+10,4,Mark);
                }
                else if (bTarget) Label(TEXT("출구"), X,Y,17, Gold, EAlign::Center);
                else if (bNext)
                {
                    Lamp(X,Y,16,Mint);
                    Lamp(X,Y,10,0x253b2d);
                }
                else if (!bUsed) Lamp(X,Y,6,0x526c57);
            }
        }
        for (int32 I=0; I<State.MIDB_PathStack.Num(); ++I)
        {
            const FVector2D A = Position(State.MIDB_PathStack[I]);
            if (I > 0)
            {
                const FVector2D B = Position(State.MIDB_PathStack[I-1]);
                Stroke(A.X,A.Y,B.X,B.Y,5,0x90bc7c);
            }
            Lamp(A.X,A.Y,13,Mint);
        }
        const FVector2D Now = Position(Head);
        Lamp(Now.X,Now.Y,26,Gold,true);
        Lamp(Now.X,Now.Y,13,0xffedab);
        Lamp(384,141,15,Gold,true);
        Label(TEXT("현재 위치"),405,141,17,Ivory);
        Lamp(384,179,15,Mint);
        Lamp(384,179,9,0x182821);
        Label(TEXT("이동할 수 있는 칸"),405,179,17,Ivory);
        Stroke(378,211,390,223,3,0xbd957f);
        Stroke(390,211,378,223,3,0xbd957f);
        Label(TEXT("끊어진 칸"),405,217,17,Ivory);
        for (int32 I=0; I<2; ++I)
        {
            const float Y=249+I*55;
            const bool bOver = Hit(I ? TEXT("MIDB_Reset") : TEXT("MIDB_Backtrack"),372,Y,273,44);
            Box(372,Y+3,273,44,0x0c110d);
            Box(372,Y,273,44,bOver ? Ivory : 0x859783);
            Box(374,Y+2,269,40,bOver ? 0x47634b : 0x2b4032);
            Label(I ? TEXT("처음부터") : TEXT("한 칸 뒤로"),508,Y+22,17,Ivory,EAlign::Center);
        }
        if (D.ToastRemaining > 0) Label(D.Toast, 645, 389, 14, 0xffac84, EAlign::Right);
        else if (Choices == 0) Label(TEXT("막다른 길입니다. 한 칸 뒤로!"),645,389,15,Gold,EAlign::Right);
    }
    else
    {
        Label(TEXT("지금은 사용할 수 없습니다."),340,205,18,Ivory,EAlign::Center);
#if !UE_BUILD_SHIPPING
        if (D.bDebug && D.PrototypePuzzlesEnabled())
        {
            Hit(TEXT("Solve"),240,250,200,42);
            Box(240,250,200,42,Night);
            Label(TEXT("개발용 완료"),340,271,16,Ivory,EAlign::Center);
        }
#endif
    }
}
