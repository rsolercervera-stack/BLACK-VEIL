#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BVBenchmarkCamera.generated.h"

class UCameraComponent;

/** Fired when a benchmark run finishes; parameter is the CSV file path written to disk. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBVBenchmarkFinishedSignature, const FString&, CsvFilePath);

/**
 * Flying benchmark camera (Phase U1): orbits Center at RadiusCm/HeightCm,
 * records every frame time, and at the end writes
 * Saved/Benchmarks/BVBenchmark_<timestamp>.csv with per-frame times plus a
 * summary header (avg, p50, p95, p99, min, max). One full revolution takes
 * DurationSeconds. Draw calls / triangles are captured via "stat unit"
 * snapshots executed by UBVBenchmarkSubsystem into the log (the same numbers
 * Unreal Insights records properly); this CSV is the portable frame record.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API ABVBenchmarkCamera : public AActor
{
	GENERATED_BODY()

public:
	ABVBenchmarkCamera();

	virtual void Tick(float DeltaTime) override;

	UPROPERTY(BlueprintAssignable, Category = "BV|Benchmark")
	FBVBenchmarkFinishedSignature OnFinished;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Benchmark", meta = (ClampMin = "1.0"))
	float DurationSeconds = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Benchmark", meta = (ClampMin = "0.0"))
	float RadiusCm = 6000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Benchmark")
	float HeightCm = 2500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Benchmark")
	FVector Center = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Benchmark")
	bool bLookAtCenter = true;

	/** Output folder name under Saved/, overridable for CI runs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BV|Benchmark")
	FString OutputSubfolder = TEXT("Benchmarks");

	float GetProgress01() const { return DurationSeconds > 0.f ? FMath::Clamp(Elapsed / DurationSeconds, 0.f, 1.f) : 1.f; }
	bool IsFinished() const { return bFinished; }

private:
	void FinishRun();
	FString BuildCsv() const;
	FString WriteCsvToDisk() const;
	static float Percentile(TArray<float> SortedTimes, float Fraction);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BV|Benchmark", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> CameraComponent;

	TArray<float> FrameTimesMs;
	float Elapsed = 0.f;
	float RecordedTime = 0.f;
	bool bFinished = false;
};
