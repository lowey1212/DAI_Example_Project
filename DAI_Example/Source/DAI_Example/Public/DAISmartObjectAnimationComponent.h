#pragma once

#include "Components/ActorComponent.h"
#include "StructUtils/InstancedStruct.h"
#include "DAISmartObjectAnimationComponent.generated.h"

USTRUCT()
struct FDAISmartObjectPlayback
{
    GENERATED_BODY()

    UPROPERTY()
    FInstancedStruct Payload;

    UPROPERTY()
    double StartedAt = 0.0;

    UPROPERTY()
    uint32 Sequence = 0;
};

UCLASS(Abstract, Blueprintable)
class DAI_EXAMPLE_API UDAISmartObjectAnimationComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UDAISmartObjectAnimationComponent();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Smart Object|Animation")
    void PublishSmartObjectPlayback(const FInstancedStruct& Payload);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Smart Object|Animation")
    void SetSmartObjectCollisionIgnored(bool bIgnore, AActor* OtherActor);

    UFUNCTION(BlueprintImplementableEvent, Category="Smart Object|Animation")
    void ApplySmartObjectPlayback(const FInstancedStruct& Payload);

private:
    UPROPERTY(ReplicatedUsing=OnRep_Playback)
    FDAISmartObjectPlayback Playback;

    UPROPERTY(ReplicatedUsing=OnRep_IgnoredActors)
    TArray<TObjectPtr<AActor>> IgnoredActors;

    UFUNCTION()
    void OnRep_Playback();

    UFUNCTION()
    void OnRep_IgnoredActors(const TArray<AActor*>& Previous);

    void ApplyCollisionState(AActor* OtherActor, bool bIgnore) const;
    double GetServerTime() const;
};
