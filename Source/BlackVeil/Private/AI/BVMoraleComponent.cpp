#include "AI/BVMoraleComponent.h"
#include "Core/BVLog.h"
#include "GameFramework/Actor.h"

UBVMoraleComponent::UBVMoraleComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

float UBVMoraleComponent::GetPersonalitySensitivity() const
{
	switch (Personality)
	{
	case EBVPersonality::Cautious: return 1.1f;
	case EBVPersonality::Nervous: return 1.6f;
	case EBVPersonality::Disciplined: return 0.6f;
	case EBVPersonality::Impulsive: return 0.9f;
	case EBVPersonality::Insecure: return 1.4f;
	case EBVPersonality::Cooperative: return 0.8f;
	default: return 1.0f;
	}
}

void UBVMoraleComponent::SetMorale01(float NewValue, FName ReasonId)
{
	const float Clamped = FMath::Clamp(NewValue, 0.0f, 1.0f);
	if (FMath::IsNearlyEqual(Clamped, Morale01, 0.001f))
	{
		return;
	}
	Morale01 = Clamped;
	OnMoraleChanged.Broadcast(Morale01);

	if (ShouldSurrender() && !bSurrenderAnnounced)
	{
		bSurrenderAnnounced = true;
		UE_LOG(LogBVAI, Log, TEXT("BV morale surrender threshold crossed on %s (%s)."), *GetNameSafe(GetOwner()), *ReasonId.ToString());
		OnSurrenderRequested.Broadcast();
	}
	else if (ShouldFlee() && !bFleeAnnounced)
	{
		bFleeAnnounced = true;
		UE_LOG(LogBVAI, Log, TEXT("BV morale flee threshold crossed on %s (%s)."), *GetNameSafe(GetOwner()), *ReasonId.ToString());
		OnFleeRequested.Broadcast();
	}
}

void UBVMoraleComponent::ApplyMoraleDelta(float Delta, FName ReasonId)
{
	SetMorale01(Morale01 + Delta * GetPersonalitySensitivity(), ReasonId);
}

void UBVMoraleComponent::NotifyDamaged(float Severity01)
{
	ApplyMoraleDelta(-0.22f * FMath::Clamp(Severity01, 0.0f, 1.0f), TEXT("Damaged"));
}

void UBVMoraleComponent::NotifyAllyIncapacitated()
{
	ApplyMoraleDelta(-0.18f, TEXT("AllyIncapacitated"));
}

void UBVMoraleComponent::NotifyLoudStimulus(float Strength01)
{
	ApplyMoraleDelta(-0.10f * FMath::Clamp(Strength01, 0.0f, 1.0f), TEXT("LoudStimulus"));
}

void UBVMoraleComponent::ResetMorale()
{
	bFleeAnnounced = false;
	bSurrenderAnnounced = false;
	SetMorale01(1.0f, TEXT("Reset"));
}
