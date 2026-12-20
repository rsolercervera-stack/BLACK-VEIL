#include "UI/BVHUDWidget.h"
#include "Core/BVGameInstance.h"
#include "Core/BVLog.h"
#include "Settings/BVSettingsSubsystem.h"
#include "Characters/BVCharacterBase.h"
#include "Damage/BVLocalizedDamageComponent.h"
#include "Campaign/BVMissionSubsystem.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Blueprint/WidgetTree.h"

void UBVHUDWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildFallbackLayoutIfNeeded();
}

namespace
{
	void ConfigureCanvasSlot(UWidget* Widget, const FAnchors& Anchors, const FVector2D& Alignment,
		const FVector2D& Position, const FVector2D& Size)
	{
		if (!Widget || !Widget->Slot)
		{
			return;
		}
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot))
		{
			CanvasSlot->SetAnchors(Anchors);
			CanvasSlot->SetAlignment(Alignment);
			CanvasSlot->SetPosition(Position);
			CanvasSlot->SetSize(Size);
			CanvasSlot->SetAutoSize(false);
		}
	}

	UTextBlock* MakeHudText(UWidgetTree* Tree, UCanvasPanel* Parent, const TCHAR* Name, int32 FontSize)
	{
		UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(Name));
		Parent->AddChildToCanvas(Text);
		Text->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		FSlateFontInfo HudFont = Text->GetFont();
		HudFont.Size = FontSize;
		Text->SetFont(HudFont);
		Text->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Text;
	}
}

void UBVHUDWidget::BuildFallbackLayoutIfNeeded()
{
	if (!WidgetTree)
	{
		return;
	}
	if (AmmoText || CreatedAmmoText)
	{
		return; // Blueprint layout is providing the widgets.
	}

	UCanvasPanel* Canvas = WidgetTree->RootWidget ? Cast<UCanvasPanel>(WidgetTree->RootWidget) : nullptr;
	if (!Canvas)
	{
		Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(TEXT("BVHUDCanvas")));
		WidgetTree->RootWidget = Canvas;
	}
	if (!Canvas)
	{
		UE_LOG(LogBlackVeil, Warning, TEXT("BV HUD: failed to create fallback canvas."));
		return;
	}

	CreatedAmmoText = MakeHudText(WidgetTree, Canvas, TEXT("BVAmmoText"), 26);
	ConfigureCanvasSlot(CreatedAmmoText, FAnchors(1.0f, 1.0f, 1.0f, 1.0f), FVector2D(1.0f, 1.0f), FVector2D(-28.0f, -30.0f), FVector2D(240.0f, 38.0f));

	CreatedWeaponNameText = MakeHudText(WidgetTree, Canvas, TEXT("BVWeaponNameText"), 16);
	ConfigureCanvasSlot(CreatedWeaponNameText, FAnchors(1.0f, 1.0f, 1.0f, 1.0f), FVector2D(1.0f, 1.0f), FVector2D(-28.0f, -68.0f), FVector2D(240.0f, 26.0f));

	CreatedPromptText = MakeHudText(WidgetTree, Canvas, TEXT("BVPromptText"), 20);
	CreatedPromptText->SetJustification(ETextJustify::Center);
	CreatedPromptText->SetVisibility(ESlateVisibility::Collapsed);
	ConfigureCanvasSlot(CreatedPromptText, FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f), FVector2D(0.0f, 130.0f), FVector2D(520.0f, 34.0f));

	CreatedMessageText = MakeHudText(WidgetTree, Canvas, TEXT("BVMessageText"), 20);
	CreatedMessageText->SetJustification(ETextJustify::Center);
	CreatedMessageText->SetVisibility(ESlateVisibility::Collapsed);
	ConfigureCanvasSlot(CreatedMessageText, FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f), FVector2D(0.0f, -150.0f), FVector2D(720.0f, 34.0f));

	CreatedObjectiveText = MakeHudText(WidgetTree, Canvas, TEXT("BVObjectiveText"), 18);
	ConfigureCanvasSlot(CreatedObjectiveText, FAnchors(0.0f, 0.0f, 0.0f, 0.0f), FVector2D(0.0f, 0.0f), FVector2D(28.0f, 24.0f), FVector2D(560.0f, 30.0f));

	CreatedBodyStateText = MakeHudText(WidgetTree, Canvas, TEXT("BVBodyStateText"), 16);
	ConfigureCanvasSlot(CreatedBodyStateText, FAnchors(0.0f, 1.0f, 0.0f, 1.0f), FVector2D(0.0f, 1.0f), FVector2D(28.0f, -30.0f), FVector2D(420.0f, 26.0f));

	CreatedInteractionProgressBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), FName(TEXT("BVInteractionProgress")));
	Canvas->AddChildToCanvas(CreatedInteractionProgressBar);
	CreatedInteractionProgressBar->SetVisibility(ESlateVisibility::Collapsed);
	CreatedInteractionProgressBar->SetPercent(0.0f);
	CreatedInteractionProgressBar->SetFillColorAndOpacity(FLinearColor(0.85f, 0.87f, 0.9f, 1.0f));
	ConfigureCanvasSlot(CreatedInteractionProgressBar, FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f), FVector2D(0.0f, 168.0f), FVector2D(260.0f, 12.0f));
}

UTextBlock* UBVHUDWidget::ResolveAmmoText() const { return AmmoText ? AmmoText.Get() : CreatedAmmoText.Get(); }
UTextBlock* UBVHUDWidget::ResolveWeaponNameText() const { return WeaponNameText ? WeaponNameText.Get() : CreatedWeaponNameText.Get(); }
UTextBlock* UBVHUDWidget::ResolvePromptText() const { return PromptText ? PromptText.Get() : CreatedPromptText.Get(); }
UTextBlock* UBVHUDWidget::ResolveMessageText() const { return MessageText ? MessageText.Get() : CreatedMessageText.Get(); }
UTextBlock* UBVHUDWidget::ResolveObjectiveText() const { return ObjectiveText ? ObjectiveText.Get() : CreatedObjectiveText.Get(); }
UTextBlock* UBVHUDWidget::ResolveBodyStateText() const { return BodyStateText ? BodyStateText.Get() : CreatedBodyStateText.Get(); }
UProgressBar* UBVHUDWidget::ResolveProgressBar() const { return InteractionProgressBar ? InteractionProgressBar.Get() : CreatedInteractionProgressBar.Get(); }

void UBVHUDWidget::SetTextOnBlock(UTextBlock* Block, const FText& Text) const
{
	if (Block && Block->GetText().ToString() != Text.ToString())
	{
		Block->SetText(Text);
	}
}

void UBVHUDWidget::SetBlockVisibility(UTextBlock* Block, bool bVisible) const
{
	if (Block)
	{
		Block->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UBVHUDWidget::SetAmmo(int32 MagazineAmmo, int32 ReserveAmmo)
{
	SetTextOnBlock(ResolveAmmoText(), FText::FromString(FString::Printf(TEXT("%d  |  %d"), MagazineAmmo, ReserveAmmo)));
}

void UBVHUDWidget::SetWeaponName(FName WeaponId, FText DisplayName)
{
	const FString Text = DisplayName.IsEmpty() ? WeaponId.ToString() : DisplayName.ToString();
	SetTextOnBlock(ResolveWeaponNameText(), FText::FromString(Text));
}

void UBVHUDWidget::SetInteractionPrompt(const FText& Prompt, bool bHasFocus)
{
	UTextBlock* Block = ResolvePromptText();
	SetTextOnBlock(Block, Prompt);
	if (Block)
	{
		Block->SetVisibility(bHasFocus && !Prompt.IsEmpty() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (!bHasFocus)
	{
		SetInteractionProgress(0.0f);
	}
}

void UBVHUDWidget::SetInteractionProgress(float Progress01)
{
	if (UProgressBar* Bar = ResolveProgressBar())
	{
		const float Clamped = FMath::Clamp(Progress01, 0.0f, 1.0f);
		Bar->SetPercent(Clamped);
		Bar->SetVisibility(Clamped > 0.0f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UBVHUDWidget::ShowMessage(const FText& Message, float DurationSeconds)
{
	UTextBlock* Block = ResolveMessageText();
	SetTextOnBlock(Block, Message);
	MessageRemainingSeconds = FMath::Max(0.1f, DurationSeconds);
	if (Block)
	{
		Block->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void UBVHUDWidget::SetBodyStateText(const FText& Text)
{
	SetTextOnBlock(ResolveBodyStateText(), Text);
}

void UBVHUDWidget::SetObjectiveText(const FText& Text)
{
	SetTextOnBlock(ResolveObjectiveText(), Text);
}

void UBVHUDWidget::ApplyHudMode(EBVHudMode Mode)
{
	const bool bFull = (Mode == EBVHudMode::Full);
	const bool bMinimal = (Mode == EBVHudMode::Minimal);
	const bool bClean = (Mode == EBVHudMode::Clean);

	SetBlockVisibility(ResolveAmmoText(), bFull || bMinimal);
	SetBlockVisibility(ResolveWeaponNameText(), bFull);
	SetBlockVisibility(ResolveObjectiveText(), bFull);
	SetBlockVisibility(ResolveBodyStateText(), bFull || bMinimal);

	if (UProgressBar* Bar = ResolveProgressBar())
	{
		if (bClean)
		{
			Bar->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void UBVHUDWidget::PollPawnState(float DeltaSeconds)
{
	PollTimerSeconds -= DeltaSeconds;
	if (PollTimerSeconds > 0.0f)
	{
		return;
	}
	PollTimerSeconds = 0.25f;

	ABVCharacterBase* PlayerPawn = Cast<ABVCharacterBase>(GetOwningPlayerPawn());
	if (PlayerPawn)
	{
		if (UBVLocalizedDamageComponent* Damage = PlayerPawn->GetDamageComponent())
		{
			FText BodyText = FText::FromString(TEXT("Estado: normal"));
			switch (Damage->GetGlobalState())
			{
			case EBVBodyGlobalState::Injured: BodyText = FText::FromString(TEXT("Estado: herido")); break;
			case EBVBodyGlobalState::ReducedMobility: BodyText = FText::FromString(TEXT("Estado: movilidad reducida")); break;
			case EBVBodyGlobalState::OnGround: BodyText = FText::FromString(TEXT("Estado: en el suelo")); break;
			case EBVBodyGlobalState::Incapacitated: BodyText = FText::FromString(TEXT("Estado: incapacitado")); break;
			case EBVBodyGlobalState::Unconscious: BodyText = FText::FromString(TEXT("Estado: inconsciente")); break;
			case EBVBodyGlobalState::Surrendered: BodyText = FText::FromString(TEXT("Estado: rendido")); break;
			case EBVBodyGlobalState::Dead: BodyText = FText::FromString(TEXT("Estado: fallecido")); break;
			default: break;
			}
			SetBodyStateText(BodyText);
		}
	}

	if (UWorld* World = GetWorld())
	{
		if (UBVMissionSubsystem* Missions = World->GetSubsystem<UBVMissionSubsystem>())
		{
			SetObjectiveText(Missions->GetCurrentObjectiveSummary());
		}

		if (UBVGameInstance* GameInstance = Cast<UBVGameInstance>(World->GetGameInstance()))
		{
			if (UBVSettingsSubsystem* SettingsSubsystem = GameInstance->GetBVSettingsSubsystem())
			{
				const EBVHudMode Mode = SettingsSubsystem->GetSettings().HudMode;
				if (!bHudModeInitialized || Mode != LastAppliedHudMode)
				{
					LastAppliedHudMode = Mode;
					bHudModeInitialized = true;
					ApplyHudMode(Mode);
				}
			}
		}
	}
}

void UBVHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (MessageRemainingSeconds > 0.0f)
	{
		MessageRemainingSeconds -= InDeltaTime;
		if (MessageRemainingSeconds <= 0.0f)
		{
			if (UTextBlock* Block = ResolveMessageText())
			{
				Block->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	}

	PollPawnState(InDeltaTime);
}
