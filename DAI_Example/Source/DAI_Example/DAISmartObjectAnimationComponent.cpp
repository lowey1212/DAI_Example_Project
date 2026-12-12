#include "DAISmartObjectAnimationComponent.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"

UDAISmartObjectAnimationComponent::UDAISmartObjectAnimationComponent()
{
    SetIsReplicatedByDefault(true);
}

void UDAISmartObjectAnimationComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UDAISmartObjectAnimationComponent, Playback);
    DOREPLIFETIME(UDAISmartObjectAnimationComponent, IgnoredActors);
}

void UDAISmartObjectAnimationComponent::PublishSmartObjectPlayback(const FInstancedStruct& Payload)
{
    AActor* Owner = GetOwner();
    if (!Owner || !Owner->HasAuthority() || !Payload.IsValid()) return;

    Owner->FlushNetDormancy();
    Playback.Payload = Payload;
    Playback.StartedAt = GetServerTime();
    ++Playback.Sequence;
    ApplySmartObjectPlayback(Payload);
    Owner->ForceNetUpdate();
}

void UDAISmartObjectAnimationComponent::OnRep_Playback()
{
    constexpr double MaxPresentationDelay = 2.0;
    if (Playback.Payload.IsValid() && GetServerTime() - Playback.StartedAt <= MaxPresentationDelay)
    {
        ApplySmartObjectPlayback(Playback.Payload);
    }
}

void UDAISmartObjectAnimationComponent::SetSmartObjectCollisionIgnored(bool bIgnore, AActor* OtherActor)
{
    AActor* Owner = GetOwner();
    if (!Owner || !Owner->HasAuthority() || !IsValid(OtherActor) || OtherActor == Owner) return;
    if (IgnoredActors.Contains(OtherActor) == bIgnore) return;

    Owner->FlushNetDormancy();
    if (bIgnore) IgnoredActors.Add(OtherActor);
    else IgnoredActors.RemoveSingleSwap(OtherActor);
    ApplyCollisionState(OtherActor, bIgnore);
    Owner->ForceNetUpdate();
}

void UDAISmartObjectAnimationComponent::OnRep_IgnoredActors(const TArray<AActor*>& Previous)
{
    for (AActor* Actor : Previous)
    {
        if (!IgnoredActors.Contains(Actor)) ApplyCollisionState(Actor, false);
    }
    for (AActor* Actor : IgnoredActors)
    {
        if (!Previous.Contains(Actor)) ApplyCollisionState(Actor, true);
    }
}

void UDAISmartObjectAnimationComponent::ApplyCollisionState(AActor* OtherActor, bool bIgnore) const
{
    if (!IsValid(OtherActor) || !GetOwner()) return;
    TInlineComponentArray<UCapsuleComponent*> Capsules(GetOwner());
    for (UCapsuleComponent* Capsule : Capsules)
    {
        Capsule->IgnoreActorWhenMoving(OtherActor, bIgnore);
    }
}

double UDAISmartObjectAnimationComponent::GetServerTime() const
{
    const AGameStateBase* GameState = GetWorld()->GetGameState();
    return GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}
