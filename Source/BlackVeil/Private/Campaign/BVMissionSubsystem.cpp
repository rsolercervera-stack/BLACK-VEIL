#include "Campaign/BVMissionSubsystem.h"
#include "Core/BVLog.h"
#include "Core/BVGameState.h"
#include "Engine/World.h"

void UBVMissionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

bool UBVMissionSubsystem::StartMission(UBVMissionDefinition* Definition)
{
	if (!Definition || Definition->MissionId.IsNone() || Definition->Objectives.Num() == 0)
	{
		UE_LOG(LogBVMissions, Error, TEXT("BV StartMission refused: invalid mission definition."));
		return false;
	}

	ActiveDefinition = Definition;
	ObjectiveStates.Empty();
	bMissionCompletedAnnounced = false;
	CurrentCheckpointId = NAME_None;

	for (const FBVObjectiveDefinition& Objective : Definition->Objectives)
	{
		if (!Objective.ObjectiveId.IsNone())
		{
			ObjectiveStates.Add(Objective.ObjectiveId, EBVObjectiveState::Hidden);
		}
	}
	RefreshAvailability();

	if (UWorld* World = GetWorld())
	{
		if (ABVGameState* GameState = Cast<ABVGameState>(World->GetGameState()))
		{
			GameState->ActiveMissionId = Definition->MissionId;
			GameState->MissionElapsedSeconds = 0.0f;
		}
	}

	UE_LOG(LogBVMissions, Log, TEXT("BV mission started: %s (%d objectives)."),
		*Definition->MissionId.ToString(), Definition->Objectives.Num());
	return true;
}

const FBVObjectiveDefinition* UBVMissionSubsystem::FindDefinition(FName ObjectiveId) const
{
	if (!::IsValid(ActiveDefinition.Get()))
	{
		return nullptr;
	}
	for (const FBVObjectiveDefinition& Objective : ActiveDefinition->Objectives)
	{
		if (Objective.ObjectiveId == ObjectiveId)
		{
			return &Objective;
		}
	}
	return nullptr;
}

void UBVMissionSubsystem::RefreshAvailability()
{
	if (!::IsValid(ActiveDefinition.Get()))
	{
		return;
	}
	for (const FBVObjectiveDefinition& Objective : ActiveDefinition->Objectives)
	{
		EBVObjectiveState* State = ObjectiveStates.Find(Objective.ObjectiveId);
		if (!State)
		{
			continue;
		}
		if (*State == EBVObjectiveState::Completed || *State == EBVObjectiveState::Failed || *State == EBVObjectiveState::Skipped)
		{
			continue;
		}
		bool bPrerequisitesMet = true;
		for (const FName& Prerequisite : Objective.PrerequisiteObjectiveIds)
		{
			const EBVObjectiveState* PrereqState = ObjectiveStates.Find(Prerequisite);
			if (!PrereqState || *PrereqState != EBVObjectiveState::Completed)
			{
				bPrerequisitesMet = false;
				break;
			}
		}
		if (bPrerequisitesMet && *State == EBVObjectiveState::Hidden)
		{
			*State = Objective.bOptional ? EBVObjectiveState::Optional : EBVObjectiveState::Available;
			if (!Objective.bOptional)
			{
				*State = EBVObjectiveState::Available;
			}
			OnObjectiveStateChanged.Broadcast(Objective.ObjectiveId, *State);
		}
	}

	// Promote the highest-priority available objective to Active.
	FName BestId = NAME_None;
	int32 BestPriority = MIN_int32;
	for (const FBVObjectiveDefinition& Objective : ActiveDefinition->Objectives)
	{
		const EBVObjectiveState* State = ObjectiveStates.Find(Objective.ObjectiveId);
		if (State && *State == EBVObjectiveState::Available && Objective.Priority > BestPriority)
		{
			BestPriority = Objective.Priority;
			BestId = Objective.ObjectiveId;
		}
	}
	if (!BestId.IsNone())
	{
		ObjectiveStates.Add(BestId, EBVObjectiveState::Active);
		const FBVObjectiveDefinition* BestDef = FindDefinition(BestId);
		if (BestDef && !BestDef->CheckpointId.IsNone())
		{
			CurrentCheckpointId = BestDef->CheckpointId;
		}
		OnObjectiveStateChanged.Broadcast(BestId, EBVObjectiveState::Active);
	}
}

void UBVMissionSubsystem::SetObjectiveState(FName ObjectiveId, EBVObjectiveState NewState)
{
	EBVObjectiveState* State = ObjectiveStates.Find(ObjectiveId);
	if (!State || *State == NewState)
	{
		return;
	}
	*State = NewState;
	OnObjectiveStateChanged.Broadcast(ObjectiveId, NewState);
	if (NewState == EBVObjectiveState::Completed)
	{
		RefreshAvailability();
		AnnounceIfComplete();
	}
}

bool UBVMissionSubsystem::CompleteObjective(FName ObjectiveId)
{
	const EBVObjectiveState* State = ObjectiveStates.Find(ObjectiveId);
	if (!State)
	{
		return false;
	}
	SetObjectiveState(ObjectiveId, EBVObjectiveState::Completed);
	return true;
}

bool UBVMissionSubsystem::FailObjective(FName ObjectiveId)
{
	const EBVObjectiveState* State = ObjectiveStates.Find(ObjectiveId);
	if (!State)
	{
		return false;
	}
	SetObjectiveState(ObjectiveId, EBVObjectiveState::Failed);
	return true;
}

EBVObjectiveState UBVMissionSubsystem::GetObjectiveState(FName ObjectiveId) const
{
	const EBVObjectiveState* State = ObjectiveStates.Find(ObjectiveId);
	return State ? *State : EBVObjectiveState::Hidden;
}

TArray<FName> UBVMissionSubsystem::GetActiveObjectiveIds() const
{
	TArray<FName> Result;
	for (const TPair<FName, EBVObjectiveState>& Pair : ObjectiveStates)
	{
		if (Pair.Value == EBVObjectiveState::Active || Pair.Value == EBVObjectiveState::Available || Pair.Value == EBVObjectiveState::Optional)
		{
			Result.Add(Pair.Key);
		}
	}
	return Result;
}

FText UBVMissionSubsystem::GetCurrentObjectiveSummary() const
{
	if (!::IsValid(ActiveDefinition.Get()))
	{
		return FText::FromString(TEXT("Sin mision cargada"));
	}
	for (const FBVObjectiveDefinition& Objective : ActiveDefinition->Objectives)
	{
		if (GetObjectiveState(Objective.ObjectiveId) == EBVObjectiveState::Active)
		{
			const FString Name = Objective.DisplayName.IsEmpty() ? Objective.ObjectiveId.ToString() : Objective.DisplayName.ToString();
			if (Objective.Description.IsEmpty())
			{
				return FText::FromString(Name);
			}
			return FText::FromString(FString::Printf(TEXT("%s - %s"), *Name, *Objective.Description.ToString()));
		}
	}
	if (IsMissionComplete())
	{
		return FText::FromString(TEXT("Mision completada"));
	}
	return FText::FromString(TEXT("Sin objetivos activos"));
}

bool UBVMissionSubsystem::IsMissionComplete() const
{
	if (!::IsValid(ActiveDefinition.Get()) || ActiveDefinition->Objectives.Num() == 0)
	{
		return false;
	}
	for (const FBVObjectiveDefinition& Objective : ActiveDefinition->Objectives)
	{
		if (Objective.bOptional)
		{
			continue;
		}
		const EBVObjectiveState State = GetObjectiveState(Objective.ObjectiveId);
		if (State != EBVObjectiveState::Completed && State != EBVObjectiveState::Skipped)
		{
			return false;
		}
	}
	return true;
}

void UBVMissionSubsystem::AnnounceIfComplete()
{
	if (!bMissionCompletedAnnounced && IsMissionComplete() && ::IsValid(ActiveDefinition.Get()))
	{
		bMissionCompletedAnnounced = true;
		OnMissionCompleted.Broadcast(ActiveDefinition->MissionId);
		UE_LOG(LogBVMissions, Log, TEXT("BV mission completed: %s"), *ActiveDefinition->MissionId.ToString());
	}
}

void UBVMissionSubsystem::SetCheckpoint(FName CheckpointId)
{
	CurrentCheckpointId = CheckpointId;
	if (UWorld* World = GetWorld())
	{
		if (ABVGameState* GameState = Cast<ABVGameState>(World->GetGameState()))
		{
			GameState->ActiveCheckpointId = CheckpointId;
		}
	}
	UE_LOG(LogBVMissions, Log, TEXT("BV checkpoint -> %s"), *CheckpointId.ToString());
}

void UBVMissionSubsystem::ExportSnapshot(FBVMissionSnapshot& OutSnapshot) const
{
	OutSnapshot = FBVMissionSnapshot();
	OutSnapshot.MissionId = ::IsValid(ActiveDefinition.Get()) ? ActiveDefinition->MissionId : NAME_None;
	OutSnapshot.CheckpointId = CurrentCheckpointId;

	for (const TPair<FName, EBVObjectiveState>& Pair : ObjectiveStates)
	{
		FBVObjectiveSnapshot Entry;
		Entry.ObjectiveId = Pair.Key;
		Entry.State = Pair.Value;
		OutSnapshot.Objectives.Add(Entry);
	}

	if (UWorld* World = GetWorld())
	{
		if (const ABVGameState* GameState = Cast<ABVGameState>(World->GetGameState()))
		{
			OutSnapshot.MissionTimeSeconds = GameState->MissionElapsedSeconds;
		}
	}
}

void UBVMissionSubsystem::ImportSnapshot(const FBVMissionSnapshot& Snapshot)
{
	ObjectiveStates.Empty();
	for (const FBVObjectiveSnapshot& Entry : Snapshot.Objectives)
	{
		if (!Entry.ObjectiveId.IsNone())
		{
			ObjectiveStates.Add(Entry.ObjectiveId, Entry.State);
		}
	}
	CurrentCheckpointId = Snapshot.CheckpointId;
	bMissionCompletedAnnounced = IsMissionComplete();

	if (UWorld* World = GetWorld())
	{
		if (ABVGameState* GameState = Cast<ABVGameState>(World->GetGameState()))
		{
			GameState->ActiveMissionId = Snapshot.MissionId;
			GameState->ActiveCheckpointId = Snapshot.CheckpointId;
			GameState->MissionElapsedSeconds = Snapshot.MissionTimeSeconds;
		}
	}
	UE_LOG(LogBVMissions, Log, TEXT("BV mission snapshot imported: %s checkpoint %s"),
		*Snapshot.MissionId.ToString(), *Snapshot.CheckpointId.ToString());
}
