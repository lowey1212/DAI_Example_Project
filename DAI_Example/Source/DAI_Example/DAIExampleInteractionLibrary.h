// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "PoseSearch/PoseSearchResult.h"
#include "DAIExampleInteractionLibrary.generated.h"

class UMotionWarpingComponent;

/** Project-specific bridge between experimental Pose Search data and DAI networking. */
UCLASS()
class DAI_EXAMPLE_API UDAIExampleInteractionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Validates the complete multi-role result before asking Pose Search to
	 * calculate anything. Invalid local results fall back to the replicated
	 * final target. No target is written when neither source is valid.
	 */
	UFUNCTION(BlueprintCallable, Category="DAI Example|Interaction|Motion Warping")
	static bool UpdateReplicatedInteractionWarpTarget(
		UMotionWarpingComponent* MotionWarpingComponent,
		const FPoseSearchBlueprintResult& CurrentResult,
		float TimeOffset,
		FName WarpTargetName,
		FRotator RotationOffset,
		bool bWarpUsingRootBone = true);

	/** Exact preconditions required by CalculateFullAlignedTransform in UE 5.8. */
	UFUNCTION(BlueprintPure, Category="DAI Example|Interaction|Motion Warping")
	static bool IsPoseSearchInteractionResultValid(
		const FPoseSearchBlueprintResult& CurrentResult);

	/** Removes the target at the end or interruption of the warp window. */
	UFUNCTION(BlueprintCallable, Category="DAI Example|Interaction|Motion Warping")
	static void ClearReplicatedInteractionWarpTarget(
		UMotionWarpingComponent* MotionWarpingComponent,
		FName WarpTargetName);
};
