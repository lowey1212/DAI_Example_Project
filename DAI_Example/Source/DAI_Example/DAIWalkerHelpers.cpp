#include "DAIWalkerHelpers.h"
#include "DAIRuntimeOptimization.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "MoverComponent.h"
#include "UObject/UnrealType.h"

namespace
{
UObject* ReadReference(UObject* Object, const FName Name)
{
    auto* Property = Object ? FindFProperty<FObjectPropertyBase>(Object->GetClass(), Name) : nullptr;
    return Property ? Property->GetObjectPropertyValue_InContainer(Object) : nullptr;
}
void WriteReference(UObject* Object, const FName Name, UObject* Value)
{
    if (auto* Property = Object ? FindFProperty<FObjectPropertyBase>(Object->GetClass(), Name) : nullptr)
        if (!Value || Value->IsA(Property->PropertyClass)) Property->SetObjectPropertyValue_InContainer(Object, Value);
}

UDAIPhysicsActivityComponent* GetRiderPhysicsActivity(APawn& Rider)
{
    auto* Activity = Rider.FindComponentByClass<UDAIPhysicsActivityComponent>();
    if (!Activity)
    {
        Activity = NewObject<UDAIPhysicsActivityComponent>(&Rider);
        Rider.AddInstanceComponent(Activity);
        Activity->RegisterComponent();
    }
    return Activity;
}
}
FRotator UDAIWalkerHelpers::GetWalkerAimRotation(APawn* Walker)
{
    if (!IsValid(Walker)) return FRotator::ZeroRotator;
    if (Walker->IsLocallyControlled()) return Walker->GetControlRotation();
    if (const auto* Mover = Walker->FindComponentByClass<UMoverComponent>())
        if (const auto* Input = Mover->GetLastInputCmd().InputCollection.FindDataByType<FCharacterDefaultInputs>())
            return Input->ControlRotation;
    return Walker->GetBaseAimRotation();
}

bool UDAIWalkerHelpers::PrepareWalkerExit(APawn* Walker)
{
    if (!IsValid(Walker) || !Walker->HasAuthority()) return false;
    auto* Controller = Cast<APlayerController>(Walker->GetController());
    if (!IsValid(Controller) || Controller->GetPawn() != Walker) return false;
    auto* ReturnPawn = Cast<APawn>(ReadReference(Walker, TEXT("Player Reference")));
    // Direct possession can bypass the interaction that saves the original player on the walker.
    if (!IsValid(ReturnPawn) || ReturnPawn == Walker)
        ReturnPawn = Cast<APawn>(ReadReference(Controller, TEXT("PlayerPawn")));
    if (!IsValid(ReturnPawn) || ReturnPawn == Walker ||
        (ReturnPawn->GetController() && ReturnPawn->GetController() != Controller)) return false;
    WriteReference(Walker, TEXT("Player Reference"), ReturnPawn);
    WriteReference(Walker, TEXT("As BP Base Player Controller"), Controller);
    if (auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Walker)) ASC->CancelAllAbilities();
    WriteReference(Controller, TEXT("MountReference"), nullptr);
    return true;
}

void UDAIWalkerHelpers::QueueWalkerExitTeleport(APawn* Rider, FVector TargetLocation, FRotator TargetRotation)
{
    if (!IsValid(Rider) || !Rider->HasAuthority()) return;
    auto* Mover = Rider->FindComponentByClass<UMoverComponent>();
    if (!Mover || !Mover->IsActive()) return;

    // Dismount markers are authored at foot level. Mover teleports the capsule
    // center, which needs clearance above the deck or ground.
    if (const auto* Collision = Mover->GetUpdatedComponent<UPrimitiveComponent>())
        TargetLocation.Z += Collision->Bounds.BoxExtent.Z + 2.f;

    GetRiderPhysicsActivity(*Rider)->QueueDismount(Mover, TargetLocation, TargetRotation);
}

void UDAIWalkerHelpers::FinishWalkerExit(APawn* Rider)
{
    if (!IsValid(Rider) || !Rider->HasAuthority()) return;

    UMoverComponent* Mover = Rider->FindComponentByClass<UMoverComponent>();
    if (!Mover || !Mover->IsActive())
    {
        Rider->SetActorHiddenInGame(false);
        return;
    }

    GetRiderPhysicsActivity(*Rider)->RevealAfterMoverTeleport(Mover);
}
