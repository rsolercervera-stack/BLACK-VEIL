#include "Debug/BVDeveloperToolsSubsystem.h"
#include "Core/BVLog.h"
#include "Debug/BVDevActors.h"
#include "Characters/BVTestCharacter.h"
#include "Characters/BVCharacterBase.h"
#include "Characters/BVPlayerCharacter.h"
#include "Weapons/BVWeaponComponent.h"
#include "Damage/BVLocalizedDamageComponent.h"
#include "Physics/BVPhysicalReactionComponent.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"

void UBVDeveloperToolsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UE_LOG(LogBlackVeil, Log, TEXT("BV developer tools subsystem initialised (dev only)."));
}

bool UBVDeveloperToolsSubsystem::IsDevelopmentBuild() const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	return true;
#endif
}

void UBVDeveloperToolsSubsystem::RegisterResettableProp(ABVResettableProp* Prop)
{
#if !UE_BUILD_SHIPPING
	if (Prop)
	{
		ResettableProps.AddUnique(Prop);
	}
#endif
}

void UBVDeveloperToolsSubsystem::RegisterTestCharacter(ABVTestCharacter* Character)
{
#if !UE_BUILD_SHIPPING
	if (Character)
	{
		TestCharacters.AddUnique(Character);
		LastTestCharacter = Character;
	}
#endif
}

void UBVDeveloperToolsSubsystem::PruneInvalidEntries()
{
	ResettableProps.RemoveAll([](const TWeakObjectPtr<ABVResettableProp>& Entry) { return !Entry.IsValid(); });
	TestCharacters.RemoveAll([](const TWeakObjectPtr<ABVTestCharacter>& Entry) { return !Entry.IsValid(); });
}

FTransform UBVDeveloperToolsSubsystem::GetFallbackSpawnTransform() const
{
	FVector Origin = FVector::ZeroVector;
	FRotator Facing = FRotator::ZeroRotator;
	if (UWorld* World = GetWorld())
	{
		if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(World, 0))
		{
			Origin = PlayerPawn->GetActorLocation();
			Facing = PlayerPawn->GetActorRotation();
		}
	}
	static const FVector FallbackOffsets[] = {
		FVector(300.0f, 0.0f, 140.0f),
		FVector(300.0f, 180.0f, 140.0f),
		FVector(300.0f, -180.0f, 140.0f),
		FVector(480.0f, 0.0f, 140.0f)
	};
	const int32 Index = FMath::Abs(FallbackSpawnCounter) % UE_ARRAY_COUNT(FallbackOffsets);
	const FVector Offset = FRotationMatrix(Facing).TransformVector(FallbackOffsets[Index]);
	return FTransform(FRotator(0.0f, Facing.Yaw + 180.0f, 0.0f), Origin + Offset, FVector::OneVector);
}

ABVTestCharacter* UBVDeveloperToolsSubsystem::SpawnTestCharacterAtNextSpawnPoint()
{
#if UE_BUILD_SHIPPING
	return nullptr;
#else
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	ABVTestCharacter* Spawned = nullptr;
	for (TActorIterator<ABVTestCharacterSpawner> It(World); It; ++It)
	{
		Spawned = (*It)->SpawnTestCharacter();
		break;
	}
	if (!Spawned)
	{
		const FTransform Transform = GetFallbackSpawnTransform();
		++FallbackSpawnCounter;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Spawned = World->SpawnActor<ABVTestCharacter>(ABVTestCharacter::StaticClass(), Transform, Params);
	}

	if (Spawned)
	{
		TestCharacters.AddUnique(Spawned);
		LastTestCharacter = Spawned;
		UE_LOG(LogBVPhysics, Log, TEXT("BV lab test character spawned at %s"), *Spawned->GetActorLocation().ToString());
	}
	return Spawned;
#endif
}

void UBVDeveloperToolsSubsystem::ResetAllTestCharacters()
{
#if !UE_BUILD_SHIPPING
	PruneInvalidEntries();
	for (const TWeakObjectPtr<ABVTestCharacter>& Entry : TestCharacters)
	{
		if (ABVTestCharacter* Character = Entry.Get())
		{
			Character->ResetTestCharacter();
		}
	}
#endif
}

void UBVDeveloperToolsSubsystem::ResetLaboratory()
{
#if !UE_BUILD_SHIPPING
	ResetAllTestCharacters();
	ResetAllTargets();

	PruneInvalidEntries();
	for (const TWeakObjectPtr<ABVResettableProp>& Entry : ResettableProps)
	{
		if (ABVResettableProp* Prop = Entry.Get())
		{
			Prop->ResetProp();
		}
	}

	SetSimulationTimeScale(1.0f);
	if (bFreeCameraOn)
	{
		ToggleFreeCamera();
	}
	UE_LOG(LogBVPhysics, Log, TEXT("BV laboratory reset (characters + targets + props + timescale)."));
#endif
}

void UBVDeveloperToolsSubsystem::SetSimulationTimeScale(float NewTimeScale)
{
#if UE_BUILD_SHIPPING
	return;
#else
	// Never allow a permanently stopped simulation from the dev menu.
	SimulationTimeScale = FMath::Clamp(NewTimeScale, 0.05f, 4.0f);
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGlobalTimeDilation(World, SimulationTimeScale);
	}
	UE_LOG(LogBlackVeil, Log, TEXT("BV simulation timescale -> %.2f"), SimulationTimeScale);
#endif
}

ABVCharacterBase* UBVDeveloperToolsSubsystem::GetPlayerCharacterCached()
{
	if (CachedPlayerCharacter.IsValid())
	{
		return CachedPlayerCharacter.Get();
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<ABVCharacterBase> It(World); It; ++It)
	{
		if ((*It)->ActorHasTag(TEXT("BV_Player")))
		{
			CachedPlayerCharacter = *It;
			return CachedPlayerCharacter.Get();
		}
	}
	return nullptr;
}

void UBVDeveloperToolsSubsystem::ResetPlayerBody()
{
#if !UE_BUILD_SHIPPING
	if (ABVCharacterBase* Player = GetPlayerCharacterCached())
	{
		Player->ResetBodyState();
		UE_LOG(LogBVDamage, Log, TEXT("BV player body state reset from dev tools."));
	}
#endif
}

void UBVDeveloperToolsSubsystem::ToggleFreeCamera()
{
#if !UE_BUILD_SHIPPING
	ABVCharacterBase* Player = GetPlayerCharacterCached();
	UCharacterMovementComponent* Movement = Player ? Player->GetCharacterMovement() : nullptr;
	if (!Player || !Movement)
	{
		UE_LOG(LogBlackVeil, Warning, TEXT("BV free camera: player pawn/movement not found."));
		return;
	}

	if (!bFreeCameraOn)
	{
		StoredGravityScale = Movement->GravityScale;
		Movement->GravityScale = 0.0f;
		Movement->SetMovementMode(MOVE_Flying);
		bFreeCameraOn = true;
		UE_LOG(LogBlackVeil, Log, TEXT("BV free camera ON (flight mode on pawn; WASD + mouse look)."));
	}
	else
	{
		Movement->GravityScale = StoredGravityScale;
		Movement->SetMovementMode(MOVE_Walking);
		bFreeCameraOn = false;
		UE_LOG(LogBlackVeil, Log, TEXT("BV free camera OFF (walking restored)."));
	}
#endif
}

FText UBVDeveloperToolsSubsystem::GetBodyDebugSummary() const
{
#if UE_BUILD_SHIPPING
	return FText::FromString(TEXT("N/D (Shipping)"));
#else
	ABVTestCharacter* Character = LastTestCharacter.Get();
	if (!Character)
	{
		return FText::FromString(TEXT("Sin personaje de prueba. Pulsa [Crear personaje]."));
	}

	UBVLocalizedDamageComponent* Damage = Character->GetDamageComponent();
	if (!Damage)
	{
		return FText::FromString(FString::Printf(TEXT("%s - sin componente de dano."), *Character->GetName()));
	}

	auto StateShort = [&Damage](EBVBodyRegion Region) -> const TCHAR*
	{
		switch (Damage->GetRegionState(Region))
		{
		case EBVRegionState::Affected: return TEXT("AFECTADA");
		case EBVRegionState::ReducedFunction: return TEXT("REDUCIDA");
		case EBVRegionState::Incapacitated: return TEXT("INCAPACITADA");
		case EBVRegionState::Unavailable: return TEXT("N/D region");
		default: return TEXT("normal");
		}
	};

	const FString Summary = FString::Printf(
		TEXT("%s\nGlobal: %d  Movilidad: %.2f\nCabeza: %s  Torso sup: %s  Pelvis: %s\nBrazo izq: %s  Brazo der: %s\nPierna izq: %s  Pierna der: %s\nFisica: %d"),
		*Character->GetName(),
		(int32)Damage->GetGlobalState(),
		Damage->GetMobilityFactor(),
		StateShort(EBVBodyRegion::Head),
		StateShort(EBVBodyRegion::TorsoUpper),
		StateShort(EBVBodyRegion::Pelvis),
		StateShort(EBVBodyRegion::UpperArmLeft),
		StateShort(EBVBodyRegion::UpperArmRight),
		StateShort(EBVBodyRegion::ThighLeft),
		StateShort(EBVBodyRegion::ThighRight),
		Character->GetPhysicalReactionComponent() ? (int32)Character->GetPhysicalReactionComponent()->GetReactionState() : -1);

	return FText::FromString(Summary);
#endif
}

void UBVDeveloperToolsSubsystem::RegisterTrainingTarget(ABVTrainingTarget* Target)
{
#if !UE_BUILD_SHIPPING
	if (Target && !TrainingTargets.Contains(Target))
	{
		TrainingTargets.Add(Target);
	}
#endif
}

void UBVDeveloperToolsSubsystem::ResetAllTargets()
{
#if !UE_BUILD_SHIPPING
	int32 ResetCount = 0;
	for (int32 Index = TrainingTargets.Num() - 1; Index >= 0; --Index)
	{
		if (ABVTrainingTarget* Target = TrainingTargets[Index].Get())
		{
			Target->ResetTarget();
			++ResetCount;
		}
		else
		{
			TrainingTargets.RemoveAtSwap(Index);
		}
	}
	UE_LOG(LogBVPhysics, Log, TEXT("BV training targets reset: %d"), ResetCount);
#endif
}

void UBVDeveloperToolsSubsystem::SetFireDiagnosticsEnabled(bool bEnabled)
{
#if !UE_BUILD_SHIPPING
	bFireDiagnosticsEnabled = bEnabled;
	if (ABVPlayerCharacter* Player = Cast<ABVPlayerCharacter>(GetPlayerCharacterCached()))
	{
		if (UBVWeaponComponent* Weapons = Player->GetWeaponComponent())
		{
			Weapons->SetFireDiagnosticsEnabled(bEnabled);
		}
	}
	UE_LOG(LogBVPhysics, Log, TEXT("BV fire diagnostics %s (DevTools)."), bEnabled ? TEXT("ON") : TEXT("OFF"));
#endif
}
