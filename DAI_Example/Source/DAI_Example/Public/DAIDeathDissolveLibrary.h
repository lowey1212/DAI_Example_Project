#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "DAIDeathDissolveLibrary.generated.h"

class UMaterialInterface;
class USkeletalMeshComponent;

UCLASS()
class DAI_EXAMPLE_API UDAIDeathDissolveLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category = "Character|Death")
    static void PrepareDeathDissolveMaterial(USkeletalMeshComponent* Mesh, UMaterialInterface* DeathMaterial, float Progress);
};
