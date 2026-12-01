#pragma once
#include "CoreMinimal.h"

namespace VolcanicFieldViews
{
struct FView
{
    const TCHAR* Name;
    FVector Eye, Aim;
};

TArray<FView> MakeViews();
}
