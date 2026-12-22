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
#include "Data/BVWeaponDataSubsystem.h" // U2
#include "Weapons/BVThrowableActor.h" // U2
#include "Weapons/BVBallistics.h" // U2
#include "Camera/BVCameraComponent.h" // U2: ADS overrides
#include "Engine/GameInstance.h" // U2: GetSubsystem<>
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

	// U2: JSON-first loadout. When Content/BlackVeil/Data/Weapons/*.json
	// loaded in the data subsystem, build transient definitions from the
	// full tactical roster (8 firearms + knife + frag + smoke = 11 entries;
	// the "10 tactical weapons" request maps to the roster without dropping
	// any entry). Blueprint-assigned definitions keep priority, and the
	// legacy DA_VXR4/DA_P17 lab assets remain the fallback when the JSON
	// data is unavailable (e.g. packaged build without the data files).
	if (UBVWeaponDataSubsystem* DataSubsystem = GetDataSubsystem())
	{
		static const TCHAR* PreferredOrder[] = {
			TEXT("ak47"), TEXT("m4a1"), TEXT("mp5"), TEXT("m249"), TEXT("kar98"), TEXT("rem870"),
			TEXT("glock17"), TEXT("deagle"), TEXT("knife"), TEXT("frag"), TEXT("smoke")
		};
		for (const TCHAR* JsonId : PreferredOrder)
		{
			FBVWeaponData Data;
			if (DataSubsystem->FindWeaponData(FName(JsonId), Data))
			{
				if (UBVWeaponDefinition* Definition = CreateTransientDefinitionFromJson(Data))
				{
					WeaponDefinitions.Add(Definition);
				}
			}
		}
		if (WeaponDefinitions.Num() > 0)
		{
			UE_LOG(LogBVWeapons, Log, TEXT("BV weapon component built U2 JSON loadout: %d weapons (ak47, m4a1, mp5, m249, kar98, rem870, glock17, deagle, knife, frag, smoke). Assign WeaponDefinitions in the editor to override."), WeaponDefinitions.Num());
			return;
		}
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

UBVWeaponDataSubsystem* UBVWeaponComponent::GetDataSubsystem() const
{
	UWorld* World = GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UBVWeaponDataSubsystem>() : nullptr;
}

EBVWeaponCategory CategoryFromJsonClass(const FString& WeaponClass)
{
	if (WeaponClass == TEXT("smg")) return EBVWeaponCategory::SubmachineGun;
	if (WeaponClass == TEXT("shotgun")) return EBVWeaponCategory::Shotgun;
	if (WeaponClass == TEXT("pistol")) return EBVWeaponCategory::Pistol;
	if (WeaponClass == TEXT("sniper")) return EBVWeaponCategory::PrecisionRifle;
	if (WeaponClass == TEXT("lmg")) return EBVWeaponCategory::LightMachineGun;
	if (WeaponClass == TEXT("melee")) return EBVWeaponCategory::Melee;
	if (WeaponClass == TEXT("throwable")) return EBVWeaponCategory::Throwable;
	return EBVWeaponCategory::AssaultRifle;
}

UBVWeaponDefinition* UBVWeaponComponent::CreateTransientDefinitionFromJson(const FBVWeaponData& Data)
{
	UBVWeaponDefinition* Definition = NewObject<UBVWeaponDefinition>(this,
		*FString::Printf(TEXT("BV_Json_%s"), *Data.Id));
	Definition->WeaponId = FName(*Data.Id);
	Definition->WeaponDataId = FName(*Data.Id);
	Definition->DisplayName = FText::FromString(Data.DisplayName.IsEmpty() ? Data.Id : Data.DisplayName);
	Definition->Category = CategoryFromJsonClass(Data.WeaponClass);
	Definition->MagazineSize = Data.MagazineSize;
	// For throwables magazine.reserve is the carried count (frag 2, smoke 1).
	Definition->StartingReserveAmmo = Data.MagazineReserve;
	Definition->RoundsPerMinute = Data.Rpm;
	Definition->ReloadDurationSeconds = (Data.ReloadTactical > 0.f) ? Data.ReloadTactical : 1.6f;
	Definition->EmptyReloadDurationSeconds = (Data.ReloadEmpty > 0.f) ? Data.ReloadEmpty : Definition->ReloadDurationSeconds;
	Definition->EquipDurationSeconds = (Data.EquipTime > 0.f) ? Data.EquipTime : 0.35f;
	Definition->AimTransitionSeconds = (Data.AdsTime > 0.f) ? Data.AdsTime : 0.18f;
	Definition->DefaultFireMode = MapJsonFireMode(Data.DefaultMode);
	Definition->bSupportsAuto = false;
	Definition->bSupportsSemi = false;
	for (const FString& Mode : Data.FireModes)
	{
		if (Mode == TEXT("auto")) Definition->bSupportsAuto = true;
		else if (Mode == TEXT("semi") || Mode == TEXT("bolt") || Mode == TEXT("pump") || Mode == TEXT("burst")) Definition->bSupportsSemi = true;
	}
	Definition->BaseSpreadDegrees = (Data.SpreadHipBase > 0.f) ? Data.SpreadHipBase : 1.2f;
	Definition->AimSpreadMultiplier = (Data.SpreadHipBase > 0.01f)
		? FMath::Clamp(Data.SpreadAdsBase / Data.SpreadHipBase, 0.02f, 2.0f) : 0.25f;
	Definition->MoveSpreadMultiplier = 2.2f;
	// Legacy intensity fallback (used only when there is no damage profile).
	Definition->NormalizedDamageIntensity = (Data.DamageProfile.Num() > 0)
		? FMath::Clamp(Data.DamageProfile[0].Dmg / 100.f, 0.05f, 1.0f) : 0.5f;
	Definition->BallisticsType = Data.BallisticsType.IsEmpty() ? FName(TEXT("hitscan")) : FName(*Data.BallisticsType);
	const bool bSpecial = (Definition->BallisticsType == TEXT("throwable") || Definition->BallisticsType == TEXT("melee"));
	Definition->Pellets = bSpecial ? 0 : FMath::Max(1, Data.Pellets);
	Definition->WeaponRangeMeters = Data.Range;
	Definition->VisualRecoilPitchDegrees = (Data.RecoilPattern.Num() > 0)
		? FMath::Clamp(Data.RecoilPattern[0].Y, 0.0f, 4.0f) : 0.8f;
	switch (Definition->Category)
	{
	case EBVWeaponCategory::Pistol: Definition->VisualRecoilBackCentimeters = 1.5f; break;
	case EBVWeaponCategory::Shotgun: Definition->VisualRecoilBackCentimeters = 3.5f; break;
	case EBVWeaponCategory::LightMachineGun: Definition->VisualRecoilBackCentimeters = 3.0f; break;
	case EBVWeaponCategory::PrecisionRifle: Definition->VisualRecoilBackCentimeters = 4.0f; break;
	case EBVWeaponCategory::Melee:
	case EBVWeaponCategory::Throwable: Definition->VisualRecoilBackCentimeters = 0.0f; break;
	default: Definition->VisualRecoilBackCentimeters = 2.5f; break;
	}
	return Definition;
}

bool UBVWeaponComponent::ResolveJsonDataForCurrentDefinition()
{
	bHasJsonData = false;
	CurrentWeaponData = FBVWeaponData();
	if (!CurrentDefinition.IsValid())
	{
		return false;
	}
	UBVWeaponDataSubsystem* Subsystem = GetDataSubsystem();
	if (!Subsystem)
	{
		return false;
	}
	const FName JsonId = CurrentDefinition->WeaponDataId.IsNone()
		? CurrentDefinition->WeaponId : CurrentDefinition->WeaponDataId;
	FBVWeaponData Data;
	if (Subsystem->FindWeaponData(JsonId, Data))
	{
		CurrentWeaponData = Data;
		bHasJsonData = true;
	}
	return bHasJsonData;
}

float UBVWeaponComponent::GetModValue(const TCHAR* ModKey, float DefaultValue) const
{
	if (const float* Found = AttachmentMods.Find(FString(ModKey)))
	{
		return *Found;
	}
	return DefaultValue;
}

void UBVWeaponComponent::RefreshDerivedStats()
{
	// Aggregate attachment multipliers (multiplicative per mod key).
	AttachmentMods.Reset();
	if (UBVWeaponDataSubsystem* Subsystem = GetDataSubsystem())
	{
		if (const FBVWeaponInstanceState* Instance = GetCurrentInstance())
		{
			for (const FName& AttachmentId : Instance->AttachedAttachmentIds)
			{
				FBVAttachmentData AttachmentData;
				if (Subsystem->FindAttachmentData(AttachmentId, AttachmentData))
				{
					for (const TPair<FString, float>& Mod : AttachmentData.Mods)
					{
						float& Accumulated = AttachmentMods.FindOrAdd(Mod.Key, 1.0f);
						Accumulated *= Mod.Value;
					}
				}
			}
		}
	}

	// Clamp the magazine to the attachment-scaled size.
	if (FBVWeaponInstanceState* Instance = GetCurrentInstance())
	{
		const int32 EffectiveSize = GetEffectiveMagazineSize();
		if (EffectiveSize > 0 && Instance->MagazineAmmo > EffectiveSize)
		{
			Instance->MagazineAmmo = EffectiveSize;
		}
	}

	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	// Camera ADS overrides from JSON (FOV + transition speed).
	if (UBVCameraComponent* BVCamera = Owner->FindComponentByClass<UBVCameraComponent>())
	{
		if (bHasJsonData && CurrentWeaponData.AdsFovMultiplier > 0.f)
		{
			const float AimFov = FMath::Clamp(
				BVCamera->BaseFieldOfView * CurrentWeaponData.AdsFovMultiplier * GetModValue(TEXT("fovMultiplier")),
				6.0f, 170.0f);
			const float Transition = (CurrentWeaponData.AdsTime > 0.f)
				? FMath::Clamp(2.5f / (CurrentWeaponData.AdsTime * GetModValue(TEXT("adsTimeMult"))), 2.0f, 25.0f)
				: -1.0f;
			BVCamera->SetAimOverrides(AimFov, Transition);
		}
		else
		{
			BVCamera->ClearAimOverrides();
		}
	}

	// Movement speed from JSON handling/ads numbers.
	if (UBVMovementComponent* Movement = Owner->FindComponentByClass<UBVMovementComponent>())
	{
		float Multiplier = 1.0f;
		if (bHasJsonData)
		{
			Multiplier = CurrentWeaponData.MoveSpeedMultiplier * GetModValue(TEXT("moveSpeedMult"));
			if (bAimingInput)
			{
				Multiplier *= CurrentWeaponData.AdsMoveSpeedMultiplier;
			}
		}
		Movement->SetWeaponMoveSpeedMultiplier(Multiplier);
	}

	ApplyAttachmentPresentation();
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
	ResolveJsonDataForCurrentDefinition();
	RefreshDerivedStats();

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
	// U2 state reset (no bloom/recoil/burst outlives a weapon switch).
	BloomDegrees = 0.0f;
	ConsecutiveShots = 0;
	BurstShotsRemaining = 0;
	bPerShellReload = false;
	bThrowableCooking = false;
	RecoilAccumPitchDeg = 0.0f;
	RecoilAccumYawDeg = 0.0f;
	bLastAimingForStats = bAimingInput;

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
	if (bNewAiming != bLastAimingForStats)
	{
		bLastAimingForStats = bNewAiming;
		if (bNewAiming)
		{
			AimStartWorldTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
		}
		else
		{
			AimStartWorldTime = -1.0f;
		}
		RefreshDerivedStats();
	}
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
	// U2: cookable throwable (frag) — holding the trigger burns fuse time;
	// the throw itself happens on release (OnTriggerReleased).
	if (IsCurrentThrowable() && bHasJsonData && CurrentWeaponData.bThrowableCookable)
	{
		bThrowableCooking = true;
		ThrowableCookStartWorldTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
		return;
	}
	// U2: burst weapons queue their burst; TickComponent spends the queue.
	if (Mode == EBVFireMode::Burst)
	{
		BurstShotsRemaining = FMath::Max(1, bHasJsonData ? CurrentWeaponData.BurstCount : 3);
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
	BurstShotsRemaining = 0;
	// U2: releasing a cooked throwable throws it with the remaining fuse.
	if (bThrowableCooking)
	{
		bThrowableCooking = false;
		const float CookSeconds = (GetWorld() ? GetWorld()->GetTimeSeconds() : ThrowableCookStartWorldTime)
			- ThrowableCookStartWorldTime;
		if (HasCurrentWeapon() && CanFireInCurrentState() && GetCurrentFireMode() != EBVFireMode::Safe)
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
				Direction = Owner->GetActorForwardVector();
			}
			ExecuteFire(Origin, Direction, CookSeconds);
		}
	}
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

	AActor* Owner = GetOwner();
	const UBVMovementComponent* MovementComp = Owner
		? Cast<UBVMovementComponent>(Owner->FindComponentByClass<UCharacterMovementComponent>()) : nullptr;
	const EBVGait Gait = MovementComp ? MovementComp->GetCurrentGait() : EBVGait::Walk;

	// U2 JSON spread model (identical formula to the web build): hip<->ADS
	// lerp, moving/sprint/jump penalties, crouch/prone scaling, then bloom.
	// Attachment spreadAdsMult and sniper breath-hold tighten the ADS cone.
	if (bHasJsonData && !IsCurrentThrowable() && !IsCurrentMelee())
	{
		const float AdsAmount = bAttachedToCamera ? AimBlendAmount : (bAimingInput ? 1.0f : 0.0f);
		const float SpeedMps = Owner ? (Owner->GetVelocity().Size2D() / 100.0f) : 0.0f;
		const bool bGrounded = MovementComp ? MovementComp->IsMovingOnGround() : true;
		float Spread = FBVBallistics::ComputeSpreadDegrees(CurrentWeaponData, AdsAmount, SpeedMps,
			Gait == EBVGait::Sprint, bGrounded,
			Gait == EBVGait::Crouch, Gait == EBVGait::Prone, BloomDegrees);
		if (AdsAmount > 0.01f)
		{
			Spread *= FMath::Lerp(1.0f, GetModValue(TEXT("spreadAdsMult")), FMath::Clamp(AdsAmount, 0.0f, 1.0f));
			// Breath hold (scoped weapons): steady cone while the hold lasts.
			if (CurrentWeaponData.ZoomLevels.Num() > 0 && CurrentWeaponData.BreathHoldTime > 0.f
				&& AimStartWorldTime >= 0.0f)
			{
				if (const UWorld* World = GetWorld())
				{
					if (World->GetTimeSeconds() - AimStartWorldTime < CurrentWeaponData.BreathHoldTime)
					{
						Spread *= 0.35f;
					}
				}
			}
		}
		if (const UBVCharacterConditionComponent* Condition = Owner ? Owner->FindComponentByClass<UBVCharacterConditionComponent>() : nullptr)
		{
			if (Condition->IsExhausted())
			{
				Spread *= 1.5f;
			}
		}
		if (const UBVLocalizedDamageComponent* Damage = Owner ? Owner->FindComponentByClass<UBVLocalizedDamageComponent>() : nullptr)
		{
			if (!Damage->HasReliableGrip(false))
			{
				Spread *= 2.0f;
			}
		}
		return FMath::Max(0.005f, Spread);
	}

	// Legacy DA path (unchanged behaviour for VXR-4 / P-17 lab assets).
	float Spread = CurrentDefinition->BaseSpreadDegrees;
	if (bAimingInput)
	{
		Spread *= CurrentDefinition->AimSpreadMultiplier;
	}
	if (Owner)
	{
		const float Speed = Owner->GetVelocity().Size2D();
		if (Speed > 30.0f)
		{
			const float MoveFactor = FMath::Clamp(Speed / 400.0f, 0.0f, 1.0f);
			Spread *= FMath::Lerp(1.0f, CurrentDefinition->MoveSpreadMultiplier, MoveFactor);
		}
		if (MovementComp)
		{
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

bool UBVWeaponComponent::ExecuteFire(const FVector& Origin, const FVector& BaseDirection, float ThrowableCookSeconds)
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

	// U2: per-shell (shotgun tube) reloads are cancelable by firing — the
	// shells loaded so far stay in the tube, exactly like the web build.
	if (WeaponState == EBVWeaponState::Reloading && bPerShellReload)
	{
		World->GetTimerManager().ClearTimer(ReloadTimerHandle);
		bPerShellReload = false;
		SetWeaponState(bAimingInput ? EBVWeaponState::Aiming : EBVWeaponState::Idle);
	}

	// U2 specials: throwables and melee never touch the magazine model.
	if (IsCurrentThrowable())
	{
		if (!CanFireInCurrentState())
		{
			return false;
		}
		NextFireWorldTime = Now + 0.35f;
		const bool bThrown = ExecuteThrowableThrow(Origin, BaseDirection, ThrowableCookSeconds);
		SetWeaponState(bAimingInput ? EBVWeaponState::Aiming : EBVWeaponState::Idle);
		return bThrown;
	}
	if (IsCurrentMelee())
	{
		if (!CanFireInCurrentState())
		{
			return false;
		}
		const float SwingSeconds = bAimingInput
			? FMath::Max(0.05f, CurrentWeaponData.MeleeHeavyTime)
			: FMath::Max(0.05f, CurrentWeaponData.MeleeSwingTime);
		NextFireWorldTime = Now + SwingSeconds;
		const bool bSwung = ExecuteMeleeSwing(Origin, BaseDirection);
		SetWeaponState(bAimingInput ? EBVWeaponState::Aiming : EBVWeaponState::Idle);
		return bSwung;
	}

	// U2 sprint-to-fire raise delay (local player, JSON weapons only).
	if (bHasJsonData && CurrentWeaponData.SprintToFireTime > 0.0f)
	{
		const APawn* OwnerPawn = Cast<APawn>(Owner);
		if (OwnerPawn && Cast<APlayerController>(OwnerPawn->GetController())
			&& (Now - LastSprintEndWorldTime) < CurrentWeaponData.SprintToFireTime
			&& LastSprintEndWorldTime > -50.0f)
		{
			if (bFireDiagnosticsEnabled)
			{
				UE_LOG(LogBVWeapons, Log, TEXT("BV FIRE-DIAG sprint-to-fire raise delay (%.2fs of %.2fs)."),
					Now - LastSprintEndWorldTime, CurrentWeaponData.SprintToFireTime);
			}
			return false;
		}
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

	NextFireWorldTime = Now + GetEffectiveFireIntervalSeconds();

	// U2: pellets (shotgun) each get their own cone; one trigger pull still
	// consumes exactly one shell. Non-pellet weapons fire a single trace.
	const int32 PelletCount = bHasJsonData
		? FMath::Max(1, CurrentWeaponData.Pellets)
		: FMath::Max(1, Definition->Pellets);
	const float GeneralConeRad = FMath::DegreesToRadians(GetCurrentSpreadDegrees());
	float PelletConeRad = GeneralConeRad;
	if (bHasJsonData && PelletCount > 1)
	{
		const float PelletDegrees = bAimingInput ? CurrentWeaponData.PelletSpreadAds : CurrentWeaponData.PelletSpreadHip;
		if (PelletDegrees > 0.0f)
		{
			PelletConeRad = FMath::DegreesToRadians(PelletDegrees);
		}
	}

	const int32 AmmoBefore = Instance->MagazineAmmo;
	const int32 ShotIndex = ConsecutiveShots;
	int32 PelletsFired = 0;
	for (int32 PelletIndex = 0; PelletIndex < PelletCount; ++PelletIndex)
	{
		FRandomStream SpreadStream(FMath::RandRange(0, MAX_int32) + (++FireEventCounter) * 7 + PelletIndex * 131);
		const float ConeRad = (PelletCount > 1) ? PelletConeRad : GeneralConeRad;
		const FVector FireDirection = (ConeRad > 0.0001f)
			? SpreadStream.VRandCone(BaseDirection.GetSafeNormal(), ConeRad)
			: BaseDirection.GetSafeNormal();
		if (PerformTraceFire(Origin, FireDirection))
		{
			++PelletsFired;
		}
		else
		{
			break; // close-geometry block: no round spent
		}
	}
	const bool bTraceConsumedAmmo = PelletsFired > 0;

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
			// U2: suppressor volumeMult quiets the shot (hearing radius in JSON).
			const float VolumeMult = GetModValue(TEXT("volumeMult"));
			UGameplayStatics::PlaySoundAtLocation(this, FireSound, MuzzleLocation, FRotator::ZeroRotator,
				GetBVEffectsVolume(this) * VolumeMult, FMath::RandRange(0.95f, 1.05f));
		}
		else if (bFireDiagnosticsEnabled)
		{
			UE_LOG(LogBVWeapons, Warning, TEXT("BV FIRE-DIAG shot accepted but NO fire sound resolved (definition slot empty and fallback asset missing)."));
		}
		if (::IsValid(CurrentWeaponActor.Get()))
		{
			CurrentWeaponActor->PlayMuzzleFlash();
		}
		if (bHasJsonData)
		{
			BloomDegrees = FMath::Min(CurrentWeaponData.SpreadMaxBloom, BloomDegrees + CurrentWeaponData.SpreadPerShotBloom);
			ApplyCameraRecoilPattern(ShotIndex);
		}
		else
		{
			HeatBloom = FMath::Min(1.0f, HeatBloom + 0.38f); // HOTFIX 023D
		}
		++ConsecutiveShots;
		LastShotWorldTime = Now;
		if (GetCurrentFireMode() == EBVFireMode::Burst && BurstShotsRemaining > 0)
		{
			--BurstShotsRemaining;
		}
		OnWeaponFiredNative.Broadcast(Definition->WeaponId, MuzzleLocation);
		ApplyRecoil();
		if (bFireDiagnosticsEnabled)
		{
			UE_LOG(LogBVWeapons, Log, TEXT("BV FIRE-DIAG shot CONFIRMED: weapon=%s ammo %d -> %d (reserve %d, pellets %d)."),
				*Definition->WeaponId.ToString(), AmmoBefore, Instance->MagazineAmmo, GetReserveAmmo(), PelletsFired);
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
	// U2: per-weapon range from JSON ballistics (rangeMult from attachments).
	const FVector End = Origin + Direction * GetEffectiveRangeCm();
	FHitResult Hit;
	// U2: custom "Weapon" channel first (DefaultEngine.ini), with the legacy
	// Visibility channel as fallback for geometry profiles that ignore the
	// custom channel — a paying full-auto miss costs one extra trace.
	bool bHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_GameTraceChannel1, Params);
	if (!bHit)
	{
		bHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
	}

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
		HitInfo.ImpactPoint = Hit.ImpactPoint;
		HitInfo.HitDistance = Distance;
		if (bHasJsonData && CurrentWeaponData.DamageProfile.Num() > 0)
		{
			// U2: explicit damage from the JSON profile (distance falloff x
			// bone-zone multiplier), mapped onto the 0..1 intensity scale.
			const FString HitZoneStr = FBVBallistics::ResolveZoneFromBone(Hit.BoneName);
			HitInfo.HitZone = FName(*HitZoneStr);
			const float ExplicitDamage = FBVBallistics::DamageAtDistance(CurrentWeaponData.DamageProfile, Distance / 100.0f)
				* FBVBallistics::ZoneMultiplier(CurrentWeaponData, HitZoneStr);
			HitInfo.Intensity = FBVBallistics::IntensityFromDamage(ExplicitDamage);
			HitInfo.bUseExplicitDamage = true;
		}
		else
		{
			HitInfo.HitZone = FName(*FBVBallistics::ResolveZoneFromBone(Hit.BoneName));
		}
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
	if (IsCurrentThrowable() || IsCurrentMelee())
	{
		return false; // no magazine to reload (U2 specials)
	}
	const int32 EffectiveSize = GetEffectiveMagazineSize();
	if (Instance->MagazineAmmo >= EffectiveSize || GetReserveAmmo() <= 0)
	{
		return false;
	}

	ClearActionTimers();
	bPerShellReload = false;
	SetWeaponState(EBVWeaponState::Reloading);

	if (USoundBase* ReloadSound = ResolveSound(Definition->ReloadSound, TEXT("/Game/BlackVeil/Audio/S_BV_WeaponReload.S_BV_WeaponReload")))
	{
		const FVector SoundLocation = ::IsValid(CurrentWeaponActor.Get()) ? CurrentWeaponActor->GetMuzzleWorldLocation() : GetOwner()->GetActorLocation();
		UGameplayStatics::PlaySoundAtLocation(this, ReloadSound, SoundLocation, FRotator::ZeroRotator, GetBVEffectsVolume(this));
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return true;
	}

	// U2: shotgun tube reload — one shell per interval until full/empty,
	// cancelable by firing (see ExecuteFire).
	if (bHasJsonData && CurrentWeaponData.ReloadPerShell > 0.01f)
	{
		bPerShellReload = true;
		const float PerShell = FMath::Max(0.05f, CurrentWeaponData.ReloadPerShell * GetModValue(TEXT("reloadTimeMult")));
		World->GetTimerManager().SetTimer(ReloadTimerHandle, this, &UBVWeaponComponent::ContinuePerShellReload, PerShell, false);
		return true;
	}

	const float BaseDuration = (Instance->MagazineAmmo <= 0) ? Definition->EmptyReloadDurationSeconds : Definition->ReloadDurationSeconds;
	const float Duration = BaseDuration * GetModValue(TEXT("reloadTimeMult")); // U2: ext_mag slows reloads
	World->GetTimerManager().SetTimer(ReloadTimerHandle, this, &UBVWeaponComponent::FinishReload, FMath::Max(0.05f, Duration), false);
	return true;
}

void UBVWeaponComponent::FinishReload()
{
	UBVWeaponDefinition* Definition = CurrentDefinition.Get();
	FBVWeaponInstanceState* Instance = GetCurrentInstance();
	if (Definition && Instance)
	{
		const int32 Needed = FMath::Max(0, GetEffectiveMagazineSize() - Instance->MagazineAmmo); // U2: attachment-scaled size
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
		const float InspectDuration = (bHasJsonData && CurrentWeaponData.InspectDuration > 0.0f) ? CurrentWeaponData.InspectDuration : 1.4f; // U2
		World->GetTimerManager().SetTimer(InspectTimerHandle, this, &UBVWeaponComponent::FinishInspect, InspectDuration, false);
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
	// U2: JSON mode list drives cycling (bolt/pump/throw/melee collapse to
	// SemiAuto internally; cadence comes from RPM/chamber time).
	TArray<EBVFireMode> Modes;
	Modes.Add(EBVFireMode::Safe);
	if (bHasJsonData)
	{
		for (const FString& Mode : CurrentWeaponData.FireModes)
		{
			const EBVFireMode Mapped = MapJsonFireMode(Mode);
			if (!Modes.Contains(Mapped))
			{
				Modes.Add(Mapped);
			}
		}
	}
	else
	{
		if (Definition->bSupportsSemi)
		{
			Modes.Add(EBVFireMode::SemiAuto);
		}
		if (Definition->bSupportsAuto)
		{
			Modes.Add(EBVFireMode::FullAuto);
		}
	}
	if (Modes.Num() <= 1)
	{
		return;
	}
	const int32 CurrentIndex = Modes.IndexOfByKey(Instance->CurrentFireMode);
	const int32 NextIndex = (CurrentIndex == INDEX_NONE) ? 0 : ((CurrentIndex + 1) % Modes.Num());
	Instance->CurrentFireMode = Modes[NextIndex];
	BurstShotsRemaining = 0;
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
	return GetEffectiveMagazineSize();
}

int32 UBVWeaponComponent::GetEffectiveMagazineSize() const
{
	if (!CurrentDefinition.IsValid() || IsCurrentThrowable() || IsCurrentMelee())
	{
		return 0;
	}
	const float Mult = GetModValue(TEXT("magSizeMult"));
	return FMath::Max(1, FMath::RoundToInt(CurrentDefinition->MagazineSize * Mult));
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
	const float RecoilMult = GetModValue(TEXT("recoilMult")); // U2: attachments (foregrip/suppressor)
	RecoilVelocity.X -= CurrentDefinition->VisualRecoilBackCentimeters * 14.0f * RecoilMult;
	RecoilOffset.X -= CurrentDefinition->VisualRecoilBackCentimeters * 0.35f * RecoilMult;
	RecoilPitchVelocity += CurrentDefinition->VisualRecoilPitchDegrees * 26.0f * RecoilMult;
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

	// U2: JSON bloom recovery (deg/s) alongside the legacy HeatBloom decay.
	if (bHasJsonData)
	{
		const float Recovery = (CurrentWeaponData.SpreadBloomRecovery > 0.0f)
			? CurrentWeaponData.SpreadBloomRecovery : 4.0f;
		BloomDegrees = FMath::Max(0.0f, BloomDegrees - Recovery * DeltaTime);
	}
	HeatBloom = FMath::Max(0.0f, HeatBloom - DeltaTime * 1.6f); // HOTFIX 023D: bloom decay

	UpdateCameraRecoilRecovery(DeltaTime);

	UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.0f;

	// Aim-start clock (sniper breath hold) edge tracking.
	if (bAimingInput && AimStartWorldTime < 0.0f)
	{
		AimStartWorldTime = Now;
	}
	else if (!bAimingInput)
	{
		AimStartWorldTime = -1.0f;
	}

	// Sprint-exit edge for the JSON sprint-to-fire raise delay.
	bool bSprintingNow = false;
	if (const UBVMovementComponent* Movement = Cast<UBVMovementComponent>(GetOwner() ? GetOwner()->FindComponentByClass<UCharacterMovementComponent>() : nullptr))
	{
		bSprintingNow = (Movement->GetCurrentGait() == EBVGait::Sprint);
	}
	if (bWasSprintingForRaise && !bSprintingNow)
	{
		LastSprintEndWorldTime = Now;
	}
	bWasSprintingForRaise = bSprintingNow;

	// Automatic fire (FullAuto held trigger, queued Burst) at cadence.
	if (!World || Now < NextFireWorldTime || !CanFireInCurrentState())
	{
		return;
	}
	const EBVFireMode Mode = GetCurrentFireMode();
	const bool bAutoDue = bTriggerHeld && Mode == EBVFireMode::FullAuto;
	const bool bBurstDue = (Mode == EBVFireMode::Burst && BurstShotsRemaining > 0);
	if (!bAutoDue && !bBurstDue)
	{
		return;
	}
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

EBVFireMode UBVWeaponComponent::MapJsonFireMode(const FString& Mode) const
{
	if (Mode == TEXT("auto")) return EBVFireMode::FullAuto;
	if (Mode == TEXT("burst")) return EBVFireMode::Burst;
	if (Mode == TEXT("safe")) return EBVFireMode::Safe;
	return EBVFireMode::SemiAuto; // semi, bolt, pump, throw, melee
}

bool UBVWeaponComponent::GetCurrentWeaponData(FBVWeaponData& OutData) const
{
	if (!bHasJsonData)
	{
		return false;
	}
	OutData = CurrentWeaponData;
	return true;
}

bool UBVWeaponComponent::IsCurrentThrowable() const
{
	if (bHasJsonData)
	{
		return CurrentWeaponData.BallisticsType == TEXT("throwable");
	}
	return CurrentDefinition.IsValid() && CurrentDefinition->BallisticsType == TEXT("throwable");
}

bool UBVWeaponComponent::IsCurrentMelee() const
{
	if (bHasJsonData)
	{
		return CurrentWeaponData.BallisticsType == TEXT("melee");
	}
	return CurrentDefinition.IsValid() && CurrentDefinition->BallisticsType == TEXT("melee");
}

float UBVWeaponComponent::GetEffectiveRangeCm() const
{
	if (!CurrentDefinition.IsValid())
	{
		return 12000.0f;
	}
	float RangeCm = 0.0f;
	if (bHasJsonData && CurrentWeaponData.Range > 0.f)
	{
		RangeCm = CurrentWeaponData.Range * 100.f;
	}
	else if (CurrentDefinition->WeaponRangeMeters > 0.f)
	{
		RangeCm = CurrentDefinition->WeaponRangeMeters * 100.f;
	}
	if (RangeCm <= 0.f)
	{
		return 12000.0f; // legacy trace length
	}
	return RangeCm * GetModValue(TEXT("rangeMult"));
}

float UBVWeaponComponent::GetCurrentRangeMeters() const
{
	return GetEffectiveRangeCm() / 100.f;
}

float UBVWeaponComponent::GetEffectiveFireIntervalSeconds() const
{
	if (bHasJsonData)
	{
		return FBVBallistics::ShotIntervalSeconds(CurrentWeaponData);
	}
	return CurrentDefinition.IsValid() ? CurrentDefinition->GetFireIntervalSeconds() : 0.1f;
}

float UBVWeaponComponent::GetExplicitDamageAtDistance(float DistanceMeters, FName Zone) const
{
	if (!bHasJsonData)
	{
		return 0.f;
	}
	return FBVBallistics::DamageAtDistance(CurrentWeaponData.DamageProfile, DistanceMeters)
		* FBVBallistics::ZoneMultiplier(CurrentWeaponData, Zone.ToString());
}

bool UBVWeaponComponent::AttachAttachment(FName AttachmentId)
{
	FBVWeaponInstanceState* Instance = GetCurrentInstance();
	if (!Instance || !bHasJsonData || IsCurrentThrowable() || IsCurrentMelee())
	{
		return false;
	}
	UBVWeaponDataSubsystem* Subsystem = GetDataSubsystem();
	if (!Subsystem)
	{
		return false;
	}
	FBVAttachmentData AttachmentData;
	if (!Subsystem->FindAttachmentData(AttachmentId, AttachmentData))
	{
		UE_LOG(LogBVWeapons, Warning, TEXT("BV attach refused: unknown attachment '%s'."), *AttachmentId.ToString());
		return false;
	}
	if (CurrentWeaponData.AttachmentsAllowed.Num() > 0
		&& !CurrentWeaponData.AttachmentsAllowed.Contains(AttachmentId.ToString()))
	{
		UE_LOG(LogBVWeapons, Warning, TEXT("BV attach refused: %s does not allow attachment '%s'."),
			*GetCurrentWeaponId().ToString(), *AttachmentId.ToString());
		return false;
	}
	// One attachment per slot: drop any fitted part using the same slot.
	if (!AttachmentData.Slot.IsEmpty())
	{
		for (int32 i = Instance->AttachedAttachmentIds.Num() - 1; i >= 0; --i)
		{
			FBVAttachmentData Existing;
			if (Subsystem->FindAttachmentData(Instance->AttachedAttachmentIds[i], Existing)
				&& Existing.Slot == AttachmentData.Slot)
			{
				Instance->AttachedAttachmentIds.RemoveAt(i);
			}
		}
	}
	if (!Instance->AttachedAttachmentIds.Contains(AttachmentId))
	{
		Instance->AttachedAttachmentIds.Add(AttachmentId);
	}
	RefreshDerivedStats();
	BroadcastAmmo();
	UE_LOG(LogBVWeapons, Log, TEXT("BV attached %s (slot %s) to %s."),
		*AttachmentId.ToString(), *AttachmentData.Slot, *GetCurrentWeaponId().ToString());
	return true;
}

bool UBVWeaponComponent::DetachAttachment(FName AttachmentId)
{
	FBVWeaponInstanceState* Instance = GetCurrentInstance();
	if (!Instance || !Instance->AttachedAttachmentIds.Contains(AttachmentId))
	{
		return false;
	}
	Instance->AttachedAttachmentIds.Remove(AttachmentId);
	RefreshDerivedStats();
	BroadcastAmmo();
	return true;
}

TArray<FName> UBVWeaponComponent::GetAttachedAttachments() const
{
	if (const FBVWeaponInstanceState* Instance = GetCurrentInstance())
	{
		return Instance->AttachedAttachmentIds;
	}
	return TArray<FName>();
}

float UBVWeaponComponent::GetAttachmentMod(FName ModKey) const
{
	return GetModValue(*ModKey.ToString(), 1.0f);
}

void UBVWeaponComponent::ApplyAttachmentPresentation()
{
	if (!::IsValid(CurrentWeaponActor.Get()))
	{
		return;
	}
	bool bHasOptic = false;
	bool bHasScope = false;
	bool bHasForegrip = false;
	bool bHasSuppressor = false;
	if (const FBVWeaponInstanceState* Instance = GetCurrentInstance())
	{
		for (const FName& Id : Instance->AttachedAttachmentIds)
		{
			if (Id == TEXT("red_dot")) bHasOptic = true;
			else if (Id == TEXT("acog")) { bHasOptic = true; bHasScope = true; }
			else if (Id == TEXT("foregrip")) bHasForegrip = true;
			else if (Id == TEXT("suppressor")) bHasSuppressor = true;
		}
	}
	CurrentWeaponActor->SetAttachmentPresentation(bHasOptic, bHasScope, bHasForegrip, bHasSuppressor);
}

bool UBVWeaponComponent::ExecuteThrowableThrow(const FVector& Origin, const FVector& Direction, float CookSeconds)
{
	UBVWeaponDefinition* Definition = CurrentDefinition.Get();
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Definition || !Owner || !World || !bHasJsonData)
	{
		return false;
	}
	UBVInventoryComponent* Inventory = GetInventory();
	if (!Inventory || !Inventory->RemoveItem(Definition->WeaponId, 1))
	{
		if (USoundBase* DrySound = ResolveSound(Definition->DryFireSound, TEXT("/Game/BlackVeil/Audio/S_BV_DryFire.S_BV_DryFire")))
		{
			UGameplayStatics::PlaySoundAtLocation(this, DrySound, Origin, FRotator::ZeroRotator, GetBVEffectsVolume(this));
		}
		return false;
	}

	const float SpeedMps = bAimingInput
		? CurrentWeaponData.ThrowableThrowSpeedMax
		: (CurrentWeaponData.ThrowableThrowSpeedMin + CurrentWeaponData.ThrowableThrowSpeedMax) * 0.5f;
	const FVector SpawnLocation = Origin + Direction * 40.0f;
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Owner;
	SpawnParams.Instigator = Cast<APawn>(Owner);
	ABVThrowableActor* Throwable = World->SpawnActor<ABVThrowableActor>(ABVThrowableActor::StaticClass(),
		SpawnLocation, FRotator::ZeroRotator, SpawnParams);
	if (!Throwable)
	{
		Inventory->AddItem(Definition->WeaponId, 1); // never eat the round on a failed spawn
		return false;
	}
	// Cooking (frag only): holding the trigger burns fuse time before release.
	const float FuseOverride = CurrentWeaponData.bThrowableCookable
		? FMath::Max(0.05f, CurrentWeaponData.ThrowableFuseTime - CookSeconds) : 0.0f;
	Throwable->InitThrowable(CurrentWeaponData, Owner, FuseOverride);
	Throwable->BodyMesh->SetPhysicsLinearVelocity(Direction.GetSafeNormal() * SpeedMps * 100.0f);

	if (USoundBase* ThrowSound = ResolveSound(Definition->FireSound, nullptr))
	{
		UGameplayStatics::PlaySoundAtLocation(this, ThrowSound, SpawnLocation, FRotator::ZeroRotator, GetBVEffectsVolume(this));
	}
	OnWeaponFiredNative.Broadcast(Definition->WeaponId, SpawnLocation);
	BroadcastAmmo();
	return true;
}

bool UBVWeaponComponent::ExecuteMeleeSwing(const FVector& Origin, const FVector& Direction)
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner || !bHasJsonData || !CurrentDefinition.IsValid())
	{
		return false;
	}
	const FVector Dir = Direction.GetSafeNormal();
	const bool bHeavy = bAimingInput; // aiming = heavy attack (documented U2 mapping)
	const float RangeCm = FMath::Max(50.f, CurrentWeaponData.MeleeRangeM * 100.f);
	const FVector Center = Origin + Dir * (RangeCm * 0.6f);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BVMeleeSwing), false);
	Params.AddIgnoredActor(Owner);
	if (::IsValid(CurrentWeaponActor.Get()))
	{
		Params.AddIgnoredActor(CurrentWeaponActor.Get());
	}
	TArray<FHitResult> Overlaps;
	World->OverlapMultiByChannel(Overlaps, Center, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeSphere(RangeCm * 0.7f), Params);

	const float MinDot = FMath::Cos(FMath::DegreesToRadians(CurrentWeaponData.MeleeArcDeg * 0.5f));
	const float BackstabDot = FMath::Cos(FMath::DegreesToRadians(CurrentWeaponData.MeleeBackstabAngleDeg));
	static int32 MeleeEventCounter = 0;
	bool bHitAny = false;
	TSet<TObjectPtr<AActor>> Processed;

	for (const FHitResult& Overlap : Overlaps)
	{
		AActor* Victim = Overlap.GetActor();
		if (!Victim || Processed.Contains(Victim))
		{
			continue;
		}
		Processed.Add(Victim);
		if (!Victim->GetClass()->ImplementsInterface(UBVDamageableInterface::StaticClass()))
		{
			continue;
		}
		const FVector VictimCenter = Overlap.GetComponent()
			? Overlap.GetComponent()->Bounds.GetBoxCenter()
			: Victim->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f);
		const FVector ToVictim = VictimCenter - Origin;
		const float DistanceCm = ToVictim.Size();
		if (DistanceCm < KINDA_SMALL_NUMBER || DistanceCm > RangeCm + 60.f)
		{
			continue;
		}
		const FVector ToVictimDir = ToVictim / DistanceCm;
		if (ToVictimDir.DotProduct(Dir) < MinDot)
		{
			continue; // outside the swing arc
		}
		// No hitting through walls.
		FCollisionQueryParams LosParams(SCENE_QUERY_STAT(BVMeleeLOS), false);
		LosParams.AddIgnoredActor(Owner);
		if (::IsValid(CurrentWeaponActor.Get()))
		{
			LosParams.AddIgnoredActor(CurrentWeaponActor.Get());
		}
		FHitResult LosHit;
		if (World->LineTraceSingleByChannel(LosHit, Origin, VictimCenter, ECC_Visibility, LosParams)
			&& LosHit.GetActor() != Victim)
		{
			continue;
		}

		const bool bBackstab = Victim->GetActorForwardVector().DotProduct(ToVictimDir) > BackstabDot;
		const float Damage = (bBackstab || bHeavy) ? CurrentWeaponData.MeleeHeavyDamage : CurrentWeaponData.MeleeDamage;
		const FString Zone = FBVBallistics::ResolveZoneFromBone(Overlap.BoneName);

		FBVHitInfo HitInfo;
		HitInfo.SourceActor = Owner;
		HitInfo.HitComponent = Overlap.GetComponent();
		HitInfo.BoneName = Overlap.BoneName;
		HitInfo.Region = EBVBodyRegion::Unknown; // resolved by the victim profile
		HitInfo.HitLocation = VictimCenter;
		HitInfo.ImpactPoint = VictimCenter;
		HitInfo.HitDistance = DistanceCm;
		HitInfo.HitZone = FName(*Zone);
		HitInfo.HitDirection = Dir;
		HitInfo.SurfaceNormal = Dir * -1.0f;
		HitInfo.Category = EBVHitCategory::Blunt;
		HitInfo.Intensity = FBVBallistics::IntensityFromDamage(Damage);
		HitInfo.bUseExplicitDamage = true;
		HitInfo.WeaponId = CurrentDefinition->WeaponId;
		HitInfo.EventId = ++MeleeEventCounter;
		if (const UBVLocalizedDamageComponent* VictimDamage = Victim->FindComponentByClass<UBVLocalizedDamageComponent>())
		{
			HitInfo.ReactionProfile = VictimDamage->RealismProfile;
		}
		IBVDamageableInterface::Execute_ApplyBVHit(Victim, HitInfo);
		OnHitConfirmedNative.Broadcast(VictimCenter);
		bHitAny = true;
	}

	if (bHitAny)
	{
		if (ACharacter* OwnerChar = Cast<ACharacter>(Owner))
		{
			FVector Lunge = Dir;
			Lunge.Z = 0.0f;
			OwnerChar->LaunchCharacter(Lunge.GetSafeNormal() * CurrentWeaponData.MeleeLungeSpeed * 35.0f, true, false);
		}
	}
	if (USoundBase* SwingSound = ResolveSound(CurrentDefinition->FireSound, nullptr))
	{
		const FVector SoundLocation = ::IsValid(CurrentWeaponActor.Get()) ? CurrentWeaponActor->GetMuzzleWorldLocation() : Origin;
		UGameplayStatics::PlaySoundAtLocation(this, SwingSound, SoundLocation, FRotator::ZeroRotator, GetBVEffectsVolume(this));
	}
	OnWeaponFiredNative.Broadcast(CurrentDefinition->WeaponId, Origin);
	return true;
}

void UBVWeaponComponent::ApplyCameraRecoilPattern(int32 ShotIndex)
{
	if (!bHasJsonData)
	{
		return;
	}
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	AController* Controller = OwnerPawn ? OwnerPawn->GetController() : nullptr;
	if (!Controller || !Cast<APlayerController>(Controller))
	{
		return; // camera recoil is a local-player feel feature only
	}
	bool bCrouch = false;
	bool bProne = false;
	if (const UBVMovementComponent* Movement = Cast<UBVMovementComponent>(GetOwner()->FindComponentByClass<UCharacterMovementComponent>()))
	{
		const EBVGait Gait = Movement->GetCurrentGait();
		bCrouch = (Gait == EBVGait::Crouch);
		bProne = (Gait == EBVGait::Prone);
	}
	const float AdsAmount = bAttachedToCamera ? AimBlendAmount : (bAimingInput ? 1.0f : 0.0f);
	const FBVBallistics::FRecoilStep Step = FBVBallistics::RecoilStepAt(
		CurrentWeaponData, ShotIndex, FMath::FRand(), AdsAmount, bCrouch, bProne);
	const float Mult = CurrentWeaponData.RecoilCameraRatio * GetModValue(TEXT("recoilMult"));
	const float PitchDeg = Step.PitchDeg * Mult;
	const float YawDeg = Step.YawDeg * Mult;
	if (FMath::IsNearlyZero(PitchDeg) && FMath::IsNearlyZero(YawDeg))
	{
		return;
	}
	FRotator ControlRotation = Controller->GetControlRotation();
	ControlRotation.Pitch = FMath::Clamp(ControlRotation.Pitch + PitchDeg, -89.9f, 89.9f);
	ControlRotation.Yaw += YawDeg;
	Controller->SetControlRotation(ControlRotation);
	RecoilAccumPitchDeg += PitchDeg;
	RecoilAccumYawDeg += YawDeg;
}

void UBVWeaponComponent::UpdateCameraRecoilRecovery(float DeltaTime)
{
	if (!bHasJsonData
		|| (FMath::IsNearlyZero(RecoilAccumPitchDeg) && FMath::IsNearlyZero(RecoilAccumYawDeg)))
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (World->GetTimeSeconds() - LastShotWorldTime < CurrentWeaponData.RecoilRecoverDelay)
	{
		return;
	}
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	AController* Controller = OwnerPawn ? OwnerPawn->GetController() : nullptr;
	if (!Controller || !Cast<APlayerController>(Controller))
	{
		RecoilAccumPitchDeg = 0.0f;
		RecoilAccumYawDeg = 0.0f;
		return;
	}
	const float Alpha = 1.0f - FMath::Exp(-FMath::Max(0.1f, CurrentWeaponData.RecoilRecoverySpeed) * DeltaTime);
	const float PitchDelta = RecoilAccumPitchDeg * Alpha;
	const float YawDelta = RecoilAccumYawDeg * Alpha;
	FRotator ControlRotation = Controller->GetControlRotation();
	ControlRotation.Pitch = FMath::Clamp(ControlRotation.Pitch - PitchDelta, -89.9f, 89.9f);
	ControlRotation.Yaw -= YawDelta;
	Controller->SetControlRotation(ControlRotation);
	RecoilAccumPitchDeg -= PitchDelta;
	RecoilAccumYawDeg -= YawDelta;
	if (FMath::Abs(RecoilAccumPitchDeg) < 0.02f) RecoilAccumPitchDeg = 0.0f;
	if (FMath::Abs(RecoilAccumYawDeg) < 0.02f) RecoilAccumYawDeg = 0.0f;
	if (RecoilAccumPitchDeg == 0.0f && RecoilAccumYawDeg == 0.0f && !bTriggerHeld)
	{
		ConsecutiveShots = 0;
	}
}

void UBVWeaponComponent::ContinuePerShellReload()
{
	UBVWeaponDefinition* Definition = CurrentDefinition.Get();
	FBVWeaponInstanceState* Instance = GetCurrentInstance();
	UWorld* World = GetWorld();
	if (!Definition || !Instance || !World || WeaponState != EBVWeaponState::Reloading || !bPerShellReload)
	{
		return;
	}
	const int32 EffectiveSize = GetEffectiveMagazineSize();
	const int32 Reserve = GetReserveAmmo();
	if (Instance->MagazineAmmo >= EffectiveSize || Reserve <= 0)
	{
		bPerShellReload = false;
		SetWeaponState(bAimingInput ? EBVWeaponState::Aiming : EBVWeaponState::Idle);
		BroadcastAmmo();
		return;
	}
	Instance->MagazineAmmo += 1;
	if (UBVInventoryComponent* Inventory = GetInventory())
	{
		Inventory->SetItemCount(Definition->WeaponId, Reserve - 1);
	}
	BroadcastAmmo();
	if (Instance->MagazineAmmo >= EffectiveSize || GetReserveAmmo() <= 0)
	{
		bPerShellReload = false;
		SetWeaponState(bAimingInput ? EBVWeaponState::Aiming : EBVWeaponState::Idle);
		BroadcastAmmo();
		return;
	}
	const float PerShell = FMath::Max(0.05f, CurrentWeaponData.ReloadPerShell * GetModValue(TEXT("reloadTimeMult")));
	World->GetTimerManager().SetTimer(ReloadTimerHandle, this, &UBVWeaponComponent::ContinuePerShellReload, PerShell, false);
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
