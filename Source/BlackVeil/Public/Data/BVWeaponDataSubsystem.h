#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BVWeaponDataSubsystem.generated.h"

class FJsonObject;
class IConsoleCommand;

/**
 * One damage-versus-distance point from a weapon JSON "damage.profile"
 * array (dist in metres, dmg before zone multipliers).
 */
USTRUCT(BlueprintType)
struct FBVWeaponDamagePoint
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon")
	float Dist = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon")
	float Dmg = 0.f;
};

/**
 * Runtime mirror of Content/BlackVeil/Data/Weapons/<id>.json.
 * Field names follow the web schema (forest-map/src/config/weapons/_schema.json)
 * so the same JSON files drive both builds. Angles in degrees, speed in m/s,
 * distances in metres, cadence in RPM.
 */
USTRUCT(BlueprintType)
struct FBVWeaponData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Identity")
	FString Id;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Identity")
	FString DisplayName;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Identity")
	FString WeaponClass;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Identity")
	FString Slot;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Identity")
	FString AmmoType;

	// fire
	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Fire")
	TArray<FString> FireModes;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Fire")
	FString DefaultMode;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Fire")
	float Rpm = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Fire")
	int32 BurstCount = 0;

	// magazine / reload
	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Magazine")
	int32 MagazineSize = 0;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Magazine")
	int32 MagazineReserve = 0;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Magazine")
	bool bChamberRound = false;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Reload")
	float ReloadTactical = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Reload")
	float ReloadEmpty = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Reload")
	float ReloadPerShell = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Reload")
	bool bReloadCancelable = false;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Reload")
	float ChamberTime = 0.f;

	// damage
	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Damage")
	TArray<FBVWeaponDamagePoint> DamageProfile;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Damage")
	TMap<FString, float> ZoneMultipliers;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Damage")
	float PenetrationPower = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Damage")
	float PenetrationDamageLossPerPen = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Damage")
	TMap<FString, float> PenetrationMaxThickness;

	// ballistics
	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Ballistics")
	FString BallisticsType;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Ballistics")
	float MuzzleVelocity = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Ballistics")
	float BallisticGravity = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Ballistics")
	int32 TracerEvery = 0;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Ballistics")
	int32 Pellets = 1;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Ballistics")
	float Range = 0.f;

	// Optional ballistics extras (sniper zoom/breath, shotgun pellet cones).
	// Pellet spreads use -1 as "not set; fall back to the computed spread".
	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Ballistics")
	TArray<float> ZoomLevels;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Ballistics")
	float BreathHoldTime = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Ballistics")
	float BreathRecoverTime = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Ballistics")
	float PelletSpreadHip = -1.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Ballistics")
	float PelletSpreadAds = -1.f;

	// recoil (pattern entries are [yawDeg, pitchDeg])
	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Recoil")
	TArray<FVector2D> RecoilPattern;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Recoil")
	float RecoilRandomness = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Recoil")
	float RecoilCameraRatio = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Recoil")
	float RecoilRecoverySpeed = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Recoil")
	float RecoilRecoverDelay = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Recoil")
	float RecoilAdsMultiplier = 1.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Recoil")
	float RecoilCrouchMultiplier = 1.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Recoil")
	float RecoilProneMultiplier = 1.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Recoil")
	float RecoilFirstShotMultiplier = 1.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Recoil")
	int32 RecoilPatternRepeatFromIndex = 0;

	// spread
	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Spread")
	float SpreadHipBase = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Spread")
	float SpreadAdsBase = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Spread")
	float SpreadMovingPenalty = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Spread")
	float SpreadSprintFirePenalty = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Spread")
	float SpreadJumpPenalty = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Spread")
	float SpreadPerShotBloom = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Spread")
	float SpreadMaxBloom = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Spread")
	float SpreadBloomRecovery = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Spread")
	float SpreadCrouchMultiplier = 1.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Spread")
	float SpreadProneMultiplier = 1.f;

	// ads / handling / sway
	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Ads")
	float AdsTime = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Ads")
	float AdsFovMultiplier = 1.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Ads")
	float AdsSensitivityMultiplier = 1.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Ads")
	float AdsMoveSpeedMultiplier = 1.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Ads")
	float AdsVignette = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Handling")
	float MoveSpeedMultiplier = 1.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Handling")
	float SprintToFireTime = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Handling")
	float EquipTime = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Handling")
	float UnequipTime = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Sway")
	float SwayIdle = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Sway")
	float SwayMoving = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Sway")
	float SwayAds = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Sway")
	float SwayInertia = 0.f;

	// audio / effects / model references (resolved to assets in later phases)
	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Audio")
	float AudioPitch = 1.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Audio")
	float AudioSuppressedPitch = 1.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Audio")
	FString AudioKind;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Audio")
	float AudioVolume = 1.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Fx")
	FString MuzzleFlashId;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Fx")
	int64 TracerColorHex = 0;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Fx")
	FVector EjectPortOffset = FVector::ZeroVector;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Model")
	FString ModelFirstPersonPath;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Model")
	FString ModelProceduralFallbackId;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Model")
	TMap<FString, FVector> SocketOffsets;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Attachments")
	TArray<FString> AttachmentsAllowed;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Animation")
	float InspectDuration = 0.f;

	// throwable section (frag/smoke JSONs)
	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Throwable")
	FString ThrowableItemType;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Throwable")
	float ThrowableFuseTime = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Throwable")
	float ThrowableThrowSpeedMin = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Throwable")
	float ThrowableThrowSpeedMax = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Throwable")
	float ThrowableRadiusM = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Throwable")
	TArray<FBVWeaponDamagePoint> ThrowableDamageProfile;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Throwable")
	bool bThrowableCookable = false;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Throwable")
	float SmokeDuration = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Throwable")
	float SmokeDelayAfterGround = 0.f;

	// melee section (knife JSON)
	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Melee")
	float MeleeDamage = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Melee")
	float MeleeHeavyDamage = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Melee")
	float MeleeRangeM = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Melee")
	float MeleeArcDeg = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Melee")
	float MeleeBackstabAngleDeg = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Melee")
	float MeleeSwingTime = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Melee")
	float MeleeHeavyTime = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Weapon|Melee")
	float MeleeLungeSpeed = 0.f;
};

/**
 * Runtime mirror of Content/BlackVeil/Data/Attachments/<id>.json.
 * "mods" is a free-form multiplier map (rangeMult, recoilMult, ...).
 */
USTRUCT(BlueprintType)
struct FBVAttachmentData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Attachment")
	FString Id;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Attachment")
	FString DisplayName;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Attachment")
	FString Slot;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Attachment")
	TMap<FString, float> Mods;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Attachment")
	FString ModelId;
};

/**
 * Runtime mirror of one entry in Content/BlackVeil/Data/Enemies.json.
 */
USTRUCT(BlueprintType)
struct FBVEnemyProfile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Enemy")
	FString Id;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Enemy")
	FString DisplayName;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Enemy")
	FString WeaponId;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Enemy")
	float Accuracy = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Enemy")
	float ReactionTime = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Enemy")
	float BurstInterval = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Enemy")
	int32 BurstCount = 0;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Enemy")
	float ShotInterval = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Enemy")
	float AggroRange = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Enemy")
	float HearRange = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Enemy")
	float SpeedWalk = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Enemy")
	float SpeedRun = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Enemy")
	float Awareness = 0.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Enemy")
	float Health = 100.f;

	UPROPERTY(BlueprintReadWrite, Category = "BV|Data|Enemy")
	float DamageScale = 1.f;
};

/**
 * Loads and validates the JSON data under Content/BlackVeil/Data at startup.
 *
 * Contract (Phase U1):
 *  - A file that fails structural validation is skipped (logged with file and
 *    field) and the game continues; one bad weapon never blocks the rest.
 *  - Out-of-range numerics that are still usable are clamped and logged as
 *    warnings in LastLoadErrors.
 *  - Reload() re-reads every file; the "Data.Reload" console command calls it,
 *    so designers can edit JSON without restarting the editor.
 *  - Lookups copy data out (FindWeaponData) instead of handing out pointers
 *    into the maps, which would be invalidated after a reload.
 */
UCLASS(Blueprintable, BlueprintType)
class BLACKVEIL_API UBVWeaponDataSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Re-reads all JSON data files. Safe to call at runtime (editor PIE included). */
	UFUNCTION(BlueprintCallable, Category = "BV|Data")
	void Reload();

	/** Logs a TTK table (shots-to-kill + time at 10/30/60/100 m, chest/head) for every loaded weapon. */
	UFUNCTION(BlueprintCallable, Category = "BV|Data")
	void PrintTTKTable();

	UFUNCTION(BlueprintCallable, Category = "BV|Data")
	bool FindWeaponData(FName WeaponId, FBVWeaponData& OutData) const;

	UFUNCTION(BlueprintCallable, Category = "BV|Data")
	TArray<FName> GetWeaponIds() const;

	UFUNCTION(BlueprintCallable, Category = "BV|Data")
	bool FindAttachmentData(FName AttachmentId, FBVAttachmentData& OutData) const;

	UFUNCTION(BlueprintCallable, Category = "BV|Data")
	bool FindEnemyProfile(FName EnemyId, FBVEnemyProfile& OutProfile) const;

	int32 GetNumWeaponsLoaded() const { return Weapons.Num(); }
	int32 GetNumAttachmentsLoaded() const { return Attachments.Num(); }
	int32 GetNumEnemyProfilesLoaded() const { return EnemyProfiles.Num(); }

	/** Errors and warnings from the last load, newest load first in effect only. */
	const TArray<FString>& GetLastLoadErrors() const { return LoadErrors; }

private:
	bool LoadAllData();
	bool ParseWeaponFile(const FString& FilePath, FBVWeaponData& OutData, TArray<FString>& OutErrors);
	bool ParseAttachmentFile(const FString& FilePath, FBVAttachmentData& OutData, TArray<FString>& OutErrors);
	bool ParseEnemiesFile(const FString& FilePath, TArray<FString>& OutErrors);

	TMap<FName, FBVWeaponData> Weapons;
	TMap<FName, FBVAttachmentData> Attachments;
	TMap<FName, FBVEnemyProfile> EnemyProfiles;
	TArray<FString> LoadErrors;

	IConsoleCommand* DataReloadCommand = nullptr;
	IConsoleCommand* DataTTKCommand = nullptr;
};
