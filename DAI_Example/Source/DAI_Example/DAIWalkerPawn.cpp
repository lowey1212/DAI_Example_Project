#include "DAIWalkerPawn.h"
#include "DAIWalkerHelpers.h"
#include "Animation/DAICharacterMeshCollision.h"
#include "Base/DAIController.h"
#include "Components/SkeletalMeshComponent.h"
#include "InventorySystem/InventoryController.h"
#include "Engine/World.h"
#include "MoverComponent.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace
{
UObject* WalkerReference(const UObject* Object, FName Name)
{
    const auto* Property = Object ? FindFProperty<FObjectPropertyBase>(Object->GetClass(), Name) : nullptr;
    return Property ? Property->GetObjectPropertyValue_InContainer(Object) : nullptr;
}

void SetWalkerReference(UObject* Object, FName Name, UObject* Value)
{
    if (auto* Property = Object ? FindFProperty<FObjectPropertyBase>(Object->GetClass(), Name) : nullptr)
        if (!Value || Value->IsA(Property->PropertyClass)) Property->SetObjectPropertyValue_InContainer(Object, Value);
}

void SetWalkerInteractionBlocked(ADAIController* Driver, bool bBlocked)
{
    if (auto* Inventory = Driver ? Driver->FindComponentByClass<UInventoryController>() : nullptr)
        if (auto* Modal = FindFProperty<FBoolProperty>(Inventory->GetClass(), TEXT("AnyOpenWidget?")))
            Modal->SetPropertyValue_InContainer(Inventory, bBlocked);
}
}

void ADAIWalkerPawn::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    if (GetNetMode() != NM_Client || !GetWorld()->IsGameWorld()) return;
    auto* Mover = FindComponentByClass<UMoverComponent>();
    auto* Mesh = DAI::CharacterMeshCollision::GetCharacterMesh(this);
    if (!Mover || !Mesh) return;

    // A placed walker exists at its authored location before Mover receives the
    // host's position. Its procedural feet also initialize in world space.
    InitialPresentationMover = Mover;
    InitialPresentationMesh = Mesh;
    bMeshWasHidden = Mesh->bHiddenInGame;
    bAnimationWasPaused = Mesh->bPauseAnims;
    Mesh->SetHiddenInGame(true);
    Mesh->bPauseAnims = true;
    Mover->OnPostFinalize.AddUniqueDynamic(this, &ThisClass::OnFirstWalkerFrame);
}

void ADAIWalkerPawn::OnFirstWalkerFrame(const FMoverSyncState& SyncState, const FMoverAuxStateContext&)
{
    if (SyncState.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>())
        FinishInitialPresentation(true);
}

void ADAIWalkerPawn::FinishInitialPresentation(bool bInitializePose)
{
    if (auto* Mover = InitialPresentationMover.Get())
        Mover->OnPostFinalize.RemoveDynamic(this, &ThisClass::OnFirstWalkerFrame);
    if (auto* Mesh = InitialPresentationMesh.Get())
    {
        Mesh->bPauseAnims = bAnimationWasPaused;
        if (bInitializePose) Mesh->InitAnim(true);
        Mesh->SetHiddenInGame(bMeshWasHidden);
    }
    InitialPresentationMover.Reset();
    InitialPresentationMesh.Reset();
}

void ADAIWalkerPawn::EndPlay(const EEndPlayReason::Type Reason)
{
    FinishInitialPresentation(false);
    Super::EndPlay(Reason);
}

bool ADAIWalkerPawn::IsWalkerAvailable() const
{
    // Other players' PlayerControllers are not present on every client. The seat state is.
    return !bSeatOccupied && (!GetController() || !GetController()->IsPlayerController());
}

bool ADAIWalkerPawn::TryEnterWalker(APlayerController* PlayerController, APawn* Rider)
{
    auto* Driver = Cast<ADAIController>(PlayerController);
    if (!HasAuthority() || !IsWalkerAvailable() || !IsValid(Driver) || !IsValid(Rider) || Rider == this ||
        Driver->GetWorld() != GetWorld() || Driver->GetPawn() != Rider || Rider->GetController() != Driver)
        return false;
    auto* Inventory = Driver->FindComponentByClass<UInventoryController>();
    auto* Modal = Inventory ? FindFProperty<FBoolProperty>(Inventory->GetClass(), TEXT("AnyOpenWidget?")) : nullptr;
    if (!Modal) return false;

    // Placed tanks can have an idle AI controller. Release that controller before
    // storing the human driver's recovery state; it does not occupy the player seat.
    if (AController* IdleController = GetController()) IdleController->UnPossess();
    if (!IsWalkerAvailable()) return false;

    const bool bWasHidden = Rider->IsHidden();
    const bool bWasModal = Modal->GetPropertyValue_InContainer(Inventory);
    SavedDriver = Driver;
    SavedRider = Rider;
    SetSeatOccupied(true); // Reserve before changing any rider or controller state.
    SetWalkerReference(this, TEXT("Player Reference"), Rider);
    Rider->FlushNetDormancy();
    Rider->SetActorHiddenInGame(true);
    Rider->ForceNetUpdate();
    Modal->SetPropertyValue_InContainer(Inventory, true);
    Driver->Possess(this);
    if (GetController() == Driver && Driver->GetPawn() == this) return true;

    Rider->SetActorHiddenInGame(bWasHidden);
    Modal->SetPropertyValue_InContainer(Inventory, bWasModal);
    SavedDriver.Reset();
    SavedRider.Reset();
    SetWalkerReference(this, TEXT("Player Reference"), nullptr);
    SetSeatOccupied(GetController() && GetController()->IsPlayerController());
    return false;
}

void ADAIWalkerPawn::PossessedBy(AController* NewController)
{
    if (HasAuthority())
    {
        if (SavedDriver.Get() != NewController)
        {
            SavedDriver = Cast<ADAIController>(NewController);
            SavedRider = Cast<APawn>(WalkerReference(NewController, TEXT("PlayerPawn")));
            SetWalkerReference(this, TEXT("Player Reference"), SavedRider.Get());
        }
        SetSeatOccupied(NewController && NewController->IsPlayerController());
    }
    Super::PossessedBy(NewController);
}

void ADAIWalkerPawn::UnPossessed()
{
    const TWeakObjectPtr<ADAIController> FormerDriver = SavedDriver;
    const TWeakObjectPtr<APawn> FormerRider = SavedRider;
    FTransform ExitTransform = GetActorTransform();
    for (auto* Component : GetComponents())
        if (auto* Scene = Cast<USceneComponent>(Component); Scene && Scene->GetFName() == TEXT("DismountLocation"))
            ExitTransform.SetLocation(Scene->GetComponentLocation());

    if (HasAuthority() && GetAbilitySystemComponent()) GetAbilitySystemComponent()->CancelAllAbilities();
    Super::UnPossessed();
    if (!HasAuthority()) return;
    SavedDriver.Reset();
    SavedRider.Reset();
    SetSeatOccupied(false);
    if (!FormerDriver.IsValid() || !FormerRider.IsValid()) return;

    // A normal exit possesses the rider later in the same Blueprint sequence. Only recover
    // when that handoff did not happen, including possession stolen by an external caller.
    GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(FormerDriver.Get(),
        [FormerDriver, FormerRider, ExitTransform]()
        {
            auto* Driver = FormerDriver.Get();
            auto* Rider = FormerRider.Get();
            if (!IsValid(Driver) || Driver->IsActorBeingDestroyed() || !IsValid(Rider) ||
                Driver->GetPawn() || (Rider->GetController() && Rider->GetController() != Driver)) return;
            Driver->Possess(Rider);
            if (Driver->GetPawn() != Rider) return;
            SetWalkerReference(Driver, TEXT("MountReference"), nullptr);
            SetWalkerInteractionBlocked(Driver, false);
            Driver->ResetIgnoreMoveInput();
            Driver->ResetIgnoreLookInput();
            Driver->bHasInput = true;
            UDAIWalkerHelpers::QueueWalkerExitTeleport(Rider, ExitTransform.GetLocation(), ExitTransform.Rotator());
            UDAIWalkerHelpers::FinishWalkerExit(Rider);
            UE_LOG(LogTemp, Warning, TEXT("Recovered tank driver %s to %s after unexpected possession loss"),
                *GetNameSafe(Driver), *GetNameSafe(Rider));
        }));
}

void ADAIWalkerPawn::NotifyControllerChanged()
{
    auto* OldDriver = Cast<ADAIController>(PreviousController);
    auto* NewDriver = Cast<ADAIController>(GetController());
    if (OldDriver && OldDriver != NewDriver && OldDriver->IsLocalController())
    {
        APawn* CurrentPawn = OldDriver->GetPawn();
        if (CurrentPawn == this || !Cast<ADAIWalkerPawn>(CurrentPawn))
        {
            SetWalkerInteractionBlocked(OldDriver, false);
            if (WalkerReference(OldDriver, TEXT("MountReference")) == this)
                SetWalkerReference(OldDriver, TEXT("MountReference"), nullptr);
            OldDriver->ResetIgnoreMoveInput();
            OldDriver->ResetIgnoreLookInput();
        }
    }
    if (NewDriver && NewDriver->IsLocalController())
    {
        SetWalkerInteractionBlocked(NewDriver, true);
        NewDriver->ClearInteractionFocus();
    }
    Super::NotifyControllerChanged();
}

void ADAIWalkerPawn::SetSeatOccupied(bool bOccupied)
{
    if (bSeatOccupied == bOccupied) return;
    bSeatOccupied = bOccupied;
    FlushNetDormancy();
    ForceNetUpdate();
    OnRep_SeatOccupied();
}

void ADAIWalkerPawn::OnRep_SeatOccupied()
{
    if (!bSeatOccupied) return;
    if (auto* Remove = FindFunction(TEXT("RemoveOutline")))
    {
        FStructOnScope Args(Remove);
        ProcessEvent(Remove, Args.GetStructMemory());
    }
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
        if (auto* FocusController = Cast<ADAIController>(It->Get()); FocusController && FocusController->IsLocalController() &&
            WalkerReference(FocusController, TEXT("LastHitActor")) == this) FocusController->ClearInteractionFocus();
}

void ADAIWalkerPawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ADAIWalkerPawn, bSeatOccupied);
}
