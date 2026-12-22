#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BVPoolSubsystem.generated.h"

class AActor;

/**
 * Idle/active actor lists for one pooled class. Actors are held through
 * TObjectPtr so idle pooled actors survive garbage collection.
 */
USTRUCT(BlueprintType)
struct FBVPoolBucket
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "BV|Pool")
	TArray<TObjectPtr<AActor>> Idle;

	UPROPERTY(BlueprintReadOnly, Category = "BV|Pool")
	TArray<TObjectPtr<AActor>> Active;
};

/**
 * Generic actor pooling (Phase U1).
 *
 * Release() hides the actor, disables collision and tick, and parks it in
 * the idle list; Acquire() reuses idle actors before spawning new ones, so
 * hot paths (shells, decals, gibs, tracer markers) never allocate actors
 * per frame after warm-up. CullFarFrom() is the lightweight significance
 * pass for pooled actors: active actors beyond a distance are released
 * back to idle. (Wiring to USignificanceManager is scheduled once its API
 * is verified against the 5.4.4 install; see docs/PORTING_MAP.md.)
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API UBVPoolSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	/** Returns a pooled actor of ActorClass at Transform (idle reuse first). */
	AActor* AcquireActorByClass(UClass* ActorClass, const FTransform& Transform);

	template <typename T>
	T* AcquireActor(TSubclassOf<T> ActorClass, const FTransform& Transform)
	{
		return Cast<T>(AcquireActorByClass(ActorClass, Transform));
	}

	/** Parks an active pooled actor back to idle. Returns false if not pooled from here. */
	UFUNCTION(BlueprintCallable, Category = "BV|Pool")
	bool ReleaseActor(AActor* Actor);

	/** Releases every active actor in every bucket. */
	UFUNCTION(BlueprintCallable, Category = "BV|Pool")
	void ReleaseAll();

	/** Releases active actors farther than CullDistanceCm (2D) from Center. Returns count released. */
	UFUNCTION(BlueprintCallable, Category = "BV|Pool")
	int32 CullFarFrom(const FVector& Center, float CullDistanceCm);

	UFUNCTION(BlueprintCallable, Category = "BV|Pool")
	int32 GetActiveCount(UClass* ActorClass) const;

	UFUNCTION(BlueprintCallable, Category = "BV|Pool")
	int32 GetIdleCount(UClass* ActorClass) const;

	UFUNCTION(BlueprintCallable, Category = "BV|Pool")
	int32 GetTotalActiveCount() const;

private:
	// UPROPERTY so idle pooled actors stay GC-rooted while parked.
	UPROPERTY()
	TMap<UClass*, FBVPoolBucket> Buckets;
};
