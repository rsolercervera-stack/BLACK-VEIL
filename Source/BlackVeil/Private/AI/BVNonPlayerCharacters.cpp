#include "AI/BVNonPlayerCharacters.h"
#include "AI/BVAIController.h"
#include "AI/BVSquadComponent.h"
#include "Characters/BVPlayerCharacter.h"
#include "Core/BVLog.h"
#include "EngineUtils.h"

ABVEnemyCharacter::ABVEnemyCharacter()
{
	TeamId = EBVTeam::Enemy;
	AIControllerClass = ABVAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	Tags.Add(FName(TEXT("BV_Enemy")));

	MoraleComponent = CreateDefaultSubobject<UBVMoraleComponent>(TEXT("BVMorale"));
	MoraleComponent->Personality = EBVPersonality::Disciplined;

	WeaponComponent = CreateDefaultSubobject<UBVWeaponComponent>(TEXT("BVWeapons"));
}

ABVAllyCharacter::ABVAllyCharacter()
{
	TeamId = EBVTeam::PlayerTeam;
	AIControllerClass = ABVAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	Tags.Add(FName(TEXT("BV_Ally")));
	Callsign = FText::FromString(TEXT("ALLY"));

	MoraleComponent = CreateDefaultSubobject<UBVMoraleComponent>(TEXT("BVMorale"));
	MoraleComponent->Personality = EBVPersonality::Cooperative;

	WeaponComponent = CreateDefaultSubobject<UBVWeaponComponent>(TEXT("BVWeapons"));
}

void ABVAllyCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (MoraleComponent)
	{
		MoraleComponent->Personality = Personality;
	}

	// Register with the player squad so team orders reach this ally.
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ABVPlayerCharacter> It(World); It; ++It)
		{
			if (UBVSquadComponent* Squad = (*It)->GetSquadComponent())
			{
				Squad->RegisterMember(this);
				if (ABVAIController* AI = Cast<ABVAIController>(GetController()))
				{
					Squad->OnSquadOrderChanged.AddDynamic(AI, &ABVAIController::HandleSquadOrderChanged);
					AI->SetSquadOrder(Squad->GetCurrentOrder(), *It);
				}
			}
			break;
		}
	}
}

ABVCivilianCharacter::ABVCivilianCharacter()
{
	TeamId = EBVTeam::Civilian;
	AIControllerClass = ABVAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	Tags.Add(FName(TEXT("BV_Civilian")));

	MoraleComponent = CreateDefaultSubobject<UBVMoraleComponent>(TEXT("BVMorale"));
	MoraleComponent->Personality = EBVPersonality::Nervous;
}
