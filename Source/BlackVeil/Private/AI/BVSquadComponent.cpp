#include "AI/BVSquadComponent.h"
#include "Characters/BVCharacterBase.h"
#include "Core/BVLog.h"

UBVSquadComponent::UBVSquadComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UBVSquadComponent::PruneInvalidMembers()
{
	Members.RemoveAll([](const TWeakObjectPtr<ABVCharacterBase>& Member) { return !Member.IsValid(); });
}

bool UBVSquadComponent::RegisterMember(ABVCharacterBase* Member)
{
	if (!Member)
	{
		return false;
	}
	for (const TWeakObjectPtr<ABVCharacterBase>& Existing : Members)
	{
		if (Existing.Get() == Member)
		{
			return false;
		}
	}
	Members.Add(Member);
	UE_LOG(LogBVAI, Log, TEXT("BV squad member registered: %s (persistent %s)."),
		*Member->GetName(), *Member->PersistentId.ToString());
	return true;
}

void UBVSquadComponent::UnregisterMember(ABVCharacterBase* Member)
{
	Members.RemoveAll([Member](const TWeakObjectPtr<ABVCharacterBase>& Entry) { return Entry.Get() == Member; });
}

TArray<ABVCharacterBase*> UBVSquadComponent::GetActiveMembers()
{
	PruneInvalidMembers();
	TArray<ABVCharacterBase*> Result;
	for (const TWeakObjectPtr<ABVCharacterBase>& Member : Members)
	{
		if (ABVCharacterBase* Valid = Member.Get())
		{
			Result.Add(Valid);
		}
	}
	return Result;
}

void UBVSquadComponent::SetTeamOrder(EBVSquadOrder NewOrder, AActor* FocusActor)
{
	CurrentOrder = NewOrder;
	OnSquadOrderChanged.Broadcast(NewOrder, FocusActor);
	UE_LOG(LogBVAI, Log, TEXT("BV squad order -> %d"), (int32)NewOrder);
}

EBVSquadOrder UBVSquadComponent::CycleOrder()
{
	// Prototype radial-menu substitute (full radial UI arrives in the squad phase):
	// Follow -> Hold -> Regroup -> Follow.
	switch (CurrentOrder)
	{
	case EBVSquadOrder::FollowPlayer: SetTeamOrder(EBVSquadOrder::HoldPosition, GetOwner()); break;
	case EBVSquadOrder::HoldPosition: SetTeamOrder(EBVSquadOrder::Regroup, GetOwner()); break;
	default: SetTeamOrder(EBVSquadOrder::FollowPlayer, GetOwner()); break;
	}
	return CurrentOrder;
}
