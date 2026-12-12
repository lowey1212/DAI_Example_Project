#include "DAIExamplePlayerIdentity.h"

#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

void ADAIExamplePlayerState::AssignPlayerNumber(int32 Number)
{
    if (!HasAuthority() || Number < 1 || PlayerNumber == Number) return;
    PlayerNumber = Number;
    SetPlayerName(FString::Printf(TEXT("Player %d"), PlayerNumber));
    OnRep_PlayerNumber(); // RepNotify is not automatically invoked by native server assignments.
    ForceNetUpdate();
}

void ADAIExamplePlayerState::OnRep_PlayerNumber()
{
    OnPlayerNumberChanged.Broadcast();
}

void ADAIExamplePlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ADAIExamplePlayerState, PlayerNumber);
}

void ADAIExamplePlayerState::CopyProperties(APlayerState* PlayerState)
{
    Super::CopyProperties(PlayerState);
    if (auto* Destination = Cast<ADAIExamplePlayerState>(PlayerState))
        Destination->AssignPlayerNumber(PlayerNumber);
}

ADAIExampleGameMode::ADAIExampleGameMode()
{
    PlayerStateClass = ADAIExamplePlayerState::StaticClass();
}

void ADAIExampleGameMode::InitializePlayerIdentity(APlayerController* Player)
{
    if (!HasAuthority() || !Player) return;
    auto* State = Player->GetPlayerState<ADAIExamplePlayerState>();
    if (!State) return;

    // Scan existing states as well as the counter so seamless travel cannot reuse a carried number.
    bool bHostNumberInUse = false;
    for (TActorIterator<ADAIExamplePlayerState> It(GetWorld()); It; ++It)
    {
        NextPlayerNumber = FMath::Max(NextPlayerNumber, It->GetPlayerNumber() + 1);
        bHostNumberInUse |= It->GetPlayerNumber() == 1;
    }

    if (State->GetPlayerNumber() == 0)
        State->AssignPlayerNumber(Player->IsLocalController() && !bHostNumberInUse ? 1 : NextPlayerNumber++);
}

void ADAIExampleGameMode::PostLogin(APlayerController* NewPlayer)
{
    InitializePlayerIdentity(NewPlayer);
    Super::PostLogin(NewPlayer);
}

void ADAIExampleGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
    // Seamless travel can start a carried player without another PostLogin.
    InitializePlayerIdentity(NewPlayer);
    Super::HandleStartingNewPlayer_Implementation(NewPlayer);
}

bool UDAIExamplePlayerNameplate::Initialize()
{
    const bool bDidInitialize = Super::Initialize();
    if (auto* Label = Cast<UTextBlock>(GetWidgetFromName(TEXT("PlayerNameplate"))); bDidInitialize && !IsDesignTime() && Label)
    {
        AuthoredNameplateText = Label->GetText();
        // Do not show the authored Player 1 placeholder while waiting for replicated identity.
        Label->SetText(FText::GetEmpty());
    }
    return bDidInitialize;
}

void UDAIExamplePlayerNameplate::NativeConstruct()
{
    Super::NativeConstruct();
    if (PlayerPawn.IsValid()) BindPlayerPawn(PlayerPawn.Get());
}

void UDAIExamplePlayerNameplate::BindPlayerPawn(APawn* Pawn)
{
    UnbindPlayerState();
    PlayerPawn = Pawn;
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(PendingPlayerStateTimer);
    TryBindPlayerState();
    if (PlayerPawn.IsValid() && !BoundPlayerState.IsValid() && GetWorld())
    {
        // The pawn's PlayerState may replicate after its widget is constructed. Stop polling as soon
        // as it arrives; subsequent name changes use the state delegate, with no permanent UI tick.
        GetWorld()->GetTimerManager().SetTimer(PendingPlayerStateTimer, this,
            &ThisClass::TryBindPlayerState, 0.1f, true);
    }
}

void UDAIExamplePlayerNameplate::TryBindPlayerState()
{
    if (!PlayerPawn.IsValid())
    {
        if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(PendingPlayerStateTimer);
        return;
    }
    auto* State = PlayerPawn->GetPlayerState<ADAIExamplePlayerState>();
    if (!State) return;
    BoundPlayerState = State;
    NumberChangedHandle = State->OnPlayerNumberChanged.AddUObject(this, &ThisClass::RefreshPlayerName);
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(PendingPlayerStateTimer);
    RefreshPlayerName();
}

void UDAIExamplePlayerNameplate::RefreshPlayerName()
{
    const auto* State = BoundPlayerState.Get();
    auto* Label = Cast<UTextBlock>(GetWidgetFromName(TEXT("PlayerNameplate")));
    if (!Label || !State || State->GetPlayerNumber() < 1) return;

    // Retain the existing "Lvl 100 " presentation instead of replacing the whole label.
    const FString Original = AuthoredNameplateText.ToString();
    const int32 PlayerStart = Original.Find(TEXT("Player 1"), ESearchCase::CaseSensitive);
    const FString Name = FString::Printf(TEXT("Player %d"), State->GetPlayerNumber());
    Label->SetText(FText::FromString(PlayerStart == INDEX_NONE ? Name :
        Original.Left(PlayerStart) + Name + Original.Mid(PlayerStart + 8)));
}

void UDAIExamplePlayerNameplate::UnbindPlayerState()
{
    if (BoundPlayerState.IsValid()) BoundPlayerState->OnPlayerNumberChanged.Remove(NumberChangedHandle);
    BoundPlayerState.Reset();
    NumberChangedHandle.Reset();
}

void UDAIExamplePlayerNameplate::NativeDestruct()
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(PendingPlayerStateTimer);
    UnbindPlayerState();
    Super::NativeDestruct();
}
