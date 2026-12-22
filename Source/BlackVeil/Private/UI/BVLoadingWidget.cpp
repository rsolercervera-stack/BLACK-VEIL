#include "UI/BVLoadingWidget.h"
#include "Core/BVBuildInfo.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Blueprint/WidgetTree.h"

void UBVLoadingWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildLayoutIfNeeded();
}

void UBVLoadingWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildLayoutIfNeeded();
	if (CreatedTitleText)
	{
		CreatedTitleText->SetText(FText::FromString(TitleBase));
	}
}

void UBVLoadingWidget::SetLoadingTitle(const FString& Title)
{
	TitleBase = Title.IsEmpty() ? TEXT("CARGANDO...") : Title;
	DotCount = 0;
	DotTimerSeconds = 0.0f;
	if (CreatedTitleText)
	{
		CreatedTitleText->SetText(FText::FromString(TitleBase));
	}
}

void UBVLoadingWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!CreatedTitleText || InDeltaTime <= 0.0f)
	{
		return;
	}

	DotTimerSeconds += InDeltaTime;
	if (DotTimerSeconds >= 0.45f)
	{
		DotTimerSeconds = 0.0f;
		DotCount = (DotCount + 1) % 4;
		FString Dots;
		for (int32 i = 0; i < DotCount; ++i)
		{
			Dots += TEXT(".");
		}
		CreatedTitleText->SetText(FText::FromString(TitleBase + Dots));
	}
}

namespace
{
	void ConfigureLoadingFullSlot(UWidget* Widget)
	{
		if (!Widget || !Widget->Slot)
		{
			return;
		}
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot))
		{
			CanvasSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
			CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			CanvasSlot->SetPosition(FVector2D::ZeroVector);
			CanvasSlot->SetSize(FVector2D::ZeroVector);
			CanvasSlot->SetAutoSize(false);
		}
	}

	void ConfigureLoadingCenteredSlot(UWidget* Widget, const FVector2D& Position, const FVector2D& Size)
	{
		if (!Widget || !Widget->Slot)
		{
			return;
		}
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot))
		{
			CanvasSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
			CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			CanvasSlot->SetPosition(Position);
			CanvasSlot->SetSize(Size);
			CanvasSlot->SetAutoSize(false);
		}
	}
}

void UBVLoadingWidget::BuildLayoutIfNeeded()
{
	if (!WidgetTree || CreatedTitleText)
	{
		return;
	}

	UCanvasPanel* Canvas = WidgetTree->RootWidget ? Cast<UCanvasPanel>(WidgetTree->RootWidget) : nullptr;
	if (!Canvas)
	{
		Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(TEXT("BVLoadingCanvas")));
		WidgetTree->RootWidget = Canvas;
	}

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(TEXT("BVLoadingBackground")));
	Canvas->AddChildToCanvas(Background);
	Background->SetBrushColor(FLinearColor(0.012f, 0.014f, 0.016f, 0.97f));
	ConfigureLoadingFullSlot(Background);

	CreatedTitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(TEXT("BVLoadingTitle")));
	Canvas->AddChildToCanvas(CreatedTitleText);
	CreatedTitleText->SetJustification(ETextJustify::Center);
	CreatedTitleText->SetColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.90f, 0.84f, 1.0f)));
	FSlateFontInfo TitleFont = CreatedTitleText->GetFont();
	TitleFont.Size = 30;
	CreatedTitleText->SetFont(TitleFont);
	CreatedTitleText->SetText(FText::FromString(TitleBase));
	CreatedTitleText->SetVisibility(ESlateVisibility::HitTestInvisible);
	ConfigureLoadingCenteredSlot(CreatedTitleText, FVector2D(0.0f, -12.0f), FVector2D(720.0f, 44.0f));

	CreatedSubtitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(TEXT("BVLoadingSubtitle")));
	Canvas->AddChildToCanvas(CreatedSubtitleText);
	CreatedSubtitleText->SetJustification(ETextJustify::Center);
	CreatedSubtitleText->SetColorAndOpacity(FSlateColor(FLinearColor(0.55f, 0.74f, 0.54f, 1.0f)));
	FSlateFontInfo SubtitleFont = CreatedSubtitleText->GetFont();
	SubtitleFont.Size = 13;
	CreatedSubtitleText->SetFont(SubtitleFont);
	CreatedSubtitleText->SetText(FText::FromString(FString::Printf(TEXT("%s - DEVELOPMENT BETA - v%s"),
		BVBuildInfo::ProductName, BVBuildInfo::Version)));
	CreatedSubtitleText->SetVisibility(ESlateVisibility::HitTestInvisible);
	ConfigureLoadingCenteredSlot(CreatedSubtitleText, FVector2D(0.0f, 30.0f), FVector2D(720.0f, 22.0f));
}
