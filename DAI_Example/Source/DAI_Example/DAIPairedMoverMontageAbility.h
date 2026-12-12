#pragma once

#include "Abilities/GameplayAbility.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DAIPairedMoverMontageAbility.generated.h"

class UMoverComponent;
class UPrimitiveComponent;
struct FAnimMontageInstance;
struct FBranchingPointNotifyPayload;
class UGameplayEffect;
void QueueDAIMoverMontageRootMotion(UMoverComponent* Mover, UAnimMontage* Montage, FAnimMontageInstance* Instance, float PlayRate);

/** Plays the server-selected paired montage through GAS on authority and owner. */
UCLASS()
class DAI_EXAMPLE_API UDAIPairedMoverMontageAbility : public UGameplayAbility
{
    GENERATED_BODY()
public:
    UDAIPairedMoverMontageAbility();
    virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
    virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
private:
    UFUNCTION() void Completed();
    UFUNCTION() void Interrupted();
    UFUNCTION() void BlendOut();
    UFUNCTION() void OnMontageNotify(FName NotifyName, const FBranchingPointNotifyPayload& Payload);
    void StopPairedRootMotion(bool bStationaryTailOnly);
    UPROPERTY() TSubclassOf<UGameplayEffect> PunchDamageEffect;
    UPROPERTY() TObjectPtr<UAnimMontage> PairedMontage;
    TWeakObjectPtr<AActor> PunchVictim;
    TWeakObjectPtr<UPrimitiveComponent> MoveCollision;
    TWeakObjectPtr<UPrimitiveComponent> IgnoredPartnerCollision;
    int32 PunchMontageInstanceId = INDEX_NONE;
    bool bEnding = false;
};

UCLASS()
class DAI_EXAMPLE_API UDAIPairedMoverMontageLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="DAI|Abilities|Paired Interaction", meta=(DefaultToSelf="InteractionInitiator"))
    static bool PlayPairedMoverMontage(UMoverComponent* InMoverComponent, UAnimMontage* MontageToPlay, float StartingPosition,
        AActor* InteractionInitiator = nullptr);
};
