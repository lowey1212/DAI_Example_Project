#include "DAIInventoryCamera.h"

#include "Blueprint/UserWidget.h"
#include "CollisionQueryParams.h"
#include "Components/Widget.h"
#include "Components/MeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Core/CameraEvaluationContext.h"
#include "Core/CameraNodeEvaluator.h"
#include "Core/CameraNodeEvaluatorBuilder.h"
#include "Directors/BlueprintCameraDirector.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "InventorySystem/InventoryController.h"
#include "UObject/UnrealType.h"
#include "World/DAIGroundSurface.h"
#include "WorldCollision.h"

namespace
{
#if !UE_BUILD_SHIPPING
TOptional<TPair<FVector2D, bool>> ProbePointer;
#endif
UInventoryController* GetInventory(APlayerController* Controller)
{
    return Controller ? Controller->FindComponentByClass<UInventoryController>() : nullptr;
}

UObject* ReadObject(UObject* Object, FName Name)
{
    if (Object)
        if (const auto* Property = FindFProperty<FObjectPropertyBase>(Object->GetClass(), Name))
            return Property->GetObjectPropertyValue_InContainer(Object);
    return nullptr;
}

UUserWidget* FindCharacterWindow(APlayerController* Controller)
{
    UObject* Layout = ReadObject(GetInventory(Controller), TEXT("InventoryEquipment_layout"));
    return Cast<UUserWidget>(ReadObject(Layout, TEXT("WBP_CharacterWindow")));
}

bool IsInPreviewGap(UUserWidget* Window, const FVector2D& Position)
{
    if (!Window) return false;
    UWidget* Left = Window->GetWidgetFromName(TEXT("Slot_Head"));
    if (!Left || !Left->IsVisible()) Left = Window->GetWidgetFromName(TEXT("Slot_FashionHead"));
    UWidget* Right = Window->GetWidgetFromName(TEXT("Slot_Necklace"));
    UWidget* Bottom = Window->GetWidgetFromName(TEXT("Slot_Feet"));
    if (!Bottom || !Bottom->IsVisible()) Bottom = Window->GetWidgetFromName(TEXT("Slot_FashionFeet"));
    if (!Left || !Right || !Bottom) return false;
    const FGeometry& L = Left->GetCachedGeometry();
    const FGeometry& R = Right->GetCachedGeometry();
    const FGeometry& B = Bottom->GetCachedGeometry();
    if (L.GetLocalSize().IsNearlyZero() || R.GetLocalSize().IsNearlyZero() || B.GetLocalSize().IsNearlyZero()) return false;
    const FVector2D Min = L.LocalToAbsolute(FVector2D(L.GetLocalSize().X, 0));
    const FVector2D Max = FVector2D(R.LocalToAbsolute(FVector2D::ZeroVector).X, B.LocalToAbsolute(B.GetLocalSize()).Y);
    // Stay above the weapon/action slots and outside both equipment columns.
    return Position.X > Min.X && Position.X < Max.X && Position.Y > Min.Y && Position.Y < Max.Y;
}
}

#if !UE_BUILD_SHIPPING
void DAI::InventoryCameraProbe::SetPointer(FVector2D Position, bool bLeftDown)
{
    if (FParse::Param(FCommandLine::Get(), TEXT("DAIInventoryCameraProbe")))
        ProbePointer.Emplace(Position, bLeftDown);
}
void DAI::InventoryCameraProbe::ClearPointer() { ProbePointer.Reset(); }
#endif

bool UDAIInventoryCameraLibrary::IsInventoryCameraOpen(UBlueprintCameraDirectorEvaluator* Director)
{
    if (!Director) return false;
    auto* Pawn = Cast<APawn>(Director->FindEvaluationContextOwnerActor(APawn::StaticClass()));
    auto* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
    const auto* Inventory = GetInventory(Controller);
    return Controller && Controller->IsLocalController() && Inventory && Inventory->bEquipmentOpen;
}

FVector UDAIInventoryCameraLibrary::FilterInventoryMovement(APawn* Pawn, FVector Movement)
{
    const auto* Inventory = GetInventory(Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr);
    return Inventory && Inventory->bEquipmentOpen ? FVector::ZeroVector : Movement;
}

namespace UE::Cameras
{
class FInventoryFramingCameraNodeEvaluator : public FCameraNodeEvaluator
{
    UE_DECLARE_CAMERA_NODE_EVALUATOR(, FInventoryFramingCameraNodeEvaluator)
protected:
    virtual void OnRun(const FCameraNodeEvaluationParams& Params, FCameraNodeEvaluationResult& OutResult) override
    {
        APlayerController* Controller = Params.EvaluationContext ? Params.EvaluationContext->GetPlayerController() : nullptr;
        APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
        if (!Pawn) return;
        const auto* Node = GetCameraNodeAs<UDAIInventoryFramingCameraNode>();
        const auto* Inventory = GetInventory(Controller);
        if (!Params.IsStatelessEvaluation() && FSlateApplication::IsInitialized())
        {
            bool bLeftDown = FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::LeftMouseButton);
            FVector2D Mouse = FSlateApplication::Get().GetCursorPos();
#if !UE_BUILD_SHIPPING
            if (ProbePointer.IsSet())
            {
                Mouse = ProbePointer->Key;
                bLeftDown = ProbePointer->Value;
            }
#endif
            const bool bCanOrbit = Controller->IsLocalController() && Inventory && Inventory->bEquipmentOpen;
            if (bCanOrbit && bLeftDown && !bWasLeftDown)
            {
                if (!CharacterWindow.IsValid()) CharacterWindow = FindCharacterWindow(Controller);
                bDragging = IsInPreviewGap(CharacterWindow.Get(), Mouse);
            }
            if (!bLeftDown || !bCanOrbit) bDragging = false;
            if (bDragging && bWasLeftDown)
            {
                const FVector2D Delta = Mouse - LastMouse;
                Yaw = FRotator::NormalizeAxis(Yaw + Delta.X * Node->OrbitDegreesPerPixel);
                Pitch = FMath::Clamp(Pitch + Delta.Y * Node->OrbitDegreesPerPixel, Node->MinPitch, Node->MaxPitch);
            }
            LastMouse = Mouse;
            bWasLeftDown = bLeftDown;
        }

        // The standard prefab still supplies Camera Offset, Boom Arm Offset, FOV and damping.
        // Rotate its evaluated boom around its own pivot, without writing ControlRotation or
        // changing any of the gameplay rig's state. This also removes normal mouse-look pitch.
        const auto Joints = OutResult.CameraRigJoints.GetJoints();
        const FVector Pivot = Joints.IsEmpty() ? Pawn->GetActorLocation() : Joints.Last().Transform.GetLocation();
        const FQuat Desired = FRotator(Node->InitialPitch + Pitch, Pawn->GetActorRotation().Yaw + Node->FrontYaw + Yaw, 0.f).Quaternion();
        const FQuat Delta = Desired * OutResult.CameraPose.GetRotation().Quaternion().Inverse();
        OutResult.CameraPose.SetLocation(Pivot + Delta.RotateVector(OutResult.CameraPose.GetLocation() - Pivot));
        OutResult.CameraPose.SetRotation(Desired.Rotator());
    }
private:
    TWeakObjectPtr<UUserWidget> CharacterWindow;
    FVector2D LastMouse = FVector2D::ZeroVector;
    double Yaw = 0;
    double Pitch = 0;
    bool bWasLeftDown = false;
    bool bDragging = false;
};

UE_DEFINE_CAMERA_NODE_EVALUATOR(FInventoryFramingCameraNodeEvaluator)

class FInventoryOcclusionCameraNodeEvaluator : public FCameraNodeEvaluator
{
    UE_DECLARE_CAMERA_NODE_EVALUATOR(, FInventoryOcclusionCameraNodeEvaluator)
public:
    virtual ~FInventoryOcclusionCameraNodeEvaluator() { Restore(); }

protected:
    virtual void OnRun(const FCameraNodeEvaluationParams& Params, FCameraNodeEvaluationResult& OutResult) override
    {
        // Stateless camera previews must not change the live player's visibility list.
        if (Params.IsStatelessEvaluation()) return;
        auto* PC = Params.EvaluationContext ? Params.EvaluationContext->GetPlayerController() : nullptr;
        APawn* Pawn = PC ? PC->GetPawn() : nullptr;
        const auto* Inventory = GetInventory(PC);
        if (!PC || !PC->IsLocalController() || !Pawn || Pawn->IsActorBeingDestroyed() || !Inventory || !Inventory->bEquipmentOpen)
        {
            Restore();
            return;
        }
        if (Controller.Get() != PC || Character.Get() != Pawn)
        {
            Restore();
            Controller = PC;
            Character = Pawn;
        }
        UWorld* World = Pawn->GetWorld();
        if (!World) { Restore(); return; }

        TArray<AActor*> CharacterActors;
        Pawn->GetAttachedActors(CharacterActors, true, true);
        CharacterActors.Add(Pawn);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(InventoryObstructionHiding), false);
        Query.AddIgnoredActors(CharacterActors);

        // Cover the character and equipped meshes, including head/feet and broad weapons.
        FBox Bounds(ForceInit);
        for (AActor* Actor : CharacterActors)
        {
            if (!IsValid(Actor)) continue;
            TInlineComponentArray<UMeshComponent*> Meshes(Actor);
            for (UMeshComponent* Mesh : Meshes)
                if (Mesh->IsRegistered() && Mesh->IsVisible() && !Mesh->bHiddenInGame)
                    Bounds += Mesh->Bounds.GetBox();
        }
        if (!Bounds.IsValid)
        {
            FVector Center, Extent;
            Pawn->GetActorBounds(true, Center, Extent);
            Bounds = FBox::BuildAABB(Center, Extent);
        }
        const auto* Node = GetCameraNodeAs<UDAIInventoryOcclusionCameraNode>();
        const float Radius = FMath::Max(1.f, Node->ProbeRadius);
        const FVector Camera = OutResult.CameraPose.GetLocation();
        TSet<TWeakObjectPtr<UPrimitiveComponent>> Obstructions;
        auto FindObstructions = [&](const FVector& Target)
        {
            const FVector Segment = Target - Camera;
            const FQuat Rotation = Segment.IsNearlyZero() ? FQuat::Identity : FQuat::FindBetweenNormals(FVector::UpVector, Segment.GetSafeNormal());
            TArray<FOverlapResult> Overlaps;
            // A capsule overlap collects every blocking layer, including meshes containing
            // the camera. A multi-sweep alone would stop at the first blocking surface.
            World->OverlapMultiByChannel(Overlaps, (Camera + Target) * 0.5, Rotation, Node->CollisionChannel,
                FCollisionShape::MakeCapsule(Radius, Segment.Size() * 0.5f + Radius), Query);
            for (const FOverlapResult& Hit : Overlaps)
                if (UPrimitiveComponent* Component = Hit.GetComponent(); Component && Hit.bBlockingHit)
                {
                    // Terrain stays visible; ordinary floor meshes can opt out using this tag.
                    if (DAI::GroundSurface::IsGround(Component)) continue;
                    Obstructions.Add(Component);
                }
        };
        FindObstructions(Bounds.GetCenter());
        for (int32 Corner = 0; Corner < 8; ++Corner)
            FindObstructions(FVector((Corner & 1) ? Bounds.Max.X : Bounds.Min.X,
                (Corner & 2) ? Bounds.Max.Y : Bounds.Min.Y, (Corner & 4) ? Bounds.Max.Z : Bounds.Min.Z));

        for (auto It = OwnedHidden.CreateIterator(); It; ++It)
            if (!Obstructions.Contains(*It))
            {
                PC->HiddenPrimitiveComponents.Remove(*It);
                It.RemoveCurrent();
            }
        for (const auto& Component : Obstructions)
            if (!PC->HiddenPrimitiveComponents.Contains(Component))
            {
                PC->HiddenPrimitiveComponents.Add(Component);
                OwnedHidden.Add(Component);
            }
    }

private:
    void Restore()
    {
        if (auto* PC = Controller.Get())
            for (const auto& Component : OwnedHidden)
                PC->HiddenPrimitiveComponents.Remove(Component);
        OwnedHidden.Reset();
        Controller.Reset();
        Character.Reset();
    }
    TWeakObjectPtr<APlayerController> Controller;
    TWeakObjectPtr<APawn> Character;
    // Only remove entries this evaluator added; preserve other visibility systems' entries.
    TSet<TWeakObjectPtr<UPrimitiveComponent>> OwnedHidden;
};

UE_DEFINE_CAMERA_NODE_EVALUATOR(FInventoryOcclusionCameraNodeEvaluator)
}

FCameraNodeEvaluatorPtr UDAIInventoryFramingCameraNode::OnBuildEvaluator(FCameraNodeEvaluatorBuilder& Builder) const
{
    return Builder.BuildEvaluator<UE::Cameras::FInventoryFramingCameraNodeEvaluator>();
}

FCameraNodeEvaluatorPtr UDAIInventoryOcclusionCameraNode::OnBuildEvaluator(FCameraNodeEvaluatorBuilder& Builder) const
{
    return Builder.BuildEvaluator<UE::Cameras::FInventoryOcclusionCameraNodeEvaluator>();
}
