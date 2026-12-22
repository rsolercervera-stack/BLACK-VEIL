#include "AI/BVAIController.h"
#include "Core/BVLog.h"
#include "AI/BVPerceptionComponent.h"
#include "AI/BVMoraleComponent.h"
#include "Characters/BVCharacterBase.h"
#include "Damage/BVLocalizedDamageComponent.h"
#include "Weapons/BVWeaponComponent.h"
#include "Perception/AISense.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "NavigationSystem.h"
#include "Engine/World.h"

ABVAIController::ABVAIController()
{
	PrimaryActorTick.bCanEverTick = true;

	BVPerceptionComponent = CreateDefaultSubobject<UBVPerceptionComponent>(TEXT("BVPerception"));

	UAISenseConfig_Sight* SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	SightConfig->SightRadius = SightRadius;
	SightConfig->LoseSightRadius = LoseSightRadius;
	SightConfig->PeripheralVisionAngleDegrees = 75.0f;
	SightConfig->AutoSuccessRangeFromLastSeenLocation = 80.0f;
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	BVPerceptionComponent->ConfigureSense(*SightConfig);

	UAISenseConfig_Hearing* HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("HearingConfig"));
	HearingConfig->HearingRange = HearingRadius;
	HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
	HearingConfig->DetectionByAffiliation.bDetectFriendlies = true;
	HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;
	BVPerceptionComponent->ConfigureSense(*HearingConfig);

	BVPerceptionComponent->OnTargetPerceptionUpdated.AddDynamic(this, &ABVAIController::HandleTargetPerceptionUpdated);
}

void ABVAIController::BeginPlay()
{
	Super::BeginPlay();
	SetPerceptionComponent(*BVPerceptionComponent);
}

void ABVAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	SetPerceptionComponent(*BVPerceptionComponent);

	if (ABVCharacterBase* BvPawn = Cast<ABVCharacterBase>(InPawn))
	{
		// Map the gameplay team onto the generic team id used by perception.
		switch (BvPawn->TeamId)
		{
		case EBVTeam::PlayerTeam: TeamId = FGenericTeamId(1); break;
		case EBVTeam::Enemy: TeamId = FGenericTeamId(2); break;
		case EBVTeam::Civilian: TeamId = FGenericTeamId(3); break;
		default: TeamId = FGenericTeamId(0); break;
		}

		if (UBVLocalizedDamageComponent* Damage = BvPawn->GetDamageComponent())
		{
			Damage->OnHitProcessed.AddDynamic(this, &ABVAIController::HandlePawnDamaged);
			Damage->OnIncapacitated.AddDynamic(this, &ABVAIController::HandlePawnIncapacitated);
		}
		if (UBVMoraleComponent* Morale = BvPawn->FindComponentByClass<UBVMoraleComponent>())
		{
			Morale->OnFleeRequested.AddDynamic(this, &ABVAIController::HandleMoraleFleeRequested);
			Morale->OnSurrenderRequested.AddDynamic(this, &ABVAIController::HandleMoraleSurrenderRequested);
		}
	}

	UE_LOG(LogBVAI, Log, TEXT("BV AI possessed %s team=%d"), InPawn ? *InPawn->GetName() : TEXT("null"), (int32)TeamId.GetId());
}

ABVCharacterBase* ABVAIController::GetBVPawn() const
{
	return Cast<ABVCharacterBase>(GetPawn());
}

UBVMoraleComponent* ABVAIController::GetMoraleComponent() const
{
	APawn* BVControlledPawn = GetPawn();
	return BVControlledPawn ? BVControlledPawn->FindComponentByClass<UBVMoraleComponent>() : nullptr;
}

bool ABVAIController::IsCivilianPawn() const
{
	const ABVCharacterBase* BVControlledPawn = GetBVPawn();
	return BVControlledPawn && BVControlledPawn->TeamId == EBVTeam::Civilian;
}

FGenericTeamId ABVAIController::GetGenericTeamId() const
{
	return TeamId;
}

void ABVAIController::SetGenericTeamId(const FGenericTeamId& NewTeamID)
{
	TeamId = NewTeamID;
}

bool ABVAIController::IsHostileTowards(const AActor* Other) const
{
	if (!Other || Other == GetPawn())
	{
		return false;
	}
	const IGenericTeamAgentInterface* OtherAgent = Cast<IGenericTeamAgentInterface>(Other);
	if (!OtherAgent)
	{
		return false;
	}
	const uint8 OtherTeam = OtherAgent->GetGenericTeamId().GetId();
	const uint8 MyTeam = TeamId.GetId();
	if (MyTeam == 2 && OtherTeam == 1)
	{
		return true; // Enemy sees the SPECTER team as hostile.
	}
	if (MyTeam == 1 && OtherTeam == 2)
	{
		return true; // SPECTER allies see enemies as hostile.
	}
	return false;
}

ETeamAttitude::Type ABVAIController::GetTeamAttitudeTowards(const AActor& Other) const
{
	if (IsHostileTowards(&Other))
	{
		return ETeamAttitude::Hostile;
	}
	const IGenericTeamAgentInterface* OtherAgent = Cast<IGenericTeamAgentInterface>(&Other);
	if (OtherAgent && OtherAgent->GetGenericTeamId() == TeamId)
	{
		return ETeamAttitude::Friendly;
	}
	return ETeamAttitude::Neutral;
}

void ABVAIController::SetAIState(EBVAIState NewState)
{
	if (CurrentState == NewState)
	{
		return;
	}
	CurrentState = NewState;
	OnAIStateChanged.Broadcast(NewState);
	UE_LOG(LogBVAI, Verbose, TEXT("BV AI %s -> %d"), *GetName(), (int32)NewState);
}

void ABVAIController::SetFollowTarget(AActor* NewTarget, const FVector& WorldOffset)
{
	FollowTargetActor = NewTarget;
	FollowWorldOffset = WorldOffset;
	if (NewTarget && CurrentState != EBVAIState::Incapacitated && CurrentState != EBVAIState::Unconscious)
	{
		SetAIState(EBVAIState::Following);
	}
}

void ABVAIController::SetSquadOrder(EBVSquadOrder Order, AActor* FocusActor)
{
	if (ABVCharacterBase* BVControlledPawn = GetBVPawn())
	{
		if (BVControlledPawn->IsIncapacitated())
		{
			return;
		}
	}

	switch (Order)
	{
	case EBVSquadOrder::FollowPlayer:
		SetFollowTarget(FocusActor, FVector::ZeroVector);
		break;
	case EBVSquadOrder::HoldPosition:
		StopMovement();
		SetAIState(EBVAIState::Holding);
		break;
	case EBVSquadOrder::Regroup:
		SetFollowTarget(FocusActor, FVector::ZeroVector);
		break;
	case EBVSquadOrder::Cancel:
		StopMovement();
		SetAIState(EBVAIState::Idle);
		break;
	default:
		break;
	}
}

void ABVAIController::HandleSquadOrderChanged(EBVSquadOrder Order, AActor* FocusActor)
{
	SetSquadOrder(Order, FocusActor);
}

void ABVAIController::CommandInvestigatePoint(const FVector& Point)
{
	if (CurrentState == EBVAIState::Incapacitated || CurrentState == EBVAIState::Unconscious)
	{
		return;
	}
	LastKnownStimulusLocation = Point;
	TimeSinceLastStimulus = 0.0f;
	SetAIState(EBVAIState::Investigating);
	MoveToLocation(Point, 60.0f);
}

void ABVAIController::StartFleeMovement(const FVector& ThreatLocation)
{
	UWorld* World = GetWorld();
	APawn* BVControlledPawn = GetPawn();
	if (!World || !BVControlledPawn)
	{
		return;
	}
	FVector RandomPoint;
	if (UNavigationSystemV1::K2_GetRandomReachablePointInRadius(World, BVControlledPawn->GetActorLocation(), RandomPoint, 900.0f))
	{
		// Prefer a destination away from the threat.
		const FVector Away = (RandomPoint - ThreatLocation);
		if (Away.Size() > (BVControlledPawn->GetActorLocation() - ThreatLocation).Size())
		{
			MoveToLocation(RandomPoint, 80.0f);
			return;
		}
	}
	MoveToLocation(BVControlledPawn->GetActorLocation() + (BVControlledPawn->GetActorLocation() - ThreatLocation).GetSafeNormal() * 700.0f, 80.0f);
}

void ABVAIController::CommandFleeFrom(const FVector& ThreatLocation)
{
	if (CurrentState == EBVAIState::Incapacitated || CurrentState == EBVAIState::Unconscious || CurrentState == EBVAIState::Surrendered)
	{
		return;
	}
	SetAIState(IsCivilianPawn() ? EBVAIState::Frightened : EBVAIState::Retreating);
	StartFleeMovement(ThreatLocation);
}

void ABVAIController::CommandSurrender()
{
	if (CurrentState == EBVAIState::Incapacitated || CurrentState == EBVAIState::Unconscious)
	{
		return;
	}
	StopMovement();
	ClearFocus(EAIFocusPriority::Gameplay);
	SetAIState(EBVAIState::Surrendering);
	if (ABVCharacterBase* BVControlledPawn = GetBVPawn())
	{
		if (UBVWeaponComponent* Weapons = BVControlledPawn->FindComponentByClass<UBVWeaponComponent>())
		{
			Weapons->DropCurrentWeapon(true);
		}
		if (UBVLocalizedDamageComponent* Damage = BVControlledPawn->GetDamageComponent())
		{
			Damage->SetSurrendered(true);
		}
	}
	SetAIState(EBVAIState::Surrendered);
}

void ABVAIController::StopAllBehavior()
{
	StopMovement();
	ClearFocus(EAIFocusPriority::Gameplay);
	SetAIState(EBVAIState::Inactive);
}

void ABVAIController::HandleMoraleFleeRequested()
{
	CommandFleeFrom(LastKnownStimulusLocation);
}

void ABVAIController::HandleMoraleSurrenderRequested()
{
	// Civilians flee rather than surrender to the player; armed hostiles may give up.
	if (!IsCivilianPawn())
	{
		CommandSurrender();
	}
	else
	{
		CommandFleeFrom(LastKnownStimulusLocation);
	}
}

void ABVAIController::HandlePawnDamaged(FBVHitInfo HitInfo, EBVRegionState ResultingState)
{
	if (UBVMoraleComponent* Morale = GetMoraleComponent())
	{
		Morale->NotifyDamaged(HitInfo.Intensity);
	}
	if (ResultingState == EBVRegionState::Incapacitated)
	{
		SetAIState(EBVAIState::Injured);
	}
	else if (CurrentState == EBVAIState::Idle || CurrentState == EBVAIState::Patrol)
	{
		SetAIState(EBVAIState::Alert);
	}
	if (HitInfo.SourceActor.IsValid())
	{
		LastKnownStimulusLocation = HitInfo.SourceActor->GetActorLocation();
		TimeSinceLastStimulus = 0.0f;
	}
}

void ABVAIController::HandlePawnIncapacitated(EBVBodyRegion CausingRegion)
{
	StopMovement();
	ClearFocus(EAIFocusPriority::Gameplay);
	SetAIState(EBVAIState::Incapacitated);
	UE_LOG(LogBVAI, Log, TEXT("BV AI %s incapacitated (region %d): behaviour stopped."), *GetName(), (int32)CausingRegion);
}

bool ABVAIController::HasLineOfSightTo(AActor* Target) const
{
	if (!Target)
	{
		return false;
	}
	const APawn* BVControlledPawn = GetPawn();
	UWorld* World = GetWorld();
	if (!BVControlledPawn || !World)
	{
		return false;
	}
	const FVector Eye = BVControlledPawn->GetActorLocation() + FVector(0.0, 0.0, 70.0);
	const FVector TargetPoint = Target->GetActorLocation() + FVector(0.0, 0.0, 70.0);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BVAISight), false);
	Params.AddIgnoredActor(BVControlledPawn);
	Params.AddIgnoredActor(Target);
	FHitResult Hit;
	return !World->LineTraceSingleByChannel(Hit, Eye, TargetPoint, ECC_Visibility, Params);
}

void ABVAIController::HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{

	if (CurrentState == EBVAIState::Incapacitated || CurrentState == EBVAIState::Unconscious || CurrentState == EBVAIState::Surrendered)
	{
		return;
	}
	if (!IsValid(Actor))
	{
		return;
	}
	if (ABVCharacterBase* BVControlledPawn = GetBVPawn())
	{
		if (BVControlledPawn->IsIncapacitated())
		{
			return;
		}
	}

	const bool bSuccessful = Stimulus.WasSuccessfullySensed();
	LastKnownStimulusLocation = Stimulus.StimulusLocation;
	if (bSuccessful)
	{
		TimeSinceLastStimulus = 0.0f;
		CurrentStimulusActor = Actor;
	}

	const bool bIsSight = Stimulus.Type == UAISense::GetSenseID<UAISense_Sight>();
	const bool bIsHearing = Stimulus.Type == UAISense::GetSenseID<UAISense_Hearing>();

	if (IsCivilianPawn())
	{
		if (bSuccessful && bIsHearing)
		{
			if (UBVMoraleComponent* Morale = GetMoraleComponent())
			{
				Morale->NotifyLoudStimulus(Stimulus.Strength);
			}
			CommandFleeFrom(Stimulus.StimulusLocation);
		}
		else if (bSuccessful && bIsSight && !IsHostileTowards(Actor))
		{
			SetAIState(EBVAIState::Alert);
		}
		return;
	}

	if (bSuccessful && bIsSight && IsHostileTowards(Actor))
	{
		SetFocus(Actor);
		SetAIState(EBVAIState::Engaged);
	}
	else if (bSuccessful && bIsHearing)
	{
		if (UBVMoraleComponent* Morale = GetMoraleComponent())
		{
			Morale->NotifyLoudStimulus(Stimulus.Strength);
		}
		SetAIState(EBVAIState::Investigating);
		MoveToLocation(Stimulus.StimulusLocation, 70.0f);
	}
	else if (!bSuccessful && CurrentState == EBVAIState::Engaged)
	{
		// Lost sight: keep the memory of the last stimulus and search it.
		SetAIState(EBVAIState::Searching);
		MoveToLocation(LastKnownStimulusLocation, 80.0f);
	}
}

void ABVAIController::TryAttackCurrentTarget(float DeltaSeconds)
{
	AttackTimerSeconds -= DeltaSeconds;
	if (AttackTimerSeconds > 0.0f)
	{
		return;
	}
	AActor* Target = CurrentStimulusActor.Get();
	APawn* BVControlledPawn = GetPawn();
	if (!Target || !BVControlledPawn)
	{
		return;
	}
	const float Distance = FVector::Distance(BVControlledPawn->GetActorLocation(), Target->GetActorLocation());
	if (Distance > EngageRangeCentimeters || !HasLineOfSightTo(Target))
	{
		return;
	}
	UBVWeaponComponent* Weapons = BVControlledPawn->FindComponentByClass<UBVWeaponComponent>();
	if (!Weapons)
	{
		return;
	}
	const FVector AimPoint = Target->GetActorLocation() + FVector(0.0, 0.0, 70.0);
	if (Weapons->FireAtPoint(AimPoint))
	{
		AttackTimerSeconds = AttackIntervalSeconds;
	}
	else
	{
		// No ammo / blocked: retry soon instead of spinning every frame.
		AttackTimerSeconds = 0.4f;
	}
}

void ABVAIController::ProcessSensorTick(float DeltaSeconds)
{
	TimeSinceLastStimulus += DeltaSeconds;

	if (CurrentState == EBVAIState::Engaged)
	{
		TryAttackCurrentTarget(DeltaSeconds);
		if (TimeSinceLastStimulus > MemoryDurationSeconds)
		{
			SetAIState(EBVAIState::Searching);
			MoveToLocation(LastKnownStimulusLocation, 80.0f);
		}
		return;
	}

	if (CurrentState == EBVAIState::Searching && TimeSinceLastStimulus > MemoryDurationSeconds)
	{
		SetAIState(EBVAIState::Idle);
		CurrentStimulusActor.Reset();
		return;
	}

	if (CurrentState == EBVAIState::Following)
	{
		AActor* Target = FollowTargetActor.Get();
		APawn* BVControlledPawn = GetPawn();
		if (Target && BVControlledPawn)
		{
			const FVector Destination = Target->GetActorLocation() + FollowWorldOffset;
			if (FVector::Distance(BVControlledPawn->GetActorLocation(), Destination) > 140.0f)
			{
				MoveToLocation(Destination, 80.0f);
			}
		}
	}
}

void ABVAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	SensorTimerSeconds += DeltaSeconds;
	if (SensorTimerSeconds < 0.2f)
	{
		return;
	}
	ProcessSensorTick(SensorTimerSeconds);
	SensorTimerSeconds = 0.0f;
}
