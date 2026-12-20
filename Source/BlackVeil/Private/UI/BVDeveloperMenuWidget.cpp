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
	UTextBlock* MakeLabel(UWidgetTree* Tree, UWidget* Parent, const TCHAR* Name, const FText& Text, int32 FontSize, FLinearColor Color)
	{
		UTextBlock* Block = Tree->ConstructWidget<UTextBlock>(Parent, FName(Name));
		Block->SetText(Text);
		Block->SetColorAndOpacity(FSlateColor(Color));
		Block->SetFontSize(FontSize);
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

	UBVDeveloperToolsSubsystem* GetDevTools(UUserWidget* Widget)
	{
		if (!Widget || !Widget->GetWorld())
		{
			return nullptr;
		}
		return Widget->GetWorld()->GetSubsystem<UBVDeveloperToolsSubsystem>();
	}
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
	bLayoutBuilt = true;

	UCanvasPanel* Canvas = WidgetTree->RootWidget ? Cast<UCanvasPanel>(WidgetTree->RootWidget) : nullptr;
	if (!Canvas)
	{
		Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(TEXT("BVDevCanvas"));
		WidgetTree->RootWidget = Canvas;
	}
	if (!Canvas)
	{
		UE_LOG(LogBlackVeil, Warning, TEXT("BV dev menu: failed to create canvas."));
		return;
	}

	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(Canvas, TEXT("BVDevPanel"));
	Panel->SetBrushColor(FLinearColor(0.015f, 0.015f, 0.02f, 0.94f));
	if (Panel->Slot)
	{
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Panel->Slot))
		{
			CanvasSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
			CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			CanvasSlot->SetPosition(FVector2D::ZeroVector);
			CanvasSlot->SetSize(FVector2D(600.0f, 700.0f));
			CanvasSlot->SetAutoSize(false);
		}
	}

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(Panel, TEXT("BVDevBox"));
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

	struct FButtonSpec { const TCHAR* Label; void (UBVDeveloperMenuWidget::*Handler)(); };
	const FButtonSpec Buttons[] = {
		{ TEXT("Crear personaje de prueba"), &UBVDeveloperMenuWidget::HandleSpawnClicked },
		{ TEXT("Reiniciar personajes de prueba"), &UBVDeveloperMenuWidget::HandleResetCharactersClicked },
		{ TEXT("Reiniciar laboratorio"), &UBVDeveloperMenuWidget::HandleResetLabClicked },
		{ TEXT("Reiniciar estado corporal del jugador"), &UBVDeveloperMenuWidget::HandleResetPlayerBodyClicked },
		{ TEXT("Camara lenta: 1.00x"), &UBVDeveloperMenuWidget::HandleSlowMotionClicked },
		{ TEXT("Camara libre: OFF"), &UBVDeveloperMenuWidget::HandleFreeCameraClicked },
		{ TEXT("Cerrar (F1)"), &UBVDeveloperMenuWidget::HandleCloseClicked }
	};

	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Buttons); ++Index)
	{
		UButton* Button = WidgetTree->ConstructWidget<UButton>(Box, FName(*FString::Printf(TEXT("BVDevButton_%d"), Index)));
		UTextBlock* ButtonText = MakeLabel(WidgetTree, Button, TEXT("Label"), FText::FromString(Buttons[Index].Label), 18, White);
		Button->SetContent(ButtonText);
		Button->OnClicked.AddDynamic(this, Buttons[Index].Handler);
		AddBoxPadding(Button, 8.0f);

		if (Index == 4)
		{
			SlowMotionButton = Button;
		}
		else if (Index == 5)
		{
			FreeCameraButton = Button;
		}
	}

	USpacer* Spacer = WidgetTree->ConstructWidget<USpacer>(Box, TEXT("BVDevSpacer"));
	Spacer->SetSize(FVector2D(1.0f, 14.0f));
}

void UBVDeveloperMenuWidget::UpdateButtonLabels()
{
	UBVDeveloperToolsSubsystem* Tools = GetDevTools(this);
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
}

void UBVDeveloperMenuWidget::RefreshAll()
{
	UpdateButtonLabels();

	if (BodyText)
	{
		UBVDeveloperToolsSubsystem* Tools = GetDevTools(this);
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
			UBVDeveloperToolsSubsystem* Tools = GetDevTools(this);
			const float Scale = Tools ? Tools->GetSimulationTimeScale() : 1.0f;
			StatsText->SetText(FText::FromString(FString::Printf(
				TEXT("FPS: %.1f   Frame: %.2f ms   Timescale: %.2fx\nGame Thread / Render Thread / GPU: N/D (usa Unreal Insights para mediciones reales)"),
				SmoothedFrameRate, FrameMs, Scale)));
		}
	}
}

void UBVDeveloperMenuWidget::HandleSpawnClicked()
{
	if (UBVDeveloperToolsSubsystem* Tools = GetDevTools(this))
	{
		Tools->SpawnTestCharacterAtNextSpawnPoint();
	}
	RefreshAll();
}

void UBVDeveloperMenuWidget::HandleResetCharactersClicked()
{
	if (UBVDeveloperToolsSubsystem* Tools = GetDevTools(this))
	{
		Tools->ResetAllTestCharacters();
	}
	RefreshAll();
}

void UBVDeveloperMenuWidget::HandleResetLabClicked()
{
	if (UBVDeveloperToolsSubsystem* Tools = GetDevTools(this))
	{
		Tools->ResetLaboratory();
	}
	RefreshAll();
}

void UBVDeveloperMenuWidget::HandleResetPlayerBodyClicked()
{
	if (UBVDeveloperToolsSubsystem* Tools = GetDevTools(this))
	{
		Tools->ResetPlayerBody();
	}
	RefreshAll();
}

void UBVDeveloperMenuWidget::HandleSlowMotionClicked()
{
	UBVDeveloperToolsSubsystem* Tools = GetDevTools(this);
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
	if (UBVDeveloperToolsSubsystem* Tools = GetDevTools(this))
	{
		Tools->ToggleFreeCamera();
	}
	RefreshAll();
}

void UBVDeveloperMenuWidget::HandleCloseClicked()
{
	if (ABVPlayerController* PlayerController = Cast<ABVPlayerController>(GetOwningPlayerController()))
	{
		PlayerController->SetDeveloperMenuVisible(false);
	}
}
