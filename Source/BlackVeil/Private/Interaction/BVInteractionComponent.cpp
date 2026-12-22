#include "Interaction/BVInteractionComponent.h"
#include "Core/BVLog.h"
#include "Interaction/BVInteractableInterface.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/Character.h"
#include "Engine/World.h"

UBVInteractionComponent::UBVInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UBVInteractionComponent::BeginPlay()
{
	Super::BeginPlay();
	TraceTimerSeconds = FMath::FRandRange(0.0f, FMath::Max(0.01f, TraceIntervalSeconds));
}

void UBVInteractionComponent::RefreshFocusNow()
{
	UpdateFocus();
}

void UBVInteractionComponent::UpdateFocus()
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		SetFocus(nullptr, FText::GetEmpty());
		return;
	}

	FVector Origin;
	FVector Direction;
	if (UCameraComponent* Camera = Owner->FindComponentByClass<UCameraComponent>())
	{
		Origin = Camera->GetComponentLocation();
		Direction = Camera->GetComponentRotation().Vector();
	}
	else
	{
		Origin = Owner->GetActorLocation() + FVector(0.0, 0.0, 60.0);
		Direction = Owner->GetActorForwardVector();
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BVInteractTrace), false);
	Params.AddIgnoredActor(Owner);
	FHitResult Hit;
	const FVector End = Origin + Direction * MaxInteractDistance;
	const bool bHit = World->LineTraceSingleByChannel(Hit, Origin, End, ECC_Visibility, Params);

	if (bHit && Hit.GetActor() && Hit.GetActor()->GetClass()->ImplementsInterface(UBVInteractableInterface::StaticClass()))
	{
		AActor* HitActor = Hit.GetActor();
		if (IBVInteractableInterface::Execute_BVCanInteract(HitActor, Owner))
		{
			SetFocus(HitActor, IBVInteractableInterface::Execute_BVGetInteractionPrompt(HitActor));
			return;
		}
	}
	SetFocus(nullptr, FText::GetEmpty());
}

void UBVInteractionComponent::SetFocus(AActor* NewActor, const FText& Prompt)
{
	const bool bChanged = FocusedActor.Get() != NewActor;
	FocusedActor = NewActor;
	FocusedPrompt = Prompt;

	if (bChanged)
	{
		// Phase 020 fix: any focus change during a held interaction cancels
		// it. Progress must never transfer to a different target.
		if (bHoldingInteract)
		{
			CancelHoldInteract();
		}
		OnInteractionFocusChanged.Broadcast(Prompt, NewActor != nullptr);
		UE_LOG(LogBVInteraction, Verbose, TEXT("BV interact focus -> %s"), NewActor ? *NewActor->GetName() : TEXT("none"));
	}
}

bool UBVInteractionComponent::TryBeginInteract()
{
	if (!FocusedActor.IsValid())
	{
		UpdateFocus();
	}
	AActor* Target = FocusedActor.Get();
	AActor* Owner = GetOwner();
	if (!Target || !Owner)
	{
		return false;
	}
	if (!IBVInteractableInterface::Execute_BVCanInteract(Target, Owner))
	{
		return false;
	}

	const float Duration = IBVInteractableInterface::Execute_BVGetInteractionDurationSeconds(Target);
	if (Duration <= 0.0f)
	{
		IBVInteractableInterface::Execute_BVInteract(Target, Owner);
		return true;
	}

	bHoldingInteract = true;
	HoldTargetActor = Target;
	HoldElapsedSeconds = 0.0f;
	OnInteractionProgressChanged.Broadcast(0.0f);
	return true;
}

void UBVInteractionComponent::CompleteHoldInteract()
{
	// Complete ONLY the actor the hold started on (never the current focus,
	// which may have moved to a different interactable meanwhile).
	AActor* Target = HoldTargetActor.Get();
	AActor* Owner = GetOwner();
	bHoldingInteract = false;
	HoldTargetActor = nullptr;
	HoldElapsedSeconds = 0.0f;
	OnInteractionProgressChanged.Broadcast(0.0f);
	if (Target && Owner && IBVInteractableInterface::Execute_BVCanInteract(Target, Owner))
	{
		IBVInteractableInterface::Execute_BVInteract(Target, Owner);
	}
}

void UBVInteractionComponent::CancelHoldInteract()
{
	if (bHoldingInteract)
	{
		bHoldingInteract = false;
		HoldTargetActor = nullptr;
		HoldElapsedSeconds = 0.0f;
		OnInteractionProgressChanged.Broadcast(0.0f);
	}
}

void UBVInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	TraceTimerSeconds -= DeltaTime;
	if (TraceTimerSeconds <= 0.0f)
	{
		TraceTimerSeconds = FMath::Max(0.01f, TraceIntervalSeconds);
		UpdateFocus();
	}

	if (bHoldingInteract && HoldTargetActor.IsValid() && FocusedActor.Get() == HoldTargetActor.Get())
	{
		const float Duration = IBVInteractableInterface::Execute_BVGetInteractionDurationSeconds(HoldTargetActor.Get());
		if (Duration <= 0.0f)
		{
			CancelHoldInteract();
			return;
		}
		HoldElapsedSeconds += DeltaTime;
		const float Progress = FMath::Clamp(HoldElapsedSeconds / Duration, 0.0f, 1.0f);
		OnInteractionProgressChanged.Broadcast(Progress);
		if (Progress >= 1.0f)
		{
			CompleteHoldInteract();
		}
	}
}
