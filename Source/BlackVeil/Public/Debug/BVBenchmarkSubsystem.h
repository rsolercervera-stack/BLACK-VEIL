#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BVBenchmarkSubsystem.generated.h"

class ABVBenchmarkCamera;
class APlayerController;
class APawn;
class IConsoleCommand;

/** Broadcast when a benchmark starts (true, 0) or finishes (false, 1). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBVBenchmarkStateChangedSignature, bool, bRunning, float, Progress01);

/**
 * Owns benchmark runs (Phase U1). Entry points:
 *  - Console "Benchmark.Run [durationSec] [mapPath]": without a map it
 *    starts immediately in the current world; with a map it travels there
 *    and auto-starts (the pending duration is kept in a process-static so
 *    it survives the level change without URL parsing).
 *  - Command line "-BVBenchmark=<seconds>": auto-starts in the first world.
 * On start the subsystem possesses an ABVBenchmarkCamera (restoring the
 * player's pawn afterwards) and executes "stat unit" so draw calls and
 * triangles land in the log next to the CSV frame record.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API UBVBenchmarkSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/**
	 * Starts a benchmark. If MapToOpen is non-empty, travels to that map
	 * first and starts there; otherwise starts in the current world.
	 * Returns false if a run is already active or no player controller exists.
	 */
	UFUNCTION(BlueprintCallable, Category = "BV|Benchmark")
	bool StartBenchmark(float DurationSeconds = 20.f, const FString& MapToOpen = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "BV|Benchmark")
	bool IsBenchmarkRunning() const { return BenchmarkCamera != nullptr; }

	UPROPERTY(BlueprintAssignable, Category = "BV|Benchmark")
	FBVBenchmarkStateChangedSignature OnBenchmarkStateChanged;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "BV|Benchmark")
	float DefaultDurationSeconds = 20.f;

private:
	void RunFromConsole(const TArray<FString>& Args);
	void StartInCurrentWorld(float DurationSeconds);
	void HandleBenchmarkFinished(const FString& CsvFilePath);
	void ExecStatUnit();

	TObjectPtr<ABVBenchmarkCamera> BenchmarkCamera;
	TWeakObjectPtr<APawn> SavedPawn;
	TWeakObjectPtr<APlayerController> BenchmarkPlayer;
	IConsoleCommand* BenchmarkRunCommand = nullptr;
};
