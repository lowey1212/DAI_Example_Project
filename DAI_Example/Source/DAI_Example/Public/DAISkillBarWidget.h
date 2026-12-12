#pragma once

#include "Blueprint/UserWidget.h"
#include "DAISkillBarWidget.generated.h"

class APawn;
class APlayerController;
class UTexture2D;

/** Updates the authored skill icons when the local controller changes pawns. */
UCLASS()
class DAI_EXAMPLE_API UDAISkillBarWidget : public UUserWidget
{
    GENERATED_BODY()

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

private:
    UFUNCTION()
    void OnPossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

    UPROPERTY(EditDefaultsOnly, Category = "Skill Bar")
    TSoftClassPtr<APawn> TankPawnClass;

    UPROPERTY(EditDefaultsOnly, Category = "Skill Bar")
    TObjectPtr<UTexture2D> TankSalvoIcon;

    UPROPERTY(Transient)
    TObjectPtr<UObject> PlayerSlotOneIcon;

    TWeakObjectPtr<APlayerController> BoundController;
    TArray<TPair<TWeakObjectPtr<UWidget>, ESlateVisibility>> HiddenPlayerIcons;
    bool bShowingTankSkills = false;
};
