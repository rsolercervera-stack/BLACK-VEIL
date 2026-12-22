#include "UI/BVHUDWidget.h"
#include "Core/BVGameInstance.h"
#include "Core/BVLog.h"
#include "Settings/BVSettingsSubsystem.h"
#include "Characters/BVCharacterBase.h"
#include "Characters/BVPlayerCharacter.h"
#include "Movement/BVMovementComponent.h"
#include "Weapons/BVWeaponComponent.h"
#include "Damage/BVLocalizedDamageComponent.h"
#include "Campaign/BVMissionSubsystem.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Blueprint/WidgetTree.h"
#include "Kismet/GameplayStatics.h" // HOTFIX 023D: hit-confirmation sound
#include "Sound/SoundBase.h"
#include "Camera/BVCameraComponent.h" // HOTFIX 023D: ADS crosshair tightening

void UBVHUDWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildFallbackLayoutIfNeeded();
}

void UBVHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildFallbackLayoutIfNeeded();
	// Immediate refresh: do not depend on equip broadcasts that may have
	// fired before this widget existed or bound its delegates.
	RefreshWeaponHud();
}

namespace
{
	const FLinearColor HudOffWhite(0.92f, 0.90f, 0.84f, 1.0f);
	const FLinearColor HudAmber(1.0f, 0.62f, 0.16f, 1.0f);
	const FLinearColor HudGreen(0.55f, 0.74f, 0.54f, 1.0f);
	constexpr int32 MaxMagazineSegments = 40; // HOTFIX 023D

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

	UTextBlock* MakeHudText(UWidgetTree* Tree, UCanvasPanel* Parent, const TCHAR* Name, int32 FontSize, const FLinearColor& Color = HudOffWhite)
	{
		UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(Name));
		Parent->AddChildToCanvas(Text);
		Text->SetColorAndOpacity(FSlateColor(Color));
		FSlateFontInfo HudFont = Text->GetFont();
		HudFont.Size = FontSize;
		Text->SetFont(HudFont);
		Text->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Text;
	}

	UBorder* MakeHudBar(UWidgetTree* Tree, UCanvasPanel* Parent, const TCHAR* Name, const FLinearColor& Color,
		const FVector2D& Position, const FVector2D& Size, float AngleDegrees)
	{
		UBorder* Bar = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(Name));
		Parent->AddChildToCanvas(Bar);
		Bar->SetBrushColor(Color);
		Bar->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (!FMath::IsNearlyZero(AngleDegrees))
		{
			Bar->SetRenderTransformAngle(AngleDegrees);
		}
		ConfigureCanvasSlot(Bar, FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f), Position, Size);
		return Bar;
	}

	void SetBarPosition(UWidget* Widget, const FVector2D& Position)
	{
		if (Widget && Widget->Slot)
		{
			if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot))
			{
				CanvasSlot->SetPosition(Position);
			}
		}
	}

	FString FireModeToSpanish(EBVFireMode Mode)
	{
		switch (Mode)
		{
		case EBVFireMode::Safe: return TEXT("SEGURO");
		case EBVFireMode::SemiAuto: return TEXT("SEMIAUTO");
		case EBVFireMode::FullAuto: return TEXT("AUTOMATICO");
		default: return TEXT("SEMIAUTO");
		}
	}

	FString WeaponStateToSpanish(EBVWeaponState State)
	{
		switch (State)
		{
		case EBVWeaponState::Reloading: return TEXT("RECARGANDO...");
		case EBVWeaponState::Equipping: return TEXT("EQUIPANDO...");
		case EBVWeaponState::Inspecting: return TEXT("INSPECCION");
		case EBVWeaponState::Blocked: return TEXT("CANON BLOQUEADO");
		case EBVWeaponState::Unequipped: return TEXT("SIN ARMA");
		default: return TEXT("");
		}
	}

	FString GaitToSpanish(EBVGait Gait)
	{
		switch (Gait)
		{
		case EBVGait::Sprint: return TEXT("CORRIENDO");
		case EBVGait::Crouch: return TEXT("AGACHADO");
		case EBVGait::Prone: return TEXT("TUMBADO");
		case EBVGait::ADSWalk: return TEXT("APUNTANDO EN MOVIMIENTO");
		default: return TEXT("DE PIE");
		}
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

	CreatedAmmoText = MakeHudText(WidgetTree, Canvas, TEXT("BVAmmoText"), 30);
	ConfigureCanvasSlot(CreatedAmmoText, FAnchors(1.0f, 1.0f, 1.0f, 1.0f), FVector2D(1.0f, 1.0f), FVector2D(-28.0f, -34.0f), FVector2D(240.0f, 40.0f));

	CreatedWeaponNameText = MakeHudText(WidgetTree, Canvas, TEXT("BVWeaponNameText"), 17);
	ConfigureCanvasSlot(CreatedWeaponNameText, FAnchors(1.0f, 1.0f, 1.0f, 1.0f), FVector2D(1.0f, 1.0f), FVector2D(-28.0f, -76.0f), FVector2D(240.0f, 26.0f));

	CreatedFireModeText = MakeHudText(WidgetTree, Canvas, TEXT("BVFireModeText"), 13, HudGreen);
	ConfigureCanvasSlot(CreatedFireModeText, FAnchors(1.0f, 1.0f, 1.0f, 1.0f), FVector2D(1.0f, 1.0f), FVector2D(-28.0f, -100.0f), FVector2D(240.0f, 20.0f));

	CreatedWeaponStateText = MakeHudText(WidgetTree, Canvas, TEXT("BVWeaponStateText"), 15, HudAmber);
	CreatedWeaponStateText->SetVisibility(ESlateVisibility::Collapsed);
	ConfigureCanvasSlot(CreatedWeaponStateText, FAnchors(1.0f, 1.0f, 1.0f, 1.0f), FVector2D(1.0f, 1.0f), FVector2D(-28.0f, -122.0f), FVector2D(240.0f, 22.0f));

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

	CreatedStanceText = MakeHudText(WidgetTree, Canvas, TEXT("BVStanceText"), 14, HudGreen);
	ConfigureCanvasSlot(CreatedStanceText, FAnchors(0.0f, 1.0f, 0.0f, 1.0f), FVector2D(0.0f, 1.0f), FVector2D(28.0f, -56.0f), FVector2D(420.0f, 22.0f));

	CreatedBodyStateText = MakeHudText(WidgetTree, Canvas, TEXT("BVBodyStateText"), 16);
	ConfigureCanvasSlot(CreatedBodyStateText, FAnchors(0.0f, 1.0f, 0.0f, 1.0f), FVector2D(0.0f, 1.0f), FVector2D(28.0f, -30.0f), FVector2D(420.0f, 26.0f));

	CreatedFpsText = MakeHudText(WidgetTree, Canvas, TEXT("BVFpsText"), 14, HudGreen);
	CreatedFpsText->SetJustification(ETextJustify::Right);
	CreatedFpsText->SetVisibility(ESlateVisibility::Collapsed);
	ConfigureCanvasSlot(CreatedFpsText, FAnchors(1.0f, 0.0f, 1.0f, 0.0f), FVector2D(1.0f, 0.0f), FVector2D(-28.0f, 24.0f), FVector2D(200.0f, 22.0f));

	CreatedInteractionProgressBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), FName(TEXT("BVInteractionProgress")));
	Canvas->AddChildToCanvas(CreatedInteractionProgressBar);
	CreatedInteractionProgressBar->SetVisibility(ESlateVisibility::Collapsed);
	CreatedInteractionProgressBar->SetPercent(0.0f);
	CreatedInteractionProgressBar->SetFillColorAndOpacity(FLinearColor(0.85f, 0.87f, 0.9f, 1.0f));
	ConfigureCanvasSlot(CreatedInteractionProgressBar, FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f), FVector2D(0.0f, 168.0f), FVector2D(260.0f, 12.0f));


	// HOTFIX 023D: segmented magazine bar (one cell per round, bottom-right
	// under the ammo counter). Cells are repositioned per magazine size.
	for (int32 i = 0; i < MaxMagazineSegments; ++i)
	{
		UBorder* Cell = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(),
			*FString::Printf(TEXT("BVMagazineSegment_%d"), i));
		Canvas->AddChildToCanvas(Cell);
		Cell->SetBrushColor(HudGreen);
		Cell->SetVisibility(ESlateVisibility::Collapsed);
		ConfigureCanvasSlot(Cell, FAnchors(1.0f, 1.0f, 1.0f, 1.0f), FVector2D(1.0f, 1.0f),
			FVector2D(-28.0f, -18.0f), FVector2D(8.0f, 14.0f));
		MagazineSegments.Add(Cell);
	}

	// HOTFIX 023D: stance pictogram - a little soldier whose block tilts
	// upright (standing), compresses (crouch) or lies flat (prone).
	StanceIconPanel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("BVStanceIcon"));
	Canvas->AddChildToCanvas(StanceIconPanel);
	StanceIconPanel->SetRenderTransformPivot(FVector2D(0.5f, 1.0f));
	ConfigureCanvasSlot(StanceIconPanel, FAnchors(0.0f, 1.0f, 0.0f, 1.0f), FVector2D(0.0f, 1.0f),
		FVector2D(28.0f, -84.0f), FVector2D(36.0f, 46.0f));
	MakeHudBar(WidgetTree, StanceIconPanel, TEXT("BVStanceHead"), HudGreen, FVector2D(0.0f, -17.0f), FVector2D(7.0f, 7.0f), 0.0f);
	MakeHudBar(WidgetTree, StanceIconPanel, TEXT("BVStanceBody"), HudGreen, FVector2D(0.0f, -5.0f), FVector2D(4.0f, 18.0f), 0.0f);
	MakeHudBar(WidgetTree, StanceIconPanel, TEXT("BVStanceLegs"), HudGreen, FVector2D(0.0f, 9.0f), FVector2D(14.0f, 4.0f), 0.0f);

	BuildCrosshairAndHitmarker(Canvas);
}

void UBVHUDWidget::BuildCrosshairAndHitmarker(UCanvasPanel* Canvas)
{
	if (!Canvas || CrosshairBorders.Num() > 0)
	{
		return;
	}

	// Order: 0=up, 1=down, 2=left, 3=right, 4=center dot.
	CrosshairBorders.Add(MakeHudBar(WidgetTree, Canvas, TEXT("BVCrossUp"), HudOffWhite, FVector2D(0.0f, -14.0f), FVector2D(2.0f, 10.0f), 0.0f));
	CrosshairBorders.Add(MakeHudBar(WidgetTree, Canvas, TEXT("BVCrossDown"), HudOffWhite, FVector2D(0.0f, 14.0f), FVector2D(2.0f, 10.0f), 0.0f));
	CrosshairBorders.Add(MakeHudBar(WidgetTree, Canvas, TEXT("BVCrossLeft"), HudOffWhite, FVector2D(-14.0f, 0.0f), FVector2D(10.0f, 2.0f), 0.0f));
	CrosshairBorders.Add(MakeHudBar(WidgetTree, Canvas, TEXT("BVCrossRight"), HudOffWhite, FVector2D(14.0f, 0.0f), FVector2D(10.0f, 2.0f), 0.0f));
	UBorder* Dot = MakeHudBar(WidgetTree, Canvas, TEXT("BVCrossDot"), HudOffWhite, FVector2D::ZeroVector, FVector2D(2.0f, 2.0f), 0.0f);
	CrosshairBorders.Add(Dot);

	// Diagonal hitmarker ticks (subtle off-white angular cross), hidden
	// until a confirmed hit. HOTFIX 023D: was amber, now HudOffWhite.
	const float Diag = 11.0f;
	HitmarkerBorders.Add(MakeHudBar(WidgetTree, Canvas, TEXT("BVHitTL"), HudOffWhite, FVector2D(-Diag, -Diag), FVector2D(10.0f, 2.0f), 45.0f));
	HitmarkerBorders.Add(MakeHudBar(WidgetTree, Canvas, TEXT("BVHitTR"), HudOffWhite, FVector2D(Diag, -Diag), FVector2D(10.0f, 2.0f), -45.0f));
	HitmarkerBorders.Add(MakeHudBar(WidgetTree, Canvas, TEXT("BVHitBL"), HudOffWhite, FVector2D(-Diag, Diag), FVector2D(10.0f, 2.0f), -45.0f));
	HitmarkerBorders.Add(MakeHudBar(WidgetTree, Canvas, TEXT("BVHitBR"), HudOffWhite, FVector2D(Diag, Diag), FVector2D(10.0f, 2.0f), 45.0f));
	for (UBorder* Bar : HitmarkerBorders)
	{
		if (Bar)
		{
			Bar->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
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
	SetTextOnBlock(ResolveAmmoText(), FText::FromString(FString::Printf(TEXT("%d  /  %d"), MagazineAmmo, ReserveAmmo)));
	if (UTextBlock* AmmoBlock = ResolveAmmoText())
	{
		AmmoBlock->SetColorAndOpacity(FSlateColor(MagazineAmmo <= 0 ? HudAmber : HudOffWhite));
	}
	RefreshMagazineSegments();
}

void UBVHUDWidget::SetWeaponName(FName WeaponId, FText DisplayName)
{
	const FString Text = DisplayName.IsEmpty() ? WeaponId.ToString() : DisplayName.ToString();
	SetTextOnBlock(ResolveWeaponNameText(), FText::FromString(Text));
}

void UBVHUDWidget::SetFireMode(EBVFireMode Mode)
{
	SetTextOnBlock(CreatedFireModeText.Get(), FText::FromString(FireModeToSpanish(Mode)));
}

void UBVHUDWidget::SetWeaponState(EBVWeaponState State)
{
	LastShownWeaponState = State;
	if (UTextBlock* Block = CreatedWeaponStateText.Get())
	{
		const FString Text = WeaponStateToSpanish(State);
		SetTextOnBlock(Block, FText::FromString(Text));
		Block->SetVisibility(Text.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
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

void UBVHUDWidget::HandleHitConfirmed(FVector Location)
{
	(void)Location;
	ShowHitmarker();
}

// HOTFIX 023D: short high confirmation tick so confirmed hits are felt.
void UBVHUDWidget::HandleHitConfirmedSound(FVector Location)
{
	(void)Location;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/BlackVeil/Audio/S_BV_ImpactGeneral.S_BV_ImpactGeneral")))
	{
		UGameplayStatics::PlaySound2D(World, Sound, 0.35f, 1.9f);
	}
}

void UBVHUDWidget::ShowHitmarker()
{
	HitmarkerRemainingSeconds = 0.15f; // HOTFIX 023D
	for (UBorder* Bar : HitmarkerBorders)
	{
		if (Bar)
		{
			Bar->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}
}

void UBVHUDWidget::UpdateCrosshair(float SpreadDegrees)
{
	if (CrosshairBorders.Num() < 5)
	{
		return;
	}
	// HOTFIX 023D: while aiming down sights the crosshair pulls tight.
	float AimFactor = 1.0f;
	if (ABVPlayerCharacter* Player = Cast<ABVPlayerCharacter>(GetOwningPlayerPawn()))
	{
		if (UBVCameraComponent* Camera = Player->GetBVPlayerCamera())
		{
			AimFactor = Camera->IsAiming() ? 0.18f : 1.0f;
		}
	}
	const float Gap = FMath::Clamp(SpreadDegrees * 5.0f, 7.0f, 44.0f) * AimFactor;
	SetBarPosition(CrosshairBorders[0].Get(), FVector2D(0.0f, -(Gap + 5.0f)));
	SetBarPosition(CrosshairBorders[1].Get(), FVector2D(0.0f, Gap + 5.0f));
	SetBarPosition(CrosshairBorders[2].Get(), FVector2D(-(Gap + 5.0f), 0.0f));
	SetBarPosition(CrosshairBorders[3].Get(), FVector2D(Gap + 5.0f, 0.0f));
}

void UBVHUDWidget::RefreshMagazineSegments()
{
	// HOTFIX 023D: light one cell per loaded round; unloaded cells stay
	// dim so the magazine size reads at a glance. Hidden in Clean mode.
	UBVWeaponComponent* WeaponComponent = BoundWeaponComponent.Get();
	const int32 Loaded = WeaponComponent ? WeaponComponent->GetMagazineAmmo() : 0;
	const int32 Capacity = WeaponComponent ? WeaponComponent->GetMagazineSize() : 0;
	if (Loaded == LastMagazineLoaded && Capacity == LastMagazineCapacity && MagazineSegments.Num() > 0)
	{
		return;
	}
	LastMagazineLoaded = Loaded;
	LastMagazineCapacity = Capacity;

	const bool bShow = (LastAppliedHudMode != EBVHudMode::Clean) && Capacity > 0;
	const bool bLowAmmo = Capacity > 0 && static_cast<float>(Loaded) <= static_cast<float>(Capacity) * 0.25f;
	const FLinearColor LitColor = bLowAmmo ? HudAmber : HudGreen;
	const FLinearColor EmptyColor(0.22f, 0.25f, 0.22f, 0.55f);
	const int32 Shown = FMath::Min(Capacity, MaxMagazineSegments);
	for (int32 i = 0; i < MagazineSegments.Num(); ++i)
	{
		UBorder* Cell = MagazineSegments[i].Get();
		if (!Cell)
		{
			continue;
		}
		if (!bShow || i >= Shown)
		{
			Cell->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}
		Cell->SetVisibility(ESlateVisibility::HitTestInvisible);
		Cell->SetBrushColor(i < Loaded ? LitColor : EmptyColor);
		if (UCanvasPanelSlot* CellSlot = Cast<UCanvasPanelSlot>(Cell->Slot))
		{
			CellSlot->SetPosition(FVector2D(-28.0f - static_cast<float>(Shown - 1 - i) * 11.0f, -18.0f));
		}
	}
}

void UBVHUDWidget::UpdateStanceIcon()
{
	if (!StanceIconPanel)
	{
		return;
	}
	// HOTFIX 023D: pictogram pose per gait (text label stays alongside).
	switch (LastGait)
	{
	case EBVGait::Prone:
		StanceIconPanel->SetRenderTransformAngle(82.0f);
		StanceIconPanel->SetRenderScale(FVector2D(1.0f, 1.0f));
		break;
	case EBVGait::Crouch:
		StanceIconPanel->SetRenderTransformAngle(0.0f);
		StanceIconPanel->SetRenderScale(FVector2D(1.0f, 0.62f));
		break;
	case EBVGait::Sprint:
		StanceIconPanel->SetRenderTransformAngle(-14.0f);
		StanceIconPanel->SetRenderScale(FVector2D(1.0f, 1.0f));
		break;
	default:
		StanceIconPanel->SetRenderTransformAngle(6.0f);
		StanceIconPanel->SetRenderScale(FVector2D(1.0f, 1.0f));
		break;
	}
}

void UBVHUDWidget::BindWeaponComponent(UBVWeaponComponent* WeaponComponent)
{
	if (BoundWeaponComponent.Get() == WeaponComponent)
	{
		return;
	}
	if (UBVWeaponComponent* Old = BoundWeaponComponent.Get())
	{
		Old->OnAmmoChanged.RemoveDynamic(this, &UBVHUDWidget::SetAmmo);
		Old->OnWeaponEquipped.RemoveDynamic(this, &UBVHUDWidget::SetWeaponName);
		Old->OnFireModeChanged.RemoveDynamic(this, &UBVHUDWidget::SetFireMode);
		Old->OnWeaponStateChanged.RemoveDynamic(this, &UBVHUDWidget::SetWeaponState);
		Old->OnHitConfirmedNative.RemoveAll(this);
	}
	BoundWeaponComponent = WeaponComponent;
	if (WeaponComponent)
	{
		WeaponComponent->OnAmmoChanged.AddDynamic(this, &UBVHUDWidget::SetAmmo);
		WeaponComponent->OnWeaponEquipped.AddDynamic(this, &UBVHUDWidget::SetWeaponName);
		WeaponComponent->OnFireModeChanged.AddDynamic(this, &UBVHUDWidget::SetFireMode);
		WeaponComponent->OnWeaponStateChanged.AddDynamic(this, &UBVHUDWidget::SetWeaponState);
		WeaponComponent->OnHitConfirmedNative.AddUObject(this, &UBVHUDWidget::HandleHitConfirmed);
		WeaponComponent->OnHitConfirmedNative.AddUObject(this, &UBVHUDWidget::HandleHitConfirmedSound); // HOTFIX 023D
	}
	RefreshWeaponHud();
}

void UBVHUDWidget::RefreshWeaponHud()
{
	UBVWeaponComponent* WeaponComponent = BoundWeaponComponent.Get();
	if (!WeaponComponent)
	{
		if (APawn* Pawn = GetOwningPlayerPawn())
		{
			if (ABVPlayerCharacter* Player = Cast<ABVPlayerCharacter>(Pawn))
			{
				BindWeaponComponent(Player->GetWeaponComponent());
				WeaponComponent = BoundWeaponComponent.Get();
			}
		}
	}
	if (!WeaponComponent)
	{
		return;
	}

	SetAmmo(WeaponComponent->GetMagazineAmmo(), WeaponComponent->GetReserveAmmo());
	if (!WeaponComponent->GetCurrentWeaponId().IsNone())
	{
		SetWeaponName(WeaponComponent->GetCurrentWeaponId(), WeaponComponent->GetCurrentDisplayName());
	}
	SetFireMode(WeaponComponent->GetCurrentFireMode());
	SetWeaponState(WeaponComponent->GetWeaponState());
	UpdateCrosshair(WeaponComponent->GetCurrentSpreadDegrees());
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
	SetBlockVisibility(CreatedFireModeText.Get(), bFull || bMinimal);
	SetBlockVisibility(CreatedStanceText.Get(), bFull);
	LastMagazineLoaded = -1; // HOTFIX 023D: force mag-bar refresh on mode change
	if (StanceIconPanel) { StanceIconPanel->SetVisibility(bClean ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible); } // HOTFIX 023D

	for (UBorder* Bar : CrosshairBorders)
	{
		if (Bar)
		{
			Bar->SetVisibility(bClean ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		}
	}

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

	// Re-bind if the possessed pawn (or its weapon component) changed.
	if (APawn* Pawn = GetOwningPlayerPawn())
	{
		if (ABVPlayerCharacter* Player = Cast<ABVPlayerCharacter>(Pawn))
		{
			BindWeaponComponent(Player->GetWeaponComponent());

			if (UBVMovementComponent* Movement = Player->GetBVMovementComponent())
			{
				LastGait = Movement->GetCurrentGait(); // HOTFIX 023D
				SetTextOnBlock(CreatedStanceText.Get(), FText::FromString(GaitToSpanish(LastGait)));
				UpdateStanceIcon();
			}
		}
	}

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

	if (HitmarkerRemainingSeconds > 0.0f)
	{
		HitmarkerRemainingSeconds -= InDeltaTime;
		if (HitmarkerRemainingSeconds <= 0.0f)
		{
			for (UBorder* Bar : HitmarkerBorders)
			{
				if (Bar)
				{
					Bar->SetVisibility(ESlateVisibility::Collapsed);
				}
			}
		}
	}

	// Optional FPS counter (settings: "Mostrar contador FPS"). Real measured
	// frame rate, smoothed, refreshed at 4 Hz. Hidden in Clean HUD mode.
	if (CreatedFpsText)
	{
		bool bShowFps = false;
		if (UWorld* World = GetWorld())
		{
			if (UBVGameInstance* GameInstance = Cast<UBVGameInstance>(World->GetGameInstance()))
			{
				if (UBVSettingsSubsystem* SettingsSubsystem = GameInstance->GetBVSettingsSubsystem())
				{
					bShowFps = SettingsSubsystem->GetSettings().bShowFpsCounter && (LastAppliedHudMode != EBVHudMode::Clean);
				}
			}
		}

		if (bShowFps)
		{
			if (InDeltaTime > 0.0f)
			{
				const float InstantFps = 1.0f / InDeltaTime;
				SmoothedFps = (SmoothedFps <= 0.0f) ? InstantFps : FMath::Lerp(SmoothedFps, InstantFps, 0.08f);
			}
			FpsTextTimerSeconds -= InDeltaTime;
			if (FpsTextTimerSeconds <= 0.0f)
			{
				FpsTextTimerSeconds = 0.25f;
				CreatedFpsText->SetText(FText::FromString(FString::Printf(TEXT("FPS %d"), FMath::RoundToInt(SmoothedFps))));
			}
			if (CreatedFpsText->GetVisibility() != ESlateVisibility::Visible)
			{
				CreatedFpsText->SetVisibility(ESlateVisibility::Visible);
			}
		}
		else if (CreatedFpsText->GetVisibility() != ESlateVisibility::Collapsed)
		{
			CreatedFpsText->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	RefreshWeaponHud();
	PollPawnState(InDeltaTime);
}
