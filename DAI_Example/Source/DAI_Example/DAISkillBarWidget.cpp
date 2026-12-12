#include "DAISkillBarWidget.h"

#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"

void UDAISkillBarWidget::NativeConstruct()
{
    Super::NativeConstruct();

    APlayerController* Controller = GetOwningPlayer();
    BoundController = Controller;
    if (Controller)
    {
        Controller->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::OnPossessedPawnChanged);
        OnPossessedPawnChanged(nullptr, Controller->GetPawn());
    }
}

void UDAISkillBarWidget::NativeDestruct()
{
    if (APlayerController* Controller = BoundController.Get())
    {
        Controller->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::OnPossessedPawnChanged);
    }
    BoundController.Reset();
    OnPossessedPawnChanged(nullptr, nullptr);

    Super::NativeDestruct();
}

void UDAISkillBarWidget::OnPossessedPawnChanged(APawn*, APawn* NewPawn)
{
    const UClass* TankClass = TankPawnClass.Get();
    const bool bShowTankSkills = TankClass && TankSalvoIcon && NewPawn && NewPawn->IsA(TankClass);
    if (bShowTankSkills == bShowingTankSkills)
    {
        return;
    }

    UImage* SlotOne = Cast<UImage>(GetWidgetFromName(TEXT("Img_1")));
    if (!SlotOne)
    {
        return;
    }

    if (bShowTankSkills)
    {
        PlayerSlotOneIcon = SlotOne->GetBrush().GetResourceObject();
        SlotOne->SetBrushResourceObject(TankSalvoIcon);

        for (FName IconName : {FName(TEXT("Img_2")), FName(TEXT("Img_3")), FName(TEXT("Img_4"))})
        {
            if (UWidget* Icon = GetWidgetFromName(IconName))
            {
                HiddenPlayerIcons.Emplace(Icon, Icon->GetVisibility());
                Icon->SetVisibility(ESlateVisibility::Hidden);
            }
        }
    }
    else
    {
        SlotOne->SetBrushResourceObject(PlayerSlotOneIcon);
        PlayerSlotOneIcon = nullptr;
        for (const auto& [Icon, OriginalVisibility] : HiddenPlayerIcons)
        {
            if (UWidget* Widget = Icon.Get())
            {
                Widget->SetVisibility(OriginalVisibility);
            }
        }
        HiddenPlayerIcons.Reset();
    }
    bShowingTankSkills = bShowTankSkills;
}
