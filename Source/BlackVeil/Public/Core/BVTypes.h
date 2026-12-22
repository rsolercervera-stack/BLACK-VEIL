#pragma once

#include "CoreMinimal.h"
#include "BVTypes.generated.h"

UENUM(BlueprintType)
enum class EBVDifficulty : uint8
{
	Recruit		UMETA(DisplayName = "Recruit"),
	Operative	UMETA(DisplayName = "Operative"),
	Veteran		UMETA(DisplayName = "Veteran"),
	Custom		UMETA(DisplayName = "Custom")
};

UENUM(BlueprintType)
enum class EBVRealismProfile : uint8
{
	Cinematic	UMETA(DisplayName = "Cinematic"),
	Tactical	UMETA(DisplayName = "Tactical"),
	Realistic	UMETA(DisplayName = "Realistic"),
	Custom		UMETA(DisplayName = "Custom")
};

UENUM(BlueprintType)
enum class EBVTeam : uint8
{
	PlayerTeam	UMETA(DisplayName = "Player Team"),
	Enemy		UMETA(DisplayName = "Enemy"),
	Civilian	UMETA(DisplayName = "Civilian"),
	Neutral		UMETA(DisplayName = "Neutral")
};

UENUM(BlueprintType)
enum class EBVPersonality : uint8
{
	Cautious	UMETA(DisplayName = "Cautious"),
	Nervous		UMETA(DisplayName = "Nervous"),
	Disciplined	UMETA(DisplayName = "Disciplined"),
	Impulsive	UMETA(DisplayName = "Impulsive"),
	Insecure	UMETA(DisplayName = "Insecure"),
	Cooperative	UMETA(DisplayName = "Cooperative")
};

UENUM(BlueprintType)
enum class EBVSurfaceType : uint8
{
	Unknown		UMETA(DisplayName = "Unknown"),
	Concrete	UMETA(DisplayName = "Concrete"),
	Wood		UMETA(DisplayName = "Wood"),
	Metal		UMETA(DisplayName = "Metal"),
	Glass		UMETA(DisplayName = "Glass"),
	Stone		UMETA(DisplayName = "Stone"),
	Dirt		UMETA(DisplayName = "Dirt"),
	Ceramic		UMETA(DisplayName = "Ceramic"),
	Fabric		UMETA(DisplayName = "Fabric"),
	Plastic		UMETA(DisplayName = "Plastic"),
	Water		UMETA(DisplayName = "Water")
};

UENUM(BlueprintType)
enum class EBVGait : uint8
{
	Walk		UMETA(DisplayName = "Walk"),
	Sprint		UMETA(DisplayName = "Sprint"),
	Crouch		UMETA(DisplayName = "Crouch"),
	Prone		UMETA(DisplayName = "Prone"),
	ADSWalk		UMETA(DisplayName = "ADS Walk")
};

UENUM(BlueprintType)
enum class EBVWeaponCategory : uint8
{
	AssaultRifle	UMETA(DisplayName = "Assault Rifle"),
	SubmachineGun	UMETA(DisplayName = "Submachine Gun"),
	Shotgun			UMETA(DisplayName = "Shotgun"),
	Pistol			UMETA(DisplayName = "Pistol"),
	PrecisionRifle	UMETA(DisplayName = "Precision Rifle"),
	Equipment		UMETA(DisplayName = "Equipment"),
	LightMachineGun	UMETA(DisplayName = "Light Machine Gun"), // U2 (appended: keeps serialized values stable)
	Melee			UMETA(DisplayName = "Melee"), // U2
	Throwable		UMETA(DisplayName = "Throwable") // U2
};

UENUM(BlueprintType)
enum class EBVFireMode : uint8
{
	Safe		UMETA(DisplayName = "Safe"),
	SemiAuto	UMETA(DisplayName = "Semi-Auto"),
	FullAuto	UMETA(DisplayName = "Full-Auto"),
	Burst		UMETA(DisplayName = "Burst") // U2 (appended: keeps serialized values stable)
};

UENUM(BlueprintType)
enum class EBVWeaponState : uint8
{
	Unequipped	UMETA(DisplayName = "Unequipped"),
	Equipping	UMETA(DisplayName = "Equipping"),
	Idle		UMETA(DisplayName = "Idle"),
	Aiming		UMETA(DisplayName = "Aiming"),
	Firing		UMETA(DisplayName = "Firing"),
	Reloading	UMETA(DisplayName = "Reloading"),
	Inspecting	UMETA(DisplayName = "Inspecting"),
	Switching	UMETA(DisplayName = "Switching"),
	Blocked		UMETA(DisplayName = "Blocked"),
	Disabled	UMETA(DisplayName = "Disabled")
};

UENUM(BlueprintType)
enum class EBVAIState : uint8
{
	Idle			UMETA(DisplayName = "Idle"),
	Patrol			UMETA(DisplayName = "Patrol"),
	Curious			UMETA(DisplayName = "Curious"),
	Investigating	UMETA(DisplayName = "Investigating"),
	Alert			UMETA(DisplayName = "Alert"),
	Searching		UMETA(DisplayName = "Searching"),
	Defensive		UMETA(DisplayName = "Defensive"),
	Engaged			UMETA(DisplayName = "Engaged"),
	Following		UMETA(DisplayName = "Following"),
	Holding			UMETA(DisplayName = "Holding"),
	Retreating		UMETA(DisplayName = "Retreating"),
	Frightened		UMETA(DisplayName = "Frightened"),
	Surrendering	UMETA(DisplayName = "Surrendering"),
	Surrendered		UMETA(DisplayName = "Surrendered"),
	Injured			UMETA(DisplayName = "Injured"),
	Incapacitated	UMETA(DisplayName = "Incapacitated"),
	Assisting		UMETA(DisplayName = "Assisting"),
	Unconscious		UMETA(DisplayName = "Unconscious"),
	Inactive		UMETA(DisplayName = "Inactive")
};

UENUM(BlueprintType)
enum class EBVSquadOrder : uint8
{
	FollowPlayer	UMETA(DisplayName = "Follow Player"),
	HoldPosition	UMETA(DisplayName = "Hold Position"),
	Regroup			UMETA(DisplayName = "Regroup"),
	Cancel			UMETA(DisplayName = "Cancel")
};

UENUM(BlueprintType)
enum class EBVObjectiveType : uint8
{
	ReachLocation		UMETA(DisplayName = "Reach Location"),
	FindCharacter		UMETA(DisplayName = "Find Character"),
	InteractObject		UMETA(DisplayName = "Interact Object"),
	RecoverItem			UMETA(DisplayName = "Recover Item"),
	ProtectCharacter	UMETA(DisplayName = "Protect Character"),
	RescueCivilian		UMETA(DisplayName = "Rescue Civilian"),
	EscortCharacter		UMETA(DisplayName = "Escort Character"),
	FinishConversation	UMETA(DisplayName = "Finish Conversation"),
	DiscoverInfo		UMETA(DisplayName = "Discover Info"),
	FinishSequence		UMETA(DisplayName = "Finish Sequence"),
	Evacuate			UMETA(DisplayName = "Evacuate"),
	Custom				UMETA(DisplayName = "Custom")
};

UENUM(BlueprintType)
enum class EBVObjectiveState : uint8
{
	Hidden		UMETA(DisplayName = "Hidden"),
	Available	UMETA(DisplayName = "Available"),
	Active		UMETA(DisplayName = "Active"),
	Completed	UMETA(DisplayName = "Completed"),
	Failed		UMETA(DisplayName = "Failed"),
	Optional	UMETA(DisplayName = "Optional"),
	Skipped		UMETA(DisplayName = "Skipped")
};

UENUM(BlueprintType)
enum class EBVHudMode : uint8
{
	Full		UMETA(DisplayName = "Full"),
	Minimal		UMETA(DisplayName = "Minimal"),
	Clean		UMETA(DisplayName = "Clean")
};
