#include "DAIDeathDissolveLibrary.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

void UDAIDeathDissolveLibrary::PrepareDeathDissolveMaterial(USkeletalMeshComponent* Mesh,
    UMaterialInterface* DeathMaterial, float Progress)
{
    if (!IsValid(Mesh) || !IsValid(DeathMaterial) || Progress <= 0.f)
    {
        return;
    }

    UMaterialInterface* Applied = Mesh->GetMaterial(0);
    auto* Dynamic = Cast<UMaterialInstanceDynamic>(Applied);
    const float PreviousProgress = Dynamic ? Dynamic->K2_GetScalarParameterValue(TEXT("FadeOut")) : 0.f;
    const bool bNeedsDeathMaterial = Applied != DeathMaterial && (!Dynamic || Dynamic->Parent != DeathMaterial);
    if (bNeedsDeathMaterial)
    {
        Mesh->SetMaterial(0, DeathMaterial);
    }

    if (AActor* Owner = Mesh->GetOwner(); Owner && Owner->HasAuthority())
    {
        if (PreviousProgress <= 0.f)
        {
            Owner->FlushNetDormancy();
        }
        // Low-frequency AI must send visible progress, without a net update for every dissolve tick.
        if (PreviousProgress <= 0.f || Progress >= 1.f ||
            FMath::FloorToInt(PreviousProgress * 20.f) != FMath::FloorToInt(Progress * 20.f))
        {
            Owner->ForceNetUpdate();
        }
    }
}
