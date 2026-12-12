#pragma once

#include "GameplayCueNotify_Actor.h"
#include "DAIMinigunFireCue.generated.h"

class UAudioComponent;
class UGameplayAbility;
class UNiagaraComponent;
class UNiagaraSystem;
class USoundBase;

USTRUCT()
struct FDAIMinigunEmitter
{
    GENERATED_BODY()

    UPROPERTY(EditDefaultsOnly, Category = "Weapon|Presentation")
    TObjectPtr<UNiagaraSystem> System;

    UPROPERTY(EditDefaultsOnly, Category = "Weapon|Presentation")
    FName Socket;

    UPROPERTY(EditDefaultsOnly, Category = "Weapon|Presentation")
    FTransform Offset;
};

UCLASS()
class DAI_EXAMPLE_API ADAIMinigunFireCue : public AGameplayCueNotify_Actor
{
    GENERATED_BODY()

public:
    ADAIMinigunFireCue();

    UFUNCTION(BlueprintPure, Category = "Weapon|Presentation")
    static FGameplayCueParameters MakeMinigunFireCueParameters(UGameplayAbility* Ability, bool& bCanStart);

    bool WhileActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) override;
    bool OnRemove_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) override;
    void EndPlay(EEndPlayReason::Type Reason) override;

    UPROPERTY(EditDefaultsOnly, Category = "Weapon|Presentation")
    TArray<FDAIMinigunEmitter> Emitters;

    UPROPERTY(EditDefaultsOnly, Category = "Weapon|Presentation")
    TObjectPtr<USoundBase> FireSound;

    UPROPERTY(EditDefaultsOnly, Category = "Weapon|Presentation", meta = (ClampMin = "0.0"))
    float SpinUpSeconds = 0.f;

    UPROPERTY(EditDefaultsOnly, Category = "Weapon|Presentation")
    FName SoundSocket;

    UPROPERTY(EditDefaultsOnly, Category = "Weapon|Presentation")
    float SoundVolume = 1.f;

    UPROPERTY(EditDefaultsOnly, Category = "Weapon|Presentation")
    float SoundPitch = 1.f;

private:
    void StartLoops();
    void StopLoops();

    UPROPERTY(Transient)
    TArray<TObjectPtr<UNiagaraComponent>> RunningEmitters;

    UPROPERTY(Transient)
    TObjectPtr<UAudioComponent> SoundLoop;

    TWeakObjectPtr<USceneComponent> WeaponMesh;
    FTimerHandle SpinUpTimer;
};
