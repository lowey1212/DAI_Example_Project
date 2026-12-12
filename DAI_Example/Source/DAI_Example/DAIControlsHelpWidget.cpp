#include "DAIControlsHelpWidget.h"

#include "Base/BaseCharacter.h"
#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/InputComponent.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "EnhancedActionKeyMapping.h"
#include "InventorySystem/InventoryController.h"
#include "MoverComponent.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"

namespace
{
UObject* ControlReference(const UObject* Owner, FName Name)
{
    const auto* Property = Owner ? FindFProperty<FObjectPropertyBase>(Owner->GetClass(), Name) : nullptr;
    return Property ? Property->GetObjectPropertyValue_InContainer(Owner) : nullptr;
}

FString ControlKeyName(const FKey& Key)
{
    if (Key == EKeys::Mouse2D) return TEXT("Mouse");
    if (Key == EKeys::LeftMouseButton) return TEXT("LMB");
    if (Key == EKeys::RightMouseButton) return TEXT("RMB");
    if (Key == EKeys::MiddleMouseButton) return TEXT("MMB");
    if (Key == EKeys::LeftShift) return TEXT("Shift");
    if (Key == EKeys::LeftControl) return TEXT("Ctrl");
    if (Key == EKeys::LeftAlt) return TEXT("Alt");
    if (Key == EKeys::Hyphen) return TEXT("-");
    if (Key == EKeys::Equals) return TEXT("=");
    if (Key == EKeys::MouseScrollUp || Key == EKeys::MouseScrollDown) return TEXT("Mouse wheel");
    return Key.GetDisplayName().ToString();
}
}

UDAIControlsHelpWidget::UDAIControlsHelpWidget(const FObjectInitializer& Initializer) : Super(Initializer)
{
    SetIsFocusable(false);
    DefaultInputMapping = FSoftObjectPath(TEXT("/Game/DAIExamples/Input/InputMappings/IMC_PlayerPawn.IMC_PlayerPawn"));
    TankPawnClass = FSoftObjectPath(TEXT("/Game/DAIExamples/Characters/BP_MountableTank.BP_MountableTank_C"));
    const auto Add = [](TArray<FDAIControlHint>& Group, std::initializer_list<const TCHAR*> Actions,
        const TCHAR* Description, FKey Modifier = FKey())
    {
        auto& Hint = Group.AddDefaulted_GetRef();
        for (const TCHAR* Action : Actions)
            Hint.Actions.Emplace(FSoftObjectPath(FString::Printf(TEXT("/Game/DAIExamples/Input/InputActions/%s.%s"), Action, Action)));
        Hint.Description = FText::FromString(Description);
        Hint.Modifier = Modifier;
    };
    Add(CharacterControls, {TEXT("IA_Move")}, TEXT("Move"));
    Add(CharacterControls, {TEXT("IA_Look")}, TEXT("Look"));
    Add(CharacterControls, {TEXT("IA_Sprint")}, TEXT("Sprint (hold)"));
    Add(CharacterControls, {TEXT("IA_Crouch"), TEXT("IA_Walk")}, TEXT("Walk / crouch / slide"));
    Add(CharacterControls, {TEXT("IA_Traverse")}, TEXT("Jump / vault"));
    Add(CharacterControls, {TEXT("IA_Fly")}, TEXT("Start flying"));
    Add(FlightControls, {TEXT("IA_Move")}, TEXT("Fly"));
    Add(FlightControls, {TEXT("IA_Look")}, TEXT("Look / steer"));
    Add(FlightControls, {TEXT("IA_Fly")}, TEXT("Land"));
    Add(CommonControls, {TEXT("IA_Interact")}, TEXT("Interact"));
    Add(CommonControls, {TEXT("IA_TriggerRagdoll")}, TEXT("Ragdoll"));
    Add(CommonControls, {TEXT("IA_Jump")}, TEXT("Jump / get up"));
    Add(CommonControls, {TEXT("IA_SwitchActiveWeaponUP"), TEXT("IA_SwitchActiveWeaponDown")}, TEXT("Cycle weapons"));
    Add(CommonControls, {TEXT("IA_cameraUp"), TEXT("IA_CameraDown")}, TEXT("Cycle camera view"), EKeys::LeftAlt);
    Add(CommonControls, {TEXT("IA_Strafe")}, TEXT("Toggle strafe"));
    Add(CommonControls, {TEXT("IA_ThrowGrenade")}, TEXT("Throw grenade"));
    Add(CommonControls, {TEXT("IA_AbilityOne"), TEXT("IA_AbilityThree"),
        TEXT("IA_AbilityFour"), TEXT("IA_AbilityFive")}, TEXT("Skills"));
    Add(CommonControls, {TEXT("IA_UseBarSlotOne"), TEXT("IA_UseBarSlotTwo"), TEXT("IA_UseBarSlotThree"),
        TEXT("IA_UseBarSlotFour"), TEXT("IA_UseBarSlotFive")}, TEXT("Quick items"));
    Add(CommonControls, {TEXT("IA_OpenCharacterWindow")}, TEXT("Inventory"));
    Add(CommonControls, {TEXT("IA_OpenInGameMenu")}, TEXT("Game menu"));
    Add(CommonControls, {TEXT("IA_SwitchViewMode")}, TEXT("Switch view"));
    Add(UnarmedControls, {TEXT("IA_LMB")}, TEXT("Punch / paired takedown"));
    Add(UnarmedControls, {TEXT("IA_RMB")}, TEXT("Block (hold)"));
    Add(MeleeControls, {TEXT("IA_LMB")}, TEXT("Attack"));
    Add(MeleeControls, {TEXT("IA_RMB")}, TEXT("Block (hold)"));
    Add(BowControls, {TEXT("IA_RMB")}, TEXT("Aim bow (hold)"));
    Add(BowControls, {TEXT("IA_LMB")}, TEXT("Fire arrow while aiming"));
    Add(BowControls, {TEXT("IA_SwitchAmmunitionUp"), TEXT("IA_SwitchAmmunitionDown")}, TEXT("Change arrow type"), EKeys::LeftShift);
    Add(GunControls, {TEXT("IA_LMB")}, TEXT("Fire"));
    Add(GunControls, {TEXT("IA_RMB")}, TEXT("Aim (hold)"));
    Add(GunControls, {TEXT("IA_Reload")}, TEXT("Reload"));
    Add(MagicControls, {TEXT("IA_LMB")}, TEXT("Cast / attack"));
    Add(MagicControls, {TEXT("IA_RMB")}, TEXT("Secondary / defend"));
    Add(TankControls, {TEXT("IA_MoveWalker")}, TEXT("Drive"));
    Add(TankControls, {TEXT("IA_LookWalker")}, TEXT("Aim turret / look"));
    Add(TankControls, {TEXT("IA_TankAbilityOne")}, TEXT("Target missile barrage"));
    Add(TankControls, {TEXT("IA_LMB")}, TEXT("Confirm barrage target"));
    Add(TankControls, {TEXT("IA_Interact"), TEXT("IA_Unmount")}, TEXT("Exit tank"));
}

void UDAIControlsHelpWidget::NativeConstruct()
{
    Super::NativeConstruct();
    SetVisibility(ESlateVisibility::HitTestInvisible);
    APlayerController* Controller = GetOwningPlayer();
    BoundController = Controller;
    if (!Controller || !Controller->IsLocalController()) return;
    HelpInputComponent = NewObject<UInputComponent>(this);
    HelpInputComponent->Priority = 100;
    HelpInputComponent->BindKey(ToggleKey, IE_Pressed, this, &ThisClass::ToggleControls).bConsumeInput = true;
    Controller->PushInputComponent(HelpInputComponent);
    RefreshControls();
    GetWorld()->GetTimerManager().SetTimer(ContextTimer, this, &ThisClass::PollContext, .25f, true);
}

void UDAIControlsHelpWidget::NativeDestruct()
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(ContextTimer);
    if (auto* Controller = BoundController.Get(); Controller && HelpInputComponent)
        Controller->PopInputComponent(HelpInputComponent);
    HelpInputComponent = nullptr;
    BoundController.Reset();
    Super::NativeDestruct();
}

void UDAIControlsHelpWidget::ToggleControls()
{
    bExpanded = !bExpanded;
    RefreshControls();
}

FName UDAIControlsHelpWidget::GetControlContext(bool& bFlying) const
{
    bFlying = false;
    auto* Controller = GetOwningPlayer();
    auto* Pawn = Controller ? Cast<ABaseCharacter>(Controller->GetPawn()) : nullptr;
    if (!Pawn) return TEXT("Character");
    if (const UClass* Tank = TankPawnClass.Get(); Tank && Pawn->IsA(Tank)) return TEXT("Tank");
    if (const auto* Mover = Pawn->FindComponentByClass<UMoverComponent>())
        bFlying = Mover->GetMovementModeName() == TEXT("Flying");
    if (Pawn->HasFreeHandsForPairedInteraction()) return TEXT("Unarmed");
    const auto* Equipment = Cast<UInventoryComponent>(ControlReference(Controller, TEXT("BP_Equipment")));
    const auto* Inventory = Controller->FindComponentByClass<UInventoryController>();
    const auto Type = Inventory ? Inventory->GetEquippedAmmunitionWeaponType(Equipment) : TEnumAsByte<WeaponType>(HandCombat);
    if (Type == Bow) return TEXT("Bow");
    if (Type == Rifle || Type == OneHandedPistol || Type == TwoHandedPistol ||
        Type == Shotgun || Type == Sniper || Type == Minigun) return TEXT("Gun");
    FEquipmentSlot MainWeapon;
    if (Equipment && Equipment->GetInventoryItemAtIndex(static_cast<int32>(MainHand), MainWeapon))
    {
        const auto Magic = MainWeapon.ItemEquipmentData.WeaponType;
        if (Magic == Staff || Magic == Wand || Magic == TwoHandedStaff) return TEXT("Magic");
    }
    return TEXT("Melee");
}

void UDAIControlsHelpWidget::PollContext()
{
    bool bFlying = false;
    const FName Context = GetControlContext(bFlying);
    const auto* Controller = GetOwningPlayer();
    if (Context != LastContext || bFlying != bLastFlying ||
        LastPawn.Get() != (Controller ? Controller->GetPawn().Get() : nullptr)) RefreshControls();
}

FText UDAIControlsHelpWidget::GetHintKeys(const FDAIControlHint& Hint) const
{
    const auto* Controller = GetOwningPlayer();
    const auto* Subsystem = Controller ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Controller->GetLocalPlayer()) : nullptr;
    const auto* Mapping = DefaultInputMapping.LoadSynchronous();
    TArray<FString> Names;
    for (const auto& Reference : Hint.Actions)
    {
        const UInputAction* Action = Reference.LoadSynchronous();
        if (!Action) continue;
        TArray<FKey> Keys = Subsystem ? Subsystem->QueryKeysMappedToAction(Action) : TArray<FKey>();
        if (Keys.IsEmpty() && Mapping)
            for (const auto& Entry : Mapping->GetMappings())
                if (Entry.Action == Action) Keys.AddUnique(Entry.Key);
        for (const FKey& Key : Keys)
            if (!Key.IsGamepadKey()) Names.AddUnique(ControlKeyName(Key));
    }
    if (Names.IsEmpty()) return FText::GetEmpty();
    FString Text = FString::Join(Names, TEXT(" / "));
    if (Hint.Modifier.IsValid()) Text = ControlKeyName(Hint.Modifier) + TEXT(" + ") + Text;
    return FText::FromString(Text);
}

void UDAIControlsHelpWidget::AddHints(const TArray<FDAIControlHint>& Hints)
{
    for (const auto& Hint : Hints)
    {
        const FText Keys = GetHintKeys(Hint);
        if (Keys.IsEmpty()) continue;
        auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
        auto* KeyText = WidgetTree->ConstructWidget<UTextBlock>();
        KeyText->SetText(Keys);
        KeyText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 12));
        KeyText->SetColorAndOpacity(FLinearColor(.95f, .75f, .20f));
        KeyText->SetAutoWrapText(true);
        auto* Description = WidgetTree->ConstructWidget<UTextBlock>();
        Description->SetText(Hint.Description);
        Description->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12));
        Description->SetColorAndOpacity(FLinearColor(.85f, .95f, .96f));
        Description->SetAutoWrapText(true);
        auto* KeySlot = Row->AddChildToHorizontalBox(KeyText);
        KeySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        KeySlot->SetPadding(FMargin(0, 0, 12, 0));
        Row->AddChildToHorizontalBox(Description)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        ControlsRows->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 3));
    }
}

void UDAIControlsHelpWidget::RefreshControls()
{
    if (!ToggleLabel || !ContextLabel || !ControlsRows || !ExpandedContent) return;
    LastContext = GetControlContext(bLastFlying);
    const auto* Controller = GetOwningPlayer();
    LastPawn = Controller ? Controller->GetPawn().Get() : nullptr;
    ToggleLabel->SetText(FText::Format(
        bExpanded ? NSLOCTEXT("DAIControls", "Collapse", "{0}  Hide controls") :
            NSLOCTEXT("DAIControls", "Expand", "{0}  Show controls"), ToggleKey.GetDisplayName()));
    ExpandedContent->SetVisibility(bExpanded ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (!bExpanded) return;
    const FString Label = bLastFlying ? FString::Printf(TEXT("Flying / %s"), *LastContext.ToString()) : LastContext.ToString();
    ContextLabel->SetText(FText::FromString(Label));
    ControlsRows->ClearChildren();
    if (LastContext == TEXT("Tank")) { AddHints(TankControls); return; }
    AddHints(bLastFlying ? FlightControls : CharacterControls);
    if (LastContext == TEXT("Bow")) AddHints(BowControls);
    else if (LastContext == TEXT("Gun")) AddHints(GunControls);
    else if (LastContext == TEXT("Melee")) AddHints(MeleeControls);
    else if (LastContext == TEXT("Magic")) AddHints(MagicControls);
    else AddHints(UnarmedControls);
    AddHints(CommonControls);
}
