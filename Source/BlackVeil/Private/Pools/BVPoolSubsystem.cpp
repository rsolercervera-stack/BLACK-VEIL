#include "Pools/BVPoolSubsystem.h"

#include "Core/BVLog.h"
#include "Engine/World.h"

void UBVPoolSubsystem::Deinitialize()
{
	// Destroy pooled actors while the world is still alive enough to own them.
	if (UWorld* World = GetWorld())
	{
		TArray<AActor*> ToDestroy;
		for (TPair<UClass*, FBVPoolBucket>& Pair : Buckets)
		{
			for (const TObjectPtr<AActor>& Actor : Pair.Value.Idle)
			{
				ToDestroy.Add(Actor.Get());
			}
			for (const TObjectPtr<AActor>& Actor : Pair.Value.Active)
			{
				ToDestroy.Add(Actor.Get());
			}
		}
		for (AActor* Actor : ToDestroy)
		{
			if (IsValid(Actor))
			{
				Actor->Destroy();
			}
		}
	}
	Buckets.Empty();
	Super::Deinitialize();
}

AActor* UBVPoolSubsystem::AcquireActorByClass(UClass* ActorClass, const FTransform& Transform)
{
	if (!ActorClass)
	{
		return nullptr;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	FBVPoolBucket& Bucket = Buckets.FindOrAdd(ActorClass);

	AActor* Actor = nullptr;
	while (Bucket.Idle.Num() > 0)
	{
		Actor = Bucket.Idle.Pop().Get();
		if (IsValid(Actor))
		{
			break;
		}
		Actor = nullptr;
	}

	if (!Actor)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnParams.bNoFail = true;
		Actor = World->SpawnActor<AActor>(ActorClass, Transform, SpawnParams);
		if (!Actor)
		{
			UE_LOG(LogBlackVeil, Warning, TEXT("[BVPool] failed to spawn pooled actor %s"), *ActorClass->GetName());
			return nullptr;
		}
	}
	else
	{
		Actor->SetActorTransform(Transform, false, nullptr, ETeleportType::TeleportPhysics);
	}

	Actor->SetActorHiddenInGame(false);
	Actor->SetActorEnableCollision(true);
	Actor->SetActorTickEnabled(true);
	Bucket.Active.Add(Actor);
	return Actor;
}

bool UBVPoolSubsystem::ReleaseActor(AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return false;
	}
	FBVPoolBucket* Bucket = Buckets.Find(Actor->GetClass());
	if (!Bucket)
	{
		return false;
	}
	const bool bWasActive = Bucket->Active.Remove(Actor) > 0;
	if (!bWasActive)
	{
		return false;
	}
	Actor->SetActorHiddenInGame(true);
	Actor->SetActorEnableCollision(false);
	Actor->SetActorTickEnabled(false);
	Bucket->Idle.Add(Actor);
	return true;
}

void UBVPoolSubsystem::ReleaseAll()
{
	TArray<AActor*> ActiveActors;
	for (TPair<UClass*, FBVPoolBucket>& Pair : Buckets)
	{
		for (const TObjectPtr<AActor>& Actor : Pair.Value.Active)
		{
			ActiveActors.Add(Actor.Get());
		}
	}
	for (AActor* Actor : ActiveActors)
	{
		ReleaseActor(Actor);
	}
}

int32 UBVPoolSubsystem::CullFarFrom(const FVector& Center, float CullDistanceCm)
{
	if (CullDistanceCm <= 0.f)
	{
		return 0;
	}
	const float CullDistSq = CullDistanceCm * CullDistanceCm;
	TArray<AActor*> ToRelease;
	for (TPair<UClass*, FBVPoolBucket>& Pair : Buckets)
	{
		for (const TObjectPtr<AActor>& Actor : Pair.Value.Active)
		{
			if (!IsValid(Actor))
			{
				continue;
			}
			FVector Delta = Actor->GetActorLocation() - Center; // not const: Z is zeroed below
			Delta.Z = 0.f;
			if (Delta.SizeSquared() > CullDistSq)
			{
				ToRelease.Add(Actor.Get());
			}
		}
	}
	int32 Released = 0;
	for (AActor* Actor : ToRelease)
	{
		if (ReleaseActor(Actor))
		{
			++Released;
		}
	}
	return Released;
}

int32 UBVPoolSubsystem::GetActiveCount(UClass* ActorClass) const
{
	const FBVPoolBucket* Bucket = Buckets.Find(ActorClass);
	return Bucket ? Bucket->Active.Num() : 0;
}

int32 UBVPoolSubsystem::GetIdleCount(UClass* ActorClass) const
{
	const FBVPoolBucket* Bucket = Buckets.Find(ActorClass);
	return Bucket ? Bucket->Idle.Num() : 0;
}

int32 UBVPoolSubsystem::GetTotalActiveCount() const
{
	int32 Total = 0;
	for (const TPair<UClass*, FBVPoolBucket>& Pair : Buckets)
	{
		Total += Pair.Value.Active.Num();
	}
	return Total;
}
