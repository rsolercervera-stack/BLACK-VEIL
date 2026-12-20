#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Core/BVTypes.h"
#include "BVSquadComponent.generated.h"

class ABVCharacterBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBVSquadOrderChanged, EBVSquadOrder, Order, AActor*, FocusActor);

/**
 * Squad registry owned by the player character (SPECTER team).
 * Allies register themselves and listen to team orders. This component holds
 * no movement logic; each ally AIController executes its own order, which
 * keeps navigation conflicts local to each pawn.
 */
UCLASS(ClassGroup = (BLACK VEIL), BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class BLACKVEIL_API UBVSquadComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBVSquadComponent();

	UFUNCTION(BlueprintCallable, Category = "BV|Squad")
	bool RegisterMember(ABVCharacterBase* Member);

	UFUNCTION(BlueprintCallable, Category = "BV|Squad")
	void UnregisterMember(ABVCharacterBase* Member);

	UFUNCTION(BlueprintCallable, Category = "BV|Squad")
	TArray<ABVCharacterBase*> GetActiveMembers();

	UFUNCTION(BlueprintCallable, Category = "BV|Squad")
	void SetTeamOrder(EBVSquadOrder NewOrder, AActor* FocusActor);

	UFUNCTION(BlueprintCallable, Category = "BV|Squad")
	EBVSquadOrder GetCurrentOrder() const { return CurrentOrder; }

	UFUNCTION(BlueprintCallable, Category = "BV|Squad")
	EBVSquadOrder CycleOrder();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Squad")
	EBVSquadOrder CurrentOrder = EBVSquadOrder::FollowPlayer;

	UPROPERTY(BlueprintAssignable, Category = "BV|Squad|Events")
	FOnBVSquadOrderChanged OnSquadOrderChanged;

private:
	UPROPERTY()
	TArray<TWeakObjectPtr<ABVCharacterBase>> Members;

	void PruneInvalidMembers();
};
