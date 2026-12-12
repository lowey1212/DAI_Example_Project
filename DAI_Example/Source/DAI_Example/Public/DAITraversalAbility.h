#pragma once

#include "Abilities/GameplayAbility.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "Camera/CameraModifier.h"
#include "Components/ActorComponent.h"
#include "MoverSimulationTypes.h"
#include "MoverTypes.h"
#include "DAITraversalAbility.generated.h"

class UAnimMontage;
class UPrimitiveComponent;
class UMoverComponent;
class USceneComponent;
class USkeletalMeshComponent;
class UDAITraversalCameraModifier;

/** Reflected fields are also the Iris payload; NetSerialize is the legacy-driver fallback. */
USTRUCT()
struct DAI_EXAMPLE_API FDAITraversalTargetData : public FGameplayAbilityTargetData
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<UAnimMontage> Montage;
    UPROPERTY() TObjectPtr<UPrimitiveComponent> Obstacle;
    UPROPERTY() FVector StartLocation = FVector::ZeroVector;
    UPROPERTY() FVector FrontLedge = FVector::ZeroVector;
    UPROPERTY() FVector FrontNormal = FVector::ZeroVector;
    UPROPERTY() FVector BackLedge = FVector::ZeroVector;
    UPROPERTY() FVector BackNormal = FVector::ZeroVector;
    UPROPERTY() FVector BackFloor = FVector::ZeroVector;
    UPROPERTY() float StartTime = 0.f;
    UPROPERTY() float PlayRate = 1.f;
    UPROPERTY() float Height = 0.f;
    UPROPERTY() float Depth = 0.f;
    UPROPERTY() float BackHeight = 0.f;
    UPROPERTY() uint8 ActionType = 0;
    UPROPERTY() bool bFront = false;
    UPROPERTY() bool bBack = false;
    UPROPERTY() bool bFloor = false;
    virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }
    bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bSuccess);
};
template<> struct TStructOpsTypeTraits<FDAITraversalTargetData> : TStructOpsTypeTraitsBase2<FDAITraversalTargetData>
{ enum { WithNetSerializer = true, WithCopy = true }; };

/** One predicted activation, GAS target data, GAS montage replication, and matching Mover root motion. */
UCLASS()
class DAI_EXAMPLE_API UDAITraversalAbility : public UGameplayAbility
{
    GENERATED_BODY()
public:
    UDAITraversalAbility();
    virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
    virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
    static bool ReadSelection(UActorComponent* Component, FDAITraversalTargetData& Out);
    static bool IsSelectionValid(const AActor* Avatar, const FDAITraversalTargetData& Data);
private:
    void ReceiveTargetData(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag Tag);
    void StartTraversal(const FDAITraversalTargetData& Data);
    UFUNCTION() void Completed();
    UFUNCTION() void Interrupted();
    UFUNCTION() void TimedOut();
    UPROPERTY() TObjectPtr<UAnimMontage> TraversalMontage;
    TWeakObjectPtr<UActorComponent> TraversalComponent;
    TWeakObjectPtr<UMoverComponent> Movement;
    TWeakObjectPtr<UPrimitiveComponent> Capsule;
    TWeakObjectPtr<UPrimitiveComponent> Obstacle;
    TWeakObjectPtr<USkeletalMeshComponent> Mesh;
    FDelegateHandle TargetDelegate;
    FTimerHandle Timeout;
    TEnumAsByte<ECollisionResponse> PreviousDynamicResponse = ECR_Block;
    bool bOwnCollisionIgnore = false;
    bool bStarted = false;
    bool bEnding = false;
};

/** Grants the traversal spec on authority, alongside the sample's existing traversal-selection component. */
UCLASS(ClassGroup=(DAI), meta=(BlueprintSpawnableComponent))
class DAI_EXAMPLE_API UDAITraversalAbilityComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UDAITraversalAbilityComponent();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    UFUNCTION(BlueprintCallable, Category="DAI|Traversal")
    static bool RequestTraversal(UActorComponent* SelectionComponent);
    void StartPresentation(UMoverComponent& Mover);
    void FinishPresentation(bool bCancelled);
    void GuardCancelledTraversal(UMoverComponent& Mover, UAnimMontage& Montage);
    void StopCancelledTraversalGuard();
    FVector GetPresentationOffset() const { return PresentationOffset; }
    uint32 GetPresentationRevision() const { return PresentationRevision; }
private:
    UFUNCTION() void BeforeMovement(const FMoverTimeStep& TimeStep, const FMoverInputCmdContext& InputCmd);
    UFUNCTION() void OnMovementRollback(const FMoverTimeStep& RestoredStep, const FMoverTimeStep& ExpungedStep);
    UFUNCTION() void OnCapsuleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit);
    UFUNCTION() void OnCancelledTraversalRollback(const FMoverTimeStep& RestoredStep, const FMoverTimeStep& ExpungedStep);
    void RestoreVisualLocation();
    void StopPresentation();

    FGameplayAbilitySpecHandle GrantedAbility;
    TWeakObjectPtr<UMoverComponent> CancelledTraversalMover;
    TWeakObjectPtr<UAnimMontage> CancelledTraversalMontage;
    FTimerHandle CancelledTraversalGuardTimer;
    TWeakObjectPtr<UMoverComponent> PresentationMover;
    TWeakObjectPtr<USceneComponent> PresentationMesh;
    TWeakObjectPtr<UPrimitiveComponent> PresentationCapsule;
    TWeakObjectPtr<UDAITraversalCameraModifier> CameraModifier;
    FVector PresentationOffset = FVector::ZeroVector;
    FVector OriginalVisualLocation = FVector::ZeroVector;
    FVector AppliedVisualLocation = FVector::ZeroVector;
    FVector PreviousPresentedCapsuleLocation = FVector::ZeroVector;
    FVector PreviousCapsuleVelocity = FVector::ZeroVector;
    FVector LandingOffset = FVector::ZeroVector;
    uint32 PresentationRevision = 0;
    float LandingBlendElapsed = 0.f;
    bool bPresentingVault = false;
    bool bSawTraversingMode = false;
    bool bHasPreviousPresentationFrame = false;
    bool bPendingRollback = false;
    bool bVisualOffsetApplied = false;
};

UCLASS(NotBlueprintable)
class UDAITraversalCameraModifier : public UCameraModifier
{
    GENERATED_BODY()
public:
    virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;
    void SetTraversalComponent(UDAITraversalAbilityComponent* Component) { Traversal = Component; }
    bool HasOffset() const { return !CameraOffset.IsNearlyZero(0.01); }
    void BeginLanding();
    void DetachFromCamera();
private:
    TWeakObjectPtr<UDAITraversalAbilityComponent> Traversal;
    FVector CameraOffset = FVector::ZeroVector;
    FVector PreviousCameraLocation = FVector::ZeroVector;
    FVector PreviousCameraVelocity = FVector::ZeroVector;
    FVector LandingCameraOffset = FVector::ZeroVector;
    uint32 PreviousPresentationRevision = 0;
    float CameraLandingElapsed = -1.f;
    bool bHasCameraSample = false;
};
