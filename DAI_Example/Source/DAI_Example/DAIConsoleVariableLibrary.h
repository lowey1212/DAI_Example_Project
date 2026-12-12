#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DAIConsoleVariableLibrary.generated.h"

/** Frequently read controls shared by the example pawn, animation and camera. */
UENUM(BlueprintType)
enum class EDAIConsoleVariable : uint8
{
    CharacterPhysicsDrawDebug,
    CharacterPhysicsDefaultProfile,
    AnalogInputStyle,
    StrafeStyle,
    AimStyle,
    ControlStyle,
    DrawCharacterDebugShapes,
    DrawCharacterDebugStates,
    DrawCharacterDebugGraphs,
    CameraStyle,
    OffsetRootBoneEnable,
    MMDatabaseLOD,
    OffsetRootBoneTranslationRadius,
    ThreadSafeAnimationUpdateEnable,
    LocomotionSetupMover,
    FootPlacementMode,
    FootPlacementEnable,
    FootPlacementDebug,
    Count UMETA(Hidden)
};

/** Reuses registry handles while reading the current CVar value on every call. */
UCLASS()
class DAI_EXAMPLE_API UDAIConsoleVariableLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="DAI|Console Variables")
    static int32 GetCachedConsoleVariableIntValue(EDAIConsoleVariable Variable);

    UFUNCTION(BlueprintCallable, Category="DAI|Console Variables")
    static float GetCachedConsoleVariableFloatValue(EDAIConsoleVariable Variable);

    UFUNCTION(BlueprintCallable, Category="DAI|Console Variables")
    static bool GetCachedConsoleVariableBoolValue(EDAIConsoleVariable Variable);

    static void InitializeCache();
    static void ShutdownCache();
};
