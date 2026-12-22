#include "Damage/BVLocalizedDamageComponent.h"
#include "Core/BVLog.h"
#include "Damage/BVRegionProfile.h"

UBVLocalizedDamageComponent::UBVLocalizedDamageComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(false); // Single-player first; replication is a future expansion.
	EnsureDefaults();
}

void UBVLocalizedDamageComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ProcessedEventIds.Empty();
	Super::EndPlay(EndPlayReason);
}

void UBVLocalizedDamageComponent::EnsureDefaults()
{
	const EBVBodyRegion AllRegions[] = {
		EBVBodyRegion::Head, EBVBodyRegion::Neck, EBVBodyRegion::TorsoUpper, EBVBodyRegion::TorsoLower,
		EBVBodyRegion::Pelvis, EBVBodyRegion::ShoulderLeft, EBVBodyRegion::ShoulderRight,
		EBVBodyRegion::UpperArmLeft, EBVBodyRegion::UpperArmRight, EBVBodyRegion::ForearmLeft,
		EBVBodyRegion::ForearmRight, EBVBodyRegion::HandLeft, EBVBodyRegion::HandRight,
		EBVBodyRegion::ThighLeft, EBVBodyRegion::ThighRight, EBVBodyRegion::KneeLeft, EBVBodyRegion::KneeRight,
		EBVBodyRegion::LowerLegLeft, EBVBodyRegion::LowerLegRight, EBVBodyRegion::FootLeft,
		EBVBodyRegion::FootRight, EBVBodyRegion::Equipment, EBVBodyRegion::Unknown
	};
	for (const EBVBodyRegion Region : AllRegions)
	{
		if (!RegionStates.Contains(Region))
		{
			RegionStates.Add(Region, EBVRegionState::Normal);
		}
	}
}

float UBVLocalizedDamageComponent::SeverityOf(EBVRegionState State) const
{
	switch (State)
	{
	case EBVRegionState::Normal: return 0.0f;
	case EBVRegionState::Affected: return 0.25f;
	case EBVRegionState::ReducedFunction: return 0.6f;
	case EBVRegionState::Incapacitated: return 1.0f;
	case EBVRegionState::Unavailable: return 1.0f;
	default: return 0.0f;
	}
}

float UBVLocalizedDamageComponent::GetRegionSensitivity(EBVBodyRegion Region) const
{
	switch (Region)
	{
	case EBVBodyRegion::Head: return 1.35f;
	case EBVBodyRegion::Neck: return 1.20f;
	case EBVBodyRegion::TorsoUpper: return 1.15f;
	case EBVBodyRegion::TorsoLower: return 1.00f;
	case EBVBodyRegion::Pelvis: return 1.05f;
	case EBVBodyRegion::KneeLeft:
	case EBVBodyRegion::KneeRight: return 1.10f;
	case EBVBodyRegion::HandLeft:
	case EBVBodyRegion::HandRight: return 1.00f;
	case EBVBodyRegion::Equipment: return 0.35f;
	case EBVBodyRegion::Unknown: return 0.50f;
	default: return 0.90f;
	}
}

float UBVLocalizedDamageComponent::GetProfileFactor() const
{
	switch (RealismProfile)
	{
	case EBVRealismProfile::Cinematic: return 0.75f;
	case EBVRealismProfile::Tactical: return 1.0f;
	case EBVRealismProfile::Realistic: return 1.30f;
	case EBVRealismProfile::Custom: return FMath::Clamp(CustomIntensityMultiplier, 0.1f, 3.0f);
	default: return 1.0f;
	}
}

EBVBodyRegion UBVLocalizedDamageComponent::ResolveHitRegion(const FBVHitInfo& HitInfo) const
{
	if (HitInfo.Region != EBVBodyRegion::Unknown && HitInfo.BoneName.IsNone())
	{
		return HitInfo.Region;
	}
	if (RegionProfile)
	{
		return RegionProfile->ResolveRegion(HitInfo.BoneName);
	}
	// No profile assigned (lab capsule proxy): trust an explicitly set region,
	// otherwise fall back to equipment so nothing crashes and nothing is invented.
	return (HitInfo.Region != EBVBodyRegion::Unknown) ? HitInfo.Region : EBVBodyRegion::Equipment;
}

EBVRegionState UBVLocalizedDamageComponent::ApplyHit(const FBVHitInfo& HitInfo)
{
	FBVHitInfo MutableInfo = HitInfo;
	MutableInfo.Region = ResolveHitRegion(HitInfo);
	return ApplyHitInternal(MutableInfo);
}

EBVRegionState UBVLocalizedDamageComponent::ApplyHitToRegion(EBVBodyRegion Region, float Intensity, int32 EventId)
{
	FBVHitInfo Info;
	Info.Region = Region;
	Info.Intensity = Intensity;
	Info.EventId = EventId;
	Info.ReactionProfile = RealismProfile;
	return ApplyHitInternal(Info);
}

EBVRegionState UBVLocalizedDamageComponent::ApplyHitInternal(const FBVHitInfo& HitInfo)
{
	const EBVBodyRegion Region = HitInfo.Region;
	const float Intensity = HitInfo.Intensity;
	const int32 EventId = HitInfo.EventId;

	EnsureDefaults();

	if (EventId != 0)
	{
		if (ProcessedEventIds.Contains(EventId))
		{
			return GetRegionState(Region); // Duplicate event: deterministic no-op.
		}
		ProcessedEventIds.Add(EventId);
		if (ProcessedEventIds.Num() > 10000)
		{
			ProcessedEventIds.Empty();
		}
	}

	if (bDead)
	{
		return GetRegionState(Region);
	}

	const EBVRegionState OldState = GetRegionState(Region);
	const float Base = FMath::Clamp(Intensity, 0.0f, 1.0f) * GetRegionSensitivity(Region) * GetProfileFactor();
	// Repeated hits on an already affected region accumulate, but with diminishing weight.
	const float Effective = Base + SeverityOf(OldState) * 0.35f;

	EBVRegionState Desired = OldState;
	if (Effective >= 0.75f)
	{
		Desired = EBVRegionState::Incapacitated;
	}
	else if (Effective >= 0.38f)
	{
		Desired = EBVRegionState::ReducedFunction;
	}
	else if (Effective >= 0.12f)
	{
		Desired = EBVRegionState::Affected;
	}

	// Protective equipment absorbs: never worse than Affected from a single logical hit.
	if (Region == EBVBodyRegion::Equipment && Desired > EBVRegionState::Affected)
	{
		Desired = EBVRegionState::Affected;
	}

	// States only worsen through hits. Recovery is an explicit designer/system action.
	if (Desired > OldState)
	{
		RegionStates.Add(Region, Desired);
		OnRegionStateChanged.Broadcast(Region, OldState, Desired);
	}

	RecomputeDerivedState(Region);

	// Broadcast the FULL hit info (source actor, direction, bone...) so AI and
	// other listeners keep the complete stimulus, not a bare region echo.
	OnHitProcessed.Broadcast(HitInfo, GetRegionState(Region));

	UE_LOG(LogBVDamage, Verbose, TEXT("BV hit region=%d intensity=%.2f effective=%.2f state %d->%d global=%d mobility=%.2f"),
		(int32)Region, Intensity, Effective, (int32)OldState, (int32)GetRegionState(Region), (int32)GlobalState, MobilityFactor);

	return GetRegionState(Region);
}

void UBVLocalizedDamageComponent::SetRegionState(EBVBodyRegion Region, EBVRegionState NewState)
{
	EnsureDefaults();
	const EBVRegionState OldState = GetRegionState(Region);
	if (OldState == NewState)
	{
		return;
	}
	RegionStates.Add(Region, NewState);
	if (NewState == EBVRegionState::Normal && Region == EBVBodyRegion::Head)
	{
		bDead = false;
	}
	OnRegionStateChanged.Broadcast(Region, OldState, NewState);
	RecomputeDerivedState(Region);
}

void UBVLocalizedDamageComponent::ResetAllRegions()
{
	EnsureDefaults();
	for (TPair<EBVBodyRegion, EBVRegionState>& Pair : RegionStates)
	{
		Pair.Value = EBVRegionState::Normal;
	}
	bDead = false;
	bSurrendered = false;
	ProcessedEventIds.Empty();
	RecomputeDerivedState(EBVBodyRegion::Unknown);
	UE_LOG(LogBVDamage, Log, TEXT("BV body state reset on %s"), GetOwner() ? *GetOwner()->GetName() : TEXT("no-owner (test)"));
}

EBVRegionState UBVLocalizedDamageComponent::GetRegionState(EBVBodyRegion Region) const
{
	const EBVRegionState* Found = RegionStates.Find(Region);
	return Found ? *Found : EBVRegionState::Normal;
}

float UBVLocalizedDamageComponent::LegPenalty(bool bLeftLeg) const
{
	const float Thigh = SeverityOf(GetRegionState(bLeftLeg ? EBVBodyRegion::ThighLeft : EBVBodyRegion::ThighRight));
	const float Knee = SeverityOf(GetRegionState(bLeftLeg ? EBVBodyRegion::KneeLeft : EBVBodyRegion::KneeRight));
	const float Lower = SeverityOf(GetRegionState(bLeftLeg ? EBVBodyRegion::LowerLegLeft : EBVBodyRegion::LowerLegRight));
	const float Foot = SeverityOf(GetRegionState(bLeftLeg ? EBVBodyRegion::FootLeft : EBVBodyRegion::FootRight));
	return FMath::Max(FMath::Max(Thigh, Knee), FMath::Max(Lower, Foot));
}

bool UBVLocalizedDamageComponent::CanUseArm(bool bLeftArm) const
{
	const EBVBodyRegion Upper = bLeftArm ? EBVBodyRegion::UpperArmLeft : EBVBodyRegion::UpperArmRight;
	const EBVBodyRegion Fore = bLeftArm ? EBVBodyRegion::ForearmLeft : EBVBodyRegion::ForearmRight;
	const EBVBodyRegion Hand = bLeftArm ? EBVBodyRegion::HandLeft : EBVBodyRegion::HandRight;
	return GetRegionState(Upper) != EBVRegionState::Incapacitated
		&& GetRegionState(Fore) != EBVRegionState::Incapacitated
		&& GetRegionState(Hand) != EBVRegionState::Incapacitated
		&& GetRegionState(Upper) != EBVRegionState::Unavailable
		&& GetRegionState(Fore) != EBVRegionState::Unavailable
		&& GetRegionState(Hand) != EBVRegionState::Unavailable;
}

bool UBVLocalizedDamageComponent::HasReliableGrip(bool bLeftArm) const
{
	if (!CanUseArm(bLeftArm))
	{
		return false;
	}
	const EBVBodyRegion Fore = bLeftArm ? EBVBodyRegion::ForearmLeft : EBVBodyRegion::ForearmRight;
	const EBVBodyRegion Hand = bLeftArm ? EBVBodyRegion::HandLeft : EBVBodyRegion::HandRight;
	return GetRegionState(Fore) != EBVRegionState::ReducedFunction
		&& GetRegionState(Hand) != EBVRegionState::ReducedFunction;
}

bool UBVLocalizedDamageComponent::IsGroundedByInjury() const
{
	const bool bLeftDown = GetRegionState(EBVBodyRegion::ThighLeft) == EBVRegionState::Incapacitated
		|| GetRegionState(EBVBodyRegion::KneeLeft) == EBVRegionState::Incapacitated
		|| GetRegionState(EBVBodyRegion::LowerLegLeft) == EBVRegionState::Incapacitated;
	const bool bRightDown = GetRegionState(EBVBodyRegion::ThighRight) == EBVRegionState::Incapacitated
		|| GetRegionState(EBVBodyRegion::KneeRight) == EBVRegionState::Incapacitated
		|| GetRegionState(EBVBodyRegion::LowerLegRight) == EBVRegionState::Incapacitated;
	return bLeftDown && bRightDown;
}

void UBVLocalizedDamageComponent::SetSurrendered(bool bNewSurrendered)
{
	if (bSurrendered == bNewSurrendered)
	{
		return;
	}
	bSurrendered = bNewSurrendered;
	RecomputeDerivedState(EBVBodyRegion::Unknown);
}

void UBVLocalizedDamageComponent::RecomputeDerivedState(EBVBodyRegion CausingRegion)
{
	const float LeftPenalty = LegPenalty(true);
	const float RightPenalty = LegPenalty(false);
	const float PelvisSeverity = SeverityOf(GetRegionState(EBVBodyRegion::Pelvis));
	const float TorsoUpperSeverity = SeverityOf(GetRegionState(EBVBodyRegion::TorsoUpper));

	float NewMobility = 1.0f - 0.45f * LeftPenalty - 0.45f * RightPenalty
		- 0.40f * PelvisSeverity - 0.25f * TorsoUpperSeverity;
	NewMobility = FMath::Clamp(NewMobility, 0.0f, 1.0f);
	if (IsGroundedByInjury())
	{
		NewMobility = FMath::Min(NewMobility, 0.10f);
	}

	const bool bHeadDown = GetRegionState(EBVBodyRegion::Head) == EBVRegionState::Incapacitated;
	const bool bNeckDown = GetRegionState(EBVBodyRegion::Neck) == EBVRegionState::Incapacitated;
	const bool bTorsoDown = GetRegionState(EBVBodyRegion::TorsoUpper) == EBVRegionState::Incapacitated;
	const bool bPelvisDown = GetRegionState(EBVBodyRegion::Pelvis) == EBVRegionState::Incapacitated;

	// Death requires the explicit Realistic threshold (head AND upper torso down).
	// In every other profile the outcome is Unconscious/Incapacitated, never auto-death.
	const bool bNewDead = (RealismProfile == EBVRealismProfile::Realistic) && bHeadDown && bTorsoDown;
	if (bNewDead && !bDead)
	{
		bDead = true;
	}

	const bool bWasIncapacitated = bIncapacitated;
	bIncapacitated = bDead || bHeadDown || bNeckDown || bTorsoDown || bPelvisDown;

	EBVBodyGlobalState NewGlobal = EBVBodyGlobalState::Normal;
	if (bSurrendered)
	{
		NewGlobal = EBVBodyGlobalState::Surrendered;
	}
	else if (bDead)
	{
		NewGlobal = EBVBodyGlobalState::Dead;
	}
	else if (bHeadDown || bNeckDown)
	{
		NewGlobal = EBVBodyGlobalState::Unconscious;
	}
	else if (bTorsoDown || bPelvisDown)
	{
		NewGlobal = EBVBodyGlobalState::Incapacitated;
	}
	else if (IsGroundedByInjury())
	{
		NewGlobal = EBVBodyGlobalState::OnGround;
	}
	else if (NewMobility < 0.55f)
	{
		NewGlobal = EBVBodyGlobalState::ReducedMobility;
	}
	else
	{
		for (const TPair<EBVBodyRegion, EBVRegionState>& Pair : RegionStates)
		{
			if (Pair.Value == EBVRegionState::ReducedFunction || Pair.Value == EBVRegionState::Incapacitated)
			{
				NewGlobal = EBVBodyGlobalState::Injured;
				break;
			}
			if (Pair.Value == EBVRegionState::Affected && NewGlobal == EBVBodyGlobalState::Normal)
			{
				NewGlobal = EBVBodyGlobalState::Injured;
			}
		}
	}

	const EBVBodyGlobalState OldGlobal = GlobalState;
	GlobalState = NewGlobal;

	if (!FMath::IsNearlyEqual(NewMobility, MobilityFactor, 0.001f))
	{
		MobilityFactor = NewMobility;
		OnMobilityChanged.Broadcast(MobilityFactor);
	}
	else
	{
		MobilityFactor = NewMobility;
	}

	const bool bNewLeft = CanUseArm(true);
	const bool bNewRight = CanUseArm(false);
	if (bNewLeft != bCanUseLeftArmCached)
	{
		bCanUseLeftArmCached = bNewLeft;
		OnArmFunctionChanged.Broadcast(true, bNewLeft);
	}
	if (bNewRight != bCanUseRightArmCached)
	{
		bCanUseRightArmCached = bNewRight;
		OnArmFunctionChanged.Broadcast(false, bNewRight);
	}

	if (OldGlobal != NewGlobal)
	{
		OnBodyStateChanged.Broadcast(OldGlobal, NewGlobal);
	}

	if (!bWasIncapacitated && bIncapacitated)
	{
		OnIncapacitated.Broadcast(CausingRegion);
	}
}

TMap<EBVBodyRegion, EBVRegionState> UBVLocalizedDamageComponent::ExportRegionStates() const
{
	return RegionStates;
}

void UBVLocalizedDamageComponent::ImportRegionStates(const TMap<EBVBodyRegion, EBVRegionState>& States)
{
	EnsureDefaults();
	for (const TPair<EBVBodyRegion, EBVRegionState>& Pair : States)
	{
		RegionStates.Add(Pair.Key, Pair.Value);
	}
	RecomputeDerivedState(EBVBodyRegion::Unknown);
}
