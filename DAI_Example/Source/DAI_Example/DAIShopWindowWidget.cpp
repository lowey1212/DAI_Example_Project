#include "DAIShopWindowWidget.h"

#include "AbilitySystem/ResourcesAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

void UDAIShopWindowWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (APlayerController* Controller = GetOwningPlayer())
    {
        WalletController = Controller;
        Controller->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::OnShopPawnChanged);
        OnShopPawnChanged(nullptr, Controller->GetPawn());
    }
}

void UDAIShopWindowWidget::NativeDestruct()
{
    if (APlayerController* Controller = WalletController.Get())
        Controller->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::OnShopPawnChanged);
    WalletController.Reset();
    SetWallet(nullptr);
    Super::NativeDestruct();
}

void UDAIShopWindowWidget::OnShopPawnChanged(APawn*, APawn* NewPawn)
{
    SetWallet(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(NewPawn));
}

void UDAIShopWindowWidget::SetWallet(UAbilitySystemComponent* NewWallet)
{
    if (Wallet.Get() == NewWallet) return;

    const FGameplayAttribute Currency = UResourcesAttributeSet::GetStatCurrencyAttribute();
    if (UAbilitySystemComponent* PreviousWallet = Wallet.Get())
        PreviousWallet->GetGameplayAttributeValueChangeDelegate(Currency).Remove(CurrencyChangedHandle);
    CurrencyChangedHandle.Reset();
    Wallet = NewWallet;

    if (NewWallet)
    {
        CurrencyChangedHandle = NewWallet->GetGameplayAttributeValueChangeDelegate(Currency)
            .AddUObject(this, &ThisClass::OnCurrencyChanged);
        if (NewWallet->HasAttributeSetForAttribute(Currency))
            OnShopBalanceChanged(NewWallet->GetNumericAttribute(Currency));
    }
}

void UDAIShopWindowWidget::OnCurrencyChanged(const FOnAttributeChangeData& Change)
{
    OnShopBalanceChanged(Change.NewValue);
}

void UDAIShopWindowWidget::GetShopCoinAmounts(float Balance, int32& Gold, int32& Silver, int32& Bronze)
{
    constexpr int64 MaximumBalance = static_cast<int64>(MAX_int32) * 1000 + 999;
    const int64 Coins = FMath::IsFinite(Balance)
        ? static_cast<int64>(FMath::Clamp<double>(Balance, 0., MaximumBalance))
        : 0;
    Gold = static_cast<int32>(Coins / 1000);
    Silver = static_cast<int32>((Coins % 1000) / 100);
    Bronze = static_cast<int32>(Coins % 100);
}
