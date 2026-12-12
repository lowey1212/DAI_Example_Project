#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Components/SceneComponent.h"
#include "MoverSimulationTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "DAIRuntimeOptimization.generated.h"

class ABaseCharacter;
class UMoverComponent;
class USkeletalMeshComponent;
class UPhysicsControlComponent;

/** Keeps full-rate Physics Control for gameplay; parks only distant, unseen idle bodies. */
UCLASS()
class DAI_EXAMPLE_API UDAIPhysicsActivityComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UDAIPhysicsActivityComponent();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
    bool IsPhysicsParked() const { return bParked; }
    void WakePhysics();
    void QueueDismount(UMoverComponent* Mover, const FVector& Location, const FRotator& Rotation);
    void RevealAfterMoverTeleport(UMoverComponent* Mover);
private:
    void OnPhysicsProfileChanged(FName Profile);
    void OnRootTransformUpdated(USceneComponent* Component, EUpdateTransformFlags Flags, ETeleportType Teleport);
    UFUNCTION()
    void OnMoverTeleported(const FVector& FromLocation, const FQuat& FromRotation,
        const FVector& ToLocation, const FQuat& ToRotation);
    void ResetAfterTeleport();
    UFUNCTION()
    void OnDismountSimulationFrame(const FMoverTimeStep& TimeStep, FMoverSyncState& SyncState, FMoverAuxStateContext& AuxState);
    void ClearDismount();
    UFUNCTION()
    void OnRevealTeleportSucceeded(const FVector& FromLocation, const FQuat& FromRotation,
        const FVector& ToLocation, const FQuat& ToRotation);
    UFUNCTION()
    void OnRevealTeleportFailed(const FVector& FromLocation, const FQuat& FromRotation,
        const FVector& ToLocation, const FQuat& ToRotation, ETeleportFailureReason Reason);
    void CompleteTeleportReveal();
    void UnbindTeleportReveal();
    TWeakObjectPtr<UMoverComponent> RevealMover;
    TWeakObjectPtr<UMoverComponent> DismountMover;
    TWeakObjectPtr<AController> DismountController;
    FVector DismountLocation = FVector::ZeroVector;
    FRotator DismountRotation = FRotator::ZeroRotator;
    TWeakObjectPtr<UMoverComponent> PhysicsMover;
    TWeakObjectPtr<AController> ReturningController;
    FTimerHandle RevealDeadline;
    TWeakObjectPtr<USceneComponent> TeleportRoot;
    FDelegateHandle TeleportHandle;
    void ParkPhysics();
    TWeakObjectPtr<ABaseCharacter> Pawn;
    TWeakObjectPtr<USkeletalMeshComponent> Mesh;
    TWeakObjectPtr<UPhysicsControlComponent> Physics;
    TWeakObjectPtr<UObject> ParkedPhysicsAsset;
    TArray<uint8> SavedSimulating;
    TArray<float> SavedBlendWeights;
    FDelegateHandle ProfileHandle;
    FVector PreviousLocation = FVector::ZeroVector;
    FRotator PreviousRotation = FRotator::ZeroRotator;
    float IdleSeconds = 0.f;
    bool bParked = false;
    bool bOwnedPhysicsTick = false;
    bool bNeedsFreshTargets = false;
    bool bWasHidden = false;
    bool bWasAnimationCulled = false;
};

/** Low-rate audit of empty mesh placeholders, including runtime equipment actors. */
UCLASS()
class DAI_EXAMPLE_API UDAIRuntimeOptimizationSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    void RefreshComponents();
    bool HasViewerNear(const FVector& Location, float Radius) const;
    bool HasViewers() const { return !ViewerLocations.IsEmpty(); }
private:
    void WakeChangedEmptyMeshes(UWorld* World, ELevelTick TickType, float DeltaTime);
    FDelegateHandle PreActorTickHandle;
    FTimerHandle RefreshTimer;
    TArray<FVector> ViewerLocations;
    TSet<TWeakObjectPtr<USkeletalMeshComponent>> ParkedEmptyMeshes;
};
