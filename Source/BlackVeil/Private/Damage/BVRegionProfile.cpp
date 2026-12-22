#include "Damage/BVRegionProfile.h"

EBVBodyRegion UBVRegionProfile::ResolveRegion(FName BoneName) const
{
	if (BoneName.IsNone())
	{
		return FallbackRegion;
	}
	const EBVBodyRegion* Found = BoneToRegion.Find(BoneName);
	return Found ? *Found : FallbackRegion;
}

FName UBVRegionProfile::GetPrimaryBoneForRegion(EBVBodyRegion Region) const
{
	const FName* Found = PrimaryBoneForRegion.Find(Region);
	return Found ? *Found : NAME_None;
}

bool UBVRegionProfile::HasBoneMapping(FName BoneName) const
{
	return !BoneName.IsNone() && BoneToRegion.Contains(BoneName);
}
