#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DAIWalkerHelpers.generated.h"
class APawn;
/** Possession helpers for the example walker. */
UCLASS()
class DAI_EXAMPLE_API UDAIWalkerHelpers : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** Read local view input or the Mover control rotation synchronized to other peers. */
    UFUNCTION(BlueprintPure, Category="DAI|Walker")
    static FRotator GetWalkerAimRotation(APawn* Walker);

    /** Validate the authority-side return pawn and restore targeting before the saved Blueprint exit sequence. */
    UFUNCTION(BlueprintCallable, Category="DAI|Walker")
    static bool PrepareWalkerExit(APawn* Walker);

    /** Queue the dismount move after the possession change has reached the movement backend. */
    UFUNCTION(BlueprintCallable, Category="DAI|Walker")
    static void QueueWalkerExitTeleport(APawn* Rider, FVector TargetLocation, FRotator TargetRotation);

    /** Reveal the rider after the queued Mover teleport has resolved. */
    UFUNCTION(BlueprintCallable, Category="DAI|Walker")
    static void FinishWalkerExit(APawn* Rider);
};
