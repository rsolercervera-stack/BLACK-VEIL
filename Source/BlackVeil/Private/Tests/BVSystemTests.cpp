#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Damage/BVLocalizedDamageComponent.h"
#include "Damage/BVRegionProfile.h"
#include "Inventory/BVInventoryComponent.h"
#include "AI/BVMoraleComponent.h"
#include "Weapons/BVWeaponDefinition.h"
#include "Weapons/BVWeaponComponent.h"
#include "Weapons/BVBallistics.h" // U2: pure ballistic math under test
#include "Movement/BVMovementComponent.h"

/**
 * Pure-logic automation tests for the BLACK VEIL signature systems.
 * They exercise components without a world/pawn, which is exactly the point:
 * body-condition, inventory and morale rules must be deterministic and
 * testable in isolation. Run with: Automation RunTests BLACK VEIL
 */

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBVLocalizedDamageTest, "BLACK VEIL.Damage.LocalizedBodyStates", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBVLocalizedDamageTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	UBVLocalizedDamageComponent* Damage = NewObject<UBVLocalizedDamageComponent>();
	Damage->RealismProfile = EBVRealismProfile::Tactical;
	Damage->ResetAllRegions();

	TestEqual(TEXT("All regions start Normal"), (int32)Damage->GetRegionState(EBVBodyRegion::ThighLeft), (int32)EBVRegionState::Normal);
	TestTrue(TEXT("Mobility starts at 1.0"), FMath::IsNearlyEqual(Damage->GetMobilityFactor(), 1.0f));

	// One strong leg hit: region incapacitated, mobility reduced, NOT global incapacitation.
	Damage->ApplyHitToRegion(EBVBodyRegion::ThighLeft, 0.9f, 1001);
	TestEqual(TEXT("Thigh incapacitated by strong hit"), (int32)Damage->GetRegionState(EBVBodyRegion::ThighLeft), (int32)EBVRegionState::Incapacitated);
	TestTrue(TEXT("Mobility reduced by one leg"), Damage->GetMobilityFactor() < 0.75f);
	TestFalse(TEXT("One leg down is not full incapacitation"), Damage->IsIncapacitated());

	// Duplicate event id must be a deterministic no-op (even with max intensity).
	const EBVRegionState BeforeDuplicate = Damage->GetRegionState(EBVBodyRegion::Head);
	Damage->ApplyHitToRegion(EBVBodyRegion::Head, 1.0f, 1001);
	TestEqual(TEXT("Duplicate EventId is a no-op"), (int32)Damage->GetRegionState(EBVBodyRegion::Head), (int32)BeforeDuplicate);

	// Both legs down: grounded by injury, mobility near zero.
	Damage->ApplyHitToRegion(EBVBodyRegion::ThighRight, 0.9f, 1002);
	TestTrue(TEXT("Both legs down grounds the character"), Damage->IsGroundedByInjury());
	TestTrue(TEXT("Grounded mobility is minimal"), Damage->GetMobilityFactor() <= 0.11f);

	// Equipment absorbs: never worse than Affected.
	Damage->ApplyHitToRegion(EBVBodyRegion::Equipment, 1.0f, 1003);
	TestEqual(TEXT("Equipment capped at Affected"), (int32)Damage->GetRegionState(EBVBodyRegion::Equipment), (int32)EBVRegionState::Affected);

	// Arm incapacitation removes arm function.
	Damage->ApplyHitToRegion(EBVBodyRegion::HandRight, 0.9f, 1004);
	TestFalse(TEXT("Right arm unusable after hand incapacitation"), Damage->CanUseArm(false));
	TestTrue(TEXT("Left arm still usable"), Damage->CanUseArm(true));

	// Reset restores everything.
	Damage->ResetAllRegions();
	TestEqual(TEXT("Reset restores leg"), (int32)Damage->GetRegionState(EBVBodyRegion::ThighLeft), (int32)EBVRegionState::Normal);
	TestTrue(TEXT("Reset restores mobility"), FMath::IsNearlyEqual(Damage->GetMobilityFactor(), 1.0f));
	TestFalse(TEXT("Reset clears incapacitation"), Damage->IsIncapacitated());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBVRegionProfileTest, "BLACK VEIL.Damage.RegionProfileMapping", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBVRegionProfileTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	UBVRegionProfile* Profile = NewObject<UBVRegionProfile>();
	Profile->BoneToRegion.Add(TEXT("thigh_l"), EBVBodyRegion::ThighLeft);
	Profile->BoneToRegion.Add(TEXT("head"), EBVBodyRegion::Head);
	Profile->FallbackRegion = EBVBodyRegion::Equipment;

	TestEqual(TEXT("Known bone maps to its region"), (int32)Profile->ResolveRegion(TEXT("thigh_l")), (int32)EBVBodyRegion::ThighLeft);
	TestEqual(TEXT("Unknown bone uses safe fallback"), (int32)Profile->ResolveRegion(TEXT("nonexistent_bone")), (int32)EBVBodyRegion::Equipment);
	TestEqual(TEXT("Missing bone uses safe fallback"), (int32)Profile->ResolveRegion(NAME_None), (int32)EBVBodyRegion::Equipment);
	TestTrue(TEXT("HasBoneMapping true for known bone"), Profile->HasBoneMapping(TEXT("head")));
	TestFalse(TEXT("HasBoneMapping false for unknown bone"), Profile->HasBoneMapping(TEXT("nope")));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBVInventoryTest, "BLACK VEIL.Inventory.NoNegativeAmmo", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBVInventoryTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	UBVInventoryComponent* Inventory = NewObject<UBVInventoryComponent>();
	Inventory->AddItem(TEXT("VXR-4"), 90);
	TestEqual(TEXT("Reserve added"), Inventory->GetItemCount(TEXT("VXR-4")), 90);
	TestTrue(TEXT("Remove within count succeeds"), Inventory->RemoveItem(TEXT("VXR-4"), 30));
	TestEqual(TEXT("Reserve after remove"), Inventory->GetItemCount(TEXT("VXR-4")), 60);
	TestFalse(TEXT("Remove beyond count is refused"), Inventory->RemoveItem(TEXT("VXR-4"), 61));
	TestEqual(TEXT("Count unchanged after refused remove"), Inventory->GetItemCount(TEXT("VXR-4")), 60);
	Inventory->SetItemCount(TEXT("VXR-4"), -5);
	TestEqual(TEXT("Negative counts clamp to zero"), Inventory->GetItemCount(TEXT("VXR-4")), 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBVMoraleTest, "BLACK VEIL.AI.MoraleThresholds", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBVMoraleTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	UBVMoraleComponent* Morale = NewObject<UBVMoraleComponent>();
	Morale->Personality = EBVPersonality::Nervous;
	Morale->ResetMorale();
	TestTrue(TEXT("Morale starts full"), FMath::IsNearlyEqual(Morale->GetMorale01(), 1.0f));
TestTrue(TEXT("Standalone morale has no owner"), Morale->GetOwner() == nullptr);

// Exercise the flee branch independently of surrender.
Morale->ApplyMoraleDelta(-0.5f, TEXT("AutomationFlee"));
TestTrue(TEXT("Flee threshold crossed"), Morale->ShouldFlee());
TestFalse(TEXT("Flee does not require surrender"), Morale->ShouldSurrender());

Morale->ResetMorale();
TestFalse(TEXT("Reset clears flee"), Morale->ShouldFlee());
TestTrue(TEXT("Reset restores full morale"), FMath::IsNearlyEqual(Morale->GetMorale01(), 1.0f));

	for (int32 Index = 0; Index < 3; ++Index)
	{
		Morale->NotifyDamaged(1.0f);
	}
	TestTrue(TEXT("Nervous morale crosses surrender threshold after repeated damage"), Morale->GetMorale01() <= Morale->SurrenderThreshold);
	TestTrue(TEXT("ShouldSurrender reports true"), Morale->ShouldSurrender());

	Morale->ResetMorale();
	TestFalse(TEXT("Reset clears surrender"), Morale->ShouldSurrender());

// Verify clamping without bypassing normal morale updates.
Morale->ApplyMoraleDelta(-10.0f, TEXT("AutomationLowerBound"));
TestTrue(TEXT("Morale lower bound"), FMath::IsNearlyZero(Morale->GetMorale01()));

Morale->ApplyMoraleDelta(10.0f, TEXT("AutomationUpperBound"));
TestTrue(TEXT("Morale upper bound"), FMath::IsNearlyEqual(Morale->GetMorale01(), 1.0f));

Morale->ResetMorale();

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBVWeaponDefinitionTest, "BLACK VEIL.Weapon.DefinitionValidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBVWeaponDefinitionTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	UBVWeaponDefinition* Definition = NewObject<UBVWeaponDefinition>();
	Definition->WeaponId = TEXT("VXR-4");
	Definition->MagazineSize = 30;
	Definition->RoundsPerMinute = 600.0f;
	TestEqual(TEXT("WeaponId stored"), Definition->WeaponId.ToString(), FString(TEXT("VXR-4")));
	TestTrue(TEXT("Fire interval = 60/RPM"), FMath::IsNearlyEqual(Definition->GetFireIntervalSeconds(), 0.1f, 0.0001f));
	TestTrue(TEXT("Magazine size sane"), Definition->MagazineSize > 0);

	UBVWeaponDefinition* RifleFallback = NewObject<UBVWeaponDefinition>();
	RifleFallback->RoundsPerMinute = 0.0f;
	TestTrue(TEXT("Zero RPM does not divide by zero"), RifleFallback->GetFireIntervalSeconds() > 0.0f);

	// A world-less weapon component must report an empty, safe state.
	UBVWeaponComponent* Weapons = NewObject<UBVWeaponComponent>();
	TestFalse(TEXT("No weapon at construction"), Weapons->HasCurrentWeapon());
	TestEqual(TEXT("No magazine ammo without weapon"), Weapons->GetMagazineAmmo(), 0);
	TestEqual(TEXT("No reserve ammo without weapon"), Weapons->GetReserveAmmo(), 0);
	TestTrue(TEXT("No current weapon id"), Weapons->GetCurrentWeaponId().IsNone());
	TestFalse(TEXT("Fire diagnostics off by default"), Weapons->IsFireDiagnosticsEnabled());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBVMovementCrouchTest, "BLACK VEIL.Movement.CrouchEnabled", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBVMovementCrouchTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	UBVMovementComponent* Movement = NewObject<UBVMovementComponent>();
	// Regression (Phase 012): ACharacter::Crouch refuses unless the movement
	// component allows it; BV characters must always be able to crouch.
	TestTrue(TEXT("Crouch enabled on BV movement component"), Movement->CanEverCrouch());
	TestTrue(TEXT("Crouched half height >= capsule radius"), Movement->GetCrouchedHalfHeight() >= 42.0f);
	TestTrue(TEXT("Prone half height default >= capsule radius + margin"), Movement->ProneCapsuleHalfHeight >= 46.0f);
	TestFalse(TEXT("Not prone at construction"), Movement->IsProne());
	TestFalse(TEXT("Not sprinting at construction"), Movement->IsSprintingEffective());

	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBVBallisticsMathTest, "BLACK VEIL.Weapons.BallisticsMath", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBVBallisticsMathTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	FBVWeaponData Data;
	Data.Id = TEXT("test");
	Data.WeaponClass = TEXT("sniper");
	Data.Rpm = 46.0f;
	Data.ChamberTime = 1.3f;
	auto AddPoint = [&Data](float Dist, float Dmg)
	{
		FBVWeaponDamagePoint Point;
		Point.Dist = Dist;
		Point.Dmg = Dmg;
		Data.DamageProfile.Add(Point);
	};
	AddPoint(0.f, 110.f);
	AddPoint(100.f, 105.f);

	TestTrue(TEXT("Damage at 0m is the first profile point"), FMath::IsNearlyEqual(FBVBallistics::DamageAtDistance(Data.DamageProfile, 0.f), 110.f, 0.001f));
	TestTrue(TEXT("Damage interpolates linearly at 50m"), FMath::IsNearlyEqual(FBVBallistics::DamageAtDistance(Data.DamageProfile, 50.f), 107.5f, 0.001f));
	TestTrue(TEXT("Damage holds past the last point"), FMath::IsNearlyEqual(FBVBallistics::DamageAtDistance(Data.DamageProfile, 900.f), 105.f, 0.001f));
	TestTrue(TEXT("Empty profile deals no damage"), FMath::IsNearlyEqual(FBVBallistics::DamageAtDistance(TArray<FBVWeaponDamagePoint>(), 10.f), 0.f, 0.001f));

	Data.ZoneMultipliers.Add(TEXT("head"), 2.5f);
	Data.ZoneMultipliers.Add(TEXT("arm"), 0.7f);
	Data.ZoneMultipliers.Add(TEXT("leg"), 0.7f);
	TestTrue(TEXT("Head zone multiplier"), FMath::IsNearlyEqual(FBVBallistics::ZoneMultiplier(Data, TEXT("head")), 2.5f, 0.001f));
	TestTrue(TEXT("arm_l falls back to arm"), FMath::IsNearlyEqual(FBVBallistics::ZoneMultiplier(Data, TEXT("arm_l")), 0.7f, 0.001f));
	TestTrue(TEXT("Unknown zone defaults to 1"), FMath::IsNearlyEqual(FBVBallistics::ZoneMultiplier(Data, TEXT("wing")), 1.0f, 0.001f));
	TestEqual(TEXT("head bone -> head zone"), FBVBallistics::ResolveZoneFromBone(TEXT("head")), FString(TEXT("head")));
	TestEqual(TEXT("thigh_r bone -> leg zone"), FBVBallistics::ResolveZoneFromBone(TEXT("thigh_r")), FString(TEXT("leg")));
	TestEqual(TEXT("forearm_l bone -> arm zone"), FBVBallistics::ResolveZoneFromBone(TEXT("forearm_l")), FString(TEXT("arm")));
	TestEqual(TEXT("missing bone -> chest zone"), FBVBallistics::ResolveZoneFromBone(NAME_None), FString(TEXT("chest")));

	TestTrue(TEXT("Sniper interval dominated by RPM"), FMath::IsNearlyEqual(FBVBallistics::ShotIntervalSeconds(Data), 60.0f / 46.0f, 0.001f));
	Data.WeaponClass = TEXT("assault_rifle");
	Data.Rpm = 600.0f;
	TestTrue(TEXT("Rifle interval = 60/RPM"), FMath::IsNearlyEqual(FBVBallistics::ShotIntervalSeconds(Data), 0.1f, 0.001f));

	TestTrue(TEXT("36 damage -> 0.36 intensity"), FMath::IsNearlyEqual(FBVBallistics::IntensityFromDamage(36.f), 0.36f, 0.001f));
	TestTrue(TEXT("Huge damage saturates intensity"), FMath::IsNearlyEqual(FBVBallistics::IntensityFromDamage(500.f), 1.0f, 0.001f));
	TestTrue(TEXT("Zero damage -> zero intensity"), FMath::IsNearlyEqual(FBVBallistics::IntensityFromDamage(0.f), 0.0f, 0.001f));

	Data.RecoilPattern.Add(FVector2D(0.0f, 1.1f));
	Data.RecoilPattern.Add(FVector2D(0.15f, 1.15f));
	Data.RecoilPatternRepeatFromIndex = 1;
	TestTrue(TEXT("Pattern index 0"), FMath::IsNearlyEqual(FBVBallistics::RecoilPatternAt(Data, 0).Y, 1.1f, 0.001f));
	TestTrue(TEXT("Pattern repeats from index 1"), FMath::IsNearlyEqual(FBVBallistics::RecoilPatternAt(Data, 3).Y, 1.15f, 0.001f));

	Data.SpreadHipBase = 3.0f;
	Data.SpreadAdsBase = 0.15f;
	Data.SpreadSprintFirePenalty = 5.0f;
	TestTrue(TEXT("Hip spread at rest"), FMath::IsNearlyEqual(FBVBallistics::ComputeSpreadDegrees(Data, 0.f, 0.f, false, true, false, false, 0.f), 3.0f, 0.001f));
	TestTrue(TEXT("ADS spread at full aim"), FMath::IsNearlyEqual(FBVBallistics::ComputeSpreadDegrees(Data, 1.f, 0.f, false, true, false, false, 0.f), 0.15f, 0.001f));
	TestTrue(TEXT("Sprint penalty adds"), FMath::IsNearlyEqual(FBVBallistics::ComputeSpreadDegrees(Data, 0.f, 0.f, true, true, false, false, 0.f), 8.0f, 0.001f));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBVWeaponAttachmentSafetyTest, "BLACK VEIL.Weapons.AttachmentStateSafe", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBVWeaponAttachmentSafetyTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	// World-less component: every U2 query must fail safe, never crash.
	UBVWeaponComponent* Weapons = NewObject<UBVWeaponComponent>();
	TestFalse(TEXT("Attach without weapon refuses"), Weapons->AttachAttachment(TEXT("red_dot")));
	TestFalse(TEXT("Detach without weapon refuses"), Weapons->DetachAttachment(TEXT("red_dot")));
	TestTrue(TEXT("No attachments fitted"), Weapons->GetAttachedAttachments().Num() == 0);
	TestTrue(TEXT("Mod defaults to 1.0"), FMath::IsNearlyEqual(Weapons->GetAttachmentMod(TEXT("recoilMult")), 1.0f, 0.001f));
	TestFalse(TEXT("Not a throwable without weapon"), Weapons->IsCurrentThrowable());
	TestFalse(TEXT("Not melee without weapon"), Weapons->IsCurrentMelee());
	TestTrue(TEXT("No explicit damage without JSON"), FMath::IsNearlyEqual(Weapons->GetExplicitDamageAtDistance(10.f, TEXT("chest")), 0.0f, 0.001f));
	TestEqual(TEXT("Effective magazine 0 without weapon"), Weapons->GetEffectiveMagazineSize(), 0);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
