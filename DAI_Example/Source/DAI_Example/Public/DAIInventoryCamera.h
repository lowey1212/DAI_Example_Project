#pragma once

#include "Core/CameraNode.h"
#include "Engine/EngineTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DAIInventoryCamera.generated.h"

class UBlueprintCameraDirectorEvaluator;
class UCameraRigAsset;
class APawn;

#if !UE_BUILD_SHIPPING
// Synthetic pointer input for the opt-in integration probe; never moves the desktop cursor.
namespace DAI::InventoryCameraProbe
{
    DAI_EXAMPLE_API void SetPointer(FVector2D Position, bool bLeftDown);
    DAI_EXAMPLE_API void ClearPointer();
}
#endif

/** Apply the inventory view without replacing the normal gameplay rig or its orbit state. */
UCLASS()
class DAI_EXAMPLE_API UDAIInventoryCameraLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintPure, Category="DAI Example|Camera")
    static bool IsInventoryCameraOpen(UBlueprintCameraDirectorEvaluator* Director);

    /** Gate the player's polled Mover input, including keys held before opening inventory. */
    UFUNCTION(BlueprintPure, Category="DAI Example|Input")
    static FVector FilterInventoryMovement(APawn* Pawn, FVector Movement);
};

/** Orient the shared third-person prefab around the character; mouse orbit is local to this rig. */
UCLASS(meta=(DisplayName="Inventory Facing and Preview Orbit", CameraNodeCategories="DAI,Input"))
class DAI_EXAMPLE_API UDAIInventoryFramingCameraNode : public UCameraNode
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, Category="Inventory")
    float FrontYaw = 180.f;

    UPROPERTY(EditAnywhere, Category="Inventory")
    float InitialPitch = 0.f;

    UPROPERTY(EditAnywhere, Category="Inventory|Orbit")
    float OrbitDegreesPerPixel = 0.25f;

    UPROPERTY(EditAnywhere, Category="Inventory|Orbit")
    float MinPitch = -30.f;

    UPROPERTY(EditAnywhere, Category="Inventory|Orbit")
    float MaxPitch = 30.f;

protected:
    virtual FCameraNodeEvaluatorPtr OnBuildEvaluator(FCameraNodeEvaluatorBuilder& Builder) const override;
};

/** Hide inventory-view obstructions for the owning local player without shortening the boom.
 * Landscapes and actors/components tagged InventoryOcclusionIgnore always stay visible. */
UCLASS(meta=(DisplayName="Inventory Obstruction Hiding", CameraNodeCategories="DAI,Collision"))
class DAI_EXAMPLE_API UDAIInventoryOcclusionCameraNode : public UCameraNode
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, Category="Occlusion", meta=(ClampMin="1.0", Units="cm"))
    float ProbeRadius = 12.f;

    UPROPERTY(EditAnywhere, Category="Occlusion")
    TEnumAsByte<ECollisionChannel> CollisionChannel = ECC_Camera;

protected:
    virtual FCameraNodeEvaluatorPtr OnBuildEvaluator(FCameraNodeEvaluatorBuilder& Builder) const override;
};
