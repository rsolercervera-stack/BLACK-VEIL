#include "Debug/BVBenchmarkSubsystem.h"

#include "Core/BVLog.h"
#include "Debug/BVBenchmarkCamera.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"

namespace
{
	// Survives level travel within the process: set by the console command
	// before OpenLevel, consumed by the next world's subsystem Initialize.
	float PendingBenchmarkDuration = -1.f;

	void ExecConsoleOnWorld(UWorld* World, const TCHAR* Command)
	{
		if (GEngine && GLog && World)
		{
			GEngine->Exec(World, Command, *GLog);
		}
	}
}

void UBVBenchmarkSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	BenchmarkRunCommand = IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("Benchmark.Run"),
		TEXT("BLACK VEIL: Benchmark.Run [durationSec] [mapPath] - camera path run with CSV frame record."),
		FConsoleCommandWithArgsDelegate::CreateUObject(this, &UBVBenchmarkSubsystem::RunFromConsole),
		ECVF_Default);

	float Duration = PendingBenchmarkDuration;
	PendingBenchmarkDuration = -1.f;
	if (Duration <= 0.f)
	{
		FString CommandLineValue;
		if (FParse::Value(FCommandLine::Get(), TEXT("BVBenchmark="), CommandLineValue))
		{
			Duration = FCString::Atof(*CommandLineValue);
		}
	}

	if (Duration > 0.f)
	{
		// The player controller may not exist yet during world init; start next tick.
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimerForNextTick(
				FTimerDelegate::CreateUObject(this, &UBVBenchmarkSubsystem::StartInCurrentWorld, Duration));
		}
	}
}

void UBVBenchmarkSubsystem::Deinitialize()
{
	if (BenchmarkRunCommand)
	{
		IConsoleManager::Get().UnregisterConsoleObject(BenchmarkRunCommand, false); // 5.4.4: no UnregisterConsoleCommand
		BenchmarkRunCommand = nullptr;
	}
	Super::Deinitialize();
}

void UBVBenchmarkSubsystem::RunFromConsole(const TArray<FString>& Args)
{
	float Duration = DefaultDurationSeconds;
	FString MapToOpen;
	if (Args.Num() > 0)
	{
		Duration = FCString::Atof(*Args[0]);
	}
	if (Args.Num() > 1)
	{
		MapToOpen = Args[1];
	}
	if (Duration <= 0.f)
	{
		Duration = DefaultDurationSeconds;
	}
	StartBenchmark(Duration, MapToOpen);
}

bool UBVBenchmarkSubsystem::StartBenchmark(float DurationSeconds, const FString& MapToOpen)
{
	if (BenchmarkCamera)
	{
		UE_LOG(LogBlackVeil, Warning, TEXT("[BVBenchmark] a run is already active"));
		return false;
	}
	if (DurationSeconds <= 0.f)
	{
		DurationSeconds = DefaultDurationSeconds;
	}

	if (!MapToOpen.IsEmpty())
	{
		PendingBenchmarkDuration = DurationSeconds;
		UE_LOG(LogBlackVeil, Log, TEXT("[BVBenchmark] traveling to %s, benchmark %.1fs queued"), *MapToOpen, DurationSeconds);
		UGameplayStatics::OpenLevel(GetWorld(), *MapToOpen);
		return true;
	}

	StartInCurrentWorld(DurationSeconds);
	return BenchmarkCamera != nullptr;
}

void UBVBenchmarkSubsystem::StartInCurrentWorld(float DurationSeconds)
{
	if (BenchmarkCamera)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(World, 0);
	if (!PlayerController)
	{
		UE_LOG(LogBlackVeil, Warning, TEXT("[BVBenchmark] no player controller yet; run not started"));
		return;
	}

	BenchmarkPlayer = PlayerController;
	SavedPawn = PlayerController->GetPawn();

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	BenchmarkCamera = World->SpawnActor<ABVBenchmarkCamera>(ABVBenchmarkCamera::StaticClass(), FTransform::Identity, SpawnParams);
	if (!BenchmarkCamera)
	{
		UE_LOG(LogBlackVeil, Error, TEXT("[BVBenchmark] could not spawn benchmark camera"));
		return;
	}

	BenchmarkCamera->DurationSeconds = DurationSeconds;
	BenchmarkCamera->OnFinished.AddUniqueDynamic(this, &UBVBenchmarkSubsystem::HandleBenchmarkFinished);

	// 5.4.4: a plain AActor cannot be possessed (Possess takes APawn*).
	// The pawn keeps possession; the benchmark camera is only a view target.
	PlayerController->SetViewTargetWithBlend(BenchmarkCamera, 0.25f);
	ExecStatUnit();
	OnBenchmarkStateChanged.Broadcast(true, 0.f);
	UE_LOG(LogBlackVeil, Log, TEXT("[BVBenchmark] started (%.1fs). CSV will land in Saved/Benchmarks."), DurationSeconds);
}

void UBVBenchmarkSubsystem::HandleBenchmarkFinished(const FString& CsvFilePath)
{
	ExecStatUnit();

	if (APlayerController* PlayerController = BenchmarkPlayer.Get())
	{
		// Possession never changed during the run (view-target only above),
		// so blend the view straight back to the player pawn.
		if (APawn* PawnToRestore = SavedPawn.Get())
		{
			PlayerController->SetViewTargetWithBlend(PawnToRestore, 0.25f);
		}
	}

	if (BenchmarkCamera)
	{
		BenchmarkCamera->OnFinished.RemoveDynamic(this, &UBVBenchmarkSubsystem::HandleBenchmarkFinished);
		BenchmarkCamera->Destroy();
		BenchmarkCamera = nullptr;
	}
	SavedPawn.Reset();
	BenchmarkPlayer.Reset();

	OnBenchmarkStateChanged.Broadcast(false, 1.f);
	UE_LOG(LogBlackVeil, Log, TEXT("[BVBenchmark] done. CSV: %s"), CsvFilePath.IsEmpty() ? TEXT("(write failed)") : *CsvFilePath);
}

void UBVBenchmarkSubsystem::ExecStatUnit()
{
	ExecConsoleOnWorld(GetWorld(), TEXT("stat unit"));
}
