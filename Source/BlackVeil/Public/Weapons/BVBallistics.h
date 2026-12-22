#pragma once

#include "CoreMinimal.h"
#include "Data/BVWeaponDataSubsystem.h"

/**
 * Pure ballistic math shared by the weapon component, the TTK table and the
 * throwable actor. This is a faithful port of legacy-web/src/weapons/
 * ballistics.ts: same formulas, same units (angles in degrees, distances in
 * metres, cadence in RPM), so the JSON tuning behaves identically in both
 * builds. Header-only and world-free on purpose: the automation tests
 * exercise it directly (BLACK VEIL.Weapons.BallisticsMath).
 */
struct FBVBallistics
{
	/** Damage at `DistM` by linear interpolation of the profile curve.
	 *  Before the first point: first value. Beyond the last point: the last
	 *  value is held (range limiting is the caller's job, e.g. trace length). */
	static float DamageAtDistance(const TArray<FBVWeaponDamagePoint>& Profile, float DistM)
	{
		if (Profile.Num() == 0)
		{
			return 0.f;
		}
		if (DistM <= Profile[0].Dist)
		{
			return Profile[0].Dmg;
		}
		for (int32 i = 1; i < Profile.Num(); ++i)
		{
			const FBVWeaponDamagePoint& A = Profile[i - 1];
			const FBVWeaponDamagePoint& B = Profile[i];
			if (DistM <= B.Dist)
			{
				const float T = (B.Dist > A.Dist) ? (DistM - A.Dist) / (B.Dist - A.Dist) : 0.f;
				return A.Dmg + (B.Dmg - A.Dmg) * T;
			}
		}
		return Profile[Profile.Num() - 1].Dmg;
	}

	/** Radial (explosion) damage: falls to 0 outside the profile's last point. */
	static float RadialDamageAt(const TArray<FBVWeaponDamagePoint>& Profile, float DistM)
	{
		if (Profile.Num() == 0 || DistM > Profile[Profile.Num() - 1].Dist)
		{
			return 0.f;
		}
		return DamageAtDistance(Profile, DistM);
	}

	/** Zone multiplier from the weapon data, with the web fallback chain
	 *  (arm* -> arm, leg* -> leg, hand* -> hand, foot* -> foot, else 1). */
	static float ZoneMultiplier(const FBVWeaponData& Data, const FString& Zone)
	{
		if (Zone.IsEmpty())
		{
			return 1.f;
		}
		if (const float* Found = Data.ZoneMultipliers.Find(Zone))
		{
			return *Found;
		}
		const TCHAR* PrefixFallbacks[][2] = {
			{ TEXT("arm"), TEXT("arm") },
			{ TEXT("leg"), TEXT("leg") },
			{ TEXT("hand"), TEXT("hand") },
			{ TEXT("foot"), TEXT("foot") }
		};
		for (const auto& Pair : PrefixFallbacks)
		{
			if (Zone.StartsWith(Pair[0], ESearchCase::IgnoreCase))
			{
				if (const float* Fallback = Data.ZoneMultipliers.Find(Pair[1]))
				{
					return *Fallback;
				}
			}
		}
		return 1.f;
	}

	/** Classifies a skeletal bone name into a damage zone key understood by
	 *  the JSON zoneMultipliers maps. Unknown bones land on "chest" (the
	 *  torso default) so capsule-only characters still take sane damage. */
	static FString ResolveZoneFromBone(FName BoneName)
	{
		const FString Bone = BoneName.ToString().ToLower();
		if (Bone.IsEmpty() || Bone == TEXT("none"))
		{
			return TEXT("chest");
		}
		const auto Contains = [&Bone](const TCHAR* Needle) { return Bone.Contains(Needle); };
		if (Contains(TEXT("head")) || Contains(TEXT("skull")) || Contains(TEXT("face")) || Contains(TEXT("jaw")))
		{
			return TEXT("head");
		}
		if (Contains(TEXT("neck")))
		{
			return TEXT("neck");
		}
		if (Contains(TEXT("hand")) || Contains(TEXT("finger")) || Contains(TEXT("thumb")) || Contains(TEXT("palm")))
		{
			return TEXT("hand");
		}
		if (Contains(TEXT("foot")) || Contains(TEXT("toe")) || Contains(TEXT("ankle")) || Contains(TEXT("heel")))
		{
			return TEXT("foot");
		}
		if (Contains(TEXT("abdomen")) || Contains(TEXT("pelvis")) || Contains(TEXT("stomach")) || Contains(TEXT("waist")) || Contains(TEXT("hip")))
		{
			return TEXT("abdomen");
		}
		if (Contains(TEXT("forearm")) || Contains(TEXT("upperarm")) || Contains(TEXT("upper_arm")) || Contains(TEXT("lowerarm"))
			|| Contains(TEXT("arm")) || Contains(TEXT("shoulder")) || Contains(TEXT("elbow")) || Contains(TEXT("wrist")) || Contains(TEXT("clavicle")))
		{
			return TEXT("arm");
		}
		if (Contains(TEXT("thigh")) || Contains(TEXT("shin")) || Contains(TEXT("calf")) || Contains(TEXT("leg")) || Contains(TEXT("knee")))
		{
			return TEXT("leg");
		}
		// spine/chest/torso and anything unrecognised: torso default.
		return TEXT("chest");
	}

	static float ZoneMultiplierForBone(const FBVWeaponData& Data, FName BoneName)
	{
		return ZoneMultiplier(Data, ResolveZoneFromBone(BoneName));
	}

	/** Maps explicit ballistic damage (HP-like points against a 100 HP
	 *  reference) onto the normalised 0..1 intensity consumed by
	 *  UBVLocalizedDamageComponent. A 100+ damage hit saturates; tiny hits
	 *  keep a small floor so region reactions still register. */
	static float IntensityFromDamage(float Damage)
	{
		if (Damage <= 0.f)
		{
			return 0.f;
		}
		return FMath::Clamp(Damage / 100.f, 0.02f, 1.0f);
	}

	/** Seconds between trigger pulls, mirroring the web shotInterval():
	 *  sniper/shotgun cycle (chamber) times dominate the nominal RPM. */
	static float ShotIntervalSeconds(const FBVWeaponData& Data)
	{
		const float ByRpm = (Data.Rpm > 0.f) ? (60.f / Data.Rpm) : 0.f;
		const float Cycle = (Data.WeaponClass == TEXT("sniper") || Data.WeaponClass == TEXT("shotgun"))
			? Data.ChamberTime : 0.f;
		return FMath::Max3(ByRpm, Cycle, 0.05f);
	}

	/** Recoil pattern step for shot index `n`: [yawDeg, pitchDeg]. After the
	 *  pattern ends it repeats from patternRepeatFromIndex (web semantics). */
	static FVector2D RecoilPatternAt(const FBVWeaponData& Data, int32 ShotIndex)
	{
		const TArray<FVector2D>& Pattern = Data.RecoilPattern;
		if (Pattern.Num() == 0)
		{
			return FVector2D::ZeroVector;
		}
		if (ShotIndex < Pattern.Num())
		{
			return Pattern[ShotIndex];
		}
		const int32 From = Data.RecoilPatternRepeatFromIndex;
		if (From < 0 || From >= Pattern.Num())
		{
			return Pattern[ShotIndex % Pattern.Num()];
		}
		return Pattern[From + ((ShotIndex - From) % (Pattern.Num() - From))];
	}

	struct FRecoilStep
	{
		float YawDeg = 0.f;
		float PitchDeg = 0.f;
	};

	/** Pattern step + controlled randomness + first-shot/stance scaling.
	 *  `Random01` is a caller-supplied 0..1 sample (keeps this pure/testable).
	 *  Attachment multipliers are applied by the caller. */
	static FRecoilStep RecoilStepAt(const FBVWeaponData& Data, int32 ShotIndex, float Random01,
		float AdsAmount, bool bCrouch, bool bProne)
	{
		const FVector2D Base = RecoilPatternAt(Data, ShotIndex);
		const float Rand = 1.f + ((Random01 * 2.f) - 1.f) * Data.RecoilRandomness;
		float Scale = (ShotIndex == 0) ? Data.RecoilFirstShotMultiplier : 1.f;
		Scale *= 1.f - (1.f - Data.RecoilAdsMultiplier) * FMath::Clamp(AdsAmount, 0.f, 1.f);
		if (bCrouch)
		{
			Scale *= Data.RecoilCrouchMultiplier;
		}
		if (bProne)
		{
			Scale *= Data.RecoilProneMultiplier;
		}
		FRecoilStep Step;
		Step.YawDeg = Base.X * Rand * Scale;
		Step.PitchDeg = Base.Y * Rand * Scale;
		return Step;
	}

	/** Total cone half-angle in degrees for the next shot (web computeSpreadDeg). */
	static float ComputeSpreadDegrees(const FBVWeaponData& Data, float AdsAmount, float SpeedMps,
		bool bSprinting, bool bGrounded, bool bCrouch, bool bProne, float BloomDeg)
	{
		float Deg = Data.SpreadHipBase + (Data.SpreadAdsBase - Data.SpreadHipBase) * FMath::Clamp(AdsAmount, 0.f, 1.f);
		if (SpeedMps > 1.2f)
		{
			Deg += Data.SpreadMovingPenalty * FMath::Min(1.f, SpeedMps / 6.f);
		}
		if (bSprinting)
		{
			Deg += Data.SpreadSprintFirePenalty;
		}
		if (!bGrounded)
		{
			Deg += Data.SpreadJumpPenalty;
		}
		if (bCrouch)
		{
			Deg *= Data.SpreadCrouchMultiplier;
		}
		if (bProne)
		{
			Deg *= Data.SpreadProneMultiplier;
		}
		Deg += BloomDeg;
		return FMath::Max(0.005f, Deg);
	}
};
