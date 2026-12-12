#pragma once

#include "Base/BaseCharacter.h"
#include "DAIWalkerPawn.generated.h"

class ADAIController;
class APlayerController;
class UMoverComponent;
class USkeletalMeshComponent;
struct FMoverSyncState;
struct FMoverAuxStateContext;

/** Single-driver possession and recovery for the example tank. */
UCLASS()
class DAI_EXAMPLE_API ADAIWalkerPawn : public ABaseCharacter
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintPure, Category="DAI|Walker")
    bool IsWalkerAvailable() const;

    /** Called by the existing GAS interaction's Used implementation, on authority only. */
    UFUNCTION(BlueprintCallable, Category="DAI|Walker")
    bool TryEnterWalker(APlayerController* PlayerController, APawn* Rider);

    virtual void PossessedBy(AController* NewController) override;
    virtual void UnPossessed() override;
    virtual void NotifyControllerChanged() override;
    virtual void PostInitializeComponents() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    UFUNCTION()
    void OnFirstWalkerFrame(const FMoverSyncState& SyncState, const FMoverAuxStateContext& AuxState);
    void FinishInitialPresentation(bool bInitializePose);
    TWeakObjectPtr<UMoverComponent> InitialPresentationMover;
    TWeakObjectPtr<USkeletalMeshComponent> InitialPresentationMesh;
    bool bMeshWasHidden = false;
    bool bAnimationWasPaused = false;

    UPROPERTY(ReplicatedUsing=OnRep_SeatOccupied)
    bool bSeatOccupied = false;

    UPROPERTY(Transient)
    TWeakObjectPtr<ADAIController> SavedDriver;
    UPROPERTY(Transient)
    TWeakObjectPtr<APawn> SavedRider;

    UFUNCTION()
    void OnRep_SeatOccupied();
    void SetSeatOccupied(bool bOccupied);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};
