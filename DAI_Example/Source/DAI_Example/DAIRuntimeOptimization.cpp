#include "DAIRuntimeOptimization.h"
#include "Base/BaseCharacter.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "MoverComponent.h"
#include "MoveLibrary/MoverBlackboard.h"
#include "PhysicsControlComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "TimerManager.h"

static TAutoConsoleVariable<int32> CVarDAIPhysicsCull(TEXT("dai.PhysicsControl.CullDistantIdle"), 1,
    TEXT("Park offscreen idle NPC Physics Control beyond the player interaction radius. 0 restores full updates."));
static TAutoConsoleVariable<float> CVarDAIPhysicsRadius(TEXT("dai.PhysicsControl.ActiveRadius"), 2500.f,
    TEXT("Keep NPC physical animation fully active within this distance (cm) of any player/viewpoint."));
static TAutoConsoleVariable<int32> CVarDAIEmptyMeshTicks(TEXT("dai.Mesh.SkipEmptyTicks"), 1,
    TEXT("Disable ticks only for empty, non-animated, non-physical skeletal mesh placeholders. 0 restores ticks."));

UDAIPhysicsActivityComponent::UDAIPhysicsActivityComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UDAIPhysicsActivityComponent::BeginPlay()
{
    Super::BeginPlay();
    Pawn = Cast<ABaseCharacter>(GetOwner());
    if (!Pawn.IsValid() || GetNetMode() == NM_DedicatedServer) { SetComponentTickEnabled(false); return; }
    Physics = Pawn->FindComponentByClass<UPhysicsControlComponent>();
    for (UActorComponent* Component : Pawn->GetComponents())
        if (auto* Body = Cast<USkeletalMeshComponent>(Component); Body && Body->GetFName() == TEXT("Mesh")) Mesh = Body;
    if (!Physics.IsValid() || !Mesh.IsValid()) { SetComponentTickEnabled(false); return; }
    // Evaluate eligibility every frame before the engine's original full-rate physics tick.
    // Player/viewpoint and component inventories are refreshed by the subsystem at 4 Hz.
    AddTickPrerequisiteComponent(Mesh.Get());
    Physics->AddTickPrerequisiteComponent(this);
    ProfileHandle = Pawn->OnPhysicsAnimationProfileChanged.AddUObject(this, &ThisClass::OnPhysicsProfileChanged);
    PhysicsMover = Pawn->FindComponentByClass<UMoverComponent>();
    if (PhysicsMover.IsValid())
    {
        // Network Prediction also marks rollback transforms TeleportPhysics.
        // Preserve the ragdoll's drives and velocities across those corrections.
        PhysicsMover->OnTeleportSucceeded.AddUniqueDynamic(this, &ThisClass::OnMoverTeleported);
    }
    else if (USceneComponent* Root = Pawn->GetRootComponent())
    {
        TeleportRoot = Root;
        TeleportHandle = Root->TransformUpdated.AddUObject(this, &ThisClass::OnRootTransformUpdated);
    }
    PreviousLocation = Pawn->GetActorLocation();
    PreviousRotation = Pawn->GetActorRotation();
    bWasHidden = Pawn->IsHidden();
}

void UDAIPhysicsActivityComponent::OnPhysicsProfileChanged(FName Profile)
{
    // Gameplay owns profiles. Never replace a ragdoll/kinematic request with a cached idle profile.
    // Modifier records and control strengths/enabled flags were never changed by parking.
    WakePhysics();
    IdleSeconds = -1.f;
}

void UDAIPhysicsActivityComponent::OnRootTransformUpdated(USceneComponent* Component, EUpdateTransformFlags Flags, ETeleportType Teleport)
{
    if (Teleport != ETeleportType::None) ResetAfterTeleport();
}

void UDAIPhysicsActivityComponent::OnMoverTeleported(const FVector&, const FQuat&, const FVector&, const FQuat&)
{
    ResetAfterTeleport();
}

void UDAIPhysicsActivityComponent::ResetAfterTeleport()
{
    if (!Mesh.IsValid() || !Physics.IsValid() || !Pawn.IsValid()) return;
    WakePhysics();
    Mesh->ResetAnimInstanceDynamics(ETeleportType::ResetPhysics);
    Mesh->ForceClothNextUpdateTeleportAndReset();
    Physics->SetCachedBoneVelocitiesToZero();
    // Wait for this frame's animation/IK pose, then snap the drives and simulated body together.
    // Ragdolls keep their pose and velocities rather than being straightened to animation.
    if (Pawn->GetPhysicsAnimationProfile() == TEXT("PhysicalAnimation"))
        Physics->ResetBodyModifiersInSetToCachedBoneTransforms(TEXT("All"), EResetToCachedTargetBehavior::ResetDuringUpdateControls);
    bNeedsFreshTargets = true;
    IdleSeconds = -1.f;
}

void UDAIPhysicsActivityComponent::RevealAfterMoverTeleport(UMoverComponent* Mover)
{
    UnbindTeleportReveal();
    auto* Rider = Cast<APawn>(GetOwner());
    if (!Rider || !Rider->GetController()) return;
    ReturningController = Rider->GetController();
    RevealMover = Mover;
    Mover->OnTeleportSucceeded.AddDynamic(this, &ThisClass::OnRevealTeleportSucceeded);
    Mover->OnTeleportFailed.AddDynamic(this, &ThisClass::OnRevealTeleportFailed);
    // A possession change can replace the movement simulation before the queued
    // teleport reports a result. Visibility still belongs to the returning rider.
    GetWorld()->GetTimerManager().SetTimer(RevealDeadline, this, &ThisClass::CompleteTeleportReveal, 0.5f);
}

void UDAIPhysicsActivityComponent::QueueDismount(UMoverComponent* Mover, const FVector& Location, const FRotator& Rotation)
{
    ClearDismount();
    auto* Rider = Cast<APawn>(GetOwner());
    if (!Rider || !Rider->GetController()) return;
    DismountMover = Mover;
    DismountController = Rider->GetController();
    DismountLocation = Location;
    DismountRotation = Rotation;
    // Write the relocation into the first completed movement frame after
    // possession, using the new owner's simulation clock.
    Mover->OnPostMovement.AddUniqueDynamic(this, &ThisClass::OnDismountSimulationFrame);
}

void UDAIPhysicsActivityComponent::OnDismountSimulationFrame(const FMoverTimeStep& TimeStep, FMoverSyncState& SyncState, FMoverAuxStateContext&)
{
    if (TimeStep.bIsResimulating) return;
    auto* Mover = DismountMover.Get();
    auto* Rider = Cast<APawn>(GetOwner());
    const bool bReturning = Mover && Rider && DismountController.IsValid() && Rider->GetController() == DismountController.Get();
    ClearDismount();
    if (!bReturning) return;

    if (Rider->TeleportTo(DismountLocation, DismountRotation))
    {
        auto& Movement = SyncState.SyncStateCollection.FindOrAddMutableDataByType<FMoverDefaultSyncState>();
        Movement.SetTransforms_WorldSpace(Rider->GetActorLocation(), Rider->GetActorRotation(),
            FVector::ZeroVector, FVector::ZeroVector, nullptr);
        if (auto* Blackboard = Mover->GetSimBlackboard_Mutable())
        {
            Blackboard->Invalidate(CommonBlackboard::LastFloorResult);
            Blackboard->Invalidate(CommonBlackboard::LastFoundDynamicMovementBase);
        }
    }
    CompleteTeleportReveal();
}

void UDAIPhysicsActivityComponent::ClearDismount()
{
    if (auto* Mover = DismountMover.Get())
        Mover->OnPostMovement.RemoveDynamic(this, &ThisClass::OnDismountSimulationFrame);
    DismountMover.Reset();
    DismountController.Reset();
}

void UDAIPhysicsActivityComponent::OnRevealTeleportSucceeded(const FVector&, const FQuat&, const FVector&, const FQuat&)
{
    CompleteTeleportReveal();
}

void UDAIPhysicsActivityComponent::OnRevealTeleportFailed(const FVector&, const FQuat&, const FVector&, const FQuat&, ETeleportFailureReason)
{
    CompleteTeleportReveal();
}

void UDAIPhysicsActivityComponent::CompleteTeleportReveal()
{
    auto* Rider = Cast<APawn>(GetOwner());
    const bool bReturned = IsValid(Rider) && ReturningController.IsValid() && Rider->GetController() == ReturningController.Get();
    UnbindTeleportReveal();
    if (bReturned)
    {
        ResetAfterTeleport();
        Rider->FlushNetDormancy();
        Rider->SetActorHiddenInGame(false);
        Rider->ForceNetUpdate();
    }
}

void UDAIPhysicsActivityComponent::UnbindTeleportReveal()
{
    if (UMoverComponent* Mover = RevealMover.Get())
    {
        Mover->OnTeleportSucceeded.RemoveDynamic(this, &ThisClass::OnRevealTeleportSucceeded);
        Mover->OnTeleportFailed.RemoveDynamic(this, &ThisClass::OnRevealTeleportFailed);
    }
    RevealMover.Reset();
    ReturningController.Reset();
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(RevealDeadline);
}

void UDAIPhysicsActivityComponent::ParkPhysics()
{
    if (bParked || !Mesh.IsValid() || !Physics.IsValid() || !Physics->IsComponentTickEnabled()) return;
    SavedSimulating.Reset();
    SavedBlendWeights.Reset();
    ParkedPhysicsAsset = Mesh->GetPhysicsAsset();
    for (const FBodyInstance* Body : Mesh->Bodies)
    {
        SavedSimulating.Add(Body && Body->bSimulatePhysics);
        SavedBlendWeights.Add(Body ? Body->PhysicsBlendWeight : 0.f);
    }
    if (!SavedSimulating.Contains(1)) return;
    bOwnedPhysicsTick = true;
    Physics->SetComponentTickEnabled(false);
    // Leaving live simulated bodies with frozen spring targets produces drift and snap-back.
    // Park only the character body; weapon meshes, hitboxes, capsule and Mover are untouched.
    Mesh->SetAllBodiesSimulatePhysics(false);
    bParked = true;
}

void UDAIPhysicsActivityComponent::WakePhysics()
{
    if (!bParked) return;
    if (Mesh.IsValid() && Mesh->GetPhysicsAsset() == ParkedPhysicsAsset.Get() && Mesh->Bodies.Num() == SavedSimulating.Num())
        for (int32 Index = 0; Index < SavedSimulating.Num(); ++Index)
            if (FBodyInstance* Body = Mesh->Bodies[Index]) {
                // Keep the capsule attachment, as the engine's Physics Control implementation does.
                // The default false third argument detaches the root body's mesh on wake.
                Body->SetInstanceSimulatePhysics(SavedSimulating[Index] != 0, true, true);
                Body->PhysicsBlendWeight = SavedBlendWeights[Index];
            }
    if (Physics.IsValid() && bOwnedPhysicsTick)
    {
        // The next original physics tick follows the mesh prerequisite and uses its fresh pose.
        // Zero historical target velocities and reset to that pose to avoid a re-entry impulse.
        Physics->SetCachedBoneVelocitiesToZero();
        Physics->ResetBodyModifiersInSetToCachedBoneTransforms(TEXT("All"), EResetToCachedTargetBehavior::ResetDuringUpdateControls);
        Physics->SetComponentTickEnabled(true);
        bNeedsFreshTargets = true;
    }
    SavedSimulating.Reset();
    SavedBlendWeights.Reset();
    bParked = false;
    bOwnedPhysicsTick = false;
}

void UDAIPhysicsActivityComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    if (!Pawn.IsValid() || !Mesh.IsValid() || !Physics.IsValid()) { WakePhysics(); return; }
    if (bParked && (Mesh->GetPhysicsAsset() != ParkedPhysicsAsset.Get() || Mesh->Bodies.Num() != SavedSimulating.Num()))
    { WakePhysics(); IdleSeconds = 0.f; }
    auto* Policy = GetWorld()->GetSubsystem<UDAIRuntimeOptimizationSubsystem>();
    const FVector Location = Pawn->GetActorLocation();
    const FRotator Rotation = Pawn->GetActorRotation();
    // Replicated/Mover jumps can arrive without a TeleportPhysics flag. Match the mesh's
    // teleport threshold so their physical targets cannot remain at the previous location.
    const float TeleportDistance = Mesh->GetTeleportDistanceThreshold();
    const bool bHidden = Pawn->IsHidden();
    const auto* Animation = Mesh->GetAnimInstance();
    const bool bMontageRefreshesBones = Animation && Animation->IsAnyMontagePlaying()
        && Mesh->VisibilityBasedAnimTickOption == EVisibilityBasedAnimTickOption::OnlyTickMontagesAndRefreshBonesWhenPlayingMontages;
    // Read the mesh's own visibility decision after its tick, including its screen-only
    // render policy. A shadow pass must not hide an animation cull/resume transition.
    const bool bAnimationCulled = !Mesh->IsComponentTickEnabled()
        || (!Mesh->bRecentlyRendered && Mesh->VisibilityBasedAnimTickOption != EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones
            && !bMontageRefreshesBones);
    const bool bAnimationResumed = bWasAnimationCulled && !bAnimationCulled
        && Pawn->GetPhysicsAnimationProfile() == TEXT("PhysicalAnimation");
    if ((bWasHidden && !bHidden) || bAnimationResumed ||
        (TeleportDistance > 0.f && FVector::DistSquared(Location, PreviousLocation) > FMath::Square(TeleportDistance)))
        ResetAfterTeleport();
    bWasHidden = bHidden;
    bWasAnimationCulled = bAnimationCulled;
    const bool Moving = !Location.Equals(PreviousLocation, .1f) || !Rotation.Equals(PreviousRotation, .1f) || Pawn->GetVelocity().SizeSquared() > 25.f;
    PreviousLocation = Location;
    PreviousRotation = Rotation;
    bool Busy = false;
    if (auto* Anim = Mesh->GetAnimInstance()) Busy = Anim->IsAnyMontagePlaying();
    if (auto* ASC = Pawn->GetAbilitySystemComponent())
        for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities()) if (Spec.IsActive()) { Busy = true; break; }
    // Match animation culling: shadow-only rendering must not count as on-screen visibility
    // when the mesh explicitly uses screen render state for its animation updates.
    const float LastVisibleTime = Mesh->bUseScreenRenderStateForUpdate ? Mesh->GetLastRenderTimeOnScreen() : Mesh->GetLastRenderTime();
    const bool RecentlyVisible = LastVisibleTime > GetWorld()->GetTimeSeconds() - .5f;
    const bool Eligible = CVarDAIPhysicsCull.GetValueOnGameThread() != 0 && Policy && Policy->HasViewers()
        && GetWorld()->GetNetMode() != NM_DedicatedServer && !Pawn->IsPlayerControlled() && !Pawn->GetPlayerState()
        && Pawn->GetPhysicsAnimationProfile() == TEXT("PhysicalAnimation")
        && !RecentlyVisible && !Moving && !Busy
        && !Policy->HasViewerNear(Location, FMath::Max(0.f, CVarDAIPhysicsRadius.GetValueOnGameThread()));
    if (!Eligible) { IdleSeconds = 0.f; WakePhysics(); }
    else { IdleSeconds += DeltaTime; if (IdleSeconds >= 1.f) ParkPhysics(); }
    if (bNeedsFreshTargets && !bParked && Physics->IsComponentTickEnabled())
    {
        // A tick enabled mid-frame may first be scheduled next frame. Warm the drives once,
        // after the mesh prerequisite, so this frame cannot simulate against frozen targets.
        Physics->UpdateTargetCaches(0.f);
        Physics->UpdateControls(0.f);
        bNeedsFreshTargets = false;
    }
}

void UDAIPhysicsActivityComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ClearDismount();
    UnbindTeleportReveal();
    WakePhysics();
    if (Pawn.IsValid()) Pawn->OnPhysicsAnimationProfileChanged.Remove(ProfileHandle);
    if (PhysicsMover.IsValid()) PhysicsMover->OnTeleportSucceeded.RemoveDynamic(this, &ThisClass::OnMoverTeleported);
    if (TeleportRoot.IsValid()) TeleportRoot->TransformUpdated.Remove(TeleportHandle);
    if (Physics.IsValid()) Physics->RemoveTickPrerequisiteComponent(this);
    if (Mesh.IsValid()) RemoveTickPrerequisiteComponent(Mesh.Get());
    Super::EndPlay(Reason);
}

bool UDAIRuntimeOptimizationSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDAIRuntimeOptimizationSubsystem::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    PreActorTickHandle = FWorldDelegates::OnWorldPreActorTick.AddUObject(this, &ThisClass::WakeChangedEmptyMeshes);
    World.GetTimerManager().SetTimer(RefreshTimer, this, &ThisClass::RefreshComponents, .25f, true, .01f);
}

bool UDAIRuntimeOptimizationSubsystem::HasViewerNear(const FVector& Location, float Radius) const
{
    const double RadiusSquared = FMath::Square(double(Radius));
    for (const FVector& Viewer : ViewerLocations) if (FVector::DistSquared(Location, Viewer) <= RadiusSquared) return true;
    return false;
}

void UDAIRuntimeOptimizationSubsystem::RefreshComponents()
{
    TRACE_CPUPROFILER_EVENT_SCOPE(DAI_RuntimeOptimizationRefresh);
    ViewerLocations.Reset();
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
        if (APlayerController* Player = It->Get())
        {
            if (APawn* PlayerPawn = Player->GetPawn()) ViewerLocations.Add(PlayerPawn->GetActorLocation());
            FVector View; FRotator Rotation; Player->GetPlayerViewPoint(View, Rotation); ViewerLocations.Add(View);
        }
    WakeChangedEmptyMeshes(GetWorld(), LEVELTICK_All, 0.f);
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        AActor* Actor = *It;
        if (!Actor->HasActorBegunPlay() || Actor->IsActorBeingDestroyed()) continue;
        if (auto* Character = Cast<ABaseCharacter>(Actor); Character && GetWorld()->GetNetMode() != NM_DedicatedServer
            && Character->FindComponentByClass<UPhysicsControlComponent>() && !Character->FindComponentByClass<UDAIPhysicsActivityComponent>())
        {
            auto* Activity = NewObject<UDAIPhysicsActivityComponent>(Character);
            Character->AddInstanceComponent(Activity);
            Activity->RegisterComponent();
        }
        if (CVarDAIEmptyMeshTicks.GetValueOnGameThread() == 0) continue;
        for (UActorComponent* Component : Actor->GetComponents())
            // Custom component subclasses may have gameplay tick logic even without an asset.
            if (auto* Empty = Cast<USkeletalMeshComponent>(Component); Empty && Empty->GetClass() == USkeletalMeshComponent::StaticClass() && Empty->IsComponentTickEnabled()
                && !Empty->GetSkeletalMeshAsset() && !Empty->GetAnimInstance()
                && !Empty->IsSimulatingPhysics())
            {
                ParkedEmptyMeshes.Add(Empty);
                Empty->SetComponentTickEnabled(false);
            }
    }
}

void UDAIRuntimeOptimizationSubsystem::WakeChangedEmptyMeshes(UWorld* World, ELevelTick TickType, float DeltaTime)
{
    if (World != GetWorld()) return;
    // Restore before actor/component ticks, so asset assignment never waits for the low-rate inventory scan.
    for (auto It = ParkedEmptyMeshes.CreateIterator(); It; ++It)
    {
        auto* Empty = It->Get();
        if (!Empty) { It.RemoveCurrent(); continue; }
        if (CVarDAIEmptyMeshTicks.GetValueOnGameThread() == 0 || Empty->GetSkeletalMeshAsset() || Empty->GetAnimInstance()
            || Empty->IsSimulatingPhysics())
        {
            Empty->SetComponentTickEnabled(true);
            It.RemoveCurrent();
        }
    }
}

void UDAIRuntimeOptimizationSubsystem::Deinitialize()
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(RefreshTimer);
    FWorldDelegates::OnWorldPreActorTick.Remove(PreActorTickHandle);
    for (const auto& Entry : ParkedEmptyMeshes) if (auto* Mesh = Entry.Get()) Mesh->SetComponentTickEnabled(true);
    ParkedEmptyMeshes.Reset();
    Super::Deinitialize();
}
