#pragma once

#include "CoreMinimal.h"
#include "BVBodyTypes.generated.h"

UENUM(BlueprintType)
enum class EBVBodyRegion : uint8
{
	Head			UMETA(DisplayName = "Head"),
	Neck			UMETA(DisplayName = "Neck"),
	TorsoUpper		UMETA(DisplayName = "Torso Upper"),
	TorsoLower		UMETA(DisplayName = "Torso Lower"),
	Pelvis			UMETA(DisplayName = "Pelvis"),
	ShoulderLeft	UMETA(DisplayName = "Shoulder Left"),
	ShoulderRight	UMETA(DisplayName = "Shoulder Right"),
	UpperArmLeft	UMETA(DisplayName = "Upper Arm Left"),
	UpperArmRight	UMETA(DisplayName = "Upper Arm Right"),
	ForearmLeft		UMETA(DisplayName = "Forearm Left"),
	ForearmRight	UMETA(DisplayName = "Forearm Right"),
	HandLeft		UMETA(DisplayName = "Hand Left"),
	HandRight		UMETA(DisplayName = "Hand Right"),
	ThighLeft		UMETA(DisplayName = "Thigh Left"),
	ThighRight		UMETA(DisplayName = "Thigh Right"),
	KneeLeft		UMETA(DisplayName = "Knee Left"),
	KneeRight		UMETA(DisplayName = "Knee Right"),
	LowerLegLeft	UMETA(DisplayName = "Lower Leg Left"),
	LowerLegRight	UMETA(DisplayName = "Lower Leg Right"),
	FootLeft		UMETA(DisplayName = "Foot Left"),
	FootRight		UMETA(DisplayName = "Foot Right"),
	Equipment		UMETA(DisplayName = "Equipment"),
	Unknown			UMETA(DisplayName = "Unknown")
};

UENUM(BlueprintType)
enum class EBVRegionState : uint8
{
	Normal			UMETA(DisplayName = "Normal"),
	Affected		UMETA(DisplayName = "Affected"),
	ReducedFunction	UMETA(DisplayName = "Reduced Function"),
	Incapacitated	UMETA(DisplayName = "Incapacitated"),
	Unavailable		UMETA(DisplayName = "Unavailable")
};

UENUM(BlueprintType)
enum class EBVBodyGlobalState : uint8
{
	Normal			UMETA(DisplayName = "Normal"),
	Alert			UMETA(DisplayName = "Alert"),
	Injured			UMETA(DisplayName = "Injured"),
	OffBalance		UMETA(DisplayName = "Off Balance"),
	Falling			UMETA(DisplayName = "Falling"),
	ReducedMobility	UMETA(DisplayName = "Reduced Mobility"),
	OnGround		UMETA(DisplayName = "On Ground"),
	Incapacitated	UMETA(DisplayName = "Incapacitated"),
	Unconscious		UMETA(DisplayName = "Unconscious"),
	Surrendered		UMETA(DisplayName = "Surrendered"),
	Recovering		UMETA(DisplayName = "Recovering"),
	Dead			UMETA(DisplayName = "Dead")
};

UENUM(BlueprintType)
enum class EBVHitCategory : uint8
{
	Unknown			UMETA(DisplayName = "Unknown"),
	Ballistic		UMETA(DisplayName = "Ballistic"),
	Blunt			UMETA(DisplayName = "Blunt"),
	Fall				UMETA(DisplayName = "Fall"),
	Explosion			UMETA(DisplayName = "Explosion"),
	PhysicalPush	UMETA(DisplayName = "Physical Push"),
	EquipmentOnly	UMETA(DisplayName = "Equipment Only")
};
