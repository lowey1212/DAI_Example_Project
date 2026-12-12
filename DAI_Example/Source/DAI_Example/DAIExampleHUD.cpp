#include "DAIExampleHUD.h"
#include "DAIControlsHelpWidget.h"
#include "GameFramework/PlayerController.h"

void ADAIExampleHUD::BeginPlay()
{
    Super::BeginPlay();
    APlayerController* Controller = GetOwningPlayerController();
    if (!Controller || !Controller->IsLocalController() || !ControlsHelpClass) return;
    ControlsHelpWidget = CreateWidget<UDAIControlsHelpWidget>(Controller, ControlsHelpClass);
    if (ControlsHelpWidget) ControlsHelpWidget->AddToPlayerScreen(20);
}

void ADAIExampleHUD::EndPlay(const EEndPlayReason::Type Reason)
{
    if (ControlsHelpWidget) ControlsHelpWidget->RemoveFromParent();
    ControlsHelpWidget = nullptr;
    Super::EndPlay(Reason);
}
