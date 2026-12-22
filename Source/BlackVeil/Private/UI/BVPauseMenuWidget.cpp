#include "UI/BVPauseMenuWidget.h"
#include "Core/BVBuildInfo.h"
#include "Core/BVLog.h"
#include "Core/BVPlayerController.h"
#include "UI/BVSettingsWidget.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Blueprint/WidgetTree.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h" // HOTFIX 016: UE 5.4.4 public header (InputCore/Types.h does not exist)
#include "Styling/SlateBrush.h"

// HOTFIX 019: named namespace instead of an anonymous one. UBT unity
// builds merge several .cpp files into one translation unit, where
// identical anonymous-namespace names from different files collide
// (C2374). Uses outside this block are qualified with BVPauseMenuWidgetPrivate::.
namespace BVPauseMenuWidgetPrivate
{
	const FLinearColor BvOffWhite(0.92f, 0.90f, 0.84f, 1.0f);
	const FLinearColor BvGreen(0.55f, 0.74f, 0.54f, 1.0f);
	const FLinearColor BvGrey(0.62f, 0.64f, 0.66f, 1.0f);
	const FLinearColor BvButtonNormal(0.10f, 0.105f, 0.11f, 1.0f);
	const FLinearColor BvButtonHovered(0.16f, 0.17f, 0.16f, 1.0f);
	const FLinearColor BvButtonPressed(0.07f, 0.08f, 0.07f, 1.0f);
	const FLinearColor BvButtonHighlighted(0.17f, 0.26f, 0.17f, 1.0f);
	const FLinearColor BvResumeNormal(0.13f, 0.22f, 0.13f, 1.0f);
	const FLinearColor BvPanelColor(0.035f, 0.038f, 0.042f, 0.98f);

	void ConfigureSlot(UWidget* Widget, const FAnchors& Anchors, const FVector2D& Alignment, const FVector2D& Position, const FVector2D& Size)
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

	void ConfigureTopLeft(UWidget* Widget, float X, float Y, float Width, float Height)
	{
		ConfigureSlot(Widget, FAnchors(0.0f, 0.0f, 0.0f, 0.0f), FVector2D(0.0f, 0.0f), FVector2D(X, Y), FVector2D(Width, Height));
	}

	void ConfigureFull(UWidget* Widget)
	{
		ConfigureSlot(Widget, FAnchors(0.0f, 0.0f, 1.0f, 1.0f), FVector2D(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D::ZeroVector);
	}

	void ConfigureCentered(UWidget* Widget, float Width, float Height)
	{
		ConfigureSlot(Widget, FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D(Width, Height));
	}

	void StylePauseButton(UButton* Button, const FLinearColor& Normal, const FLinearColor& Hovered, const FLinearColor& Pressed)
	{
		if (!Button)
		{
			return;
		}
		FSlateBrush NormalBrush;
		NormalBrush.DrawAs = ESlateBrushDrawType::Box;
		NormalBrush.TintColor = Normal;
		FSlateBrush HoverBrush;
		HoverBrush.DrawAs = ESlateBrushDrawType::Box;
		HoverBrush.TintColor = Hovered;
		FSlateBrush PressedBrush;
		PressedBrush.DrawAs = ESlateBrushDrawType::Box;
		PressedBrush.TintColor = Pressed;
		Button->WidgetStyle.Normal = NormalBrush;
		Button->WidgetStyle.Hovered = HoverBrush;
		Button->WidgetStyle.Pressed = PressedBrush;
		Button->WidgetStyle.Disabled = NormalBrush;
	}

	UTextBlock* MakePauseLabel(UWidgetTree* Tree, UCanvasPanel* Parent, const TCHAR* Name, const FString& Text,
		int32 FontSize, const FLinearColor& Color, float X, float Y, float Width, float Height)
	{
		UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(Name));
		Parent->AddChildToCanvas(Label);
		Label->SetJustification(ETextJustify::Center);
		Label->SetColorAndOpacity(FSlateColor(Color));
		FSlateFontInfo Font = Label->GetFont();
		Font.Size = FontSize;
		Label->SetFont(Font);
		Label->SetText(FText::FromString(Text));
		Label->SetVisibility(ESlateVisibility::HitTestInvisible);
		ConfigureTopLeft(Label, X, Y, Width, Height);
		return Label;
	}

	UButton* MakePauseButton(UWidgetTree* Tree, UCanvasPanel* Parent, const TCHAR* Name, const FString& Text,
		float X, float Y, float Width, float Height, const FLinearColor& Normal)
	{
		UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), FName(Name));
		Parent->AddChildToCanvas(Button);
		StylePauseButton(Button, Normal, BvButtonHovered, BvButtonPressed);
		Button->IsFocusable = true; // HOTFIX 019: no SetIsFocusable on UButton in 5.4.4

		UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(FString(Name) + TEXT("_Label")));
		Button->AddChild(Label);
		Label->SetJustification(ETextJustify::Center);
		Label->SetColorAndOpacity(FSlateColor(BvOffWhite));
		FSlateFontInfo Font = Label->GetFont();
		Font.Size = 16;
		Label->SetFont(Font);
		Label->SetText(FText::FromString(Text));
		Label->SetVisibility(ESlateVisibility::HitTestInvisible);

		ConfigureTopLeft(Button, X, Y, Width, Height);
		return Button;
	}
}

void UBVPauseMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildLayoutIfNeeded();
}

void UBVPauseMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildLayoutIfNeeded();
	ResolveOwnerPC();
}

FReply UBVPauseMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (Screen == EBVPauseScreen::Settings)
	{
		// The settings panel owns keyboard handling while it is open.
		return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
	}

	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape)
	{
		if (Screen == EBVPauseScreen::ConfirmAction)
		{
			CloseConfirm();
			SetScreen(EBVPauseScreen::Main);
		}
		else
		{
			HandleResumeClicked();
		}
		return FReply::Handled();
	}
	if (Key == EKeys::W || Key == EKeys::Up || Key == EKeys::A || Key == EKeys::Left)
	{
		MoveFocus(-1);
		return FReply::Handled();
	}
	if (Key == EKeys::S || Key == EKeys::Down || Key == EKeys::D || Key == EKeys::Right)
	{
		MoveFocus(1);
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

ABVPlayerController* UBVPauseMenuWidget::ResolveOwnerPC()
{
	if (!OwnerPC)
	{
		OwnerPC = Cast<ABVPlayerController>(GetOwningPlayer());
	}
	return OwnerPC;
}

void UBVPauseMenuWidget::NotifyPauseOpened()
{
	ResolveOwnerPC();
	SetScreen(EBVPauseScreen::Main);
	if (ResumeButton)
	{
		FocusButton(ResumeButton);
	}
}

void UBVPauseMenuWidget::BuildLayoutIfNeeded()
{
	if (!WidgetTree || MainPanel)
	{
		return;
	}

	UCanvasPanel* RootCanvas = WidgetTree->RootWidget ? Cast<UCanvasPanel>(WidgetTree->RootWidget) : nullptr;
	if (!RootCanvas)
	{
		RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(TEXT("BVPauseRoot")));
		WidgetTree->RootWidget = RootCanvas;
	}

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(TEXT("BVPauseBackground")));
	RootCanvas->AddChildToCanvas(Background);
	Background->SetBrushColor(FLinearColor(0.012f, 0.014f, 0.016f, 0.80f));
	Background->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BVPauseMenuWidgetPrivate::ConfigureFull(Background);

	MainPanel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(TEXT("BVPauseMainPanel")));
	RootCanvas->AddChildToCanvas(MainPanel);
	BVPauseMenuWidgetPrivate::ConfigureCentered(MainPanel, 460.0f, 500.0f);

	UBorder* PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(TEXT("BVPausePanelBorder")));
	MainPanel->AddChildToCanvas(PanelBorder);
	PanelBorder->SetBrushColor(BVPauseMenuWidgetPrivate::BvPanelColor);
	PanelBorder->SetPadding(FMargin(0.0f));
	BVPauseMenuWidgetPrivate::ConfigureFull(PanelBorder);

	BVPauseMenuWidgetPrivate::MakePauseLabel(WidgetTree, MainPanel, TEXT("BVPauseTitle"), TEXT("PAUSA"), 34, BVPauseMenuWidgetPrivate::BvOffWhite, 30.0f, 24.0f, 400.0f, 42.0f);
	BVPauseMenuWidgetPrivate::MakePauseLabel(WidgetTree, MainPanel, TEXT("BVPauseSubtitle"),
		FString::Printf(TEXT("%s - DEVELOPMENT BETA - v%s"), BVBuildInfo::ProductName, BVBuildInfo::Version),
		12, BVPauseMenuWidgetPrivate::BvGreen, 30.0f, 68.0f, 400.0f, 20.0f);

	float ButtonY = 116.0f;
	const float ButtonStep = 56.0f;
	ResumeButton = BVPauseMenuWidgetPrivate::MakePauseButton(WidgetTree, MainPanel, TEXT("BVPauseResume"), TEXT("CONTINUAR"), 40.0f, ButtonY, 380.0f, 44.0f, BVPauseMenuWidgetPrivate::BvResumeNormal);
	ResumeButton->OnClicked.AddDynamic(this, &UBVPauseMenuWidget::HandleResumeClicked);
	ButtonY += ButtonStep;
	RestartButton = BVPauseMenuWidgetPrivate::MakePauseButton(WidgetTree, MainPanel, TEXT("BVPauseRestart"), TEXT("REINICIAR PRUEBA"), 40.0f, ButtonY, 380.0f, 44.0f, BVPauseMenuWidgetPrivate::BvButtonNormal);
	RestartButton->OnClicked.AddDynamic(this, &UBVPauseMenuWidget::HandleRestartClicked);
	ButtonY += ButtonStep;
	SettingsButton = BVPauseMenuWidgetPrivate::MakePauseButton(WidgetTree, MainPanel, TEXT("BVPauseSettings"), TEXT("CONFIGURACION"), 40.0f, ButtonY, 380.0f, 44.0f, BVPauseMenuWidgetPrivate::BvButtonNormal);
	SettingsButton->OnClicked.AddDynamic(this, &UBVPauseMenuWidget::HandleSettingsClicked);
	ButtonY += ButtonStep;
	ReturnMenuButton = BVPauseMenuWidgetPrivate::MakePauseButton(WidgetTree, MainPanel, TEXT("BVPauseReturn"), TEXT("VOLVER AL MENU PRINCIPAL"), 40.0f, ButtonY, 380.0f, 44.0f, BVPauseMenuWidgetPrivate::BvButtonNormal);
	ReturnMenuButton->OnClicked.AddDynamic(this, &UBVPauseMenuWidget::HandleReturnMenuClicked);
	ButtonY += ButtonStep;
	QuitButton = BVPauseMenuWidgetPrivate::MakePauseButton(WidgetTree, MainPanel, TEXT("BVPauseQuit"), TEXT("SALIR AL ESCRITORIO"), 40.0f, ButtonY, 380.0f, 44.0f, BVPauseMenuWidgetPrivate::BvButtonNormal);
	QuitButton->OnClicked.AddDynamic(this, &UBVPauseMenuWidget::HandleQuitClicked);

	BVPauseMenuWidgetPrivate::MakePauseLabel(WidgetTree, MainPanel, TEXT("BVPauseHint"), TEXT("ESC - continuar"), 12, BVPauseMenuWidgetPrivate::BvGrey, 30.0f, 452.0f, 400.0f, 20.0f);

	// ---- Confirmation ----
	ConfirmPanel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(TEXT("BVPauseConfirmRoot")));
	RootCanvas->AddChildToCanvas(ConfirmPanel);
	BVPauseMenuWidgetPrivate::ConfigureCentered(ConfirmPanel, 540.0f, 210.0f);
	ConfirmPanel->SetVisibility(ESlateVisibility::Collapsed);

	UBorder* ConfirmBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(TEXT("BVPauseConfirmBorder")));
	ConfirmPanel->AddChildToCanvas(ConfirmBorder);
	ConfirmBorder->SetBrushColor(BVPauseMenuWidgetPrivate::BvPanelColor);
	ConfirmBorder->SetPadding(FMargin(0.0f));
	BVPauseMenuWidgetPrivate::ConfigureFull(ConfirmBorder);

	ConfirmBodyText = BVPauseMenuWidgetPrivate::MakePauseLabel(WidgetTree, ConfirmPanel, TEXT("BVPauseConfirmBody"), TEXT("Confirmar?"), 16, BVPauseMenuWidgetPrivate::BvOffWhite, 28.0f, 34.0f, 484.0f, 60.0f);
	ConfirmBodyText->SetAutoWrapText(true);

	ConfirmNoButton = BVPauseMenuWidgetPrivate::MakePauseButton(WidgetTree, ConfirmPanel, TEXT("BVPauseConfirmNo"), TEXT("NO"), 150.0f, 140.0f, 110.0f, 38.0f, BVPauseMenuWidgetPrivate::BvButtonNormal);
	ConfirmNoButton->OnClicked.AddDynamic(this, &UBVPauseMenuWidget::HandleConfirmNoClicked);
	ConfirmYesButton = BVPauseMenuWidgetPrivate::MakePauseButton(WidgetTree, ConfirmPanel, TEXT("BVPauseConfirmYes"), TEXT("SI"), 274.0f, 140.0f, 110.0f, 38.0f, BVPauseMenuWidgetPrivate::BvButtonNormal);
	ConfirmYesButton->OnClicked.AddDynamic(this, &UBVPauseMenuWidget::HandleConfirmYesClicked);
}

void UBVPauseMenuWidget::EnsureSettingsWidget()
{
	if (SettingsWidget || !WidgetTree)
	{
		return;
	}
	UCanvasPanel* RootCanvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (!RootCanvas)
	{
		return;
	}
	SettingsWidget = WidgetTree->ConstructWidget<UBVSettingsWidget>(UBVSettingsWidget::StaticClass(), FName(TEXT("BVPauseSettingsPanel")));
	RootCanvas->AddChildToCanvas(SettingsWidget);
	BVPauseMenuWidgetPrivate::ConfigureFull(SettingsWidget);
	SettingsWidget->SetVisibility(ESlateVisibility::Collapsed);
	SettingsWidget->OnPanelClosed.AddUObject(this, &UBVPauseMenuWidget::HandleSettingsClosed);
}

void UBVPauseMenuWidget::SetScreen(EBVPauseScreen NewScreen)
{
	Screen = NewScreen;
	if (MainPanel)
	{
		MainPanel->SetVisibility(Screen == EBVPauseScreen::Main ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (Screen != EBVPauseScreen::ConfirmAction && ConfirmPanel)
	{
		ConfirmPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (SettingsWidget && Screen != EBVPauseScreen::Settings)
	{
		SettingsWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
	RebuildFocusList();
	FocusIndex = -1;
	if (FocusList.Num() > 0)
	{
		FocusWidgetAt(0);
	}
}

void UBVPauseMenuWidget::RebuildFocusList()
{
	FocusList.Reset();
	auto AddWidget = [this](UWidget* Widget)
	{
		if (Widget)
		{
			FocusList.Add(Widget);
		}
	};

	if (Screen == EBVPauseScreen::Main)
	{
		AddWidget(ResumeButton);
		AddWidget(RestartButton);
		AddWidget(SettingsButton);
		AddWidget(ReturnMenuButton);
		AddWidget(QuitButton);
	}
	else if (Screen == EBVPauseScreen::ConfirmAction)
	{
		AddWidget(ConfirmNoButton);
		AddWidget(ConfirmYesButton);
	}
}

void UBVPauseMenuWidget::MoveFocus(int32 Direction)
{
	if (FocusList.Num() == 0)
	{
		return;
	}
	int32 NewIndex = FocusIndex + Direction;
	if (NewIndex < 0)
	{
		NewIndex = FocusList.Num() - 1;
	}
	else if (NewIndex >= FocusList.Num())
	{
		NewIndex = 0;
	}
	FocusWidgetAt(NewIndex);
}

void UBVPauseMenuWidget::FocusWidgetAt(int32 Index)
{
	if (!FocusList.IsValidIndex(Index))
	{
		return;
	}
	FocusIndex = Index;
	UWidget* Widget = FocusList[Index];
	if (!Widget)
	{
		return;
	}
	FSlateApplication::Get().SetKeyboardFocus(Widget->TakeWidget(), EFocusCause::SetDirectly);
	if (HighlightedButton)
	{
		SetButtonHighlighted(HighlightedButton, false);
		HighlightedButton = nullptr;
	}
	if (UButton* Button = Cast<UButton>(Widget))
	{
		SetButtonHighlighted(Button, true);
		HighlightedButton = Button;
	}
}

void UBVPauseMenuWidget::FocusButton(UButton* Button)
{
	for (int32 i = 0; i < FocusList.Num(); ++i)
	{
		if (FocusList[i] == Button)
		{
			FocusWidgetAt(i);
			return;
		}
	}
	if (FocusList.Num() > 0)
	{
		FocusWidgetAt(0);
	}
}

void UBVPauseMenuWidget::SetButtonHighlighted(UButton* Button, bool bHighlighted)
{
	if (!Button)
	{
		return;
	}
	const bool bIsResume = (Button == ResumeButton);
	if (bHighlighted)
	{
		BVPauseMenuWidgetPrivate::StylePauseButton(Button, BVPauseMenuWidgetPrivate::BvButtonHighlighted, BVPauseMenuWidgetPrivate::BvButtonHighlighted, BVPauseMenuWidgetPrivate::BvButtonPressed);
	}
	else
	{
		BVPauseMenuWidgetPrivate::StylePauseButton(Button, bIsResume ? BVPauseMenuWidgetPrivate::BvResumeNormal : BVPauseMenuWidgetPrivate::BvButtonNormal, BVPauseMenuWidgetPrivate::BvButtonHovered, BVPauseMenuWidgetPrivate::BvButtonPressed);
	}
}

void UBVPauseMenuWidget::OpenConfirm(EBVPauseConfirmKind Kind, const FString& Message)
{
	ConfirmKind = Kind;
	if (ConfirmBodyText)
	{
		ConfirmBodyText->SetText(FText::FromString(Message));
	}
	Screen = EBVPauseScreen::ConfirmAction;
	if (MainPanel)
	{
		MainPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (ConfirmPanel)
	{
		ConfirmPanel->SetVisibility(ESlateVisibility::Visible);
	}
	RebuildFocusList();
	FocusIndex = -1;
	if (FocusList.Num() > 0)
	{
		FocusWidgetAt(0); // NO first: safe default.
	}
}

void UBVPauseMenuWidget::CloseConfirm()
{
	ConfirmKind = EBVPauseConfirmKind::None;
	if (ConfirmPanel)
	{
		ConfirmPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UBVPauseMenuWidget::HandleSettingsClosed()
{
	SetScreen(EBVPauseScreen::Main);
	FocusButton(SettingsButton);
}

void UBVPauseMenuWidget::HandleResumeClicked()
{
	if (ABVPlayerController* PC = ResolveOwnerPC())
	{
		PC->ResumeFromPauseMenu();
	}
}

void UBVPauseMenuWidget::HandleRestartClicked()
{
	OpenConfirm(EBVPauseConfirmKind::RestartTest, TEXT("Reiniciar la prueba actual?\nSe perdera el progreso de esta sesion."));
}

void UBVPauseMenuWidget::HandleSettingsClicked()
{
	EnsureSettingsWidget();
	SetScreen(EBVPauseScreen::Settings);
	if (SettingsWidget)
	{
		SettingsWidget->OpenPanel();
	}
}

void UBVPauseMenuWidget::HandleReturnMenuClicked()
{
	OpenConfirm(EBVPauseConfirmKind::ReturnToMenu, TEXT("Volver al menu principal?"));
}

void UBVPauseMenuWidget::HandleQuitClicked()
{
	OpenConfirm(EBVPauseConfirmKind::QuitGame, TEXT("Seguro que quieres salir al escritorio?"));
}

void UBVPauseMenuWidget::HandleConfirmYesClicked()
{
	const EBVPauseConfirmKind Kind = ConfirmKind;
	CloseConfirm();
	ABVPlayerController* PC = ResolveOwnerPC();
	if (!PC)
	{
		return;
	}
	switch (Kind)
	{
	case EBVPauseConfirmKind::RestartTest:
		PC->RequestRestartCurrentLevel();
		break;
	case EBVPauseConfirmKind::ReturnToMenu:
		PC->RequestReturnToMainMenu();
		break;
	case EBVPauseConfirmKind::QuitGame:
		PC->QuitToDesktop();
		break;
	default:
		break;
	}
}

void UBVPauseMenuWidget::HandleConfirmNoClicked()
{
	CloseConfirm();
	SetScreen(EBVPauseScreen::Main);
}
