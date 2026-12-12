#include "DAIConsoleVariableLibrary.h"
#include "DAIConsoleVariableCache.h"

namespace
{
const TCHAR* const VariableNames[] = {
    TEXT("DDCVar.CharacterPhysics.DrawDebug"),
    TEXT("DDCVar.CharacterPhysics.DefaultProfile"),
    TEXT("DDCvar.AnalogInputStyle"),
    TEXT("DDCvar.StrafeStyle"),
    TEXT("DDCvar.AimStyle"),
    TEXT("DDCvar.ControlStyle"),
    TEXT("DDCvar.DrawCharacterDebugShapes"),
    TEXT("DDCvar.DrawCharacterDebugStates"),
    TEXT("DDCvar.DrawCharacterDebugGraphs"),
    TEXT("DDCvar.CameraStyle"),
    TEXT("a.AnimNode.OffsetRootBone.Enable"),
    TEXT("DDCvar.MMDatabaseLOD"),
    TEXT("DDCvar.OffsetRootBone.TranslationRadius"),
    TEXT("DDCVar.ThreadSafeAnimationUpdate.Enable"),
    TEXT("DDCVar.LocomotionSetupMover"),
    TEXT("DDCVar.FootPlacementMode"),
    TEXT("a.AnimNode.FootPlacement.Enable"),
    TEXT("a.AnimNode.FootPlacement.Debug")
};
static_assert(UE_ARRAY_COUNT(VariableNames) == static_cast<int32>(EDAIConsoleVariable::Count));

FDAIConsoleVariableCache& Cache()
{
    static FDAIConsoleVariableCache Instance(VariableNames);
    return Instance;
}
}

void UDAIConsoleVariableLibrary::InitializeCache() { (void)Cache(); }
void UDAIConsoleVariableLibrary::ShutdownCache() { Cache().Shutdown(); }

int32 UDAIConsoleVariableLibrary::GetCachedConsoleVariableIntValue(EDAIConsoleVariable Variable)
{
    return Cache().Read<int32>(static_cast<int32>(Variable));
}

float UDAIConsoleVariableLibrary::GetCachedConsoleVariableFloatValue(EDAIConsoleVariable Variable)
{
    return Cache().Read<float>(static_cast<int32>(Variable));
}

bool UDAIConsoleVariableLibrary::GetCachedConsoleVariableBoolValue(EDAIConsoleVariable Variable)
{
    return Cache().Read<int32>(static_cast<int32>(Variable)) != 0;
}
