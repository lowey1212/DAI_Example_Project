#pragma once

#include "GameFramework/HUD.h"
#include "DAIExampleHUD.generated.h"

class UDAIControlsHelpWidget;

/** Hosts the local controls panel alongside the existing Blueprint HUD. */
UCLASS()
class DAI_EXAMPLE_API ADAIExampleHUD : public AHUD
{
    GENERATED_BODY()

public:
    UPROPERTY(EditDefaultsOnly, Category="Controls")
    TSubclassOf<UDAIControlsHelpWidget> ControlsHelpClass;

    UFUNCTION(BlueprintPure, Category="Controls")
    UDAIControlsHelpWidget* GetControlsHelpWidget() const { return ControlsHelpWidget; }

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    UPROPERTY(Transient) TObjectPtr<UDAIControlsHelpWidget> ControlsHelpWidget;
};
