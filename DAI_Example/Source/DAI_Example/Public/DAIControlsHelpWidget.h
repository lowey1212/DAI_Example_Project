#pragma once

#include "Blueprint/UserWidget.h"
#include "InputCoreTypes.h"
#include "DAIControlsHelpWidget.generated.h"

class UInputAction;
class UInputMappingContext;
class UInputComponent;
class UTextBlock;
class UVerticalBox;
class APawn;

USTRUCT(BlueprintType)
struct FDAIControlHint
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Controls")
    TArray<TSoftObjectPtr<UInputAction>> Actions;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Controls")
    FText Description;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Controls")
    FKey Modifier;
};

/** Local HUD help that follows possession, movement mode and held equipment. */
UCLASS()
class DAI_EXAMPLE_API UDAIControlsHelpWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UDAIControlsHelpWidget(const FObjectInitializer& Initializer);

    UFUNCTION(BlueprintCallable, Category="Controls")
    void ToggleControls();

    UFUNCTION(BlueprintPure, Category="Controls")
    bool IsControlsExpanded() const { return bExpanded; }

    UFUNCTION(BlueprintCallable, Category="Controls")
    void RefreshControls();

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    UPROPERTY(EditDefaultsOnly, Category="Controls")
    FKey ToggleKey = EKeys::F7;

    UPROPERTY(EditDefaultsOnly, Category="Controls")
    TSoftObjectPtr<UInputMappingContext> DefaultInputMapping;

    UPROPERTY(EditDefaultsOnly, Category="Controls")
    TSoftClassPtr<APawn> TankPawnClass;

    UPROPERTY(EditDefaultsOnly, Category="Controls") TArray<FDAIControlHint> CharacterControls;
    UPROPERTY(EditDefaultsOnly, Category="Controls") TArray<FDAIControlHint> FlightControls;
    UPROPERTY(EditDefaultsOnly, Category="Controls") TArray<FDAIControlHint> CommonControls;
    UPROPERTY(EditDefaultsOnly, Category="Controls") TArray<FDAIControlHint> UnarmedControls;
    UPROPERTY(EditDefaultsOnly, Category="Controls") TArray<FDAIControlHint> MeleeControls;
    UPROPERTY(EditDefaultsOnly, Category="Controls") TArray<FDAIControlHint> BowControls;
    UPROPERTY(EditDefaultsOnly, Category="Controls") TArray<FDAIControlHint> GunControls;
    UPROPERTY(EditDefaultsOnly, Category="Controls") TArray<FDAIControlHint> MagicControls;
    UPROPERTY(EditDefaultsOnly, Category="Controls") TArray<FDAIControlHint> TankControls;

    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> ToggleLabel;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> ContextLabel;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UVerticalBox> ControlsRows;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> ExpandedContent;

private:
    void PollContext();
    FName GetControlContext(bool& bFlying) const;
    FText GetHintKeys(const FDAIControlHint& Hint) const;
    void AddHints(const TArray<FDAIControlHint>& Hints);

    UPROPERTY(Transient) TObjectPtr<UInputComponent> HelpInputComponent;
    TWeakObjectPtr<APlayerController> BoundController;
    TWeakObjectPtr<APawn> LastPawn;
    FTimerHandle ContextTimer;
    FName LastContext;
    bool bLastFlying = false;
    bool bExpanded = false;
};
