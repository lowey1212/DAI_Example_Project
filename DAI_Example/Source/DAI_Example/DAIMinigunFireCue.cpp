#include "DAIMinigunFireCue.h"

#include "Abilities/GameplayAbility.h"
#include "Base/BaseCharacter.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "InventorySystem/EquipmentActor.h"
#include "Kismet/GameplayStatics.h"
#include "NativeGameplayTags.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_MinigunFireCue, "GameplayCue.DAI.Weapon.MinigunFire");

ADAIMinigunFireCue::ADAIMinigunFireCue()
{
    GameplayCueTag = TAG_MinigunFireCue;
    GameplayCueName = GameplayCueTag.GetTagName();
    bAutoDestroyOnRemove = true;
    bAllowMultipleWhileActiveEvents = false;
}

FGameplayCueParameters ADAIMinigunFireCue::MakeMinigunFireCueParameters(UGameplayAbility* Ability, bool& bCanStart)
{
    const auto* Character = Ability ? Cast<ABaseCharacter>(Ability->GetAvatarActorFromActorInfo()) : nullptr;
    auto* Weapon = Character ? Character->MainHandEquipment : nullptr;
    bCanStart = Ability && Ability->IsActive() && IsValid(Weapon) && IsValid(Weapon->SkeletalMeshComponent);

    FGameplayCueParameters Parameters;
    if (bCanStart)
    {
        Parameters.SourceObject = Weapon;
        Parameters.TargetAttachComponent = Weapon->SkeletalMeshComponent;
    }
    return Parameters;
}

bool ADAIMinigunFireCue::WhileActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters)
{
    if (!IsValid(MyTarget) || GetNetMode() == NM_DedicatedServer)
    {
        return false;
    }

    const auto* Character = Cast<ABaseCharacter>(MyTarget);
    auto* Attach = Parameters.TargetAttachComponent.Get();
    if (!IsValid(Attach) && Character && IsValid(Character->MainHandEquipment))
    {
        Attach = Character->MainHandEquipment->SkeletalMeshComponent;
    }
    if (!IsValid(Attach))
    {
        return false;
    }

    StopLoops();
    WeaponMesh = Attach;
    if (SpinUpSeconds > 0.f)
    {
        GetWorldTimerManager().SetTimer(SpinUpTimer, this, &ThisClass::StartLoops, SpinUpSeconds, false);
    }
    else
    {
        StartLoops();
    }
    return true;
}

void ADAIMinigunFireCue::StartLoops()
{
    auto* Attach = WeaponMesh.Get();
    if (!Attach)
    {
        return;
    }
    for (const FDAIMinigunEmitter& Emitter : Emitters)
    {
        if (!Emitter.System) continue;
        if (auto* Component = UNiagaraFunctionLibrary::SpawnSystemAttached(Emitter.System, Attach, Emitter.Socket,
            Emitter.Offset.GetLocation(), Emitter.Offset.Rotator(), Emitter.Offset.GetScale3D(),
            EAttachLocation::KeepRelativeOffset, false, ENCPoolMethod::None, true, false))
        {
            RunningEmitters.Add(Component);
        }
    }
    if (FireSound)
    {
        SoundLoop = UGameplayStatics::SpawnSoundAttached(FireSound, Attach, SoundSocket, FVector::ZeroVector,
            FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true, SoundVolume, SoundPitch,
            0.f, nullptr, nullptr, false);
    }
}

bool ADAIMinigunFireCue::OnRemove_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters)
{
    StopLoops();
    return true;
}

void ADAIMinigunFireCue::EndPlay(EEndPlayReason::Type Reason)
{
    StopLoops();
    Super::EndPlay(Reason);
}

void ADAIMinigunFireCue::StopLoops()
{
    if (GetWorld())
    {
        GetWorldTimerManager().ClearTimer(SpinUpTimer);
    }
    for (UNiagaraComponent* Emitter : RunningEmitters)
    {
        if (!IsValid(Emitter)) continue;
        Emitter->DeactivateImmediate();
        Emitter->DestroyComponent();
    }
    if (IsValid(SoundLoop))
    {
        SoundLoop->Stop();
        SoundLoop->DestroyComponent();
    }
    RunningEmitters.Reset();
    SoundLoop = nullptr;
    WeaponMesh.Reset();
}
