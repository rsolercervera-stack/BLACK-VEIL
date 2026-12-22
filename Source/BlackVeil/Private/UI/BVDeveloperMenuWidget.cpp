#include "UI/BVDeveloperMenuWidget.h"
#include "Core/BVLog.h"
#include "Core/BVPlayerController.h"
#include "Debug/BVDeveloperToolsSubsystem.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/Spacer.h"
#include "Blueprint/WidgetTree.h"

namespace
{
	UTextBlock* MakeLabel(UWidgetTree* Tree, UVerticalBox* Parent, const TCHAR* Name, const FText& Text, int32 FontSize, FLinearColor Color)
	{
		UTextBlock* Block = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(Name));
		if (Parent)
		{
			Parent->AddChildToVerticalBox(Block);
		}
		Block->SetText(Text);
		Block->SetColorAndOpacity(FSlateColor(Color));
		FSlateFontInfo LabelFont = Block->GetFont();
		LabelFont.Size = FontSize;
		Block->SetFont(LabelFont);
		return Block;
	}

	void AddBoxPadding(UWidget* Widget, float TopPadding)
	{
		if (!Widget || !Widget->Slot)
		{
			return;
		}
		if (UVerticalBoxSlot* BoxSlot = Cast<UVerticalBoxSlot>(Widget->Slot))
		{
			BoxSlot->SetPadding(FMargin(0.0f, TopPadding, 0.0f, 0.0f));
		}
	}

	UBVDeveloperToolsSubsystem* GetDevToolsForWidget(UUserWidget* Widget) // HOTFIX 019: renamed from GetDevTools (same-named helper in BVPlayerController.cpp; unity-build ambiguity)
	{
		if (!Widget || !Widget->GetWorld())
		{
			return nullptr;
		}
		return Widget->GetWorld()->GetSubsystem<UBVDeveloperToolsSubsystem>();
	}
}

void UBVDeveloperMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildLayout();
}

void UBVDeveloperMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildLayout();
	RefreshAll();
}

void UBVDeveloperMenuWidget::BuildLayout()
{
	if (bLayoutBuilt || !WidgetTree)
	{
		return;
	}
	// Layout marked as built after successful construction.

	UCanvasPanel* Canvas = WidgetTree->RootWidget ? Cast<UCanvasPanel>(WidgetTree->RootWidget) : nullptr;
	if (!Canvas)
	{
		Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(TEXT("BVDevCanvas")));
		WidgetTree->RootWidget = Canvas;
	}
	if (!Canvas)
	{
		UE_LOG(LogBlackVeil, Warning, TEXT("BV dev menu: failed to create canvas."));
		return;
	}

	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(TEXT("BVDevPanel")));
	Canvas->AddChildToCanvas(Panel);
	Panel->SetBrushColor(FLinearColor(0.015f, 0.015f, 0.02f, 0.94f));
	if (Panel->Slot)
	{
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Panel->Slot))
		{
			CanvasSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
			CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			CanvasSlot->SetPosition(FVector2D::ZeroVector);
			CanvasSlot->SetSize(FVector2D(600.0f, 800.0f));
			CanvasSlot->SetAutoSize(false);
		}
	}

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), FName(TEXT("BVDevBox")));
	Panel->SetContent(Box);

	const FLinearColor White(1.0f, 1.0f, 1.0f, 1.0f);
	const FLinearColor Grey(0.72f, 0.74f, 0.78f, 1.0f);

	UTextBlock* Title = MakeLabel(WidgetTree, Box, TEXT("BVDevTitle"),
		FText::FromString(TEXT("BLACK VEIL - PHYSICAL REACTION LAB")), 22, White);
	AddBoxPadding(Title, 8.0f);

	StatsText = MakeLabel(WidgetTree, Box, TEXT("BVDevStats"),
		FText::FromString(TEXT("FPS: N/D")), 16, Grey);
	StatsText->SetAutoWrapText(true);
	AddBoxPadding(StatsText, 10.0f);

	BodyText = MakeLabel(WidgetTree, Box, TEXT("BVDevBody"),
		FText::FromString(TEXT("Estado corporal: N/D")), 16, White);
	BodyText->SetAutoWrapText(true);
	AddBoxPadding(BodyText, 10.0f);

	struct FButtonSpec { const TCHAR* Label; };
	const FButtonSpec Buttons[] = {
		{ TEXT("Crear personaje de prueba") },
		{ TEXT("Reiniciar personajes de prueba") },
		{ TEXT("Reiniciar blancos de entrenamiento") },
		{ TEXT("Reiniciar laboratorio") },
		{ TEXT("Reiniciar estado corporal del jugador") },
		{ TEXT("Diagnostico de disparo: OFF") },
		{ TEXT("HUD: visible") },
		{ TEXT("Camara lenta: 1.00x") },
		{ TEXT("Camara libre: OFF") },
		{ TEXT("Cerrar (F1)") }
	};

	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Buttons); ++Index)
	{
		UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), FName(*FString::Printf(TEXT("BVDevButton_%d"), Index)));
		Box->AddChildToVerticalBox(Button);
		UTextBlock* ButtonText = MakeLabel(WidgetTree, nullptr, *FString::Printf(TEXT("BVDevButtonLabel_%d"), Index), FText::FromString(Buttons[Index].Label), 18, White);
		Button->SetContent(ButtonText);
		switch (Index)
		{
		case 0: Button->OnClicked.AddDynamic(this, &UBVDeveloperMenuWidget::HandleSpawnClicked); break;
		case 1: Button->OnClicked.AddDynamic(this, &UBVDeveloperMenuWidget::HandleResetCharactersClicked); break;
		case 2: Button->OnClicked.AddDynamic(this, &UBVDeveloperMenuWidget::HandleResetTargetsClicked); break;
		case 3: Button->OnClicked.AddDynamic(this, &UBVDeveloperMenuWidget::HandleResetLabClicked); break;
		case 4: Button->OnClicked.AddDynamic(this, &UBVDeveloperMenuWidget::HandleResetPlayerBodyClicked); break;
		case 5: Button->OnClicked.AddDynamic(this, &UBVDeveloperMenuWidget::HandleFireDiagnosticsClicked); break;
		case 6: Button->OnClicked.AddDynamic(this, &UBVDeveloperMenuWidget::HandleToggleHudClicked); break;
		case 7: Button->OnClicked.AddDynamic(this, &UBVDeveloperMenuWidget::HandleSlowMotionClicked); break;
		case 8: Button->OnClicked.AddDynamic(this, &UBVDeveloperMenuWidget::HandleFreeCameraClicked); break;
		case 9: Button->OnClicked.AddDynamic(this, &UBVDeveloperMenuWidget::HandleCloseClicked); break;
		default: break;
		}
		AddBoxPadding(Button, 8.0f);

		if (Index == 5)
		{
			FireDiagnosticsButton = Button;
		}
		else if (Index == 6)
		{
			HudToggleButton = Button;
		}
		else if (Index == 7)
		{
			SlowMotionButton = Button;
		}
		else if (Index == 8)
		{
			FreeCameraButton = Button;
		}
	}

	USpacer* Spacer = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass(), FName(TEXT("BVDevSpacer")));
	Box->AddChildToVerticalBox(Spacer);
	Spacer->SetSize(FVector2D(1.0f, 14.0f));
	bLayoutBuilt = true;
}

void UBVDeveloperMenuWidget::UpdateButtonLabels()
{
	UBVDeveloperToolsSubsystem* Tools = GetDevToolsForWidget(this);
	auto SetButtonLabel = [](UButton* Button, const FText& Text)
	{
		if (!Button)
		{
			return;
		}
		if (UTextBlock* TextBlock = Cast<UTextBlock>(Button->GetContent()))
		{
			TextBlock->SetText(Text);
		}
	};

	if (SlowMotionButton)
	{
		const float Scale = Tools ? Tools->GetSimulationTimeScale() : 1.0f;
		SetButtonLabel(SlowMotionButton, FText::FromString(FString::Printf(TEXT("Camara lenta: %.2fx"), Scale)));
	}
	if (FreeCameraButton)
	{
		const bool bOn = Tools && Tools->IsFreeCameraOn();
		SetButtonLabel(FreeCameraButton, FText::FromString(bOn ? TEXT("Camara libre: ON") : TEXT("Camara libre: OFF")));
	}
	if (FireDiagnosticsButton)
	{
		const bool bDiagOn = Tools && Tools->IsFireDiagnosticsEnabled();
		SetButtonLabel(FireDiagnosticsButton, FText::FromString(bDiagOn ? TEXT("Diagnostico de disparo: ON") : TEXT("Diagnostico de disparo: OFF")));
	}
	if (HudToggleButton)
	{
		ABVPlayerController* PlayerController = Cast<ABVPlayerController>(GetOwningPlayer());
		const bool bHudOn = !PlayerController || PlayerController->IsHudVisible();
		SetButtonLabel(HudToggleButton, FText::FromString(bHudOn ? TEXT("HUD: visible") : TEXT("HUD: oculto")));
	}
}

void UBVDeveloperMenuWidget::RefreshAll()
{
	UpdateButtonLabels();

	if (BodyText)
	{
		UBVDeveloperToolsSubsystem* Tools = GetDevToolsForWidget(this);
		BodyText->SetText(Tools ? Tools->GetBodyDebugSummary() : FText::FromString(TEXT("Estado corporal: N/D (sin subsistema dev)")));
	}
}

void UBVDeveloperMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (InDeltaTime > 0.0f)
	{
		const float InstantFps = 1.0f / InDeltaTime;
		SmoothedFrameRate = (SmoothedFrameRate <= 0.0f) ? InstantFps : FMath::FInterpTo(SmoothedFrameRate, InstantFps, InDeltaTime, 3.0f);
	}

	RefreshTimerSeconds -= InDeltaTime;
	if (RefreshTimerSeconds <= 0.0f)
	{
		RefreshTimerSeconds = 0.25f;
		RefreshAll();
		if (StatsText)
		{
			const float FrameMs = (SmoothedFrameRate > 0.0f) ? (1000.0f / SmoothedFrameRate) : 0.0f;
			UBVDeveloperToolsSubsystem* Tools = GetDevToolsForWidget(this);
			const float Scale = Tools ? Tools->GetSimulationTimeScale() : 1.0f;
			StatsText->SetText(FText::FromString(FString::Printf(
				TEXT("FPS: %.1f   Frame: %.2f ms   Timescale: %.2fx\nGame Thread / Render Thread / GPU: N/D (usa Unreal Insights para mediciones reales)"),
				SmoothedFrameRate, FrameMs, Scale)));
		}
	}
}

void UBVDeveloperMenuWidget::HandleSpawnClicked()
{
	if (UBVDeveloperToolsSubsystem* Tools = GetDevToolsForWidget(this))
	{
		Tools->SpawnTestCharacterAtNextSpawnPoint();
	}
	RefreshAll();
}

void UBVDeveloperMenuWidget::HandleResetCharactersClicked()
{
	if (UBVDeveloperToolsSubsystem* Tools = GetDevToolsForWidget(this))
	{
		Tools->ResetAllTestCharacters();
	}
	RefreshAll();
}

void UBVDeveloperMenuWidget::HandleResetLabClicked()
{
	if (UBVDeveloperToolsSubsystem* Tools = GetDevToolsForWidget(this))
	{
		Tools->ResetLaboratory();
	}
	RefreshAll();
}

void UBVDeveloperMenuWidget::HandleResetPlayerBodyClicked()
{
	if (UBVDeveloperToolsSubsystem* Tools = GetDevToolsForWidget(this))
	{
		Tools->ResetPlayerBody();
	}
	RefreshAll();
}

void UBVDeveloperMenuWidget::HandleSlowMotionClicked()
{
	UBVDeveloperToolsSubsystem* Tools = GetDevToolsForWidget(this);
	if (!Tools)
	{
		return;
	}
	static const float Scales[] = { 1.0f, 0.5f, 0.25f, 0.1f, 0.05f, 2.0f };
	const float Current = Tools->GetSimulationTimeScale();
	int32 NextIndex = 0;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Scales); ++Index)
	{
		if (FMath::IsNearlyEqual(Scales[Index], Current, 0.01f))
		{
			NextIndex = (Index + 1) % UE_ARRAY_COUNT(Scales);
			break;
		}
	}
	Tools->SetSimulationTimeScale(Scales[NextIndex]);
	RefreshAll();
}

void UBVDeveloperMenuWidget::HandleFreeCameraClicked()
{
	if (UBVDeveloperToolsSubsystem* Tools = GetDevToolsForWidget(this))
	{
		Tools->ToggleFreeCamera();
	}
	RefreshAll();
}

void UBVDeveloperMenuWidget::HandleCloseClicked()
{
	if (ABVPlayerController* PlayerController = Cast<ABVPlayerController>(GetOwningPlayer()))
	{
		PlayerController->SetDeveloperMenuVisible(false);
	}
}

void UBVDeveloperMenuWidget::HandleResetTargetsClicked()
{
	if (UBVDeveloperToolsSubsystem* Tools = GetDevToolsForWidget(this))
	{
		Tools->ResetAllTargets();
	}
	RefreshAll();
}

void UBVDeveloperMenuWidget::HandleFireDiagnosticsClicked()
{
	if (UBVDeveloperToolsSubsystem* Tools = GetDevToolsForWidget(this))
	{
		Tools->SetFireDiagnosticsEnabled(!Tools->IsFireDiagnosticsEnabled());
	}
	RefreshAll();
}

void UBVDeveloperMenuWidget::HandleToggleHudClicked()
{
	if (ABVPlayerController* PlayerController = Cast<ABVPlayerController>(GetOwningPlayer()))
	{
		PlayerController->SetHudVisible(!PlayerController->IsHudVisible());
	}
	RefreshAll();
}
