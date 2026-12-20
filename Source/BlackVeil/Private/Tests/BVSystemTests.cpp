#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Damage/BVLocalizedDamageComponent.h"
#include "Damage/BVRegionProfile.h"
#include "Inventory/BVInventoryComponent.h"
#include "AI/BVMoraleComponent.h"
#include "Weapons/BVWeaponDefinition.h"
#include "Weapons/BVWeaponComponent.h"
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

#endif // WITH_DEV_AUTOMATION_TESTS
