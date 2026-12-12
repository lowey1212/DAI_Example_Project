#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerState.h"
#include "DAIExamplePlayerIdentity.generated.h"

class UTextBlock;

/** Session identity shared by the server and every client, independent of local controller indices. */
UCLASS()
class DAI_EXAMPLE_API ADAIExamplePlayerState : public APlayerState
{
    GENERATED_BODY()
public:
    int32 GetPlayerNumber() const { return PlayerNumber; }
    void AssignPlayerNumber(int32 Number);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void CopyProperties(APlayerState* PlayerState) override;

    FSimpleMulticastDelegate OnPlayerNumberChanged;

private:
    UPROPERTY(ReplicatedUsing = OnRep_PlayerNumber)
    int32 PlayerNumber = 0;

    UFUNCTION()
    void OnRep_PlayerNumber();
};

/** Base for BP_DAIExamples: reserve number 1 for the listen host and number clients from 2. */
UCLASS()
class DAI_EXAMPLE_API ADAIExampleGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ADAIExampleGameMode();
    virtual void PostLogin(APlayerController* NewPlayer) override;
    virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
    void InitializePlayerIdentity(APlayerController* Player);

private:
    int32 NextPlayerNumber = 2;
};

/** Native base for the existing overhead UI; its Blueprint retains the bars and level styling. */
UCLASS()
class DAI_EXAMPLE_API UDAIExamplePlayerNameplate : public UUserWidget
{
    GENERATED_BODY()
public:
    virtual bool Initialize() override;
    UFUNCTION(BlueprintCallable, Category = "DAI|Player Identity")
    void BindPlayerPawn(APawn* Pawn);

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

private:
    void TryBindPlayerState();
    void RefreshPlayerName();
    void UnbindPlayerState();

    TWeakObjectPtr<APawn> PlayerPawn;
    TWeakObjectPtr<ADAIExamplePlayerState> BoundPlayerState;
    FDelegateHandle NumberChangedHandle;
    FTimerHandle PendingPlayerStateTimer;
    FText AuthoredNameplateText;
};
