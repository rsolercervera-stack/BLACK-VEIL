#include "Data/BVWeaponDataSubsystem.h"

#include "Core/BVLog.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/IConsoleManager.h"
#include "Json.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Weapons/BVBallistics.h"

namespace
{
bool GetFloatField(const TSharedPtr<FJsonObject>& Json, const TCHAR* Name, float& OutValue)
{
	double NumberValue = 0.0;
	if (!Json->TryGetNumberField(Name, NumberValue))
	{
		return false;
	}
	OutValue = static_cast<float>(NumberValue);
	return true;
}

bool GetIntField(const TSharedPtr<FJsonObject>& Json, const TCHAR* Name, int32& OutValue)
{
	double NumberValue = 0.0;
	if (!Json->TryGetNumberField(Name, NumberValue))
	{
		return false;
	}
	OutValue = static_cast<int32>(NumberValue);
	return true;
}

bool GetStringField(const TSharedPtr<FJsonObject>& Json, const TCHAR* Name, FString& OutValue)
{
	if (!Json->TryGetStringField(Name, OutValue))
	{
		return false;
	}
	return !OutValue.IsEmpty();
}

float ReadFloatOr(const TSharedPtr<FJsonObject>& Json, const TCHAR* Name, float DefaultValue)
{
	float Value = DefaultValue;
	GetFloatField(Json, Name, Value);
	return Value;
}

int32 ReadIntOr(const TSharedPtr<FJsonObject>& Json, const TCHAR* Name, int32 DefaultValue)
{
	int32 Value = DefaultValue;
	GetIntField(Json, Name, Value);
	return Value;
}

bool GetBoolFieldOr(const TSharedPtr<FJsonObject>& Json, const TCHAR* Name, bool DefaultValue)
{
	bool Value = DefaultValue;
	Json->TryGetBoolField(Name, Value);
	return Value;
}

FVector ReadVector3OrZero(const TSharedPtr<FJsonObject>& Json, const TCHAR* Name)
{
	const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
	if (!Json->TryGetArrayField(Name, Array) || Array->Num() < 3)
	{
		return FVector::ZeroVector;
	}
	return FVector(
		static_cast<float>((*Array)[0]->AsNumber()),
		static_cast<float>((*Array)[1]->AsNumber()),
		static_cast<float>((*Array)[2]->AsNumber()));
}

TSharedPtr<FJsonObject> LoadJsonObject(const FString& FilePath, FString& OutError)
{
	FString FileContents;
	if (!FFileHelper::LoadFileToString(FileContents, *FilePath))
	{
		OutError = FString::Printf(TEXT("%s: file could not be read"), *FilePath);
		return nullptr;
	}

	TSharedPtr<FJsonObject> JsonObject;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(FileContents);
	if (!FJsonSerializer::Deserialize(Reader, JsonObject) || !JsonObject.IsValid())
	{
		OutError = FString::Printf(TEXT("%s: invalid JSON"), *FilePath);
		return nullptr;
	}
	return JsonObject;
}

void AddFloatMap(const TSharedPtr<FJsonObject>& Json, const TCHAR* Name, TMap<FString, float>& OutMap,
	const FString& SourceLabel, TArray<FString>& OutWarnings)
{
	TSharedPtr<FJsonObject> MapObject;
	if (!Json->TryGetObjectField(Name, MapObject) || !MapObject.IsValid())
	{
		return;
	}
	// UE 5.4.4 note: FJsonObject exposes its storage as the public Values map;
	// there is no GetFieldNames() in 5.4.4 — iterate the pairs directly.
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : MapObject->Values)
	{
		const FString& Key = Pair.Key;
		double NumberValue = 0.0;
		if (!MapObject->TryGetNumberField(Key, NumberValue))
		{
			OutWarnings.Add(FString::Printf(TEXT("%s: '%s.%s' is not a number, skipped"), *SourceLabel, Name, *Key));
			continue;
		}
		float Value = static_cast<float>(NumberValue);
		if (Value < 0.f)
		{
			OutWarnings.Add(FString::Printf(TEXT("%s: '%s.%s'=%s clamped to 0"), *SourceLabel, Name, *Key, *FString::SanitizeFloat(Value)));
			Value = 0.f;
		}
		OutMap.Add(Key, Value);
	}
}
} // namespace

void UBVWeaponDataSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	DataReloadCommand = IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("Data.Reload"),
		TEXT("BLACK VEIL: reload all JSON data (weapons, attachments, enemies) from Content/BlackVeil/Data."),
		FConsoleCommandDelegate::CreateUObject(this, &UBVWeaponDataSubsystem::Reload),
		ECVF_Default);

	DataTTKCommand = IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("Data.TTK"),
		TEXT("BLACK VEIL: print TTK table for all loaded weapons (10/30/60/100 m, chest/head)."),
		FConsoleCommandDelegate::CreateUObject(this, &UBVWeaponDataSubsystem::PrintTTKTable),
		ECVF_Default);

	LoadAllData();
}

void UBVWeaponDataSubsystem::Deinitialize()
{
	if (DataReloadCommand)
	{
		IConsoleManager::Get().UnregisterConsoleObject(DataReloadCommand, false); // 5.4.4: no UnregisterConsoleCommand
		DataReloadCommand = nullptr;
	}
	if (DataTTKCommand)
	{
		IConsoleManager::Get().UnregisterConsoleObject(DataTTKCommand, false); // 5.4.4: no UnregisterConsoleCommand
		DataTTKCommand = nullptr;
	}
	Super::Deinitialize();
}

void UBVWeaponDataSubsystem::Reload()
{
	LoadAllData();
}

bool UBVWeaponDataSubsystem::LoadAllData()
{
	Weapons.Empty();
	Attachments.Empty();
	EnemyProfiles.Empty();
	LoadErrors.Empty();

	const FString ContentRoot = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("BlackVeil/Data"));
	const FString WeaponsDir = FPaths::Combine(ContentRoot, TEXT("Weapons"));
	const FString AttachmentsDir = FPaths::Combine(ContentRoot, TEXT("Attachments"));
	const FString EnemiesFile = FPaths::Combine(ContentRoot, TEXT("Enemies.json"));

	TArray<FString> JsonFiles;
	IFileManager::Get().FindFiles(JsonFiles, *WeaponsDir, TEXT("*.json"));
	for (const FString& Entry : JsonFiles)
	{
		const FString FullPath = Entry.Contains(TEXT("/")) || Entry.Contains(TEXT("\\"))
			? Entry
			: FPaths::Combine(WeaponsDir, Entry);
		FBVWeaponData WeaponData;
		if (ParseWeaponFile(FullPath, WeaponData, LoadErrors))
		{
			Weapons.Add(FName(*WeaponData.Id), MoveTemp(WeaponData));
		}
	}

	TArray<FString> AttachmentFiles;
	IFileManager::Get().FindFiles(AttachmentFiles, *AttachmentsDir, TEXT("*.json"));
	for (const FString& Entry : AttachmentFiles)
	{
		const FString FullPath = Entry.Contains(TEXT("/")) || Entry.Contains(TEXT("\\"))
			? Entry
			: FPaths::Combine(AttachmentsDir, Entry);
		FBVAttachmentData AttachmentData;
		if (ParseAttachmentFile(FullPath, AttachmentData, LoadErrors))
		{
			Attachments.Add(FName(*AttachmentData.Id), MoveTemp(AttachmentData));
		}
	}

	ParseEnemiesFile(EnemiesFile, LoadErrors);

	for (const FString& Error : LoadErrors)
	{
		UE_LOG(LogBlackVeil, Warning, TEXT("[BVData] %s"), *Error);
	}
	UE_LOG(LogBlackVeil, Log,
		TEXT("[BVData] loaded: %d weapons, %d attachments, %d enemy profiles (%d messages)"),
		Weapons.Num(), Attachments.Num(), EnemyProfiles.Num(), LoadErrors.Num());
	return true;
}

bool UBVWeaponDataSubsystem::ParseWeaponFile(const FString& FilePath, FBVWeaponData& OutData, TArray<FString>& OutErrors)
{
	FString Error;
	const TSharedPtr<FJsonObject> Json = LoadJsonObject(FilePath, Error);
	if (!Json.IsValid())
	{
		OutErrors.Add(Error);
		return false;
	}

	const FString Label = FPaths::GetCleanFilename(FilePath);
	auto Fail = [&OutErrors, &Label](const TCHAR* Reason) -> bool
	{
		OutErrors.Add(FString::Printf(TEXT("%s: %s (weapon skipped)"), *Label, Reason));
		return false;
	};

	// Required identity fields (mirrors _schema.json "required").
	if (!GetStringField(Json, TEXT("id"), OutData.Id)) return Fail(TEXT("missing 'id'"));
	if (!GetStringField(Json, TEXT("displayName"), OutData.DisplayName)) return Fail(TEXT("missing 'displayName'"));
	if (!GetStringField(Json, TEXT("class"), OutData.WeaponClass)) return Fail(TEXT("missing 'class'"));
	if (!GetStringField(Json, TEXT("slot"), OutData.Slot)) return Fail(TEXT("missing 'slot'"));
	OutData.AmmoType = TEXT("");
	Json->TryGetStringField(TEXT("ammoType"), OutData.AmmoType);

	// Required sections.
	const TCHAR* RequiredObjectSections[] = {
		TEXT("fire"), TEXT("magazine"), TEXT("reload"), TEXT("damage"), TEXT("ballistics"),
		TEXT("recoil"), TEXT("spread"), TEXT("ads"), TEXT("handling"), TEXT("sway"),
		TEXT("audio"), TEXT("effects"), TEXT("model")
	};
	for (const TCHAR* Section : RequiredObjectSections)
	{
		if (!Json->HasField(Section))
		{
			return Fail(*FString::Printf(TEXT("missing required section '%s'"), Section));
		}
	}
	if (!Json->HasField(TEXT("attachmentsAllowed")))
	{
		return Fail(TEXT("missing required section 'attachmentsAllowed'"));
	}

	TSharedPtr<FJsonObject> Section;

	// fire
	Json->TryGetObjectField(TEXT("fire"), Section);
	const TArray<TSharedPtr<FJsonValue>>* FireModes = nullptr;
	if (Section->TryGetArrayField(TEXT("modes"), FireModes))
	{
		for (const TSharedPtr<FJsonValue>& ModeValue : *FireModes)
		{
			OutData.FireModes.Add(ModeValue->AsString());
		}
	}
	Json->TryGetStringField(TEXT("defaultMode"), OutData.DefaultMode);
	OutData.Rpm = ReadFloatOr(Section, TEXT("rpm"), 0.f);
	OutData.BurstCount = ReadIntOr(Section, TEXT("burstCount"), 0);
	// Rpm validity is checked after the ballistics type is known (throwables have rpm 0).

	// magazine / reload
	Json->TryGetObjectField(TEXT("magazine"), Section);
	OutData.MagazineSize = ReadIntOr(Section, TEXT("size"), 0);
	OutData.MagazineReserve = ReadIntOr(Section, TEXT("reserve"), 0);
	OutData.bChamberRound = GetBoolFieldOr(Section, TEXT("chamberRound"), false);
	// Magazine validity likewise (throwables/melee carry no magazine).

	Json->TryGetObjectField(TEXT("reload"), Section);
	OutData.ReloadTactical = ReadFloatOr(Section, TEXT("tactical"), 0.f);
	OutData.ReloadEmpty = ReadFloatOr(Section, TEXT("empty"), 0.f);
	OutData.ReloadPerShell = ReadFloatOr(Section, TEXT("perShell"), 0.f);
	OutData.bReloadCancelable = GetBoolFieldOr(Section, TEXT("cancelable"), false);
	OutData.ChamberTime = ReadFloatOr(Section, TEXT("chamberTime"), 0.f);

	// damage
	Json->TryGetObjectField(TEXT("damage"), Section);
	const TArray<TSharedPtr<FJsonValue>>* Profile = nullptr;
	if (!Section->TryGetArrayField(TEXT("profile"), Profile) || Profile->Num() == 0)
	{
		return Fail(TEXT("'damage.profile' must be a non-empty array"));
	}
	float PreviousDist = -1.f;
	for (const TSharedPtr<FJsonValue>& PointValue : *Profile)
	{
		const TSharedPtr<FJsonObject> Point = PointValue->AsObject();
		if (!Point.IsValid())
		{
			return Fail(TEXT("'damage.profile' entries must be objects"));
		}
		FBVWeaponDamagePoint DamagePoint;
		DamagePoint.Dist = ReadFloatOr(Point, TEXT("dist"), 0.f);
		DamagePoint.Dmg = ReadFloatOr(Point, TEXT("dmg"), 0.f);
		if (DamagePoint.Dist < PreviousDist)
		{
			return Fail(TEXT("'damage.profile' distances must ascend"));
		}
		PreviousDist = DamagePoint.Dist;
		OutData.DamageProfile.Add(DamagePoint);
	}
	AddFloatMap(Section, TEXT("zoneMultipliers"), OutData.ZoneMultipliers, Label, OutErrors);

	TSharedPtr<FJsonObject> Penetration;
	if (Section->TryGetObjectField(TEXT("penetration"), Penetration) && Penetration.IsValid())
	{
		OutData.PenetrationPower = ReadFloatOr(Penetration, TEXT("power"), 0.f);
		OutData.PenetrationDamageLossPerPen = ReadFloatOr(Penetration, TEXT("damageLossPerPen"), 0.f);
		AddFloatMap(Penetration, TEXT("maxMaterialThickness"), OutData.PenetrationMaxThickness, Label, OutErrors);
	}

	// ballistics
	Json->TryGetObjectField(TEXT("ballistics"), Section);
	Section->TryGetStringField(TEXT("type"), OutData.BallisticsType);
	OutData.MuzzleVelocity = ReadFloatOr(Section, TEXT("muzzleVelocity"), 0.f);
	OutData.BallisticGravity = ReadFloatOr(Section, TEXT("gravity"), 0.f);
	OutData.TracerEvery = ReadIntOr(Section, TEXT("tracerEvery"), 0);
	OutData.Pellets = ReadIntOr(Section, TEXT("pellets"), 1);
	OutData.Range = ReadFloatOr(Section, TEXT("range"), 0.f);
	if (OutData.Range <= 0.f) return Fail(TEXT("'ballistics.range' must be > 0"));

	const bool bIsThrowableOrMelee = OutData.BallisticsType == TEXT("throwable") || OutData.BallisticsType == TEXT("melee");
	if (!bIsThrowableOrMelee && OutData.Rpm <= 0.f) return Fail(TEXT("'fire.rpm' must be > 0 for non-throwable weapons"));
	if (!bIsThrowableOrMelee && OutData.MagazineSize <= 0) return Fail(TEXT("'magazine.size' must be > 0 for non-throwable weapons"));

	const TArray<TSharedPtr<FJsonValue>>* ZoomLevels = nullptr;
	if (Section->TryGetArrayField(TEXT("zoomLevels"), ZoomLevels))
	{
		for (const TSharedPtr<FJsonValue>& ZoomValue : *ZoomLevels)
		{
			OutData.ZoomLevels.Add(static_cast<float>(ZoomValue->AsNumber()));
		}
	}
	OutData.BreathHoldTime = ReadFloatOr(Section, TEXT("breathHoldTime"), 0.f);
	OutData.BreathRecoverTime = ReadFloatOr(Section, TEXT("breathRecoverTime"), 0.f);
	OutData.PelletSpreadHip = ReadFloatOr(Section, TEXT("pelletSpreadHip"), -1.f);
	OutData.PelletSpreadAds = ReadFloatOr(Section, TEXT("pelletSpreadAds"), -1.f);

	// recoil
	Json->TryGetObjectField(TEXT("recoil"), Section);
	const TArray<TSharedPtr<FJsonValue>>* Pattern = nullptr;
	if (Section->TryGetArrayField(TEXT("pattern"), Pattern))
	{
		for (const TSharedPtr<FJsonValue>& StepValue : *Pattern)
		{
			const TArray<TSharedPtr<FJsonValue>>& Step = StepValue->AsArray();
			if (Step.Num() >= 2)
			{
				OutData.RecoilPattern.Add(FVector2D(
					static_cast<float>(Step[0]->AsNumber()),
					static_cast<float>(Step[1]->AsNumber())));
			}
		}
	}
	OutData.RecoilRandomness = ReadFloatOr(Section, TEXT("randomness"), 0.f);
	OutData.RecoilCameraRatio = ReadFloatOr(Section, TEXT("cameraRatio"), 0.f);
	OutData.RecoilRecoverySpeed = ReadFloatOr(Section, TEXT("recoverySpeed"), 0.f);
	OutData.RecoilRecoverDelay = ReadFloatOr(Section, TEXT("recoverDelay"), 0.f);
	OutData.RecoilAdsMultiplier = ReadFloatOr(Section, TEXT("adsMultiplier"), 1.f);
	OutData.RecoilCrouchMultiplier = ReadFloatOr(Section, TEXT("crouchMultiplier"), 1.f);
	OutData.RecoilProneMultiplier = ReadFloatOr(Section, TEXT("proneMultiplier"), 1.f);
	OutData.RecoilFirstShotMultiplier = ReadFloatOr(Section, TEXT("firstShotMultiplier"), 1.f);
	OutData.RecoilPatternRepeatFromIndex = ReadIntOr(Section, TEXT("patternRepeatFromIndex"), 0);

	// spread
	Json->TryGetObjectField(TEXT("spread"), Section);
	OutData.SpreadHipBase = ReadFloatOr(Section, TEXT("hipBase"), 0.f);
	OutData.SpreadAdsBase = ReadFloatOr(Section, TEXT("adsBase"), 0.f);
	OutData.SpreadMovingPenalty = ReadFloatOr(Section, TEXT("movingPenalty"), 0.f);
	OutData.SpreadSprintFirePenalty = ReadFloatOr(Section, TEXT("sprintFirePenalty"), 0.f);
	OutData.SpreadJumpPenalty = ReadFloatOr(Section, TEXT("jumpPenalty"), 0.f);
	OutData.SpreadPerShotBloom = ReadFloatOr(Section, TEXT("perShotBloom"), 0.f);
	OutData.SpreadMaxBloom = ReadFloatOr(Section, TEXT("maxBloom"), 0.f);
	OutData.SpreadBloomRecovery = ReadFloatOr(Section, TEXT("bloomRecovery"), 0.f);
	OutData.SpreadCrouchMultiplier = ReadFloatOr(Section, TEXT("crouchMultiplier"), 1.f);
	OutData.SpreadProneMultiplier = ReadFloatOr(Section, TEXT("proneMultiplier"), 1.f);

	// ads / handling / sway
	Json->TryGetObjectField(TEXT("ads"), Section);
	OutData.AdsTime = ReadFloatOr(Section, TEXT("time"), 0.f);
	OutData.AdsFovMultiplier = ReadFloatOr(Section, TEXT("fovMultiplier"), 1.f);
	OutData.AdsSensitivityMultiplier = ReadFloatOr(Section, TEXT("sensitivityMultiplier"), 1.f);
	OutData.AdsMoveSpeedMultiplier = ReadFloatOr(Section, TEXT("moveSpeedMultiplier"), 1.f);
	OutData.AdsVignette = ReadFloatOr(Section, TEXT("vignette"), 0.f);

	Json->TryGetObjectField(TEXT("handling"), Section);
	OutData.MoveSpeedMultiplier = ReadFloatOr(Section, TEXT("moveSpeedMultiplier"), 1.f);
	OutData.SprintToFireTime = ReadFloatOr(Section, TEXT("sprintToFireTime"), 0.f);
	OutData.EquipTime = ReadFloatOr(Section, TEXT("equipTime"), 0.f);
	OutData.UnequipTime = ReadFloatOr(Section, TEXT("unequipTime"), 0.f);

	Json->TryGetObjectField(TEXT("sway"), Section);
	OutData.SwayIdle = ReadFloatOr(Section, TEXT("idle"), 0.f);
	OutData.SwayMoving = ReadFloatOr(Section, TEXT("moving"), 0.f);
	OutData.SwayAds = ReadFloatOr(Section, TEXT("ads"), 0.f);
	OutData.SwayInertia = ReadFloatOr(Section, TEXT("inertia"), 0.f);

	// audio / effects / model
	Json->TryGetObjectField(TEXT("audio"), Section);
	OutData.AudioPitch = ReadFloatOr(Section, TEXT("pitch"), 1.f);
	OutData.AudioSuppressedPitch = ReadFloatOr(Section, TEXT("shotSuppressedPitch"), OutData.AudioPitch);
	Json->TryGetStringField(TEXT("kind"), OutData.AudioKind);
	OutData.AudioVolume = ReadFloatOr(Section, TEXT("volume"), 1.f);

	Json->TryGetObjectField(TEXT("effects"), Section);
	Json->TryGetStringField(TEXT("muzzleFlash"), OutData.MuzzleFlashId);
	int32 TracerColor = 0;
	if (GetIntField(Section, TEXT("tracerColor"), TracerColor))
	{
		OutData.TracerColorHex = TracerColor;
	}
	OutData.EjectPortOffset = ReadVector3OrZero(Section, TEXT("ejectPortOffset"));

	Json->TryGetObjectField(TEXT("model"), Section);
	Json->TryGetStringField(TEXT("firstPerson"), OutData.ModelFirstPersonPath);
	Json->TryGetStringField(TEXT("proceduralFallback"), OutData.ModelProceduralFallbackId);
	TSharedPtr<FJsonObject> Sockets;
	if (Section->TryGetObjectField(TEXT("sockets"), Sockets) && Sockets.IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Sockets->Values)
		{
			const FString& SocketName = Pair.Key;
			OutData.SocketOffsets.Add(SocketName, ReadVector3OrZero(Sockets, *SocketName));
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* Allowed = nullptr;
	if (Json->TryGetArrayField(TEXT("attachmentsAllowed"), Allowed))
	{
		for (const TSharedPtr<FJsonValue>& AttachmentValue : *Allowed)
		{
			OutData.AttachmentsAllowed.Add(AttachmentValue->AsString());
		}
	}

	TSharedPtr<FJsonObject> Animations;
	if (Json->TryGetObjectField(TEXT("animations"), Animations) && Animations.IsValid())
	{
		OutData.InspectDuration = ReadFloatOr(Animations, TEXT("inspectDuration"), 0.f);
	}

	TSharedPtr<FJsonObject> Throwable;
	if (Json->TryGetObjectField(TEXT("throwable"), Throwable) && Throwable.IsValid())
	{
		Throwable->TryGetStringField(TEXT("itemType"), OutData.ThrowableItemType);
		OutData.ThrowableFuseTime = ReadFloatOr(Throwable, TEXT("fuseTime"), 0.f);
		OutData.ThrowableThrowSpeedMin = ReadFloatOr(Throwable, TEXT("throwSpeedMin"), 0.f);
		OutData.ThrowableThrowSpeedMax = ReadFloatOr(Throwable, TEXT("throwSpeedMax"), 0.f);
		OutData.ThrowableRadiusM = ReadFloatOr(Throwable, TEXT("radius"), 0.f);
		OutData.bThrowableCookable = GetBoolFieldOr(Throwable, TEXT("cookable"), false);
		OutData.SmokeDuration = ReadFloatOr(Throwable, TEXT("smokeDuration"), 0.f);
		OutData.SmokeDelayAfterGround = ReadFloatOr(Throwable, TEXT("smokeDelayAfterGround"), 0.f);

		const TArray<TSharedPtr<FJsonValue>>* ThrowableProfile = nullptr;
		if (Throwable->TryGetArrayField(TEXT("damageProfile"), ThrowableProfile))
		{
			for (const TSharedPtr<FJsonValue>& PointValue : *ThrowableProfile)
			{
				const TSharedPtr<FJsonObject> Point = PointValue->AsObject();
				if (Point.IsValid())
				{
					FBVWeaponDamagePoint DamagePoint;
					DamagePoint.Dist = ReadFloatOr(Point, TEXT("dist"), 0.f);
					DamagePoint.Dmg = ReadFloatOr(Point, TEXT("dmg"), 0.f);
					OutData.ThrowableDamageProfile.Add(DamagePoint);
				}
			}
		}
	}

	TSharedPtr<FJsonObject> Melee;
	if (Json->TryGetObjectField(TEXT("melee"), Melee) && Melee.IsValid())
	{
		OutData.MeleeDamage = ReadFloatOr(Melee, TEXT("damage"), 0.f);
		OutData.MeleeHeavyDamage = ReadFloatOr(Melee, TEXT("heavyDamage"), 0.f);
		OutData.MeleeRangeM = ReadFloatOr(Melee, TEXT("range"), 0.f);
		OutData.MeleeArcDeg = ReadFloatOr(Melee, TEXT("arcDeg"), 0.f);
		OutData.MeleeBackstabAngleDeg = ReadFloatOr(Melee, TEXT("backstabAngleDeg"), 0.f);
		OutData.MeleeSwingTime = ReadFloatOr(Melee, TEXT("swingTime"), 0.f);
		OutData.MeleeHeavyTime = ReadFloatOr(Melee, TEXT("heavyTime"), 0.f);
		OutData.MeleeLungeSpeed = ReadFloatOr(Melee, TEXT("lungeSpeed"), 0.f);
	}

	return true;
}

bool UBVWeaponDataSubsystem::ParseAttachmentFile(const FString& FilePath, FBVAttachmentData& OutData, TArray<FString>& OutErrors)
{
	FString Error;
	const TSharedPtr<FJsonObject> Json = LoadJsonObject(FilePath, Error);
	if (!Json.IsValid())
	{
		OutErrors.Add(Error);
		return false;
	}

	const FString Label = FPaths::GetCleanFilename(FilePath);
	if (!GetStringField(Json, TEXT("id"), OutData.Id))
	{
		OutErrors.Add(FString::Printf(TEXT("%s: missing 'id' (attachment skipped)"), *Label));
		return false;
	}
	Json->TryGetStringField(TEXT("displayName"), OutData.DisplayName);
	Json->TryGetStringField(TEXT("slot"), OutData.Slot);
	Json->TryGetStringField(TEXT("model"), OutData.ModelId);
	AddFloatMap(Json, TEXT("mods"), OutData.Mods, Label, OutErrors);
	return true;
}

bool UBVWeaponDataSubsystem::ParseEnemiesFile(const FString& FilePath, TArray<FString>& OutErrors)
{
	FString Error;
	const TSharedPtr<FJsonObject> Json = LoadJsonObject(FilePath, Error);
	if (!Json.IsValid())
	{
		OutErrors.Add(Error);
		return false;
	}

	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Json->Values)
	{
		const FString& ProfileName = Pair.Key;
		const TSharedPtr<FJsonObject> Profile = Json->GetObjectField(ProfileName);
		if (!Profile.IsValid())
		{
			OutErrors.Add(FString::Printf(TEXT("Enemies.json: '%s' is not an object (skipped)"), *ProfileName));
			continue;
		}

		FBVEnemyProfile EnemyProfile;
		EnemyProfile.Id = ProfileName;
		Profile->TryGetStringField(TEXT("id"), EnemyProfile.Id);
		Profile->TryGetStringField(TEXT("displayName"), EnemyProfile.DisplayName);
		Profile->TryGetStringField(TEXT("weaponId"), EnemyProfile.WeaponId);
		EnemyProfile.Accuracy = ReadFloatOr(Profile, TEXT("accuracy"), 0.5f);
		EnemyProfile.ReactionTime = ReadFloatOr(Profile, TEXT("reactionTime"), 0.f);
		EnemyProfile.BurstInterval = ReadFloatOr(Profile, TEXT("burstInterval"), 0.f);
		EnemyProfile.BurstCount = ReadIntOr(Profile, TEXT("burstCount"), 0);
		EnemyProfile.ShotInterval = ReadFloatOr(Profile, TEXT("shotInterval"), 0.f);
		EnemyProfile.AggroRange = ReadFloatOr(Profile, TEXT("aggroRange"), 0.f);
		EnemyProfile.HearRange = ReadFloatOr(Profile, TEXT("hearRange"), 0.f);
		EnemyProfile.SpeedWalk = ReadFloatOr(Profile, TEXT("speedWalk"), 0.f);
		EnemyProfile.SpeedRun = ReadFloatOr(Profile, TEXT("speedRun"), 0.f);
		EnemyProfile.Awareness = ReadFloatOr(Profile, TEXT("awareness"), 1.f);
		EnemyProfile.Health = ReadFloatOr(Profile, TEXT("health"), 100.f);
		EnemyProfile.DamageScale = ReadFloatOr(Profile, TEXT("damageScale"), 1.f);

		if (EnemyProfile.Id.IsEmpty() || EnemyProfile.WeaponId.IsEmpty())
		{
			OutErrors.Add(FString::Printf(TEXT("Enemies.json: '%s' needs 'id' and 'weaponId' (skipped)"), *ProfileName));
			continue;
		}
		EnemyProfiles.Add(FName(*EnemyProfile.Id), MoveTemp(EnemyProfile));
	}
	return true;
}

bool UBVWeaponDataSubsystem::FindWeaponData(FName WeaponId, FBVWeaponData& OutData) const
{
	const FBVWeaponData* Found = Weapons.Find(WeaponId);
	if (!Found)
	{
		return false;
	}
	OutData = *Found;
	return true;
}

TArray<FName> UBVWeaponDataSubsystem::GetWeaponIds() const
{
	TArray<FName> Ids;
	Weapons.GetKeys(Ids);
	return Ids;
}

bool UBVWeaponDataSubsystem::FindAttachmentData(FName AttachmentId, FBVAttachmentData& OutData) const
{
	const FBVAttachmentData* Found = Attachments.Find(AttachmentId);
	if (!Found)
	{
		return false;
	}
	OutData = *Found;
	return true;
}

bool UBVWeaponDataSubsystem::FindEnemyProfile(FName EnemyId, FBVEnemyProfile& OutProfile) const
{
	const FBVEnemyProfile* Found = EnemyProfiles.Find(EnemyId);
	if (!Found)
	{
		return false;
	}
	OutProfile = *Found;
	return true;
}

void UBVWeaponDataSubsystem::PrintTTKTable()
{
	UE_LOG(LogBlackVeil, Log, TEXT("[TTK] BLACK VEIL time-to-kill vs 100 HP (shots x damage = seconds)"));
	TArray<FName> Ids;
	Weapons.GetKeys(Ids);
	Ids.Sort([](const FName& A, const FName& B) { return A.ToString() < B.ToString(); });

	const float Distances[] = { 10.f, 30.f, 60.f, 100.f };
	for (const FName& Id : Ids)
	{
		const FBVWeaponData* Data = Weapons.Find(Id);
		if (!Data)
		{
			continue;
		}
		if (Data->BallisticsType == TEXT("throwable") || Data->BallisticsType == TEXT("melee"))
		{
			UE_LOG(LogBlackVeil, Log, TEXT("[TTK] %-12s (%s) special: see throwable/melee data"),
				*Data->Id, *Data->BallisticsType);
			continue;
		}
		const float Interval = Data->Rpm > 0.f ? 60.f / Data->Rpm : 0.f;
		for (float Distance : Distances)
		{
			const float BaseDamage = FBVBallistics::DamageAtDistance(Data->DamageProfile, Distance);
			const float ChestDamage = BaseDamage * FBVBallistics::ZoneMultiplier(*Data, TEXT("chest"));
			const float HeadDamage = BaseDamage * FBVBallistics::ZoneMultiplier(*Data, TEXT("head"));
			const int32 ChestShots = ChestDamage > 0.f ? FMath::CeilToInt(100.f / ChestDamage) : 0;
			const int32 HeadShots = HeadDamage > 0.f ? FMath::CeilToInt(100.f / HeadDamage) : 0;
			const float ChestTtk = ChestShots > 0 ? (ChestShots - 1) * Interval : -1.f;
			const float HeadTtk = HeadShots > 0 ? (HeadShots - 1) * Interval : -1.f;
			UE_LOG(LogBlackVeil, Log, TEXT("[TTK] %-12s %5.0fm chest %5.1f x%d = %.2fs | head %5.1f x%d = %.2fs"),
				*Data->Id, Distance, ChestDamage, ChestShots, ChestTtk, HeadDamage, HeadShots, HeadTtk);
		}
	}
}
