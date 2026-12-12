#include "DAITraversalAbility.h"

#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "MoverComponent.h"

namespace
{
const FName TraversingMode(TEXT("Traversing"));
constexpr double MaximumVisualOffset = 75.0;
constexpr double MinimumVisibleCorrection = 4.0;
constexpr float VaultOffsetHalfLife = 0.13f;
constexpr float LandingBlendTime = 0.16f;
TAutoConsoleVariable<bool> CVarTraversalVisualSmoothing(TEXT("DAI.Traversal.VisualSmoothing"), true,
    TEXT("Smooth the owning client's visible vault movement when Mover reconciles."));
}

void UDAITraversalAbilityComponent::StartPresentation(UMoverComponent& Mover)
{
    auto* Pawn = Cast<APawn>(GetOwner());
    if (!Pawn || Pawn->GetLocalRole() != ROLE_AutonomousProxy || !Pawn->IsLocallyControlled() ||
        Mover.IsBackendAsync() || !CVarTraversalVisualSmoothing.GetValueOnGameThread()) return;

    StopPresentation();
    auto* Visual = Cast<UPrimitiveComponent>(Mover.GetPrimaryVisualComponent());
    if (!Visual || Visual == Mover.GetUpdatedComponent() || Visual->IsSimulatingPhysics()) return;

    PresentationMover = &Mover;
    PresentationMesh = Visual;
    bPresentingVault = true;
    Mover.OnPreSimulationTick.AddUniqueDynamic(this, &ThisClass::BeforeMovement);
    Mover.OnPostSimulationRollback.AddUniqueDynamic(this, &ThisClass::OnMovementRollback);
    if (auto* Capsule = Mover.GetUpdatedComponent<UPrimitiveComponent>())
    {
        PresentationCapsule = Capsule;
        Capsule->OnComponentHit.AddUniqueDynamic(this, &ThisClass::OnCapsuleHit);
    }
    if (auto* Player = Cast<APlayerController>(Pawn->GetController()); Player && Player->PlayerCameraManager)
    {
        auto* Manager = Player->PlayerCameraManager.Get();
        auto* Modifier = Cast<UDAITraversalCameraModifier>(Manager->AddNewCameraModifier(UDAITraversalCameraModifier::StaticClass()));
        if (Modifier)
        {
            Modifier->SetTraversalComponent(this);
            CameraModifier = Modifier;
        }
    }
    SetComponentTickEnabled(true);
}

void UDAITraversalAbilityComponent::FinishPresentation(bool bCancelled)
{
    if (!bPresentingVault) return;
    auto* Modifier = CameraModifier.Get();
    if (bCancelled || (PresentationOffset.IsNearlyZero() && (!Modifier || !Modifier->HasOffset())))
    {
        StopPresentation();
        return;
    }
    bPresentingVault = false;
    bPendingRollback = false;
    LandingOffset = PresentationOffset;
    LandingBlendElapsed = 0.f;
    if (Modifier) Modifier->BeginLanding();
}

void UDAITraversalAbilityComponent::BeforeMovement(const FMoverTimeStep&, const FMoverInputCmdContext&)
{
    // Motion Warping reads the visual component's relative transform during simulation.
    RestoreVisualLocation();
}

void UDAITraversalAbilityComponent::OnMovementRollback(const FMoverTimeStep&, const FMoverTimeStep&)
{
    RestoreVisualLocation();
    if (!bPresentingVault || !PresentationMover.IsValid()) return;

    // Mover calls this after restoring the historical frame and before replaying
    // inputs. That frame can predate an accepted vault or its landing.
    bPendingRollback = true;
}

void UDAITraversalAbilityComponent::OnCapsuleHit(UPrimitiveComponent*, AActor*, UPrimitiveComponent*, FVector, const FHitResult& Hit)
{
    // Ordinary contact with a walkable floor is expected on landing. A wall or
    // ceiling contact must stay visible so the mesh does not hide a blocked vault.
    if (Hit.bBlockingHit && Hit.ImpactNormal.Z < 0.5)
        StopPresentation();
}

void UDAITraversalAbilityComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    RestoreVisualLocation();
    auto* Pawn = Cast<APawn>(GetOwner());
    auto* Visual = Cast<UPrimitiveComponent>(PresentationMesh.Get());
    if (!Pawn || !Pawn->IsLocallyControlled() || !PresentationMover.IsValid() || !Visual || Visual->IsSimulatingPhysics())
    {
        StopPresentation();
        return;
    }

    const bool bTraversing = PresentationMover->GetMovementModeName() == TraversingMode;
    if (bPresentingVault && bSawTraversingMode && !bTraversing && !bPendingRollback)
    {
        FinishPresentation(false);
        if (!PresentationMesh.IsValid()) return;
    }

    if (bPresentingVault)
    {
        bSawTraversingMode |= bTraversing;
        const FVector CapsuleLocation = PresentationMover->GetUpdatedComponentTransform().GetLocation();
        const FVector PreviousOffset = PresentationOffset;
        PresentationOffset *= FMath::Exp2(-DeltaTime / VaultOffsetHalfLife);

        if (bHasPreviousPresentationFrame && bPendingRollback)
        {
            // Resimulation can resolve most of a historical difference before
            // the frame is displayed. Cover only the discrepancy left in the
            // final capsule trajectory so the offset cannot create a new snap.
            const FVector ExpectedLocation = PreviousPresentedCapsuleLocation + PreviousOffset +
                PreviousCapsuleVelocity * FMath::Min(DeltaTime, 0.05f);
            const FVector ActualLocation = CapsuleLocation + PresentationOffset;
            const FVector VisibleCorrection = ExpectedLocation - ActualLocation;
            const double ErrorSquared = VisibleCorrection.SizeSquared();
            if (ErrorSquared >= FMath::Square(MinimumVisibleCorrection) && ErrorSquared <= FMath::Square(MaximumVisualOffset))
            {
                PresentationOffset = (PresentationOffset + VisibleCorrection).GetClampedToMaxSize(MaximumVisualOffset);
                ++PresentationRevision;
                UE_LOG(LogTemp, Verbose, TEXT("DAI_TRAVERSAL presentation correction=%.2f offset=%.2f"),
                    FMath::Sqrt(ErrorSquared), PresentationOffset.Size());
            }
        }
        bPendingRollback = false;
        PreviousPresentedCapsuleLocation = CapsuleLocation;
        PreviousCapsuleVelocity = PresentationMover->GetVelocity();
        bHasPreviousPresentationFrame = true;
    }
    else
    {
        LandingBlendElapsed += DeltaTime;
        if (LandingBlendElapsed >= LandingBlendTime)
        {
            StopPresentation();
            return;
        }
        PresentationOffset = LandingOffset * (1.f - FMath::SmoothStep(0.f, LandingBlendTime, LandingBlendElapsed));
    }

    if (!PresentationOffset.IsNearlyZero(0.01))
    {
        OriginalVisualLocation = Visual->GetRelativeLocation();
        Visual->MoveComponent(PresentationOffset, Visual->GetComponentQuat(), false, nullptr, MOVECOMP_SkipPhysicsMove, ETeleportType::TeleportPhysics);
        AppliedVisualLocation = Visual->GetRelativeLocation();
        bVisualOffsetApplied = true;
    }
}

void UDAITraversalAbilityComponent::RestoreVisualLocation()
{
    if (!bVisualOffsetApplied) return;
    bVisualOffsetApplied = false;
    auto* Visual = PresentationMesh.Get();
    // FinalizeFrame or other presentation code may already have replaced our offset.
    if (!Visual || !Visual->GetRelativeLocation().Equals(AppliedVisualLocation, 0.01)) return;
    const FTransform ParentTransform = Visual->GetAttachParent() ?
        Visual->GetAttachParent()->GetSocketTransform(Visual->GetAttachSocketName()) : FTransform::Identity;
    const FVector Delta = OriginalVisualLocation - AppliedVisualLocation;
    Visual->MoveComponent(Visual->IsUsingAbsoluteLocation() ? Delta : ParentTransform.TransformVector(Delta),
        Visual->GetComponentQuat(), false, nullptr, MOVECOMP_SkipPhysicsMove, ETeleportType::TeleportPhysics);
}

void UDAITraversalAbilityComponent::StopPresentation()
{
    RestoreVisualLocation();
    if (auto* Capsule = PresentationCapsule.Get())
        Capsule->OnComponentHit.RemoveDynamic(this, &ThisClass::OnCapsuleHit);
    PresentationCapsule.Reset();
    if (auto* Mover = PresentationMover.Get())
    {
        Mover->OnPreSimulationTick.RemoveDynamic(this, &ThisClass::BeforeMovement);
        Mover->OnPostSimulationRollback.RemoveDynamic(this, &ThisClass::OnMovementRollback);
    }
    if (auto* Modifier = CameraModifier.Get())
        Modifier->DetachFromCamera();
    CameraModifier.Reset();
    PresentationMover.Reset();
    PresentationMesh.Reset();
    PresentationOffset = FVector::ZeroVector;
    PresentationRevision = 0;
    bPendingRollback = false;
    bPresentingVault = false;
    bSawTraversingMode = false;
    bHasPreviousPresentationFrame = false;
    SetComponentTickEnabled(false);
}

bool UDAITraversalCameraModifier::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
    const auto* Component = Traversal.Get();
    if (!Component || !CameraOwner || CameraOwner->GetViewTarget() != Component->GetOwner()) return false;

    if (CameraLandingElapsed >= 0.f)
    {
        CameraLandingElapsed += DeltaTime;
        CameraOffset = LandingCameraOffset * (1.f - FMath::SmoothStep(0.f, LandingBlendTime, CameraLandingElapsed));
    }
    else
    {
        CameraOffset *= FMath::Exp2(-DeltaTime / VaultOffsetHalfLife);
        const uint32 Revision = Component->GetPresentationRevision();
        if (bHasCameraSample && PreviousPresentationRevision != Revision)
        {
            // The camera rig can already follow the corrected mesh. Use the
            // remaining error in its own view instead of applying the mesh offset twice.
            const FVector Expected = PreviousCameraLocation + PreviousCameraVelocity * FMath::Min(DeltaTime, 0.05f);
            const FVector Correction = Expected - InOutPOV.Location;
            if (Correction.SizeSquared() <= FMath::Square(MaximumVisualOffset))
            {
                CameraOffset = Correction;
            }
        }
        PreviousPresentationRevision = Revision;
    }

    if (!CameraOffset.IsNearlyZero(0.01))
    {
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(TraversalCameraSmoothing), false, Component->GetOwner());
        const FVector End = InOutPOV.Location + CameraOffset;
        const bool bBlocked = CameraOwner->GetWorld()->LineTraceSingleByChannel(Hit, InOutPOV.Location, End, ECC_Camera, Params);
        InOutPOV.Location += CameraOffset * (bBlocked ? FMath::Max(Hit.Time - 0.05f, 0.f) : 1.f);
    }
    if (bHasCameraSample && DeltaTime > UE_SMALL_NUMBER)
    {
        PreviousCameraVelocity = ((InOutPOV.Location - PreviousCameraLocation) / DeltaTime).GetClampedToMaxSize(900.f);
    }
    PreviousCameraLocation = InOutPOV.Location;
    bHasCameraSample = true;
    return false;
}

void UDAITraversalCameraModifier::BeginLanding()
{
    LandingCameraOffset = CameraOffset;
    CameraLandingElapsed = 0.f;
}

void UDAITraversalCameraModifier::DetachFromCamera()
{
    Traversal.Reset();
    if (CameraOwner) CameraOwner->RemoveCameraModifier(this);
}
