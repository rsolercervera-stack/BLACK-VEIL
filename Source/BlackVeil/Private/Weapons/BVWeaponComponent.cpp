#include "Weapons/BVWeaponComponent.h"
#include "Core/BVLog.h"
#include "Core/BVGameInstance.h"
#include "Settings/BVSettingsSubsystem.h"
#include "Weapons/BVWeaponBase.h"
#include "Inventory/BVInventoryComponent.h"
#include "Damage/BVLocalizedDamageComponent.h"
#include "Damage/BVCharacterConditionComponent.h"
#include "Movement/BVMovementComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "Effects/BVImpactFlashActor.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"

namespace
{
	// Real SFX volume: the settings "Efectos" slider multiplies every weapon
	// sound played through UGameplayStatics::PlaySoundAtLocation. The master
	// volume additionally scales the final output via au.MasterVolume.
	float GetBVEffectsVolume(const UObject* WorldContext)
	{
		if (!WorldContext)
		{
			return 1.0f;
		}
		const UWorld* World = WorldContext->GetWorld();
		if (!World)
		{
			return 1.0f;
		}
		UBVGameInstance* GameInstance = Cast<UBVGameInstance>(World->GetGameInstance());
		UBVSettingsSubsystem* Subsystem = GameInstance ? GameInstance->GetBVSettingsSubsystem() : nullptr;
		return Subsystem ? FMath::Clamp(Subsystem->GetSettings().EffectsVolume, 0.0f, 1.0f) : 1.0f;
	}
}

bool UBVWeaponComponent::HasCurrentWeapon() const
{
	return ::IsValid(CurrentWeaponActor.Get()) && CurrentDefinition.IsValid();
}

UBVWeaponComponent::UBVWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UBVWeaponComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureDefaultDefinitions();
	InitializeInstancesIfNeeded();
	if (WeaponDefinitions.Num() > 0)
	{
		EquipSlot(FMath::Clamp(StartingSlotIndex, 0, WeaponDefinitions.Num() - 1));
	}
}

void UBVWeaponComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearActionTimers();
	for (TWeakObjectPtr<ABVImpactFlashActor>& Fx : ImpactFlashPool)
	{
		if (ABVImpactFlashActor* FxActor = Fx.Get())
		{
			FxActor->Destroy();
		}
	}
	ImpactFlashPool.Reset();
	if (::IsValid(CurrentWeaponActor.Get()))
	{
		CurrentWeaponActor->Destroy();
		CurrentWeaponActor = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void UBVWeaponComponent::EnsureDefaultDefinitions()
{
	if (WeaponDefinitions.Num() > 0)
	{
		return;
	}

	// Phase 012 root-cause fix: prefer the real generated DA assets so the
	// player uses authored tuning (DA_VXR4 primary, DA_P17 secondary) even
	// when the Blueprint loadout array is empty. Transient definitions are
	// only a development fallback for a missing asset, never the norm.
	UBVWeaponDefinition* RifleAsset = LoadObject<UBVWeaponDefinition>(nullptr,
		TEXT("/Game/BlackVeil/Weapons/Definitions/DA_VXR4.DA_VXR4"));
	UBVWeaponDefinition* PistolAsset = LoadObject<UBVWeaponDefinition>(nullptr,
		TEXT("/Game/BlackVeil/Weapons/Definitions/DA_P17.DA_P17"));
	if (RifleAsset)
	{
		WeaponDefinitions.Add(RifleAsset);
	}
	if (PistolAsset)
	{
		WeaponDefinitions.Add(PistolAsset);
	}
	if (WeaponDefinitions.Num() == 2)
	{
		UE_LOG(LogBVWeapons, Log, TEXT("BV weapon component using real DA assets: DA_VXR4 (slot 0), DA_P17 (slot 1). Assign WeaponDefinitions in the editor to customise the loadout."));
		return;
	}

	UE_LOG(LogBVWeapons, Warning, TEXT("BV weapon component: DA_VXR4/DA_P17 assets not found (rifle=%s pistol=%s); creating transient lab definitions for missing slots only."),
		RifleAsset ? TEXT("ok") : TEXT("MISSING"), PistolAsset ? TEXT("ok") : TEXT("MISSING"));

	if (!RifleAsset)
	{
		UBVWeaponDefinition* Rifle = NewObject<UBVWeaponDefinition>(this, TEXT("BV_Default_VXR4"));
		Rifle->WeaponId = TEXT("VXR-4");
		Rifle->DisplayName = FText::FromString(TEXT("VXR-4"));
		Rifle->Category = EBVWeaponCategory::AssaultRifle;
		Rifle->MagazineSize = 30;
		Rifle->StartingReserveAmmo = 120;
		Rifle->RoundsPerMinute = 700.0f;
		Rifle->ReloadDurationSeconds = 1.6f;
		Rifle->EmptyReloadDurationSeconds = 2.1f;
		Rifle->EquipDurationSeconds = 0.35f;
		Rifle->DefaultFireMode = EBVFireMode::FullAuto;
		Rifle->BaseSpreadDegrees = 1.2f;
		Rifle->NormalizedDamageIntensity = 0.55f;
		WeaponDefinitions.Add(Rifle);
	}

	if (!PistolAsset)
	{
		UBVWeaponDefinition* Pistol = NewObject<UBVWeaponDefinition>(this, TEXT("BV_Default_P17"));
		Pistol->WeaponId = TEXT("P-17");
		Pistol->DisplayName = FText::FromString(TEXT("P-17"));
		Pistol->Category = EBVWeaponCategory::Pistol;
		Pistol->MagazineSize = 17;
		Pistol->StartingReserveAmmo = 68;
		Pistol->RoundsPerMinute = 320.0f;
		Pistol->ReloadDurationSeconds = 1.1f;
		Pistol->EmptyReloadDurationSeconds = 1.4f;
		Pistol->EquipDurationSeconds = 0.25f;
		Pistol->DefaultFireMode = EBVFireMode::SemiAuto;
		Pistol->BaseSpreadDegrees = 2.0f;
		Pistol->NormalizedDamageIntensity = 0.45f;
		WeaponDefinitions.Add(Pistol);
	}
}

void UBVWeaponComponent::InitializeInstancesIfNeeded()
{
	if (bInstancesInitialized)
	{
		return;
	}
	bInstancesInitialized = true;

	UBVInventoryComponent* Inventory = GetInventory();
	for (UBVWeaponDefinition* Definition : WeaponDefinitions)
	{
		if (!Definition || Definition->WeaponId.IsNone())
		{
			continue;
		}
		FBVWeaponInstanceState& Instance = WeaponInstances.FindOrAdd(Definition->WeaponId);
		if (!Instance.bInitialized)
		{
			Instance.WeaponId = Definition->WeaponId;
			Instance.MagazineAmmo = FMath::Max(0, Definition->MagazineSize);
			Instance.CurrentFireMode = Definition->DefaultFireMode;
			Instance.bFlashlightOn = false;
			Instance.bInitialized = true;
			if (Inventory && Inventory->GetItemCount(Definition->WeaponId) == 0)
			{
				Inventory->SetItemCount(Definition->WeaponId, FMath::Max(0, Definition->StartingReserveAmmo));
			}
		}
	}
}

UBVInventoryComponent* UBVWeaponComponent::GetInventory() const
{
	AActor* Owner = GetOwner();
	return Owner ? Owner->FindComponentByClass<UBVInventoryComponent>() : nullptr;
}

UBVWeaponDefinition* UBVWeaponComponent::GetDefinitionForSlot(int32 SlotIndex) const
{
	if (!WeaponDefinitions.IsValidIndex(SlotIndex))
	{
		return nullptr;
	}
	return WeaponDefinitions[SlotIndex];
}

FBVWeaponInstanceState* UBVWeaponComponent::GetCurrentInstance()
{
	if (!CurrentDefinition.IsValid())
	{
		return nullptr;
	}
	return WeaponInstances.Find(CurrentDefinition->WeaponId);
}

const FBVWeaponInstanceState* UBVWeaponComponent::GetCurrentInstance() const
{
	if (!CurrentDefinition.IsValid())
	{
		return nullptr;
	}
	return WeaponInstances.Find(CurrentDefinition->WeaponId);
}

void UBVWeaponComponent::SetWeaponState(EBVWeaponState NewState)
{
	if (WeaponState == NewState)
	{
		return;
	}
	WeaponState = NewState;
	OnWeaponStateChanged.Broadcast(NewState);
}

void UBVWeaponComponent::ClearActionTimers()
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		Timers.ClearTimer(ReloadTimerHandle);
		Timers.ClearTimer(EquipTimerHandle);
		Timers.ClearTimer(InspectTimerHandle);
		Timers.ClearTimer(BlockedStateTimerHandle);
	}
}

bool UBVWeaponComponent::EquipSlot(int32 SlotIndex)
{
	EnsureDefaultDefinitions();
	InitializeInstancesIfNeeded();

	UBVWeaponDefinition* Definition = GetDefinitionForSlot(SlotIndex);
	if (!Definition || Definition->WeaponId.IsNone())
	{
		UE_LOG(LogBVWeapons, Warning, TEXT("BV EquipSlot(%d) refused: no valid definition."), SlotIndex);
		return false;
	}

	ClearActionTimers();
	bTriggerHeld = false;

	if (::IsValid(CurrentWeaponActor.Get()))
	{
		CurrentWeaponActor->Destroy();
		CurrentWeaponActor = nullptr;
	}

	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Owner;
	SpawnParams.Instigator = Cast<APawn>(Owner);
	CurrentWeaponActor = World->SpawnActor<ABVWeaponBase>(ABVWeaponBase::StaticClass(), Owner->GetActorLocation(), Owner->GetActorRotation(), SpawnParams);
	if (!::IsValid(CurrentWeaponActor.Get()))
	{
		CurrentSlotIndex = INDEX_NONE;
		CurrentDefinition = nullptr;
		SetWeaponState(EBVWeaponState::Unequipped);
		return false;
	}

	CurrentWeaponActor->SetWeaponDefinition(Definition);

	// Attach: camera viewmodel for the local player, capsule-mounted for AI pawns.
	bAttachedToCamera = false;
	UCameraComponent* Camera = Owner->FindComponentByClass<UCameraComponent>();
	const APawn* OwnerPawn = Cast<APawn>(Owner);
	const bool bIsLocalPlayer = OwnerPawn && Cast<APlayerController>(OwnerPawn->GetController()) != nullptr;
	if (Camera && bIsLocalPlayer)
	{
		CurrentWeaponActor->AttachToComponent(Camera, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		CurrentWeaponActor->SetActorRelativeLocation(Definition->ViewmodelLocation);
		CurrentWeaponActor->SetActorRelativeRotation(Definition->ViewmodelRotation);
		bAttachedToCamera = true;
	}
	else if (ACharacter* OwnerChar = Cast<ACharacter>(Owner))
	{
		CurrentWeaponActor->AttachToComponent(OwnerChar->GetCapsuleComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		CurrentWeaponActor->SetActorRelativeLocation(FVector(28.0f, 22.0f, 12.0f));
		CurrentWeaponActor->SetActorRelativeRotation(FRotator::ZeroRotator);
	}

	CurrentSlotIndex = SlotIndex;
	CurrentDefinition = Definition;

	if (FBVWeaponInstanceState* Instance = GetCurrentInstance())
	{
		CurrentWeaponActor->SetFlashlightEnabled(Instance->bFlashlightOn);
	}
	else
	{
		CurrentWeaponActor->SetFlashlightEnabled(false);
	}

	RecoilPitchDegrees = 0.0f;
	RecoilPitchVelocity = 0.0f;
	RecoilOffset = FVector::ZeroVector;
	RecoilVelocity = FVector::ZeroVector;
	SwayOffset = FVector::ZeroVector;
	bHasLastControlRotation = false;

	if (Definition->EquipDurationSeconds > 0.01f && World)
	{
		SetWeaponState(EBVWeaponState::Equipping);
		World->GetTimerManager().SetTimer(EquipTimerHandle, this, &UBVWeaponComponent::FinishEquip, Definition->EquipDurationSeconds, false);
	}
	else
	{
		SetWeaponState(bAimingInput ? EBVWeaponState::Aiming : EBVWeaponState::Idle);
	}

	OnWeaponEquipped.Broadcast(Definition->WeaponId, Definition->DisplayName);
	BroadcastAmmo();
	UE_LOG(LogBVWeapons, Log, TEXT("BV equipped %s (slot %d)."), *Definition->WeaponId.ToString(), SlotIndex);
	return true;
}

bool UBVWeaponComponent::EquipById(FName WeaponId)
{
	EnsureDefaultDefinitions();
	for (int32 Index = 0; Index < WeaponDefinitions.Num(); ++Index)
	{
		if (WeaponDefinitions[Index] && WeaponDefinitions[Index]->WeaponId == WeaponId)
		{
			return EquipSlot(Index);
		}
	}
	return false;
}

void UBVWeaponComponent::CycleNextWeapon()
{
	if (WeaponDefinitions.Num() <= 1)
	{
		return;
	}
	const int32 Next = (CurrentSlotIndex == INDEX_NONE) ? 0 : ((CurrentSlotIndex + 1) % WeaponDefinitions.Num());
	EquipSlot(Next);
}

void UBVWeaponComponent::FinishEquip()
{
	if (WeaponState == EBVWeaponState::Equipping)
	{
		SetWeaponState(bAimingInput ? EBVWeaponState::Aiming : EBVWeaponState::Idle);
	}
}

void UBVWeaponComponent::SetAimingInput(bool bNewAiming)
{
	bAimingInput = bNewAiming;
	if (WeaponState == EBVWeaponState::Idle && bNewAiming)
	{
		SetWeaponState(EBVWeaponState::Aiming);
	}
	else if (WeaponState == EBVWeaponState::Aiming && !bNewAiming)
	{
		SetWeaponState(EBVWeaponState::Idle);
	}
	// Camera ADS is driven by the camera component reading its own aiming flag;
	// the player character mirrors this input there.
}

bool UBVWeaponComponent::CanFireInCurrentState() const
{
	return WeaponState == EBVWeaponState::Idle
		|| WeaponState == EBVWeaponState::Aiming
		|| WeaponState == EBVWeaponState::Firing;
}

void UBVWeaponComponent::OnTriggerPressed()
{
	bTriggerHeld = true;
	if (bFireDiagnosticsEnabled)
	{
		UE_LOG(LogBVWeapons, Log, TEXT("BV FIRE-DIAG trigger received: weapon=%s state=%d mode=%d mag=%d reserve=%d hasWeapon=%d canFire=%d"),
			*GetCurrentWeaponId().ToString(), (int32)WeaponState, (int32)GetCurrentFireMode(),
			GetMagazineAmmo(), GetReserveAmmo(), HasCurrentWeapon() ? 1 : 0, CanFireInCurrentState() ? 1 : 0);
	}
	if (!HasCurrentWeapon() || !CanFireInCurrentState())
	{
		if (bFireDiagnosticsEnabled)
		{
			UE_LOG(LogBVWeapons, Log, TEXT("BV FIRE-DIAG blocked at trigger: hasWeapon=%d state=%d (Unequipped=%d Equipping=%d Reloading=%d)."),
				HasCurrentWeapon() ? 1 : 0, (int32)WeaponState, (int32)EBVWeaponState::Unequipped,
				(int32)EBVWeaponState::Equipping, (int32)EBVWeaponState::Reloading);
		}
		return;
	}
	const EBVFireMode Mode = GetCurrentFireMode();
	if (Mode == EBVFireMode::Safe)
	{
		return;
	}
	// PlayerPawn camera direction is resolved inside ExecuteFire via the camera.
	FVector Origin = FVector::ZeroVector;
	FVector Direction = FVector::ForwardVector;
	if (UCameraComponent* Camera = GetOwner() ? GetOwner()->FindComponentByClass<UCameraComponent>() : nullptr)
	{
		Origin = Camera->GetComponentLocation();
		Direction = Camera->GetComponentRotation().Vector();
	}
	else if (AActor* Owner = GetOwner())
	{
		Origin = Owner->GetActorLocation() + FVector(0.0, 0.0, 70.0);
		Direction = Owner->GetActorForwardVector();
	}
	ExecuteFire(Origin, Direction);
}

void UBVWeaponComponent::OnTriggerReleased()
{
	bTriggerHeld = false;
}

EBVSurfaceType UBVWeaponComponent::ResolveSurfaceType(const FHitResult& Hit) const
{
	if (!Hit.GetComponent())
	{
		return EBVSurfaceType::Unknown;
	}
	struct FTagSurface { const TCHAR* Tag; EBVSurfaceType Surface; };
	static const FTagSurface TagMap[] = {
		{ TEXT("BV_Surface_Glass"), EBVSurfaceType::Glass },
		{ TEXT("BV_Surface_Wood"), EBVSurfaceType::Wood },
		{ TEXT("BV_Surface_Metal"), EBVSurfaceType::Metal },
		{ TEXT("BV_Surface_Concrete"), EBVSurfaceType::Concrete },
		{ TEXT("BV_Surface_Stone"), EBVSurfaceType::Stone },
		{ TEXT("BV_Surface_Dirt"), EBVSurfaceType::Dirt },
		{ TEXT("BV_Surface_Ceramic"), EBVSurfaceType::Ceramic },
		{ TEXT("BV_Surface_Fabric"), EBVSurfaceType::Fabric },
		{ TEXT("BV_Surface_Plastic"), EBVSurfaceType::Plastic },
		{ TEXT("BV_Surface_Water"), EBVSurfaceType::Water }
	};
	for (const FTagSurface& Entry : TagMap)
	{
		if (Hit.GetComponent()->ComponentHasTag(FName(Entry.Tag)))
		{
			return Entry.Surface;
		}
	}
	return EBVSurfaceType::Unknown;
}

float UBVWeaponComponent::GetCurrentSpreadDegrees() const
{
	if (!CurrentDefinition.IsValid())
	{
		return 5.0f;
	}
	float Spread = CurrentDefinition->BaseSpreadDegrees;
	if (bAimingInput)
	{
		Spread *= CurrentDefinition->AimSpreadMultiplier;
	}

	AActor* Owner = GetOwner();
	if (Owner)
	{
		const float Speed = Owner->GetVelocity().Size2D();
		if (Speed > 30.0f)
		{
			const float MoveFactor = FMath::Clamp(Speed / 400.0f, 0.0f, 1.0f);
			Spread *= FMath::Lerp(1.0f, CurrentDefinition->MoveSpreadMultiplier, MoveFactor);
		}
		if (const UBVMovementComponent* Movement = Cast<UBVMovementComponent>(Owner->FindComponentByClass<UCharacterMovementComponent>()))
		{
			const EBVGait Gait = Movement->GetCurrentGait();
			if (Gait == EBVGait::Crouch || Gait == EBVGait::Prone)
			{
				Spread *= 0.7f;
			}
			else if (Gait == EBVGait::Sprint)
			{
				Spread *= 1.8f;
			}
		}
		if (const UBVCharacterConditionComponent* Condition = Owner->FindComponentByClass<UBVCharacterConditionComponent>())
		{
			if (Condition->IsExhausted())
			{
				Spread *= 1.5f;
			}
		}
		if (const UBVLocalizedDamageComponent* Damage = Owner->FindComponentByClass<UBVLocalizedDamageComponent>())
		{
			if (!Damage->HasReliableGrip(false))
			{
				Spread *= 2.0f;
			}
		}
	}
	// HOTFIX 023D: recent-fire bloom widens spread briefly after each shot.
	Spread *= FMath::Lerp(1.0f, 2.2f, HeatBloom);
	return FMath::Max(0.05f, Spread);
}

bool UBVWeaponComponent::ExecuteFire(const FVector& Origin, const FVector& BaseDirection)
{
	UBVWeaponDefinition* Definition = CurrentDefinition.Get();
	FBVWeaponInstanceState* Instance = GetCurrentInstance();
	if (!Definition || !Instance || !CanFireInCurrentState())
	{
		return false;
	}
	if (GetCurrentFireMode() == EBVFireMode::Safe)
	{
		return false;
	}

	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return false;
	}
	if (const UBVLocalizedDamageComponent* Damage = Owner->FindComponentByClass<UBVLocalizedDamageComponent>())
	{
		if (!Damage->CanUseArm(false))
		{
			UE_LOG(LogBVWeapons, Log, TEXT("BV fire refused: right arm function lost on %s."), *Owner->GetName());
			return false;
		}
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const float Now = World->GetTimeSeconds();
	if (Now < NextFireWorldTime)
	{
		return false;
	}

	const EBVWeaponState PreviousState = WeaponState;

	// Dry fire: explicit sound slot, no negative ammo, no state corruption.
	if (Instance->MagazineAmmo <= 0)
	{
		if (USoundBase* DrySound = ResolveSound(Definition->DryFireSound, TEXT("/Game/BlackVeil/Audio/S_BV_DryFire.S_BV_DryFire")))
		{
			const FVector SoundLocation = ::IsValid(CurrentWeaponActor.Get()) ? CurrentWeaponActor->GetMuzzleWorldLocation() : Origin;
			UGameplayStatics::PlaySoundAtLocation(this, DrySound, SoundLocation, FRotator::ZeroRotator, GetBVEffectsVolume(this));
		}
		if (bFireDiagnosticsEnabled)
		{
			UE_LOG(LogBVWeapons, Log, TEXT("BV FIRE-DIAG dry fire (empty magazine): weapon=%s reserve=%d."), *Definition->WeaponId.ToString(), GetReserveAmmo());
		}
		SetWeaponState(EBVWeaponState::Blocked);
		World->GetTimerManager().ClearTimer(BlockedStateTimerHandle);
		World->GetTimerManager().SetTimer(BlockedStateTimerHandle, this, &UBVWeaponComponent::FinishBlocked, 0.18f, false);
		return false;
	}

	NextFireWorldTime = Now + Definition->GetFireIntervalSeconds();

	const float SpreadRad = FMath::DegreesToRadians(GetCurrentSpreadDegrees());
	FRandomStream SpreadStream(FMath::RandRange(0, MAX_int32) + ++FireEventCounter);
	const FVector FireDirection = SpreadStream.VRandCone(BaseDirection.GetSafeNormal(), SpreadRad);

	const int32 AmmoBefore = Instance->MagazineAmmo;
	const bool bTraceConsumedAmmo = PerformTraceFire(Origin, FireDirection);
	if (bTraceConsumedAmmo)
	{
		Instance->MagazineAmmo = FMath::Max(0, Instance->MagazineAmmo - 1);
		BroadcastAmmo();

		const FVector MuzzleLocation = ::IsValid(CurrentWeaponActor.Get()) ? CurrentWeaponActor->GetMuzzleWorldLocation() : Origin;
		const TCHAR* FireFallback = (Definition->Category == EBVWeaponCategory::Pistol)
			? TEXT("/Game/BlackVeil/Audio/S_BV_PistolFire.S_BV_PistolFire")
			: TEXT("/Game/BlackVeil/Audio/S_BV_RifleFire.S_BV_RifleFire");
		if (USoundBase* FireSound = ResolveSound(Definition->FireSound, FireFallback))
		{
			UGameplayStatics::PlaySoundAtLocation(this, FireSound, MuzzleLocation, FRotator::ZeroRotator, GetBVEffectsVolume(this), FMath::RandRange(0.95f, 1.05f));
		}
		else if (bFireDiagnosticsEnabled)
		{
			UE_LOG(LogBVWeapons, Warning, TEXT("BV FIRE-DIAG shot accepted but NO fire sound resolved (definition slot empty and fallback asset missing)."));
		}
		if (::IsValid(CurrentWeaponActor.Get()))
		{
			CurrentWeaponActor->PlayMuzzleFlash();
		}
		HeatBloom = FMath::Min(1.0f, HeatBloom + 0.38f); // HOTFIX 023D
		OnWeaponFiredNative.Broadcast(Definition->WeaponId, MuzzleLocation);
		ApplyRecoil();
		if (bFireDiagnosticsEnabled)
		{
			UE_LOG(LogBVWeapons, Log, TEXT("BV FIRE-DIAG shot CONFIRMED: weapon=%s ammo %d -> %d (reserve %d)."),
				*Definition->WeaponId.ToString(), AmmoBefore, Instance->MagazineAmmo, GetReserveAmmo());
		}
	}
	else if (bFireDiagnosticsEnabled)
	{
		UE_LOG(LogBVWeapons, Log, TEXT("BV FIRE-DIAG trace did not consume ammo (blocked by close geometry or invalid trace)."));
	}

	// PerformTraceFire may have entered the Blocked state (close geometry):
	// keep it until FinishBlocked runs instead of overwriting it here.
	if (WeaponState == EBVWeaponState::Blocked)
	{
		return bTraceConsumedAmmo;
	}

	SetWeaponState(PreviousState == EBVWeaponState::Firing ? PreviousState : (bAimingInput ? EBVWeaponState::Aiming : EBVWeaponState::Idle));
	return bTraceConsumedAmmo;
}

bool UBVWeaponComponent::PerformTraceFire(const FVector& Origin, const FVector& Direction)
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner || !CurrentDefinition.IsValid())
	{
		return false;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BVWeaponFire), false);
	Params.AddIgnoredActor(Owner);
	if (::IsValid(CurrentWeaponActor.Get()))
	{
		Params.AddIgnoredActor(CurrentWeaponActor.Get());
	}

	const FVector Start = Origin + Direction * 5.0f;
	const FVector End = Origin + Direction * 12000.0f;
	FHitResult Hit;
	const bool bHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);

	if (bFireDiagnosticsEnabled)
	{
		DrawDebugLine(World, Start, bHit ? Hit.ImpactPoint : End, bHit ? FColor::Yellow : FColor::Silver, false, 1.5f);
	}

	if (!bHit)
	{
		if (bFireDiagnosticsEnabled)
		{
			UE_LOG(LogBVWeapons, Log, TEXT("BV FIRE-DIAG trace miss (round spent into air)."));
		}
		return true; // Round spent into the air; ammo is consumed by the caller.
	}

	AActor* HitActor = Hit.GetActor();
	const bool bIsDamageable = HitActor && HitActor->GetClass()->ImplementsInterface(UBVDamageableInterface::StaticClass());
	const float Distance = (Hit.ImpactPoint - Origin).Size();

	// A wall between camera and weapon must block the shot: no free kills through walls.
	if (Distance < 30.0f && !bIsDamageable)
	{
		UE_LOG(LogBVWeapons, Verbose, TEXT("BV shot blocked by close geometry at %.1f cm."), Distance);
		SetWeaponState(EBVWeaponState::Blocked);
		if (UWorld* W = GetWorld())
		{
			W->GetTimerManager().ClearTimer(BlockedStateTimerHandle);
			W->GetTimerManager().SetTimer(BlockedStateTimerHandle, this, &UBVWeaponComponent::FinishBlocked, 0.18f, false);
		}
		return false;
	}

	const EBVSurfaceType Surface = ResolveSurfaceType(Hit);

	if (bIsDamageable)
	{
		FBVHitInfo HitInfo;
		HitInfo.SourceActor = Owner;
		HitInfo.HitComponent = Hit.GetComponent();
		HitInfo.BoneName = Hit.BoneName;
		HitInfo.Region = EBVBodyRegion::Unknown; // Resolved by the victim's region profile.
		HitInfo.HitLocation = Hit.ImpactPoint;
		HitInfo.HitDirection = Direction;
		HitInfo.SurfaceNormal = Hit.ImpactNormal;
		HitInfo.Category = EBVHitCategory::Ballistic;
		HitInfo.Intensity = CurrentDefinition->NormalizedDamageIntensity;
		HitInfo.ReactionProfile = EBVRealismProfile::Tactical;
		if (const UBVLocalizedDamageComponent* VictimDamage = HitActor->FindComponentByClass<UBVLocalizedDamageComponent>())
		{
			HitInfo.ReactionProfile = VictimDamage->RealismProfile;
		}
		HitInfo.EventId = FireEventCounter;
		HitInfo.WeaponId = CurrentDefinition->WeaponId;
		HitInfo.SurfaceType = Surface;
		const EBVRegionState ResultingRegionState = IBVDamageableInterface::Execute_ApplyBVHit(HitActor, HitInfo);
		OnHitConfirmedNative.Broadcast(Hit.ImpactPoint); // HOTFIX 023D: HUD plays the 2D confirmation tick
		SpawnImpactFlash(Hit, Surface);
		if (bFireDiagnosticsEnabled)
		{
			UE_LOG(LogBVWeapons, Log, TEXT("BV FIRE-DIAG HIT character: actor=%s component=%s bone=%s regionResult=%d intensity=%.2f"),
				*HitActor->GetName(), Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("none"),
				*Hit.BoneName.ToString(), (int32)ResultingRegionState, HitInfo.Intensity);
		}
	}
	else
	{
		OnSurfaceImpact.Broadcast(Hit.ImpactPoint, Hit.ImpactNormal, Surface);
		SpawnImpactFlash(Hit, Surface);
		// HOTFIX 023B: surface-specific impact voice. Dedicated assets
		// (S_BV_ImpactMetal/Concrete/Wood/Glass) are used when present;
		// otherwise the general impact is pitch-shifted per surface.
		const TCHAR* SurfaceFallback = TEXT("/Game/BlackVeil/Audio/S_BV_ImpactGeneral.S_BV_ImpactGeneral");
		float SurfacePitch = 1.0f;
		switch (Surface)
		{
		case EBVSurfaceType::Metal:
			SurfaceFallback = TEXT("/Game/BlackVeil/Audio/S_BV_ImpactMetal.S_BV_ImpactMetal");
			SurfacePitch = 1.5f;
			break;
		case EBVSurfaceType::Concrete:
		case EBVSurfaceType::Stone:
			SurfaceFallback = TEXT("/Game/BlackVeil/Audio/S_BV_ImpactConcrete.S_BV_ImpactConcrete");
			SurfacePitch = 0.75f;
			break;
		case EBVSurfaceType::Wood:
			SurfaceFallback = TEXT("/Game/BlackVeil/Audio/S_BV_ImpactWood.S_BV_ImpactWood");
			SurfacePitch = 1.05f;
			break;
		case EBVSurfaceType::Glass:
			SurfaceFallback = TEXT("/Game/BlackVeil/Audio/S_BV_ImpactGlass.S_BV_ImpactGlass");
			SurfacePitch = 1.8f;
			break;
		default:
			break;
		}
		USoundBase* ImpactSound = ResolveSound(CurrentDefinition->ImpactSound, SurfaceFallback);
		if (!ImpactSound)
		{
			ImpactSound = ResolveSound(nullptr, TEXT("/Game/BlackVeil/Audio/S_BV_ImpactGeneral.S_BV_ImpactGeneral"));
		}
		if (ImpactSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, ImpactSound, Hit.ImpactPoint, FRotator::ZeroRotator, GetBVEffectsVolume(this), SurfacePitch);
		}
		if (bFireDiagnosticsEnabled)
		{
			UE_LOG(LogBVWeapons, Log, TEXT("BV FIRE-DIAG HIT surface: actor=%s component=%s surface=%d distance=%.0fcm"),
				HitActor ? *HitActor->GetName() : TEXT("none"),
				Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("none"),
				(int32)Surface, Distance);
		}
		if (Hit.GetComponent() && Hit.GetComponent()->IsSimulatingPhysics())
		{
			Hit.GetComponent()->AddImpulseAtLocation(
				Direction.GetClampedToMaxSize(1.0f) * CurrentDefinition->ImpactImpulseStrength,
				Hit.ImpactPoint,
				NAME_None);
		}
	}
	return true;
}

void UBVWeaponComponent::FinishBlocked()
{
	if (WeaponState == EBVWeaponState::Blocked)
	{
		SetWeaponState(bAimingInput ? EBVWeaponState::Aiming : EBVWeaponState::Idle);
	}
}

bool UBVWeaponComponent::StartReload()
{
	UBVWeaponDefinition* Definition = CurrentDefinition.Get();
	FBVWeaponInstanceState* Instance = GetCurrentInstance();
	if (!Definition || !Instance)
	{
		return false;
	}
	if (WeaponState == EBVWeaponState::Reloading || WeaponState == EBVWeaponState::Equipping || WeaponState == EBVWeaponState::Switching)
	{
		return false;
	}
	if (Instance->MagazineAmmo >= Definition->MagazineSize || GetReserveAmmo() <= 0)
	{
		return false;
	}

	ClearActionTimers();
	SetWeaponState(EBVWeaponState::Reloading);

	if (USoundBase* ReloadSound = ResolveSound(Definition->ReloadSound, TEXT("/Game/BlackVeil/Audio/S_BV_WeaponReload.S_BV_WeaponReload")))
	{
		const FVector SoundLocation = ::IsValid(CurrentWeaponActor.Get()) ? CurrentWeaponActor->GetMuzzleWorldLocation() : GetOwner()->GetActorLocation();
		UGameplayStatics::PlaySoundAtLocation(this, ReloadSound, SoundLocation, FRotator::ZeroRotator, GetBVEffectsVolume(this));
	}

	const float Duration = (Instance->MagazineAmmo <= 0) ? Definition->EmptyReloadDurationSeconds : Definition->ReloadDurationSeconds;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(ReloadTimerHandle, this, &UBVWeaponComponent::FinishReload, FMath::Max(0.05f, Duration), false);
	}
	return true;
}

void UBVWeaponComponent::FinishReload()
{
	UBVWeaponDefinition* Definition = CurrentDefinition.Get();
	FBVWeaponInstanceState* Instance = GetCurrentInstance();
	if (Definition && Instance)
	{
		const int32 Needed = FMath::Max(0, Definition->MagazineSize - Instance->MagazineAmmo);
		const int32 Reserve = GetReserveAmmo();
		const int32 Transfer = FMath::Min(Needed, Reserve);
		if (Transfer > 0)
		{
			Instance->MagazineAmmo += Transfer;
			if (UBVInventoryComponent* Inventory = GetInventory())
			{
				Inventory->SetItemCount(Definition->WeaponId, Reserve - Transfer);
			}
		}
	}
	SetWeaponState(bAimingInput ? EBVWeaponState::Aiming : EBVWeaponState::Idle);
	BroadcastAmmo();
}

void UBVWeaponComponent::InspectWeapon()
{
	if (!HasCurrentWeapon() || WeaponState == EBVWeaponState::Reloading || WeaponState == EBVWeaponState::Equipping)
	{
		return;
	}
	ClearActionTimers();
	SetWeaponState(EBVWeaponState::Inspecting);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(InspectTimerHandle, this, &UBVWeaponComponent::FinishInspect, 1.4f, false);
	}
}

void UBVWeaponComponent::FinishInspect()
{
	if (WeaponState == EBVWeaponState::Inspecting)
	{
		SetWeaponState(bAimingInput ? EBVWeaponState::Aiming : EBVWeaponState::Idle);
	}
}

void UBVWeaponComponent::CycleFireMode()
{
	UBVWeaponDefinition* Definition = CurrentDefinition.Get();
	FBVWeaponInstanceState* Instance = GetCurrentInstance();
	if (!Definition || !Instance)
	{
		return;
	}
	TArray<EBVFireMode> Modes;
	Modes.Add(EBVFireMode::Safe);
	if (Definition->bSupportsSemi)
	{
		Modes.Add(EBVFireMode::SemiAuto);
	}
	if (Definition->bSupportsAuto)
	{
		Modes.Add(EBVFireMode::FullAuto);
	}
	const int32 CurrentIndex = Modes.IndexOfByKey(Instance->CurrentFireMode);
	const int32 NextIndex = (CurrentIndex == INDEX_NONE) ? 0 : ((CurrentIndex + 1) % Modes.Num());
	Instance->CurrentFireMode = Modes[NextIndex];
	OnFireModeChanged.Broadcast(Instance->CurrentFireMode);
}

EBVFireMode UBVWeaponComponent::GetCurrentFireMode() const
{
	const FBVWeaponInstanceState* Instance = GetCurrentInstance();
	return Instance ? Instance->CurrentFireMode : EBVFireMode::SemiAuto;
}

void UBVWeaponComponent::ToggleFlashlight()
{
	FBVWeaponInstanceState* Instance = GetCurrentInstance();
	if (!Instance || !::IsValid(CurrentWeaponActor.Get()))
	{
		return;
	}
	Instance->bFlashlightOn = !Instance->bFlashlightOn;
	CurrentWeaponActor->SetFlashlightEnabled(Instance->bFlashlightOn);
}

void UBVWeaponComponent::DropCurrentWeapon(bool bSimulateDrop)
{
	ClearActionTimers();
	bTriggerHeld = false;

	const FName DroppedId = GetCurrentWeaponId();
	if (::IsValid(CurrentWeaponActor.Get()))
	{
		if (bSimulateDrop)
		{
			CurrentWeaponActor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			CurrentWeaponActor->SetDroppedPhysicsEnabled(true);
			CurrentWeaponActor->SetOwner(nullptr);
		}
		else
		{
			CurrentWeaponActor->Destroy();
		}
		CurrentWeaponActor = nullptr;
	}

	CurrentSlotIndex = INDEX_NONE;
	CurrentDefinition = nullptr;
	SetWeaponState(EBVWeaponState::Unequipped);
	OnWeaponDroppedNative.Broadcast(DroppedId);
	BroadcastAmmo();
}

bool UBVWeaponComponent::FireAtPoint(const FVector& TargetPoint)
{
	if (!HasCurrentWeapon())
	{
		if (!EquipSlot(FMath::Clamp(StartingSlotIndex, 0, WeaponDefinitions.Num() - 1)))
		{
			return false;
		}
	}
	if (!CanFireInCurrentState() || GetCurrentFireMode() == EBVFireMode::Safe)
	{
		return false;
	}
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return false;
	}
	const FVector Origin = Owner->GetActorLocation() + FVector(0.0, 0.0, 70.0);
	const FVector Direction = (TargetPoint - Origin).GetSafeNormal();
	if (Direction.IsNearlyZero())
	{
		return false;
	}
	const bool bPreviousAiming = bAimingInput;
	bAimingInput = true;
	const bool bFired = ExecuteFire(Origin, Direction);
	bAimingInput = bPreviousAiming;
	return bFired;
}

int32 UBVWeaponComponent::GetMagazineSize() const
{
	return CurrentDefinition.IsValid() ? CurrentDefinition->MagazineSize : 0;
}

int32 UBVWeaponComponent::GetMagazineAmmo() const
{
	const FBVWeaponInstanceState* Instance = GetCurrentInstance();
	return Instance ? FMath::Max(0, Instance->MagazineAmmo) : 0;
}

int32 UBVWeaponComponent::GetReserveAmmo() const
{
	if (!CurrentDefinition.IsValid())
	{
		return 0;
	}
	UBVInventoryComponent* Inventory = GetInventory();
	return Inventory ? Inventory->GetItemCount(CurrentDefinition->WeaponId) : 0;
}

FName UBVWeaponComponent::GetCurrentWeaponId() const
{
	return CurrentDefinition.IsValid() ? CurrentDefinition->WeaponId : NAME_None;
}

void UBVWeaponComponent::BroadcastAmmo()
{
	OnAmmoChanged.Broadcast(GetMagazineAmmo(), GetReserveAmmo());
}

void UBVWeaponComponent::ApplyRecoil()
{
	if (!CurrentDefinition.IsValid())
	{
		return;
	}
	RecoilVelocity.X -= CurrentDefinition->VisualRecoilBackCentimeters * 14.0f;
	RecoilOffset.X -= CurrentDefinition->VisualRecoilBackCentimeters * 0.35f;
	RecoilPitchVelocity += CurrentDefinition->VisualRecoilPitchDegrees * 26.0f;
}

void UBVWeaponComponent::UpdateViewmodelTransform(float DeltaTime)
{
	if (!bAttachedToCamera || !::IsValid(CurrentWeaponActor.Get()) || !CurrentDefinition.IsValid())
	{
		return;
	}

	// Recoil spring (visual only).
	RecoilVelocity += (-RecoilOffset * 140.0f - RecoilVelocity * 16.0f) * DeltaTime;
	RecoilOffset += RecoilVelocity * DeltaTime;
	RecoilOffset = RecoilOffset.GetClampedToMaxSize(6.0f);
	RecoilPitchVelocity += (-RecoilPitchDegrees * 150.0f - RecoilPitchVelocity * 15.0f) * DeltaTime;
	RecoilPitchDegrees += RecoilPitchVelocity * DeltaTime;
	RecoilPitchDegrees = FMath::Clamp(RecoilPitchDegrees, -4.0f, 6.0f);

	// Look-delta sway (visual only).
	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (OwnerPawn && OwnerPawn->GetController())
	{
		const FRotator ControlRotation = OwnerPawn->GetController()->GetControlRotation();
		if (bHasLastControlRotation)
		{
			const float YawDelta = FMath::FindDeltaAngleDegrees(LastControlRotation.Yaw, ControlRotation.Yaw);
			const float PitchDelta = FMath::FindDeltaAngleDegrees(LastControlRotation.Pitch, ControlRotation.Pitch);
			const FVector SwayTarget(
				0.0f,
				FMath::Clamp(-YawDelta * 0.06f, -2.0f, 2.0f),
				FMath::Clamp(PitchDelta * 0.06f, -2.0f, 2.0f));
			SwayOffset = FMath::VInterpTo(SwayOffset, SwayTarget, DeltaTime, 10.0f);
		}
		LastControlRotation = ControlRotation;
		bHasLastControlRotation = true;
	}
	SwayOffset = FMath::VInterpTo(SwayOffset, FVector::ZeroVector, DeltaTime, 6.0f);

	UBVWeaponDefinition* Definition = CurrentDefinition.Get();

	// HOTFIX 022: ADS recentres the viewmodel on the sight line
	// (sights at local Z +8 rifles / +5 pistols) and damps sway.
	AimBlendAmount = FMath::FInterpTo(AimBlendAmount, bAimingInput ? 1.0f : 0.0f, DeltaTime, 14.0f);
	const float SightLineZ = (Definition->Category == EBVWeaponCategory::Pistol) ? -5.0f : -8.0f;
	const FVector AdsLocation(Definition->ViewmodelLocation.X, 0.0f, SightLineZ);
	const FVector BaseLocation = FMath::Lerp(Definition->ViewmodelLocation, AdsLocation, AimBlendAmount);
	const FVector EffectiveSway = SwayOffset * (1.0f - 0.85f * AimBlendAmount);

	CurrentWeaponActor->SetActorRelativeLocation(BaseLocation + RecoilOffset + EffectiveSway);
	CurrentWeaponActor->SetActorRelativeRotation(Definition->ViewmodelRotation + FRotator(EffectiveSway.Z * 1.5f + RecoilPitchDegrees, EffectiveSway.Y * 1.5f, 0.0f));
}

void UBVWeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UpdateViewmodelTransform(DeltaTime);
	HeatBloom = FMath::Max(0.0f, HeatBloom - DeltaTime * 1.6f); // HOTFIX 023D: bloom decay

	if (bTriggerHeld && GetCurrentFireMode() == EBVFireMode::FullAuto && CanFireInCurrentState())
	{
		UWorld* World = GetWorld();
		if (World && World->GetTimeSeconds() >= NextFireWorldTime)
		{
			FVector Origin = FVector::ZeroVector;
			FVector Direction = FVector::ForwardVector;
			if (UCameraComponent* Camera = GetOwner() ? GetOwner()->FindComponentByClass<UCameraComponent>() : nullptr)
			{
				Origin = Camera->GetComponentLocation();
				Direction = Camera->GetComponentRotation().Vector();
			}
			else if (AActor* Owner = GetOwner())
			{
				Origin = Owner->GetActorLocation() + FVector(0.0, 0.0, 70.0);
				const APawn* OwnerPawn = Cast<APawn>(Owner);
				Direction = OwnerPawn ? OwnerPawn->GetActorForwardVector() : FVector::ForwardVector;
			}
			ExecuteFire(Origin, Direction);
		}
	}
}

FText UBVWeaponComponent::GetCurrentDisplayName() const
{
	return CurrentDefinition.IsValid() ? CurrentDefinition->DisplayName : FText::GetEmpty();
}

void UBVWeaponComponent::SetFireDiagnosticsEnabled(bool bEnabled)
{
	bFireDiagnosticsEnabled = bEnabled;
	UE_LOG(LogBVWeapons, Log, TEXT("BV fire diagnostics %s (verbosa por disparo; desactivar en juego normal)."), bEnabled ? TEXT("ON") : TEXT("OFF"));
}

USoundBase* UBVWeaponComponent::ResolveSound(const TSoftObjectPtr<USoundBase>& SoftSound, const TCHAR* FallbackPath) const
{
	if (USoundBase* Sound = SoftSound.LoadSynchronous())
	{
		return Sound;
	}
	if (FallbackPath && FallbackPath[0] != TCHAR(0))
	{
		return LoadObject<USoundBase>(nullptr, FallbackPath);
	}
	return nullptr;
}

void UBVWeaponComponent::SpawnImpactFlash(const FHitResult& Hit, EBVSurfaceType Surface)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	ABVImpactFlashActor* FxActor = nullptr;
	if (ImpactFlashPool.Num() < 16)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		FxActor = World->SpawnActor<ABVImpactFlashActor>(ABVImpactFlashActor::StaticClass(), Hit.ImpactPoint, FRotator::ZeroRotator, SpawnParams);
		if (FxActor)
		{
			ImpactFlashPool.Add(FxActor);
		}
	}
	if (!FxActor && ImpactFlashPool.Num() > 0)
	{
		NextImpactFlashIndex = NextImpactFlashIndex % ImpactFlashPool.Num();
		FxActor = ImpactFlashPool[NextImpactFlashIndex].Get();
		++NextImpactFlashIndex;
	}
	if (FxActor)
	{
		FxActor->PlayImpactFlash(Hit.ImpactPoint, Hit.ImpactNormal, Surface);
	}
}
