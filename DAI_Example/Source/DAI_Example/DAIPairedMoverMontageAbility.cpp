#include "DAIPairedMoverMontageAbility.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystem/DAIPairedInteractionAbility.h"
#include "AbilitySystem/DAI_GameplayTags.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/PrimitiveComponent.h"
#include "DefaultMovementSet/LayeredMoves/AnimRootMotionLayeredMove.h"
#include "MotionWarpingComponent.h"
#include "MoverComponent.h"
#include "NativeGameplayTags.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/StructOnScope.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_DAI_PairedMontageEvent, "Event.DAI.PairedInteraction.Montage");

namespace
{
const FName PunchImpactNotify(TEXT("DAI_PairedPunchImpact"));
}

void QueueDAIMoverMontageRootMotion(UMoverComponent* Mover, UAnimMontage* Montage, FAnimMontageInstance* Instance, float PlayRate)
{
    Mover->CancelFeaturesWithTag(Mover_AnimRootMotion_Montage, false);
    // Construct through the reflected struct: UE 5.8 does not export
    // the async variant's OnStart_Async for external vtable creation.
    auto Storage = MakeShared<FStructOnScope>(Mover->IsBackendAsync()
        ? FLayeredMove_AnimRootMotion_SimDriven::StaticStruct() : FLayeredMove_AnimRootMotion::StaticStruct());
    TSharedPtr<FLayeredMove_AnimRootMotion> Move(Storage,
        reinterpret_cast<FLayeredMove_AnimRootMotion*>(Storage->GetStructMemory()));
    Move->MontageState.Montage = Montage;
    Move->MontageState.PlayRate = PlayRate;
    Move->MontageState.StartingMontagePosition = Instance->GetPosition();
    Move->MontageState.CurrentPosition = Instance->GetPosition();
    Move->MontageState.BlendOutTimeSeconds = Montage->GetDefaultBlendOutTime();
    Move->MontageState.bEnableAutoBlendOut = Montage->CompositeSections.IsEmpty() || Montage->CompositeSections.Last().NextSectionName == NAME_None;
    Move->DurationMs = (Montage->GetPlayLength() - Instance->GetPosition()) / FMath::Max(PlayRate * Montage->RateScale, SMALL_NUMBER) * 1000.f;
    Move->MixMode = EMoveMixMode::OverrideAll;
    Mover->QueueLayeredMove(Move);
}

UDAIPairedMoverMontageAbility::UDAIPairedMoverMontageAbility()
{
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerInitiated;
    NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ServerOnly;
    InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
    SetAssetTags(FGameplayTagContainer(TAG_Ability_Attack_PairedInteraction));
    // BP_GA_Fists uses this physical damage effect.
    static ConstructorHelpers::FClassFinder<UGameplayEffect> FistDamage(
        TEXT("/Game/DAIExamples/GameplayAbilities/Player/GameplayAbilities/WeaponAbilities/Swords/BP_GE_SwordAndShieldDMG"));
    PunchDamageEffect = FistDamage.Class;
}

bool UDAIPairedMoverMontageLibrary::PlayPairedMoverMontage(UMoverComponent* InMoverComponent,
    UAnimMontage* MontageToPlay, float StartingPosition, AActor* InteractionInitiator)
{
    AActor* Avatar = InMoverComponent ? InMoverComponent->GetOwner() : nullptr;
    auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Avatar);
    if (!Avatar || !Avatar->HasAuthority() || !ASC || !MontageToPlay || !FMath::IsFinite(StartingPosition)) return false;
    FGameplayEventData Event;
    // GAS forwards event payloads to the owning instance only for a valid tag.
    Event.EventTag = TAG_DAI_PairedMontageEvent;
    AActor* Initiator = InteractionInitiator ? InteractionInitiator : Avatar;
    Event.Instigator = Initiator;
    if (auto* InitiatorASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Initiator))
    {
        for (UClass* Class : {UDAIPairedTakedownAbility::StaticClass(), UDAIPairedInteractionAbility::StaticClass()})
        {
            const auto* Spec = InitiatorASC->FindAbilitySpecFromClass(Class);
            const auto* Selection = Spec ? Cast<UDAIPairedInteractionAbility>(Spec->GetPrimaryInstance()) : nullptr;
            AActor* Partner = Selection ? Selection->GetMatchedParticipant() : nullptr;
            if (!Partner) continue;
            if (Avatar == Initiator) Event.Target = Partner;
            else if (Avatar == Partner) Event.Target = Initiator;
            break;
        }
    }
    Event.OptionalObject = MontageToPlay;
    Event.EventMagnitude = StartingPosition;
    // GAS also queues this safely when the ability list is locked. The spec is
    // removed after playback instead of accumulating an ability per interaction.
    FGameplayAbilitySpec Spec(UDAIPairedMoverMontageAbility::StaticClass(), 1);
    return ASC->GiveAbilityAndActivateOnce(Spec, &Event).IsValid();
}

void UDAIPairedMoverMontageAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo,
    const FGameplayEventData* TriggerEventData)
{
    PairedMontage = TriggerEventData ? Cast<UAnimMontage>(const_cast<UObject*>(TriggerEventData->OptionalObject.Get())) : nullptr;
    AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
    auto* Mover = Avatar ? Avatar->FindComponentByClass<UMoverComponent>() : nullptr;
    const float Start = TriggerEventData ? TriggerEventData->EventMagnitude : 0.f;
    if (!Mover || !PairedMontage || !FMath::IsFinite(Start) || Start < 0.f || Start >= PairedMontage->GetPlayLength())
    { EndAbility(Handle, ActorInfo, ActivationInfo, true, true); return; }
    auto* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, NAME_None,
        PairedMontage, 1.f, NAME_None, true, 1.f, Start, true);
    Task->OnCompleted.AddDynamic(this, &ThisClass::Completed);
    Task->OnInterrupted.AddDynamic(this, &ThisClass::Interrupted);
    Task->OnCancelled.AddDynamic(this, &ThisClass::Interrupted);
    Task->OnBlendOut.AddDynamic(this, &ThisClass::BlendOut);
    Task->ReadyForActivation();
    if (!IsActive()) return;
    UAnimInstance* Anim = ActorInfo->GetAnimInstance();
    FAnimMontageInstance* Instance = Anim ? Anim->GetActiveInstanceForMontage(PairedMontage) : nullptr;
    if (!Instance) { EndAbility(Handle, ActorInfo, ActivationInfo, true, true); return; }
    const AActor* Partner = TriggerEventData ? TriggerEventData->Target.Get() : nullptr;
    auto* Capsule = Cast<UPrimitiveComponent>(Avatar->GetRootComponent());
    auto* PartnerCapsule = Partner ? Cast<UPrimitiveComponent>(Partner->GetRootComponent()) : nullptr;
    if (Capsule && PartnerCapsule && Capsule != PartnerCapsule && !Capsule->GetMoveIgnoreComponents().Contains(PartnerCapsule))
    {
        Capsule->IgnoreComponentWhenMoving(PartnerCapsule, true);
        MoveCollision = Capsule;
        IgnoredPartnerCollision = PartnerCapsule;
    }
    if (ActorInfo->IsNetAuthority() && TriggerEventData && TriggerEventData->Instigator.Get() == Avatar && PunchDamageEffect)
    {
        PunchVictim = const_cast<AActor*>(TriggerEventData->Target.Get());
        if (PunchVictim.IsValid())
        {
            PunchMontageInstanceId = Instance->GetInstanceID();
            Anim->OnPlayMontageNotifyBegin.AddDynamic(this, &ThisClass::OnMontageNotify);
        }
    }
    UE_LOG(LogTemp, Verbose, TEXT("DAI_PAIRED montage=%s authority=%d local=%d start=%.3f punch_victim=%s"),
        *GetNameSafe(PairedMontage), Avatar->HasAuthority(), ActorInfo->IsLocallyControlled(), Start, *GetNameSafe(PunchVictim.Get()));
    if (PairedMontage->HasRootMotion())
    {
        // As in Epic's Mover montage proxy, Mover owns the root motion.
        Instance->PushDisableRootMotion();
        // The autonomous pawn must simulate the same move between server updates.
        // Disabling animation root motion without this leaves it correction-driven.
        if (Avatar->HasAuthority() || ActorInfo->IsLocallyControlled())
        {
            QueueDAIMoverMontageRootMotion(Mover, PairedMontage, Instance, 1.f);
        }
    }
}

void UDAIPairedMoverMontageAbility::OnMontageNotify(FName NotifyName, const FBranchingPointNotifyPayload& Payload)
{
    if (NotifyName != PunchImpactNotify || Payload.MontageInstanceID != PunchMontageInstanceId ||
        !IsActive() || !GetCurrentActorInfo()->IsNetAuthority()) return;

    AActor* Victim = PunchVictim.Get();
    PunchVictim.Reset();
    PunchMontageInstanceId = INDEX_NONE;
    auto* Source = GetAbilitySystemComponentFromActorInfo();
    auto* Target = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Victim);
    if (!Source || !Target || Source == Target || !IsValid(Victim) || Victim->IsActorBeingDestroyed()) return;

    const FGameplayEffectSpecHandle Damage = MakeOutgoingGameplayEffectSpec(PunchDamageEffect, GetAbilityLevel());
    if (Damage.IsValid())
    {
        Source->ApplyGameplayEffectSpecToTarget(*Damage.Data.Get(), Target);
        UE_LOG(LogTemp, Verbose, TEXT("DAI_PAIRED punch impact attacker=%s victim=%s"), *GetNameSafe(GetAvatarActorFromActorInfo()), *GetNameSafe(Victim));
    }
}

void UDAIPairedMoverMontageAbility::Completed()
{ EndAbility(GetCurrentAbilitySpecHandle(), GetCurrentActorInfo(), GetCurrentActivationInfo(), true, false); }

void UDAIPairedMoverMontageAbility::Interrupted()
{ EndAbility(GetCurrentAbilitySpecHandle(), GetCurrentActorInfo(), GetCurrentActivationInfo(), true, true); }

void UDAIPairedMoverMontageAbility::BlendOut()
{
    // A stationary blend tail should let locomotion resume on both peers while the pose fades out.
    StopPairedRootMotion(true);
}

void UDAIPairedMoverMontageAbility::StopPairedRootMotion(bool bStationaryTailOnly)
{
    AActor* Avatar = GetAvatarActorFromActorInfo();
    auto* Mover = Avatar ? Avatar->FindComponentByClass<UMoverComponent>() : nullptr;
    if (!Mover || !PairedMontage || !PairedMontage->HasRootMotion()) return;
    const auto* Move = Mover->GetSyncState().LayeredMoves.FindActiveMove<FLayeredMove_AnimRootMotion>();
    if (!Move || Move->MontageState.Montage != PairedMontage) return;
    if (bStationaryTailOnly)
    {
        const float End = PairedMontage->GetPlayLength();
        const float Start = FMath::Clamp(Move->MontageState.CurrentPosition, 0.f, End);
        const FTransform Remaining = UMotionWarpingUtilities::ExtractRootMotionFromAnimation(PairedMontage, Start, End);
        if (!Remaining.GetTranslation().IsNearlyZero(1.f) || !Remaining.GetRotation().IsIdentity(.001f)) return;
    }
    Mover->CancelFeaturesWithTag(Mover_AnimRootMotion_Montage, false);
}

void UDAIPairedMoverMontageAbility::EndAbility(FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo,
    bool bReplicateEndAbility, bool bWasCancelled)
{
    if (bEnding) return;
    TGuardValue<bool> Guard(bEnding, true);
    UAnimInstance* Anim = ActorInfo ? ActorInfo->GetAnimInstance() : nullptr;
    if (Anim) Anim->OnPlayMontageNotifyBegin.RemoveDynamic(this, &ThisClass::OnMontageNotify);
    PunchVictim.Reset();
    PunchMontageInstanceId = INDEX_NONE;
    StopPairedRootMotion(false);
    PairedMontage = nullptr;
    if (MoveCollision.IsValid() && IgnoredPartnerCollision.IsValid())
        MoveCollision->IgnoreComponentWhenMoving(IgnoredPartnerCollision.Get(), false);
    MoveCollision.Reset();
    IgnoredPartnerCollision.Reset();
    Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
