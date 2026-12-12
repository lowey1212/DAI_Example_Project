// Fill out your copyright notice in the Description page of Project Settings.

#include "DAIExampleInteractionLibrary.h"

#include "Animation/DAIInteractionReplicationComponent.h"
#include "Animation/AnimInstance.h"
#include "Components/ActorComponent.h"
#include "MotionWarpingComponent.h"
#include "PoseSearch/MultiAnimAsset.h"
#include "PoseSearch/PoseSearchDatabase.h"
#include "PoseSearch/PoseSearchInteractionLibrary.h"
#include "PoseSearch/PoseSearchSchema.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(DAIExampleInteractionLibrary)

namespace
{
// The sample selects nearby participants. Reject an alignment that would
// move either participant far outside that interaction.
constexpr float MaxPairedWarpDistance = 350.f;
/**
 * Pose Search stores each interaction role's animation context rather than an
 * actor reference. In the Game Animation Sample those contexts are skeletal
 * components, so recover the other role's owning pawn without guessing from a
 * world-space transform or a fixed authoring offset.
 */
AActor* ResolveInteractionPartner(
	const FPoseSearchBlueprintResult& CurrentResult,
	const AActor* Owner)
{
	for (int32 RoleIndex = 0; RoleIndex < CurrentResult.AnimContexts.Num(); ++RoleIndex)
	{
		if (RoleIndex == CurrentResult.RoleIndex)
		{
			continue;
		}

		const UObject* AnimContext = CurrentResult.AnimContexts[RoleIndex].Get();
		if (const UActorComponent* ActorComponent = Cast<UActorComponent>(AnimContext))
		{
			if (AActor* Partner = ActorComponent->GetOwner();
				IsValid(Partner) && Partner != Owner)
			{
				return Partner;
			}
		}
		else if (const UAnimInstance* AnimInstance = Cast<UAnimInstance>(AnimContext))
		{
			if (AActor* Partner = AnimInstance->GetOwningActor();
				IsValid(Partner) && Partner != Owner)
			{
				return Partner;
			}
		}
		else if (const AActor* ContextActor = Cast<AActor>(AnimContext))
		{
			if (IsValid(ContextActor) && ContextActor != Owner)
			{
				return const_cast<AActor*>(ContextActor);
			}
		}
	}

	return nullptr;
}
}

bool UDAIExampleInteractionLibrary::UpdateReplicatedInteractionWarpTarget(
	UMotionWarpingComponent* MotionWarpingComponent,
	const FPoseSearchBlueprintResult& CurrentResult,
	float TimeOffset,
	FName WarpTargetName,
	FRotator RotationOffset,
	bool bWarpUsingRootBone)
{
	if (!MotionWarpingComponent || WarpTargetName.IsNone() ||
		!FMath::IsFinite(TimeOffset) || RotationOffset.ContainsNaN())
	{
		return false;
	}

	AActor* Owner = MotionWarpingComponent->GetOwner();
	if (!Owner)
	{
		return false;
	}

	UDAIInteractionReplicationComponent* ReplicationBridge =
		Owner->FindComponentByClass<UDAIInteractionReplicationComponent>();
	// Both roles are selected on authority. The owner may not have the same
	// Pose Search history, so only apply the server's per-pawn target here.
	if (!Owner->HasAuthority())
	{
		FVector Location;
		FRotator Rotation;
		int32 Revision = 0;
		if (ReplicationBridge && ReplicationBridge->TryGetInteractionWarpTarget(WarpTargetName, Location, Rotation, Revision) &&
			UDAIInteractionReplicationComponent::IsWarpLocationPlausible(Owner->GetActorLocation(), Location, MaxPairedWarpDistance))
		{
			MotionWarpingComponent->AddOrUpdateWarpTargetFromLocationAndRotation(WarpTargetName, Location, Rotation);
			return true;
		}
		return false;
	}

	if (IsPoseSearchInteractionResultValid(CurrentResult))
	{
		FTransform FullAlignedTransform = FTransform::Identity;
		UPoseSearchInteractionLibrary::CalculateFullAlignedTransform(
			CurrentResult, TimeOffset, bWarpUsingRootBone, FullAlignedTransform);

		const FVector WarpLocation = FullAlignedTransform.GetLocation();
		AActor* const Partner = ResolveInteractionPartner(CurrentResult, Owner);
		// Match the Notify Blueprint's "Combine Rotators" node exactly.  That
		// node composes B * A (the authored offset after the Pose Search aligned
		// rotation); adding Euler angles loses the aligned basis when the root has
		// pitch or roll, which can make every interaction use its apparent default
		// facing direction.
		const FQuat WarpRotationQuat =
			RotationOffset.Quaternion() * FullAlignedTransform.GetRotation();
		FRotator WarpRotation = WarpRotationQuat.Rotator().GetNormalized();

		// Multi-character combat must preserve the initiator's real facing direction
		// toward the participant at interaction start, not use the multi-animation
		// asset's authoring axis. WarpLocation is the initiator's *destination*;
		// calculating a look-at from that destination to the partner mixes two
		// reference frames. For the initiator role it can be perpendicular to the
		// real pair direction, which is the observed fixed 90° turn on the first
		// root-motion frame.
		// Pose Search builds the interaction result for the main actor first and
		// assigns it role index 0. Only that initiator needs the real-world
		// partner-facing correction. The receiving role must retain the paired
		// asset's authored/aligned rotation; applying a live look-at to it makes
		// the receiver continuously turn in place as the initiator moves.
		if (Partner && CurrentResult.RoleIndex == 0)
		{
			FVector FacingDirection = Partner->GetActorLocation() - Owner->GetActorLocation();
			FacingDirection.Z = 0.0f;
			if (!FacingDirection.IsNearlyZero())
			{
				WarpRotation = FacingDirection.Rotation().GetNormalized();
			}
		}
		else if (ReplicationBridge &&
			ReplicationBridge->HasActiveInteractionWarpTarget())
		{
			// Once the bridge has an authoritative target, neither participant
			// should chase the changing per-frame aligned rotation.  Requiring a
			// matching partner/role here was too strict for Mover AI proxies: their
			// local Pose Search result can legitimately omit or rename the partner
			// context for a frame, which made the receiver fall back to the asset's
			// authored rotation and produce the turntable spin.
			FVector ExistingLocation;
			FRotator ExistingRotation;
			int32 ExistingRevision = 0;
			if (ReplicationBridge->TryGetInteractionWarpTarget(WarpTargetName,
				ExistingLocation, ExistingRotation, ExistingRevision))
			{
				WarpRotation = ExistingRotation;
			}
		}
		const float MaximumDistance = ReplicationBridge
			? FMath::Min(MaxPairedWarpDistance, ReplicationBridge->MaxWarpDistanceFromOwner)
			: MaxPairedWarpDistance;

		// This spatial guard is intentionally relative to the pawn. It rejects
		// an identity fallback when fighting elsewhere in the level while still
		// allowing a real interaction that happens near world origin.
		if (!FullAlignedTransform.ContainsNaN() && !WarpRotation.ContainsNaN() &&
			UDAIInteractionReplicationComponent::IsWarpLocationPlausible(
				Owner->GetActorLocation(), WarpLocation, MaximumDistance))
		{
			if (ReplicationBridge)
			{
				ReplicationBridge->PublishInteractionWarpTarget(
					WarpTargetName,
					WarpLocation,
					WarpRotation,
					Partner,
					CurrentResult.Role,
					CurrentResult.SelectedTime);
			}

			MotionWarpingComponent->AddOrUpdateWarpTargetFromLocationAndRotation(
				WarpTargetName, WarpLocation, WarpRotation);
			return true;
		}
	}

	if (ReplicationBridge)
	{
		FVector Location;
		FRotator Rotation;
		int32 Revision = 0;
		if (ReplicationBridge->TryGetInteractionWarpTarget(WarpTargetName, Location, Rotation, Revision) &&
			UDAIInteractionReplicationComponent::IsWarpLocationPlausible(Owner->GetActorLocation(), Location, MaxPairedWarpDistance))
		{
			MotionWarpingComponent->AddOrUpdateWarpTargetFromLocationAndRotation(WarpTargetName, Location, Rotation);
			return true;
		}
		ReplicationBridge->ClearInteractionWarpTarget(WarpTargetName);
	}
	MotionWarpingComponent->RemoveWarpTarget(WarpTargetName);
	return false;
}

bool UDAIExampleInteractionLibrary::IsPoseSearchInteractionResultValid(
	const FPoseSearchBlueprintResult& CurrentResult)
{
	const UMultiAnimAsset* MultiAnimAsset =
		Cast<UMultiAnimAsset>(CurrentResult.SelectedAnim);
	if (!CurrentResult.bIsInteraction || !MultiAnimAsset ||
		!CurrentResult.SelectedDatabase || !CurrentResult.SelectedDatabase->Schema)
	{
		return false;
	}

	const int32 NumRoles = MultiAnimAsset->GetNumRoles();
	return NumRoles > 0 &&
		CurrentResult.RoleIndex >= 0 &&
		CurrentResult.RoleIndex < NumRoles &&
		CurrentResult.AnimContexts.Num() == NumRoles &&
		CurrentResult.ActorRootTransforms.Num() == NumRoles &&
		CurrentResult.ActorRootBoneTransforms.Num() == NumRoles &&
		CurrentResult.AnimContexts.IsValidIndex(CurrentResult.RoleIndex) &&
		CurrentResult.AnimContexts[CurrentResult.RoleIndex] != nullptr;
}

void UDAIExampleInteractionLibrary::ClearReplicatedInteractionWarpTarget(
	UMotionWarpingComponent* MotionWarpingComponent,
	FName WarpTargetName)
{
	if (!MotionWarpingComponent || WarpTargetName.IsNone())
	{
		return;
	}

	if (AActor* Owner = MotionWarpingComponent->GetOwner())
	{
		if (UDAIInteractionReplicationComponent* ReplicationBridge =
			Owner->FindComponentByClass<UDAIInteractionReplicationComponent>())
		{
			ReplicationBridge->ClearInteractionWarpTarget(WarpTargetName);
		}
	}

	MotionWarpingComponent->RemoveWarpTarget(WarpTargetName);
}
