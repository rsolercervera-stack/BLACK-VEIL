#include "Debug/BVBenchmarkCamera.h"

#include "Camera/CameraComponent.h"
#include "Core/BVLog.h"
#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Kismet/KismetMathLibrary.h"

ABVBenchmarkCamera::ABVBenchmarkCamera()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;

	CameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("BenchmarkCamera"));
	CameraComponent->SetFieldOfView(90.f);
	RootComponent = CameraComponent;
}

void ABVBenchmarkCamera::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (bFinished)
	{
		return;
	}

	Elapsed += DeltaTime;
	RecordedTime += DeltaTime;
	FrameTimesMs.Add(DeltaTime * 1000.f);

	const float AngleRad = (GetProgress01() * 2.f * PI);
	const float X = Center.X + FMath::Cos(AngleRad) * RadiusCm;
	const float Y = Center.Y + FMath::Sin(AngleRad) * RadiusCm;
	const FVector Location(X, Y, Center.Z + HeightCm);
	SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);

	if (bLookAtCenter)
	{
		SetActorRotation(UKismetMathLibrary::FindLookAtRotation(GetActorLocation(), Center));
	}

	if (Elapsed >= DurationSeconds)
	{
		FinishRun();
	}
}

float ABVBenchmarkCamera::Percentile(TArray<float> SortedTimes, float Fraction)
{
	if (SortedTimes.Num() == 0)
	{
		return 0.f;
	}
	SortedTimes.Sort();
	const int32 Index = FMath::Clamp(static_cast<int32>(Fraction * static_cast<float>(SortedTimes.Num() - 1)), 0, SortedTimes.Num() - 1);
	return SortedTimes[Index];
}

FString ABVBenchmarkCamera::BuildCsv() const
{
	TArray<float> Sorted = FrameTimesMs;
	const float AverageMs = Sorted.Num() > 0
		? [&Sorted]() { float Sum = 0.f; for (float V : Sorted) { Sum += V; } return Sum / static_cast<float>(Sorted.Num()); }()
		: 0.f;

	FString Csv;
	Csv += TEXT("# BLACK VEIL benchmark\n");
	Csv += FString::Printf(TEXT("# duration_s,%.3f\n# radius_cm,%.1f\n# height_cm,%.1f\n"), DurationSeconds, RadiusCm, HeightCm);
	Csv += FString::Printf(TEXT("# frames,%d\n# avg_ms,%.3f\n# p50_ms,%.3f\n# p95_ms,%.3f\n# p99_ms,%.3f\n# min_ms,%.3f\n# max_ms,%.3f\n"),
		Sorted.Num(), AverageMs,
		Percentile(Sorted, 0.50f), Percentile(Sorted, 0.95f), Percentile(Sorted, 0.99f),
		Sorted.Num() > 0 ? Sorted[0] : 0.f, Sorted.Num() > 0 ? Sorted[Sorted.Num() - 1] : 0.f);
	Csv += TEXT("# 1pct_low_fps computed from p99 frame time in analysis\n");
	Csv += TEXT("time_s,frame_ms\n");

	float Time = 0.f;
	for (float FrameMs : FrameTimesMs)
	{
		Time += FrameMs / 1000.f;
		Csv += FString::Printf(TEXT("%.4f,%.3f\n"), Time, FrameMs);
	}
	return Csv;
}

FString ABVBenchmarkCamera::WriteCsvToDisk() const
{
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), OutputSubfolder);
	IFileManager::Get().MakeDirectory(*Directory, true); // 5.4.4: (Path, bTree) only

	const FString Stamp = FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"));
	const FString FullPath = FPaths::Combine(Directory, FString::Printf(TEXT("BVBenchmark_%s.csv"), *Stamp));
	if (!FFileHelper::SaveStringToFile(BuildCsv(), *FullPath))
	{
		UE_LOG(LogBlackVeil, Error, TEXT("[BVBenchmark] could not write CSV to %s"), *FullPath);
		return TEXT("");
	}
	return FullPath;
}

void ABVBenchmarkCamera::FinishRun()
{
	bFinished = true;
	const FString CsvPath = WriteCsvToDisk();
	UE_LOG(LogBlackVeil, Log, TEXT("[BVBenchmark] finished in %.1fs, %d frames, CSV: %s"),
		DurationSeconds, FrameTimesMs.Num(), CsvPath.IsEmpty() ? TEXT("(write failed)") : *CsvPath);
	OnFinished.Broadcast(CsvPath);
}
