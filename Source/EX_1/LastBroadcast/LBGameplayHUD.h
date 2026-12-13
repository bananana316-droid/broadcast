#pragma once

#include "CoreMinimal.h"

class ALBDevice;
class ALBDirector;

namespace LBGameplayHUD
{
    struct FBroadcastZone
    {
        FName Id;
        const TCHAR* Label;
    };

    const TArray<FBroadcastZone>& BroadcastZones();
    bool IsBroadcastControl(const ALBDevice* Device);
    bool CanUseBroadcastShortcuts(const ALBDirector& Director);
}
