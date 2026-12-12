#include "DAITraversalAbility.h"
#include "DAIPairedMoverMontageAbility.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/DAICharacterMeshCollision.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DefaultMovementSet/LayeredMoves/AnimRootMotionLayeredMove.h"
#include "Engine/World.h"
#include "GameplayPrediction.h"
#include "GameFramework/Pawn.h"
#include "MotionWarpingComponent.h"
#include "MoverComponent.h"
#include "NativeGameplayTags.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_DAI_TraversalAbility, "Ability.Traversal");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_DAI_TraversalActive, "State.Traversal.Active");

namespace
{
UActorComponent* FindTraversal(AActor* Actor)
{
    if (Actor) for (UActorComponent* C : Actor->GetComponents())
        if (C && C->FindFunction(TEXT("SetWarpTargets")) && FindFProperty<FStructProperty>(C->GetClass(), TEXT("TraversalResult"))) return C;
    return nullptr;
}

FProperty* ResultField(UStruct* Struct, const TCHAR* Stem)
{
    const FString Prefix = FString(Stem) + TEXT("_");
    for (TFieldIterator<FProperty> It(Struct); It; ++It)
        if (It->GetFName() == Stem || It->GetName().StartsWith(Prefix)) return *It;
    return nullptr;
}

// Adapt the sample's authored user-defined struct at its boundary. No Blueprint
// memory, generated-field names or arbitrary strings are sent over the network.
bool TransferSelection(UActorComponent* Component, FDAITraversalTargetData& Data, bool bWrite)
{
    auto* Result = Component ? FindFProperty<FStructProperty>(Component->GetClass(), TEXT("TraversalResult")) : nullptr;
    if (!Result) return false;
    void* Memory = Result->ContainerPtrToValuePtr<void>(Component);
    const auto Vector = [&](const TCHAR* Name, FVector& Value)
    {
        auto* P = CastField<FStructProperty>(ResultField(Result->Struct, Name));
        if (!P || P->Struct != TBaseStructure<FVector>::Get()) return false;
        auto* V = P->ContainerPtrToValuePtr<FVector>(Memory);
        if (bWrite) *V = Value; else Value = *V;
        return true;
    };
    const auto Number = [&](const TCHAR* Name, float& Value)
    {
        auto* P = CastField<FNumericProperty>(ResultField(Result->Struct, Name));
        if (!P || !P->IsFloatingPoint()) return false;
        void* V = P->ContainerPtrToValuePtr<void>(Memory);
        if (bWrite) P->SetFloatingPointPropertyValue(V, Value); else Value = P->GetFloatingPointPropertyValue(V);
        return true;
    };
    const auto Bool = [&](const TCHAR* Name, bool& Value)
    {
        auto* P = CastField<FBoolProperty>(ResultField(Result->Struct, Name));
        if (!P) return false;
        if (bWrite) P->SetPropertyValue_InContainer(Memory, Value); else Value = P->GetPropertyValue_InContainer(Memory);
        return true;
    };
    auto* Montage = CastField<FObjectPropertyBase>(ResultField(Result->Struct, TEXT("ChosenMontage")));
    auto* Obstacle = CastField<FObjectPropertyBase>(ResultField(Result->Struct, TEXT("HitComponent")));
    auto* Action = CastField<FByteProperty>(ResultField(Result->Struct, TEXT("ActionType")));
    if (!Montage || !Obstacle || !Action) return false;
    if (bWrite)
    {
        Montage->SetObjectPropertyValue_InContainer(Memory, Data.Montage);
        Obstacle->SetObjectPropertyValue_InContainer(Memory, Data.Obstacle);
        Action->SetPropertyValue_InContainer(Memory, Data.ActionType);
    }
    else
    {
        Data.Montage = Cast<UAnimMontage>(Montage->GetObjectPropertyValue_InContainer(Memory));
        Data.Obstacle = Cast<UPrimitiveComponent>(Obstacle->GetObjectPropertyValue_InContainer(Memory));
        Data.ActionType = Action->GetPropertyValue_InContainer(Memory);
    }
    return Vector(TEXT("FrontLedgeLocation"), Data.FrontLedge) && Vector(TEXT("FrontLedgeNormal"), Data.FrontNormal) &&
        Vector(TEXT("BackLedgeLocation"), Data.BackLedge) && Vector(TEXT("BackLedgeNormal"), Data.BackNormal) &&
        Vector(TEXT("BackFloorLocation"), Data.BackFloor) && Number(TEXT("StartTime"), Data.StartTime) &&
        Number(TEXT("PlayRate"), Data.PlayRate) && Number(TEXT("ObstacleHeight"), Data.Height) &&
        Number(TEXT("ObstacleDepth"), Data.Depth) && Number(TEXT("BackLedgeHeight"), Data.BackHeight) &&
        Bool(TEXT("HasFrontLedge"), Data.bFront) && Bool(TEXT("HasBackLedge"), Data.bBack) && Bool(TEXT("HasBackFloor"), Data.bFloor);
}

void SetDoingTraversal(UActorComponent* Component, bool bDoing)
{
    if (auto* P = Component ? FindFProperty<FBoolProperty>(Component->GetClass(), TEXT("DoingTraversalAction")) : nullptr)
        P->SetPropertyValue_InContainer(Component, bDoing);
}
}

bool FDAITraversalTargetData::NetSerialize(FArchive& Ar, UPackageMap*, bool& bSuccess)
{
    Ar << Montage << Obstacle << StartLocation << FrontLedge << FrontNormal << BackLedge << BackNormal << BackFloor;
    Ar << StartTime << PlayRate << Height << Depth << BackHeight << ActionType << bFront << bBack << bFloor;
    bSuccess = !Ar.IsError();
    return true;
}

UDAITraversalAbilityComponent::UDAITraversalAbilityComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PostPhysics;
}
void UDAITraversalAbilityComponent::BeginPlay()
{
    Super::BeginPlay();
    auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
    if (GetOwner()->HasAuthority() && ASC && !ASC->FindAbilitySpecFromClass(UDAITraversalAbility::StaticClass()))
        GrantedAbility = ASC->GiveAbility(FGameplayAbilitySpec(UDAITraversalAbility::StaticClass(), 1));
}
void UDAITraversalAbilityComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    StopPresentation();
    StopCancelledTraversalGuard();
    if (GetOwner()->HasAuthority() && GrantedAbility.IsValid())
        if (auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner())) ASC->ClearAbility(GrantedAbility);
    Super::EndPlay(Reason);
}
bool UDAITraversalAbilityComponent::RequestTraversal(UActorComponent* SelectionComponent)
{
    auto* Avatar = SelectionComponent ? Cast<APawn>(SelectionComponent->GetOwner()) : nullptr;
    auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Avatar);
    return Avatar && (Avatar->IsLocallyControlled() || Avatar->HasAuthority()) && ASC &&
        ASC->TryActivateAbilityByClass(UDAITraversalAbility::StaticClass(), false);
}

void UDAITraversalAbilityComponent::GuardCancelledTraversal(UMoverComponent& Mover, UAnimMontage& Montage)
{
    StopCancelledTraversalGuard();
    const auto* Pawn = Cast<APawn>(GetOwner());
    if (!Pawn || Pawn->GetLocalRole() != ROLE_AutonomousProxy || !Pawn->IsLocallyControlled() || Mover.IsBackendAsync()) return;

    CancelledTraversalMover = &Mover;
    CancelledTraversalMontage = &Montage;
    Mover.OnPostSimulationRollback.AddUniqueDynamic(this, &ThisClass::OnCancelledTraversalRollback);
    GetWorld()->GetTimerManager().SetTimer(CancelledTraversalGuardTimer, this, &ThisClass::StopCancelledTraversalGuard, 1.f, false);
}

void UDAITraversalAbilityComponent::StopCancelledTraversalGuard()
{
    if (auto* Mover = CancelledTraversalMover.Get())
        Mover->OnPostSimulationRollback.RemoveDynamic(this, &ThisClass::OnCancelledTraversalRollback);
    CancelledTraversalMover.Reset();
    CancelledTraversalMontage.Reset();
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(CancelledTraversalGuardTimer);
}

void UDAITraversalAbilityComponent::OnCancelledTraversalRollback(const FMoverTimeStep&, const FMoverTimeStep&)
{
    auto* Mover = CancelledTraversalMover.Get();
    if (!Mover || !CancelledTraversalMontage.IsValid() || Mover->GetSyncState().MovementMode != TEXT("Traversing")) return;
    const auto* Move = Mover->GetSyncState().LayeredMoves.FindActiveMove<FLayeredMove_AnimRootMotion>();
    if (Move && Move->MontageState.Montage != CancelledTraversalMontage.Get()) return;

    // An older authority frame can restore the montage's layered move before
    // the server processes the GAS cancellation. Preserve the local exit.
    Mover->CancelFeaturesWithTag(Mover_AnimRootMotion_Montage, false);
    if (Mover->GetNextMovementModeName() == TEXT("Traversing"))
        Mover->QueueNextMode(TEXT("Falling"));
}

UDAITraversalAbility::UDAITraversalAbility()
{
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
    InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
    SetAssetTags(FGameplayTagContainer(TAG_DAI_TraversalAbility));
    ActivationOwnedTags.AddTag(TAG_DAI_TraversalActive);
    ActivationBlockedTags.AddTag(TAG_DAI_TraversalActive);
}

bool UDAITraversalAbility::ReadSelection(UActorComponent* Component, FDAITraversalTargetData& Out)
{
    if (!TransferSelection(Component, Out, false) || !Component->GetOwner()) return false;
    Out.StartLocation = Component->GetOwner()->GetActorLocation();
    return true;
}

bool UDAITraversalAbility::IsSelectionValid(const AActor* Avatar, const FDAITraversalTargetData& D)
{
    if (!IsValid(Avatar) || !IsValid(D.Montage) || !IsValid(D.Obstacle) || !D.bFront || D.ActionType > 3 ||
        D.Obstacle->GetWorld() != Avatar->GetWorld() || D.Obstacle->GetOwner() == Avatar || !D.Obstacle->IsQueryCollisionEnabled() ||
        !D.Montage->HasRootMotion() || !D.Montage->GetPathName().StartsWith(TEXT("/Game/DAIExamples/Animation/Anims/Traversal/")) ||
        !FMath::IsFinite(D.StartTime) || !FMath::IsFinite(D.PlayRate) || D.StartTime < 0.f ||
        D.StartTime >= D.Montage->GetPlayLength() || D.PlayRate < .1f || D.PlayRate > 3.f ||
        !FMath::IsFinite(D.Height) || !FMath::IsFinite(D.Depth) || !FMath::IsFinite(D.BackHeight)) return false;
    const auto Nearby = [&](const FVector& P) { return !P.ContainsNaN() && FVector::DistSquared(D.StartLocation, P) < FMath::Square(650.); };
    return !D.StartLocation.ContainsNaN() && FVector::DistSquared(Avatar->GetActorLocation(), D.StartLocation) < FMath::Square(250.) &&
        Nearby(D.FrontLedge) && (!D.bBack || Nearby(D.BackLedge)) && (!D.bFloor || Nearby(D.BackFloor)) &&
        !D.FrontNormal.ContainsNaN() && !D.BackNormal.ContainsNaN() && D.FrontNormal.IsNormalized() &&
        D.Obstacle->Bounds.GetBox().ExpandBy(75.).IsInsideOrOn(D.FrontLedge);
}

void UDAITraversalAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
    FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData*)
{
    bStarted = false;
    TraversalComponent = FindTraversal(GetAvatarActorFromActorInfo());
    auto* ASC = GetAbilitySystemComponentFromActorInfo();
    if (!TraversalComponent.IsValid() || !ASC) { Interrupted(); return; }
    GetWorld()->GetTimerManager().SetTimer(Timeout, this, &ThisClass::TimedOut, 3.f, false);
    if (ActorInfo->IsNetAuthority() && !ActorInfo->IsLocallyControlled())
    {
        TargetDelegate = ASC->AbilityTargetDataSetDelegate(Handle, ActivationInfo.GetActivationPredictionKey()).AddUObject(this, &ThisClass::ReceiveTargetData);
        ASC->CallReplicatedTargetDataDelegatesIfSet(Handle, ActivationInfo.GetActivationPredictionKey());
        return;
    }
    FDAITraversalTargetData Selection;
    if (!ReadSelection(TraversalComponent.Get(), Selection) || !IsSelectionValid(GetAvatarActorFromActorInfo(), Selection)) { Interrupted(); return; }
    if (!ActorInfo->IsNetAuthority())
    {
        FScopedPredictionWindow Prediction(ASC, true);
        ASC->ServerSetReplicatedTargetData(Handle, ActivationInfo.GetActivationPredictionKey(),
            FGameplayAbilityTargetDataHandle(new FDAITraversalTargetData(Selection)), FGameplayTag(), ASC->ScopedPredictionKey);
    }
    StartTraversal(Selection);
}

void UDAITraversalAbility::ReceiveTargetData(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag)
{
    const auto* Selection = Data.Num() == 1 && Data.Get(0) && Data.Get(0)->GetScriptStruct() == FDAITraversalTargetData::StaticStruct()
        ? static_cast<const FDAITraversalTargetData*>(Data.Get(0)) : nullptr;
    FDAITraversalTargetData Copy;
    const bool bValid = Selection && IsSelectionValid(GetAvatarActorFromActorInfo(), *Selection);
    if (bValid) Copy = *Selection;
    GetAbilitySystemComponentFromActorInfo()->ConsumeClientReplicatedTargetData(GetCurrentAbilitySpecHandle(), GetCurrentActivationInfo().GetActivationPredictionKey());
    if (!bValid || bStarted) { Interrupted(); return; }
    StartTraversal(Copy);
}

void UDAITraversalAbility::StartTraversal(const FDAITraversalTargetData& Selection)
{
    AActor* Avatar = GetAvatarActorFromActorInfo();
    Movement = Avatar->FindComponentByClass<UMoverComponent>();
    Capsule = Cast<UPrimitiveComponent>(Avatar->GetRootComponent());
    Mesh = DAI::CharacterMeshCollision::GetCharacterMesh(Avatar);
    FDAITraversalTargetData Mutable = Selection;
    if (!Movement.IsValid() || !Capsule.IsValid() || !Mesh.IsValid() ||
        !TransferSelection(TraversalComponent.Get(), Mutable, true) || !CommitAbility(GetCurrentAbilitySpecHandle(), GetCurrentActorInfo(), GetCurrentActivationInfo()))
    { Interrupted(); return; }
    bStarted = true;
    TraversalMontage = Selection.Montage;
    Obstacle = Selection.Obstacle;
    SetDoingTraversal(TraversalComponent.Get(), true);
    TraversalComponent->ProcessEvent(TraversalComponent->FindFunction(TEXT("SetWarpTargets")), nullptr);
    bOwnCollisionIgnore = !Capsule->GetMoveIgnoreComponents().Contains(Obstacle.Get());
    if (bOwnCollisionIgnore) Capsule->IgnoreComponentWhenMoving(Obstacle.Get(), true);
    PreviousDynamicResponse = Mesh->GetCollisionResponseToChannel(ECC_WorldDynamic);
    Mesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Ignore);
    Movement->QueueNextMode(TEXT("Traversing"));
    auto* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, NAME_None,
        TraversalMontage, Selection.PlayRate, NAME_None, true, 1.f, Selection.StartTime, true);
    Task->OnCompleted.AddDynamic(this, &ThisClass::Completed);
    Task->OnInterrupted.AddDynamic(this, &ThisClass::Interrupted);
    Task->OnCancelled.AddDynamic(this, &ThisClass::Interrupted);
    Task->ReadyForActivation();
    if (!IsActive()) return;
    auto* Anim = GetCurrentActorInfo()->GetAnimInstance();
    auto* Instance = Anim ? Anim->GetActiveInstanceForMontage(TraversalMontage) : nullptr;
    if (!Instance) { Interrupted(); return; }
    Instance->PushDisableRootMotion();
    QueueDAIMoverMontageRootMotion(Movement.Get(), TraversalMontage, Instance, Selection.PlayRate);
    if (auto* Presentation = Avatar->FindComponentByClass<UDAITraversalAbilityComponent>())
    {
        Presentation->StopCancelledTraversalGuard();
        Presentation->StartPresentation(*Movement.Get());
    }
    GetWorld()->GetTimerManager().SetTimer(Timeout, this, &ThisClass::TimedOut,
        (TraversalMontage->GetPlayLength() - Selection.StartTime) / FMath::Max(.01f, Selection.PlayRate * TraversalMontage->RateScale) + 1.f, false);
    UE_LOG(LogTemp, Verbose, TEXT("DAI_TRAVERSAL start authority=%d montage=%s"), GetCurrentActorInfo()->IsNetAuthority(), *TraversalMontage->GetName());
}

void UDAITraversalAbility::Completed()
{ EndAbility(GetCurrentAbilitySpecHandle(), GetCurrentActorInfo(), GetCurrentActivationInfo(), true, false); }
void UDAITraversalAbility::Interrupted()
{ EndAbility(GetCurrentAbilitySpecHandle(), GetCurrentActorInfo(), GetCurrentActivationInfo(), true, true); }
void UDAITraversalAbility::TimedOut() { Interrupted(); }

void UDAITraversalAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
    FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
    if (bEnding) return;
    TGuardValue<bool> Guard(bEnding, true);
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(Timeout);
    if (ActorInfo && ActorInfo->AbilitySystemComponent.IsValid())
        ActorInfo->AbilitySystemComponent->AbilityTargetDataSetDelegate(Handle, ActivationInfo.GetActivationPredictionKey()).Remove(TargetDelegate);
    TargetDelegate.Reset();
    if (bStarted)
    {
        if (auto* Avatar = GetAvatarActorFromActorInfo())
        {
            if (auto* Presentation = Avatar->FindComponentByClass<UDAITraversalAbilityComponent>())
            {
                Presentation->FinishPresentation(bWasCancelled);
                if (bWasCancelled && Movement.IsValid() && TraversalMontage)
                    Presentation->GuardCancelledTraversal(*Movement.Get(), *TraversalMontage.Get());
            }
        }
        if (Movement.IsValid())
        {
            const auto* Move = Movement->GetSyncState().LayeredMoves.FindActiveMove<FLayeredMove_AnimRootMotion>();
            // Also cancel a move queued this frame, before its first simulation tick.
            if (!Move || Move->MontageState.Montage == TraversalMontage) Movement->CancelFeaturesWithTag(Mover_AnimRootMotion_Montage, false);
            if (Movement->GetNextMovementModeName() == TEXT("Traversing"))
            {
                // A cancelled montage can leave the capsule in the air. Let the
                // falling mode find the landing instead of snapping it to a floor.
                Movement->QueueNextMode(bWasCancelled ? TEXT("Falling") : TEXT("Walking"));
            }
        }
        if (bOwnCollisionIgnore && Capsule.IsValid() && Obstacle.IsValid()) Capsule->IgnoreComponentWhenMoving(Obstacle.Get(), false);
        if (Mesh.IsValid() && Mesh->GetCollisionResponseToChannel(ECC_WorldDynamic) == ECR_Ignore)
            Mesh->SetCollisionResponseToChannel(ECC_WorldDynamic, PreviousDynamicResponse);
        SetDoingTraversal(TraversalComponent.Get(), false);
        if (auto* Warping = GetAvatarActorFromActorInfo() ? GetAvatarActorFromActorInfo()->FindComponentByClass<UMotionWarpingComponent>() : nullptr)
            for (FName Name : {FName(TEXT("FrontLedge")), FName(TEXT("BackLedge")), FName(TEXT("BackFloor"))}) Warping->RemoveWarpTarget(Name);
    }
    bStarted = false;
    bOwnCollisionIgnore = false;
    TraversalMontage = nullptr;
    Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
