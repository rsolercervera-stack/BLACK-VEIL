#include "UI/BVMainMenuWidget.h"
#include "Core/BVBuildInfo.h"
#include "Core/BVGameInstance.h"
#include "Core/BVLog.h"
#include "Core/BVPlayerController.h"
#include "UI/BVSettingsWidget.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Blueprint/WidgetTree.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h" // HOTFIX 016: UE 5.4.4 public header (InputCore/Types.h does not exist)
#include "Styling/SlateBrush.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "UObject/Package.h"

// HOTFIX 019: named namespace instead of an anonymous one. UBT unity
// builds merge several .cpp files into one translation unit, where
// identical anonymous-namespace names from different files collide
// (C2374). Uses outside this block are qualified with BVMainMenuWidgetPrivate::.
namespace BVMainMenuWidgetPrivate
{
	const FLinearColor BvOffWhite(0.92f, 0.90f, 0.84f, 1.0f);
	const FLinearColor BvGreen(0.55f, 0.74f, 0.54f, 1.0f);
	const FLinearColor BvAmber(1.0f, 0.62f, 0.16f, 1.0f);
	const FLinearColor BvGrey(0.62f, 0.64f, 0.66f, 1.0f);
	const FLinearColor BvDarkGrey(0.42f, 0.44f, 0.46f, 1.0f);
	const FLinearColor BvButtonNormal(0.10f, 0.105f, 0.11f, 1.0f);
	const FLinearColor BvButtonHovered(0.16f, 0.17f, 0.16f, 1.0f);
	const FLinearColor BvButtonPressed(0.07f, 0.08f, 0.07f, 1.0f);
	const FLinearColor BvButtonHighlighted(0.17f, 0.26f, 0.17f, 1.0f);
	const FLinearColor BvPlayNormal(0.13f, 0.22f, 0.13f, 1.0f);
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

	void StyleMenuButton(UButton* Button, const FLinearColor& Normal, const FLinearColor& Hovered, const FLinearColor& Pressed)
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
}

void UBVMainMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildLayoutIfNeeded();
}

void UBVMainMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildLayoutIfNeeded();
	ResolveOwnerPC();
	if (!bHasBuildInfo)
	{
		LoadBuildInfo();
	}
	RefreshVersionTexts();
	RefreshAvailabilityTexts();
}

void UBVMainMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (TitleAccentBar && GetWorld())
	{
		const float Pulse = 0.62f + 0.30f * FMath::Sin(GetWorld()->GetTimeSeconds() * 1.6f);
		TitleAccentBar->SetBrushColor(FLinearColor(BVMainMenuWidgetPrivate::BvGreen.R, BVMainMenuWidgetPrivate::BvGreen.G, BVMainMenuWidgetPrivate::BvGreen.B, Pulse));
	}
}

FReply UBVMainMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (Screen == EBVMenuScreen::Settings)
	{
		// The settings panel owns keyboard handling while it is open.
		return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
	}

	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape)
	{
		if (Screen == EBVMenuScreen::ConfirmExit)
		{
			CloseConfirm();
			SetScreen(EBVMenuScreen::Main);
		}
		else if (Screen == EBVMenuScreen::Campaign || Screen == EBVMenuScreen::News || Screen == EBVMenuScreen::Credits)
		{
			SetScreen(EBVMenuScreen::Main);
		}
		else if (Screen == EBVMenuScreen::Main)
		{
			OpenConfirm(EBVConfirmKind::ExitGame);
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

ABVPlayerController* UBVMainMenuWidget::ResolveOwnerPC()
{
	if (!OwnerPC)
	{
		OwnerPC = Cast<ABVPlayerController>(GetOwningPlayer());
	}
	return OwnerPC;
}

void UBVMainMenuWidget::NotifyMainMenuOpened()
{
	ResolveOwnerPC();
	if (!bHasBuildInfo)
	{
		LoadBuildInfo();
	}
	RefreshVersionTexts();
	RefreshAvailabilityTexts();
	SetScreen(EBVMenuScreen::Main);
}

void UBVMainMenuWidget::BuildInfoPanel(TObjectPtr<UCanvasPanel>& OutPanel, const TCHAR* PanelName, const FString& TitleText,
	const FString& BodyText, TObjectPtr<UButton>& OutBackButton) // HOTFIX 019: callers pass TObjectPtr members
{
	UCanvasPanel* RootCanvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);

	OutPanel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(PanelName));
	RootCanvas->AddChildToCanvas(OutPanel);
	BVMainMenuWidgetPrivate::ConfigureCentered(OutPanel, 640.0f, 440.0f);
	OutPanel->SetVisibility(ESlateVisibility::Collapsed);

	UBorder* PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(FString(PanelName) + TEXT("Border")));
	OutPanel->AddChildToCanvas(PanelBorder);
	PanelBorder->SetBrushColor(BVMainMenuWidgetPrivate::BvPanelColor);
	PanelBorder->SetPadding(FMargin(0.0f));
	BVMainMenuWidgetPrivate::ConfigureFull(PanelBorder);

	UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(FString(PanelName) + TEXT("Title")));
	OutPanel->AddChildToCanvas(Title);
	Title->SetColorAndOpacity(FSlateColor(BVMainMenuWidgetPrivate::BvOffWhite));
	FSlateFontInfo TitleFont = Title->GetFont();
	TitleFont.Size = 24;
	Title->SetFont(TitleFont);
	Title->SetText(FText::FromString(TitleText));
	Title->SetVisibility(ESlateVisibility::HitTestInvisible);
	BVMainMenuWidgetPrivate::ConfigureTopLeft(Title, 28.0f, 20.0f, 560.0f, 34.0f);

	UScrollBox* ScrollBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), FName(FString(PanelName) + TEXT("Scroll")));
	OutPanel->AddChildToCanvas(ScrollBox);
	BVMainMenuWidgetPrivate::ConfigureTopLeft(ScrollBox, 28.0f, 66.0f, 584.0f, 292.0f);

	USizeBox* SizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), FName(FString(PanelName) + TEXT("Size")));
	SizeBox->SetWidthOverride(560.0f);
	ScrollBox->AddChild(SizeBox);

	UTextBlock* Body = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(FString(PanelName) + TEXT("Body")));
	SizeBox->AddChild(Body);
	Body->SetAutoWrapText(true);
	Body->SetColorAndOpacity(FSlateColor(BVMainMenuWidgetPrivate::BvOffWhite));
	FSlateFontInfo BodyFont = Body->GetFont();
	BodyFont.Size = 15;
	Body->SetFont(BodyFont);
	Body->SetText(FText::FromString(BodyText));
	if (FString(PanelName) == TEXT("BVNewsPanel"))
	{
		NewsBodyText = Body;
	}

	OutBackButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), FName(FString(PanelName) + TEXT("Back")));
	OutPanel->AddChildToCanvas(OutBackButton);
	BVMainMenuWidgetPrivate::StyleMenuButton(OutBackButton, BVMainMenuWidgetPrivate::BvButtonNormal, BVMainMenuWidgetPrivate::BvButtonHovered, BVMainMenuWidgetPrivate::BvButtonPressed);
	OutBackButton->IsFocusable = true; // HOTFIX 019: no SetIsFocusable on UButton in 5.4.4
	BVMainMenuWidgetPrivate::ConfigureTopLeft(OutBackButton, 502.0f, 382.0f, 110.0f, 36.0f);

	UTextBlock* BackLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(FString(PanelName) + TEXT("BackLabel")));
	OutBackButton->AddChild(BackLabel);
	BackLabel->SetJustification(ETextJustify::Center);
	BackLabel->SetColorAndOpacity(FSlateColor(BVMainMenuWidgetPrivate::BvOffWhite));
	FSlateFontInfo BackFont = BackLabel->GetFont();
	BackFont.Size = 15;
	BackLabel->SetFont(BackFont);
	BackLabel->SetText(FText::FromString(TEXT("VOLVER")));
	BackLabel->SetVisibility(ESlateVisibility::HitTestInvisible);
}

namespace
{
	UTextBlock* MakeMenuLabel(UWidgetTree* Tree, UCanvasPanel* Parent, const TCHAR* Name, const FString& Text,
		int32 FontSize, const FLinearColor& Color, float X, float Y, float Width, float Height, ETextJustify::Type Justify = ETextJustify::Left)
	{
		UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(Name));
		Parent->AddChildToCanvas(Label);
		Label->SetJustification(Justify);
		Label->SetColorAndOpacity(FSlateColor(Color));
		FSlateFontInfo Font = Label->GetFont();
		Font.Size = FontSize;
		Label->SetFont(Font);
		Label->SetText(FText::FromString(Text));
		Label->SetVisibility(ESlateVisibility::HitTestInvisible);
		BVMainMenuWidgetPrivate::ConfigureTopLeft(Label, X, Y, Width, Height);
		return Label;
	}

	UButton* MakeMenuButton(UWidgetTree* Tree, UCanvasPanel* Parent, const TCHAR* Name, const FString& Text,
		float X, float Y, float Width, float Height, const FLinearColor& Normal, UTextBlock*& OutLabel)
	{
		UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), FName(Name));
		Parent->AddChildToCanvas(Button);
		BVMainMenuWidgetPrivate::StyleMenuButton(Button, Normal, BVMainMenuWidgetPrivate::BvButtonHovered, BVMainMenuWidgetPrivate::BvButtonPressed);
		Button->IsFocusable = true; // HOTFIX 019: no SetIsFocusable on UButton in 5.4.4

		OutLabel = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(FString(Name) + TEXT("_Label")));
		Button->AddChild(OutLabel);
		OutLabel->SetJustification(ETextJustify::Center);
		OutLabel->SetColorAndOpacity(FSlateColor(BVMainMenuWidgetPrivate::BvOffWhite));
		FSlateFontInfo Font = OutLabel->GetFont();
		Font.Size = 17;
		OutLabel->SetFont(Font);
		OutLabel->SetText(FText::FromString(Text));
		OutLabel->SetVisibility(ESlateVisibility::HitTestInvisible);

		BVMainMenuWidgetPrivate::ConfigureTopLeft(Button, X, Y, Width, Height);
		return Button;
	}
}

void UBVMainMenuWidget::BuildLayoutIfNeeded()
{
	if (!WidgetTree || MainPanel)
	{
		return;
	}

	UCanvasPanel* RootCanvas = WidgetTree->RootWidget ? Cast<UCanvasPanel>(WidgetTree->RootWidget) : nullptr;
	if (!RootCanvas)
	{
		RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(TEXT("BVMenuRoot")));
		WidgetTree->RootWidget = RootCanvas;
	}

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(TEXT("BVMenuBackground")));
	RootCanvas->AddChildToCanvas(Background);
	Background->SetBrushColor(FLinearColor(0.012f, 0.014f, 0.016f, 0.84f));
	Background->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BVMainMenuWidgetPrivate::ConfigureFull(Background);

	// Subtle right-side monogram over the live scene behind the menu.
	UTextBlock* Monogram = MakeMenuLabel(WidgetTree, RootCanvas, TEXT("BVMonogram"), TEXT("BV"), 210, FLinearColor(0.92f, 0.90f, 0.84f, 0.07f),
		0.0f, 0.0f, 440.0f, 240.0f, ETextJustify::Right);
	if (Monogram && Monogram->Slot)
	{
		// HOTFIX 019: CanvasSlot (a local named Slot shadows UWidget::Slot, C4458).
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Monogram->Slot))
		{
			CanvasSlot->SetAnchors(FAnchors(1.0f, 0.5f, 1.0f, 0.5f));
			CanvasSlot->SetAlignment(FVector2D(1.0f, 0.5f));
			CanvasSlot->SetPosition(FVector2D(-48.0f, 0.0f));
		}
	}

	MainPanel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(TEXT("BVMainPanel")));
	RootCanvas->AddChildToCanvas(MainPanel);
	BVMainMenuWidgetPrivate::ConfigureSlot(MainPanel, FAnchors(0.0f, 0.5f, 0.0f, 0.5f), FVector2D(0.0f, 0.5f), FVector2D(56.0f, 0.0f), FVector2D(430.0f, 660.0f));

	TitleAccentBar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(TEXT("BVTitleBar")));
	MainPanel->AddChildToCanvas(TitleAccentBar);
	TitleAccentBar->SetBrushColor(FLinearColor(BVMainMenuWidgetPrivate::BvGreen.R, BVMainMenuWidgetPrivate::BvGreen.G, BVMainMenuWidgetPrivate::BvGreen.B, 0.85f));
	TitleAccentBar->SetVisibility(ESlateVisibility::HitTestInvisible);
	BVMainMenuWidgetPrivate::ConfigureTopLeft(TitleAccentBar, 2.0f, 6.0f, 64.0f, 4.0f);

	MakeMenuLabel(WidgetTree, MainPanel, TEXT("BVTitle"), BVBuildInfo::ProductName, 54, BVMainMenuWidgetPrivate::BvOffWhite, 0.0f, 16.0f, 430.0f, 62.0f);
	MakeMenuLabel(WidgetTree, MainPanel, TEXT("BVSubtitle"), TEXT("DEVELOPMENT BETA"), 16, BVMainMenuWidgetPrivate::BvGreen, 2.0f, 84.0f, 430.0f, 24.0f);
	IncompleteText = MakeMenuLabel(WidgetTree, MainPanel, TEXT("BVIncomplete"), TEXT("BUILD INCOMPLETA - SOLO LABORATORIO"), 14, BVMainMenuWidgetPrivate::BvAmber, 2.0f, 110.0f, 430.0f, 22.0f);
	IncompleteText->SetVisibility(ESlateVisibility::Collapsed);

	UTextBlock* DummyLabel = nullptr;
	float ButtonY = 146.0f;
	const float ButtonH = 42.0f;
	const float ButtonStep = 50.0f;
	const float ButtonW = 380.0f;

	PlayButton = MakeMenuButton(WidgetTree, MainPanel, TEXT("BVPlayButton"), TEXT("JUGAR"), 0.0f, ButtonY, ButtonW, ButtonH, BVMainMenuWidgetPrivate::BvPlayNormal, DummyLabel);
	PlayButton->OnClicked.AddDynamic(this, &UBVMainMenuWidget::HandlePlayClicked);
	ButtonY += ButtonStep;

	TrainingButton = MakeMenuButton(WidgetTree, MainPanel, TEXT("BVTrainingButton"), TEXT("CAMPO DE ENTRENAMIENTO"), 0.0f, ButtonY, ButtonW, ButtonH, BVMainMenuWidgetPrivate::BvButtonNormal, DummyLabel);
	TrainingButton->OnClicked.AddDynamic(this, &UBVMainMenuWidget::HandleTrainingClicked);
	ButtonY += ButtonStep;

	LabButton = MakeMenuButton(WidgetTree, MainPanel, TEXT("BVLabButton"), TEXT("LABORATORIO DE FISICAS"), 0.0f, ButtonY, ButtonW, ButtonH, BVMainMenuWidgetPrivate::BvButtonNormal, DummyLabel);
	LabButton->OnClicked.AddDynamic(this, &UBVMainMenuWidget::HandleLabClicked);
	ButtonY += ButtonStep;

	CampaignButton = MakeMenuButton(WidgetTree, MainPanel, TEXT("BVCampaignButton"), TEXT("CAMPANA"), 0.0f, ButtonY, ButtonW, ButtonH, BVMainMenuWidgetPrivate::BvButtonNormal, DummyLabel);
	CampaignButton->OnClicked.AddDynamic(this, &UBVMainMenuWidget::HandleCampaignClicked);
	ButtonY += ButtonStep;

	SettingsButton = MakeMenuButton(WidgetTree, MainPanel, TEXT("BVSettingsButton"), TEXT("CONFIGURACION"), 0.0f, ButtonY, ButtonW, ButtonH, BVMainMenuWidgetPrivate::BvButtonNormal, DummyLabel);
	SettingsButton->OnClicked.AddDynamic(this, &UBVMainMenuWidget::HandleSettingsClicked);
	ButtonY += ButtonStep;

	NewsButton = MakeMenuButton(WidgetTree, MainPanel, TEXT("BVNewsButton"), TEXT("NOVEDADES"), 0.0f, ButtonY, ButtonW, ButtonH, BVMainMenuWidgetPrivate::BvButtonNormal, DummyLabel);
	NewsButton->OnClicked.AddDynamic(this, &UBVMainMenuWidget::HandleNewsClicked);
	ButtonY += ButtonStep;

	CreditsButton = MakeMenuButton(WidgetTree, MainPanel, TEXT("BVCreditsButton"), TEXT("CREDITOS"), 0.0f, ButtonY, ButtonW, ButtonH, BVMainMenuWidgetPrivate::BvButtonNormal, DummyLabel);
	CreditsButton->OnClicked.AddDynamic(this, &UBVMainMenuWidget::HandleCreditsClicked);
	ButtonY += ButtonStep;

	ExitButton = MakeMenuButton(WidgetTree, MainPanel, TEXT("BVExitButton"), TEXT("SALIR"), 0.0f, ButtonY, ButtonW, ButtonH, BVMainMenuWidgetPrivate::BvButtonNormal, DummyLabel);
	ExitButton->OnClicked.AddDynamic(this, &UBVMainMenuWidget::HandleExitClicked);
	ButtonY += ButtonStep;

	StatusText = MakeMenuLabel(WidgetTree, MainPanel, TEXT("BVStatusText"), TEXT(""), 14, BVMainMenuWidgetPrivate::BvAmber, 2.0f, ButtonY + 2.0f, 420.0f, 40.0f);
	StatusText->SetAutoWrapText(true);
	VersionText = MakeMenuLabel(WidgetTree, MainPanel, TEXT("BVVersionText"), TEXT(""), 13, BVMainMenuWidgetPrivate::BvGrey, 2.0f, ButtonY + 44.0f, 420.0f, 20.0f);
	ProfileText = MakeMenuLabel(WidgetTree, MainPanel, TEXT("BVProfileText"), TEXT(""), 13, BVMainMenuWidgetPrivate::BvGrey, 2.0f, ButtonY + 64.0f, 420.0f, 20.0f);

	BuildInfoPanel(CampaignPanel, TEXT("BVCampaignPanel"), TEXT("CAMPANA"),
		TEXT("OPERACION MEDIANOCHE\nPROXIMAMENTE\n\nLa campana todavia no esta disponible en esta beta de desarrollo. Los mapas jugables actuales son el laboratorio de fisicas y, cuando esta incluido en la build, el campo de entrenamiento."),
		CampaignBackButton);
	CampaignBackButton->OnClicked.AddDynamic(this, &UBVMainMenuWidget::HandlePanelBackClicked);

	BuildInfoPanel(NewsPanel, TEXT("BVNewsPanel"), TEXT("NOVEDADES"), LoadChangelogText(), NewsBackButton);
	NewsBackButton->OnClicked.AddDynamic(this, &UBVMainMenuWidget::HandlePanelBackClicked);

	BuildInfoPanel(CreditsPanel, TEXT("BVCreditsPanel"), TEXT("CREDITOS"),
		TEXT("BLACK VEIL - Development Beta\n\nDiseno y programacion: equipo del proyecto BLACK VEIL.\nMotor: Unreal Engine 5.4.\nRecursos visuales: texturas CC0 (Poly Haven) y texturas procedurales propias.\nAudio: efectos procedurales provisionales de la beta.\n\nGracias por probar esta version de desarrollo."),
		CreditsBackButton);
	CreditsBackButton->OnClicked.AddDynamic(this, &UBVMainMenuWidget::HandlePanelBackClicked);

	// ---- Exit confirmation ----
	ConfirmPanel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(TEXT("BVConfirmPanelRoot")));
	RootCanvas->AddChildToCanvas(ConfirmPanel);
	BVMainMenuWidgetPrivate::ConfigureCentered(ConfirmPanel, 560.0f, 220.0f);
	ConfirmPanel->SetVisibility(ESlateVisibility::Collapsed);

	UBorder* ConfirmBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(TEXT("BVConfirmBorder")));
	ConfirmPanel->AddChildToCanvas(ConfirmBorder);
	ConfirmBorder->SetBrushColor(BVMainMenuWidgetPrivate::BvPanelColor);
	ConfirmBorder->SetPadding(FMargin(0.0f));
	BVMainMenuWidgetPrivate::ConfigureFull(ConfirmBorder);

	MakeMenuLabel(WidgetTree, ConfirmPanel, TEXT("BVConfirmTitle"), TEXT("SALIR"), 22, BVMainMenuWidgetPrivate::BvOffWhite, 28.0f, 20.0f, 500.0f, 32.0f);
	MakeMenuLabel(WidgetTree, ConfirmPanel, TEXT("BVConfirmBody"), TEXT("Seguro que quieres salir al escritorio?"), 16, BVMainMenuWidgetPrivate::BvOffWhite, 28.0f, 62.0f, 500.0f, 28.0f);

	ConfirmNoButton = MakeMenuButton(WidgetTree, ConfirmPanel, TEXT("BVConfirmNo"), TEXT("NO"), 250.0f, 150.0f, 130.0f, 40.0f, BVMainMenuWidgetPrivate::BvButtonNormal, DummyLabel);
	ConfirmNoButton->OnClicked.AddDynamic(this, &UBVMainMenuWidget::HandleConfirmNoClicked);
	ConfirmYesButton = MakeMenuButton(WidgetTree, ConfirmPanel, TEXT("BVConfirmYes"), TEXT("SI"), 394.0f, 150.0f, 130.0f, 40.0f, BVMainMenuWidgetPrivate::BvButtonNormal, DummyLabel);
	ConfirmYesButton->OnClicked.AddDynamic(this, &UBVMainMenuWidget::HandleConfirmYesClicked);
}

void UBVMainMenuWidget::EnsureSettingsWidget()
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
	SettingsWidget = WidgetTree->ConstructWidget<UBVSettingsWidget>(UBVSettingsWidget::StaticClass(), FName(TEXT("BVMenuSettings")));
	RootCanvas->AddChildToCanvas(SettingsWidget);
	BVMainMenuWidgetPrivate::ConfigureFull(SettingsWidget);
	SettingsWidget->SetVisibility(ESlateVisibility::Collapsed);
	SettingsWidget->OnPanelClosed.AddUObject(this, &UBVMainMenuWidget::HandleSettingsClosed);
}

void UBVMainMenuWidget::LoadBuildInfo()
{
	const FString BuildInfoPath = FPaths::ProjectDir() / BVBuildInfo::BuildInfoFileName;
	FString Contents;
	if (!FFileHelper::LoadFileToString(Contents, *BuildInfoPath))
	{
		return;
	}

	TSharedPtr<FJsonObject> Root; // HOTFIX 019: Deserialize takes TSharedPtr<FJsonObject>& (TSharedRef has no IsValid())
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Contents);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		UE_LOG(LogBlackVeil, Warning, TEXT("BLACK VEIL: BUILD_INFO.json exists but could not be parsed; using fallbacks."));
		return;
	}

	bHasBuildInfo = true;
	if (Root->HasField(TEXT("Version")))
	{
		BuildVersion = Root->GetStringField(TEXT("Version"));
	}
	BuildNumber = TEXT("DEV");
	if (Root->HasField(TEXT("BuildNumber")))
	{
		const FString AsString = Root->GetStringField(TEXT("BuildNumber"));
		BuildNumber = AsString.IsEmpty() ? FString::FromInt(Root->GetNumberField(TEXT("BuildNumber"))) : AsString;
	}
	if (Root->HasField(TEXT("ContentProfile")))
	{
		BuildProfile = Root->GetStringField(TEXT("ContentProfile"));
	}
	else if (Root->HasField(TEXT("Profile")))
	{
		BuildProfile = Root->GetStringField(TEXT("Profile"));
	}
	IncludedMaps.Reset();
	if (Root->HasField(TEXT("IncludedMaps")))
	{
		for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("IncludedMaps")))
		{
			if (Value.IsValid())
			{
				IncludedMaps.Add(Value->AsString());
			}
		}
	}
}

FString UBVMainMenuWidget::LoadChangelogText() const
{
	const FString ChangelogPath = FPaths::ProjectDir() / BVBuildInfo::ChangelogFileName;
	FString Contents;
	if (FFileHelper::LoadFileToString(Contents, *ChangelogPath) && !Contents.IsEmpty())
	{
		return Contents;
	}
	return TEXT("NOVEDADES DE LA BETA\n\nIMPLEMENTADO\n- Menu principal, pausa y configuracionfuncionales.\n- Laboratorio de fisicas jugable.\n\nEN DESARROLLO\n- Campana \"Operacion Medianoche\" (proximamente).\n- Campo de entrenamiento segun la build.\n\nConsulta CHANGELOG_BETA.txt junto al ejecutable para el detalle de esta build.");
}

bool UBVMainMenuWidget::IsPackageAvailable(const FString& PackagePath)
{
	if (bool* Cached = PackageExistsCache.Find(PackagePath))
	{
		return *Cached;
	}
	const bool bExists = LoadPackage(nullptr, *PackagePath, 0) != nullptr;
	PackageExistsCache.Add(PackagePath, bExists);
	return bExists;
}

bool UBVMainMenuWidget::IsLabIncluded()
{
	const bool bListed = !bHasBuildInfo || IncludedMaps.Contains(FString(BVBuildInfo::LabMapPackage));
	return bListed && IsPackageAvailable(BVBuildInfo::LabMapPackage);
}

bool UBVMainMenuWidget::IsTrainingIncluded()
{
	const bool bListed = !bHasBuildInfo || IncludedMaps.Contains(FString(BVBuildInfo::TrainingMapPackage));
	return bListed && IsPackageAvailable(BVBuildInfo::TrainingMapPackage);
}

void UBVMainMenuWidget::RefreshAvailabilityTexts()
{
	if (TrainingButton)
	{
		if (UTextBlock* Label = Cast<UTextBlock>(TrainingButton->GetChildAt(0)))
		{
			Label->SetColorAndOpacity(FSlateColor(IsTrainingIncluded() ? BVMainMenuWidgetPrivate::BvOffWhite : BVMainMenuWidgetPrivate::BvDarkGrey));
		}
	}
	if (LabButton)
	{
		if (UTextBlock* Label = Cast<UTextBlock>(LabButton->GetChildAt(0)))
		{
			Label->SetColorAndOpacity(FSlateColor(IsLabIncluded() ? BVMainMenuWidgetPrivate::BvOffWhite : BVMainMenuWidgetPrivate::BvDarkGrey));
		}
	}
}

void UBVMainMenuWidget::RefreshVersionTexts()
{
	const FString Version = BuildVersion.IsEmpty() ? FString(BVBuildInfo::Version) : BuildVersion;
	if (VersionText)
	{
		VersionText->SetText(FText::FromString(FString::Printf(TEXT("v%s - BUILD %s"), *Version, *BuildNumber)));
	}
	if (ProfileText)
	{
		FString ProfileLine;
		if (!bHasBuildInfo)
		{
			ProfileLine = TEXT("PERFIL: DESARROLLO (EDITOR)");
		}
		else if (BuildProfile == TEXT("LabPreview"))
		{
			ProfileLine = TEXT("PERFIL: LAB PREVIEW (INCOMPLETO)");
		}
		else if (BuildProfile == TEXT("Full"))
		{
			ProfileLine = TEXT("PERFIL: COMPLETO");
		}
		else
		{
			ProfileLine = FString::Printf(TEXT("PERFIL: %s"), *BuildProfile);
		}
		ProfileText->SetText(FText::FromString(ProfileLine));
	}
	if (IncompleteText)
	{
		IncompleteText->SetVisibility(bHasBuildInfo && BuildProfile == TEXT("LabPreview")
			? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void UBVMainMenuWidget::SetScreen(EBVMenuScreen NewScreen)
{
	Screen = NewScreen;
	const bool bIsMain = Screen == EBVMenuScreen::Main;
	if (MainPanel)
	{
		MainPanel->SetVisibility(bIsMain ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (CampaignPanel)
	{
		CampaignPanel->SetVisibility(Screen == EBVMenuScreen::Campaign ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (NewsPanel)
	{
		NewsPanel->SetVisibility(Screen == EBVMenuScreen::News ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (Screen == EBVMenuScreen::News && NewsBodyText)
		{
			NewsBodyText->SetText(FText::FromString(LoadChangelogText()));
		}
	}
	if (CreditsPanel)
	{
		CreditsPanel->SetVisibility(Screen == EBVMenuScreen::Credits ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (Screen != EBVMenuScreen::ConfirmExit && ConfirmPanel)
	{
		ConfirmPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (SettingsWidget && Screen != EBVMenuScreen::Settings)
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

void UBVMainMenuWidget::RebuildFocusList()
{
	FocusList.Reset();
	auto AddWidget = [this](UWidget* Widget)
	{
		if (Widget)
		{
			FocusList.Add(Widget);
		}
	};

	if (Screen == EBVMenuScreen::Main)
	{
		AddWidget(PlayButton);
		AddWidget(TrainingButton);
		AddWidget(LabButton);
		AddWidget(CampaignButton);
		AddWidget(SettingsButton);
		AddWidget(NewsButton);
		AddWidget(CreditsButton);
		AddWidget(ExitButton);
	}
	else if (Screen == EBVMenuScreen::Campaign)
	{
		AddWidget(CampaignBackButton);
	}
	else if (Screen == EBVMenuScreen::News)
	{
		AddWidget(NewsBackButton);
	}
	else if (Screen == EBVMenuScreen::Credits)
	{
		AddWidget(CreditsBackButton);
	}
	else if (Screen == EBVMenuScreen::ConfirmExit)
	{
		AddWidget(ConfirmNoButton);
		AddWidget(ConfirmYesButton);
	}
}

void UBVMainMenuWidget::MoveFocus(int32 Direction)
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

void UBVMainMenuWidget::FocusWidgetAt(int32 Index)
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

void UBVMainMenuWidget::FocusButton(UButton* Button)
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

void UBVMainMenuWidget::SetButtonHighlighted(UButton* Button, bool bHighlighted)
{
	if (!Button)
	{
		return;
	}
	const bool bIsPlay = (Button == PlayButton);
	if (bHighlighted)
	{
		BVMainMenuWidgetPrivate::StyleMenuButton(Button, BVMainMenuWidgetPrivate::BvButtonHighlighted, BVMainMenuWidgetPrivate::BvButtonHighlighted, BVMainMenuWidgetPrivate::BvButtonPressed);
	}
	else
	{
		BVMainMenuWidgetPrivate::StyleMenuButton(Button, bIsPlay ? BVMainMenuWidgetPrivate::BvPlayNormal : BVMainMenuWidgetPrivate::BvButtonNormal, BVMainMenuWidgetPrivate::BvButtonHovered, BVMainMenuWidgetPrivate::BvButtonPressed);
	}
}

void UBVMainMenuWidget::SetStatusText(const FString& Text)
{
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(Text));
	}
}

void UBVMainMenuWidget::OpenConfirm(EBVConfirmKind Kind)
{
	ConfirmKind = Kind;
	if (ConfirmPanel)
	{
		ConfirmPanel->SetVisibility(ESlateVisibility::Visible);
	}
	Screen = EBVMenuScreen::ConfirmExit;
	RebuildFocusList();
	FocusIndex = -1;
	if (FocusList.Num() > 0)
	{
		FocusWidgetAt(0); // NO by default: safe choice first.
	}
}

void UBVMainMenuWidget::CloseConfirm()
{
	ConfirmKind = EBVConfirmKind::None;
	if (ConfirmPanel)
	{
		ConfirmPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UBVMainMenuWidget::RequestTravel(const FString& PackagePath, const FString& DisplayTitle)
{
	ABVPlayerController* PC = ResolveOwnerPC();
	if (!PC)
	{
		UE_LOG(LogBlackVeil, Warning, TEXT("BLACK VEIL: main menu travel requested without a player controller."));
		SetStatusText(TEXT("No se pudo iniciar el viaje (sin controlador)."));
		return;
	}
	PC->RequestTravelToMap(PackagePath, DisplayTitle, false);
}

void UBVMainMenuWidget::HandleSettingsClosed()
{
	SetScreen(EBVMenuScreen::Main);
	FocusButton(SettingsButton);
}

void UBVMainMenuWidget::HandlePlayClicked()
{
	if (IsTrainingIncluded())
	{
		RequestTravel(BVBuildInfo::TrainingMapPackage, TEXT("CARGANDO CAMPO DE ENTRENAMIENTO..."));
	}
	else if (IsLabIncluded())
	{
		RequestTravel(BVBuildInfo::LabMapPackage, TEXT("CARGANDO LABORATORIO DE FISICAS..."));
	}
	else
	{
		SetStatusText(TEXT("Ningun mapa jugable esta incluido en esta build."));
	}
}

void UBVMainMenuWidget::HandleTrainingClicked()
{
	if (IsTrainingIncluded())
	{
		RequestTravel(BVBuildInfo::TrainingMapPackage, TEXT("CARGANDO CAMPO DE ENTRENAMIENTO..."));
	}
	else
	{
		SetStatusText(TEXT("Campo de entrenamiento: contenido en desarrollo (no incluido en esta build)."));
	}
}

void UBVMainMenuWidget::HandleLabClicked()
{
	if (IsLabIncluded())
	{
		RequestTravel(BVBuildInfo::LabMapPackage, TEXT("CARGANDO LABORATORIO DE FISICAS..."));
	}
	else
	{
		SetStatusText(TEXT("Laboratorio de fisicas no disponible en esta build (error de empaquetado)."));
	}
}

void UBVMainMenuWidget::HandleCampaignClicked()
{
	SetScreen(EBVMenuScreen::Campaign);
}

void UBVMainMenuWidget::HandleSettingsClicked()
{
	EnsureSettingsWidget();
	SetScreen(EBVMenuScreen::Settings);
	if (SettingsWidget)
	{
		SettingsWidget->OpenPanel();
	}
}

void UBVMainMenuWidget::HandleNewsClicked()
{
	SetScreen(EBVMenuScreen::News);
}

void UBVMainMenuWidget::HandleCreditsClicked()
{
	SetScreen(EBVMenuScreen::Credits);
}

void UBVMainMenuWidget::HandleExitClicked()
{
	OpenConfirm(EBVConfirmKind::ExitGame);
}

void UBVMainMenuWidget::HandlePanelBackClicked()
{
	SetScreen(EBVMenuScreen::Main);
}

void UBVMainMenuWidget::HandleConfirmYesClicked()
{
	const EBVConfirmKind Kind = ConfirmKind;
	CloseConfirm();
	if (Kind == EBVConfirmKind::ExitGame)
	{
		if (ABVPlayerController* PC = ResolveOwnerPC())
		{
			PC->QuitToDesktop();
		}
	}
	Screen = EBVMenuScreen::Main;
}

void UBVMainMenuWidget::HandleConfirmNoClicked()
{
	CloseConfirm();
	SetScreen(EBVMenuScreen::Main);
}
