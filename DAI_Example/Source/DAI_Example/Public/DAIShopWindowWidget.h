#pragma once

#include "Blueprint/UserWidget.h"
#include "DAIShopWindowWidget.generated.h"

class UAbilitySystemComponent;
struct FOnAttributeChangeData;

UCLASS(Abstract)
class DAI_EXAMPLE_API UDAIShopWindowWidget : public UUserWidget
{
    GENERATED_BODY()

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    UFUNCTION(BlueprintImplementableEvent, Category = "Shop")
    void OnShopBalanceChanged(float Balance);

    UFUNCTION(BlueprintPure, Category = "Shop")
    static void GetShopCoinAmounts(float Balance, int32& Gold, int32& Silver, int32& Bronze);

private:
    UFUNCTION()
    void OnShopPawnChanged(APawn* PreviousPawn, APawn* NewPawn);

    void SetWallet(UAbilitySystemComponent* NewWallet);
    void OnCurrencyChanged(const FOnAttributeChangeData& Change);

    TWeakObjectPtr<APlayerController> WalletController;
    TWeakObjectPtr<UAbilitySystemComponent> Wallet;
    FDelegateHandle CurrencyChangedHandle;
};
