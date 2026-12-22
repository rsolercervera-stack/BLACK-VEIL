#include "UI/BVSettingsWidget.h"
#include "Core/BVGameInstance.h"
#include "Core/BVLog.h"
#include "Settings/BVSettingsSubsystem.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Blueprint/WidgetTree.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h" // HOTFIX 016: UE 5.4.4 public header (InputCore/Types.h does not exist)
#include "Styling/SlateBrush.h"

// HOTFIX 019: named namespace instead of an anonymous one. UBT unity
// builds merge several .cpp files into one translation unit, where
// identical anonymous-namespace names from different files collide
// (C2374). Uses outside this block are qualified with BVSettingsWidgetPrivate::.
namespace BVSettingsWidgetPrivate
{
	const FLinearColor BvOffWhite(0.92f, 0.90f, 0.84f, 1.0f);
	const FLinearColor BvGreen(0.55f, 0.74f, 0.54f, 1.0f);
	const FLinearColor BvAmber(1.0f, 0.62f, 0.16f, 1.0f);
	const FLinearColor BvGrey(0.62f, 0.64f, 0.66f, 1.0f);
	const FLinearColor BvButtonNormal(0.10f, 0.105f, 0.11f, 1.0f);
	const FLinearColor BvButtonHovered(0.16f, 0.17f, 0.16f, 1.0f);
	const FLinearColor BvButtonPressed(0.07f, 0.08f, 0.07f, 1.0f);
	const FLinearColor BvButtonHighlighted(0.17f, 0.26f, 0.17f, 1.0f);
	const FLinearColor BvPanelColor(0.035f, 0.038f, 0.042f, 0.97f);
	const FLinearColor BvBarColor(0.16f, 0.12f, 0.04f, 0.98f);

	void ConfigureSlot(UWidget* Widget, const FVector2D& Position, const FVector2D& Size)
	{
		if (!Widget || !Widget->Slot)
		{
			return;
		}
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot))
		{
			CanvasSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
			CanvasSlot->SetAlignment(FVector2D(0.0f, 0.0f));
			CanvasSlot->SetPosition(Position);
			CanvasSlot->SetSize(Size);
			CanvasSlot->SetAutoSize(false);
		}
	}

	void ConfigureFullSlot(UWidget* Widget)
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

	void ConfigureCenteredSlot(UWidget* Widget, const FVector2D& Size)
	{
		if (!Widget || !Widget->Slot)
		{
			return;
		}
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot))
		{
			CanvasSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
			CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			CanvasSlot->SetPosition(FVector2D::ZeroVector);
			CanvasSlot->SetSize(Size);
			CanvasSlot->SetAutoSize(false);
		}
	}

	void StyleButton(UButton* Button, const FLinearColor& Normal, const FLinearColor& Hovered, const FLinearColor& Pressed)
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

	FString LevelOptionName(int32 Level)
	{
		switch (Level)
		{
		case 0: return TEXT("BAJO");
		case 1: return TEXT("MEDIO");
		case 2: return TEXT("ALTO");
		case 3: return TEXT("EPICO");
		default: return TEXT("AUTO");
		}
	}

	int32 LevelFromOptionName(const FString& Option)
	{
		if (Option == TEXT("BAJO")) return 0;
		if (Option == TEXT("MEDIO")) return 1;
		if (Option == TEXT("ALTO")) return 2;
		if (Option == TEXT("EPICO")) return 3;
		return -1;
	}

	const TCHAR* ScalabilityNames[9] =
	{
		TEXT("TEXTURAS"), TEXT("SOMBRAS"), TEXT("EFECTOS"), TEXT("POSTPROCESO"),
		TEXT("DISTANCIA DE VISTA"), TEXT("ANTIALIASING"), TEXT("REFLEJOS"),
		TEXT("ILUMINACION GLOBAL"), TEXT("FOLLAJE")
	};
}

void UBVSettingsWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildLayoutIfNeeded();
}

void UBVSettingsWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildLayoutIfNeeded();
}

UBVSettingsSubsystem* UBVSettingsWidget::GetSettingsSubsystem() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	UBVGameInstance* GameInstance = Cast<UBVGameInstance>(World->GetGameInstance());
	return GameInstance ? GameInstance->GetBVSettingsSubsystem() : nullptr;
}

void UBVSettingsWidget::OpenPanel()
{
	BuildLayoutIfNeeded();

	if (UBVSettingsSubsystem* Subsystem = GetSettingsSubsystem())
	{
		if (!bBoundSettingsChanged)
		{
			Subsystem->OnSettingsChanged.AddUObject(this, &UBVSettingsWidget::HandleSettingsChangedExternal);
			bBoundSettingsChanged = true;
		}
		RefreshControls(Subsystem->GetSettings());
	}
	else
	{
		UE_LOG(LogBlackVeil, Warning, TEXT("BLACK VEIL: settings panel opened without a settings subsystem; showing defaults."));
		RefreshControls(FBVGameSettings());
	}

	bPanelOpen = true;
	SetVisibility(ESlateVisibility::Visible);
	ShowPage(0);
	SetStatus(TEXT(""));
	UpdateConfirmBarVisibility();
	FocusIndex = -1;
	MoveFocus(1);
}

void UBVSettingsWidget::ClosePanel()
{
	if (!bPanelOpen)
	{
		return;
	}
	bPanelOpen = false;
	SetVisibility(ESlateVisibility::Collapsed);
	OnPanelClosed.Broadcast();
}

FReply UBVSettingsWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (!bPanelOpen)
	{
		return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
	}

	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape)
	{
		ClosePanel();
		return FReply::Handled();
	}
	if (Key == EKeys::W || Key == EKeys::Up)
	{
		MoveFocus(-1);
		return FReply::Handled();
	}
	if (Key == EKeys::S || Key == EKeys::Down)
	{
		MoveFocus(1);
		return FReply::Handled();
	}
	if (Key == EKeys::A || Key == EKeys::Left)
	{
		MoveFocus(-1);
		return FReply::Handled();
	}
	if (Key == EKeys::D || Key == EKeys::Right)
	{
		MoveFocus(1);
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

UTextBlock* UBVSettingsWidget::MakeLabel(UCanvasPanel* Parent, const TCHAR* Name, const FString& Text, int32 FontSize,
	const FLinearColor& Color, float X, float Y, float Width, float Height)
{
	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(Name));
	Parent->AddChildToCanvas(Label);
	Label->SetColorAndOpacity(FSlateColor(Color));
	FSlateFontInfo Font = Label->GetFont();
	Font.Size = FontSize;
	Label->SetFont(Font);
	Label->SetText(FText::FromString(Text));
	Label->SetVisibility(ESlateVisibility::HitTestInvisible);
	BVSettingsWidgetPrivate::ConfigureSlot(Label, FVector2D(X, Y), FVector2D(Width, Height));
	return Label;
}

UButton* UBVSettingsWidget::MakeRowButton(UCanvasPanel* Parent, const TCHAR* Name, const FString& Text, float X, float Y, float Width, float Height)
{
	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), FName(Name));
	Parent->AddChildToCanvas(Button);
	BVSettingsWidgetPrivate::StyleButton(Button, BVSettingsWidgetPrivate::BvButtonNormal, BVSettingsWidgetPrivate::BvButtonHovered, BVSettingsWidgetPrivate::BvButtonPressed);
	Button->IsFocusable = true; // HOTFIX 019: no SetIsFocusable on UButton/UCheckBox/UComboBoxString/USlider in 5.4.4

	UTextBlock* ButtonText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(FString(Name) + TEXT("_Label")));
	Button->AddChild(ButtonText);
	ButtonText->SetJustification(ETextJustify::Center);
	ButtonText->SetColorAndOpacity(FSlateColor(BVSettingsWidgetPrivate::BvOffWhite));
	FSlateFontInfo Font = ButtonText->GetFont();
	Font.Size = 15;
	ButtonText->SetFont(Font);
	ButtonText->SetText(FText::FromString(Text));
	ButtonText->SetVisibility(ESlateVisibility::HitTestInvisible);

	BVSettingsWidgetPrivate::ConfigureSlot(Button, FVector2D(X, Y), FVector2D(Width, Height));
	return Button;
}

UCheckBox* UBVSettingsWidget::MakeRowCheckBox(UCanvasPanel* Parent, const TCHAR* Name, const FString& Text, float X, float Y, float Width)
{
	UCheckBox* CheckBox = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), FName(Name));
	Parent->AddChildToCanvas(CheckBox);
	CheckBox->IsFocusable = true; // HOTFIX 019: no SetIsFocusable on UButton/UCheckBox/UComboBoxString/USlider in 5.4.4

	UTextBlock* CheckText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(FString(Name) + TEXT("_Label")));
	CheckBox->AddChild(CheckText);
	CheckText->SetColorAndOpacity(FSlateColor(BVSettingsWidgetPrivate::BvOffWhite));
	FSlateFontInfo Font = CheckText->GetFont();
	Font.Size = 15;
	CheckText->SetFont(Font);
	CheckText->SetText(FText::FromString(Text));
	CheckText->SetVisibility(ESlateVisibility::HitTestInvisible);

	BVSettingsWidgetPrivate::ConfigureSlot(CheckBox, FVector2D(X, Y), FVector2D(Width, 28.0f));
	return CheckBox;
}

UComboBoxString* UBVSettingsWidget::MakeRowCombo(UCanvasPanel* Parent, const TCHAR* Name, float X, float Y, float Width)
{
	UComboBoxString* Combo = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), FName(Name));
	Parent->AddChildToCanvas(Combo);
	Combo->IsFocusable = true; // HOTFIX 019: no SetIsFocusable on UButton/UCheckBox/UComboBoxString/USlider in 5.4.4
	BVSettingsWidgetPrivate::ConfigureSlot(Combo, FVector2D(X, Y), FVector2D(Width, 32.0f));
	return Combo;
}

USlider* UBVSettingsWidget::MakeRowSlider(UCanvasPanel* Parent, const TCHAR* Name, float X, float Y, float Width,
	float MinValue, float MaxValue, float StepSize)
{
	USlider* Slider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass(), FName(Name));
	Parent->AddChildToCanvas(Slider);
	Slider->IsFocusable = true; // HOTFIX 019: no SetIsFocusable on UButton/UCheckBox/UComboBoxString/USlider in 5.4.4
	Slider->SetMinValue(MinValue);
	Slider->SetMaxValue(MaxValue);
	Slider->SetStepSize(StepSize);
	BVSettingsWidgetPrivate::ConfigureSlot(Slider, FVector2D(X, Y), FVector2D(Width, 28.0f));
	return Slider;
}

void UBVSettingsWidget::BuildLayoutIfNeeded()
{
	if (!WidgetTree || PanelBorder)
	{
		return;
	}

	UCanvasPanel* RootCanvas = WidgetTree->RootWidget ? Cast<UCanvasPanel>(WidgetTree->RootWidget) : nullptr;
	if (!RootCanvas)
	{
		RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(TEXT("BVSettingsRoot")));
		WidgetTree->RootWidget = RootCanvas;
	}

	PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(TEXT("BVSettingsPanel")));
	RootCanvas->AddChildToCanvas(PanelBorder);
	PanelBorder->SetBrushColor(BVSettingsWidgetPrivate::BvPanelColor);
	PanelBorder->SetPadding(FMargin(0.0f));
	BVSettingsWidgetPrivate::ConfigureCenteredSlot(PanelBorder, FVector2D(1020.0f, 640.0f));

	UCanvasPanel* Inner = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(TEXT("BVSettingsInner")));
	PanelBorder->AddChild(Inner);

	MakeLabel(Inner, TEXT("BVSettingsTitle"), TEXT("CONFIGURACION"), 26, BVSettingsWidgetPrivate::BvOffWhite, 36.0f, 16.0f, 420.0f, 34.0f);

	GraphicsTabButton = MakeRowButton(Inner, TEXT("BVTabGraphics"), TEXT("GRAFICOS"), 36.0f, 58.0f, 150.0f);
	GraphicsTabButton->OnClicked.AddDynamic(this, &UBVSettingsWidget::OnGraphicsTabClicked);
	GameplayTabButton = MakeRowButton(Inner, TEXT("BVTabGameplay"), TEXT("JUEGO"), 194.0f, 58.0f, 150.0f);
	GameplayTabButton->OnClicked.AddDynamic(this, &UBVSettingsWidget::OnGameplayTabClicked);
	AudioTabButton = MakeRowButton(Inner, TEXT("BVTabAudio"), TEXT("AUDIO"), 352.0f, 58.0f, 150.0f);
	AudioTabButton->OnClicked.AddDynamic(this, &UBVSettingsWidget::OnAudioTabClicked);

	GraphicsPage = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(TEXT("BVPageGraphics")));
	Inner->AddChildToCanvas(GraphicsPage);
	BVSettingsWidgetPrivate::ConfigureSlot(GraphicsPage, FVector2D::ZeroVector, FVector2D(1020.0f, 640.0f));

	GameplayPage = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(TEXT("BVPageGameplay")));
	Inner->AddChildToCanvas(GameplayPage);
	BVSettingsWidgetPrivate::ConfigureSlot(GameplayPage, FVector2D::ZeroVector, FVector2D(1020.0f, 640.0f));

	AudioPage = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(TEXT("BVPageAudio")));
	Inner->AddChildToCanvas(AudioPage);
	BVSettingsWidgetPrivate::ConfigureSlot(AudioPage, FVector2D::ZeroVector, FVector2D(1020.0f, 640.0f));

	// ---- Graphics page ----
	{
		UCanvasPanel* Page = GraphicsPage;
		MakeLabel(Page, TEXT("BVPresetLabel"), TEXT("PREAJUSTE"), 15, BVSettingsWidgetPrivate::BvOffWhite, 36.0f, 116.0f, 150.0f);

		const TCHAR* PresetNames[5] = { TEXT("BAJO"), TEXT("MEDIO"), TEXT("ALTO"), TEXT("EPICO"), TEXT("PERSONALIZADO") };
		const float PresetWidths[5] = { 96.0f, 96.0f, 96.0f, 96.0f, 152.0f };
		float PresetX = 196.0f;
		for (int32 i = 0; i < 5; ++i)
		{
			UButton* Button = MakeRowButton(Page, *FString::Printf(TEXT("BVPreset%d"), i), PresetNames[i], PresetX, 112.0f, PresetWidths[i]);
			switch (i)
			{
			case 0: Button->OnClicked.AddDynamic(this, &UBVSettingsWidget::OnPreset0Clicked); break;
			case 1: Button->OnClicked.AddDynamic(this, &UBVSettingsWidget::OnPreset1Clicked); break;
			case 2: Button->OnClicked.AddDynamic(this, &UBVSettingsWidget::OnPreset2Clicked); break;
			case 3: Button->OnClicked.AddDynamic(this, &UBVSettingsWidget::OnPreset3Clicked); break;
			default: Button->OnClicked.AddDynamic(this, &UBVSettingsWidget::OnPreset4Clicked); break;
			}
			PresetButtons.Add(Button);
			PresetX += PresetWidths[i] + 8.0f;
		}

		MakeLabel(Page, TEXT("BVResolutionLabel"), TEXT("RESOLUCION"), 15, BVSettingsWidgetPrivate::BvOffWhite, 36.0f, 158.0f, 230.0f);
		ResolutionCombo = MakeRowCombo(Page, TEXT("BVResolutionCombo"), 276.0f, 154.0f, 220.0f);
		ResolutionCombo->OnSelectionChanged.AddDynamic(this, &UBVSettingsWidget::OnResolutionComboChanged);
		ResolutionOptions = { TEXT("1280x720"), TEXT("1600x900"), TEXT("1920x1080"), TEXT("2560x1440"), TEXT("3840x2160") };
		for (const FString& Option : ResolutionOptions)
		{
			ResolutionCombo->AddOption(Option);
		}

		MakeLabel(Page, TEXT("BVWindowModeLabel"), TEXT("MODO DE VENTANA"), 15, BVSettingsWidgetPrivate::BvOffWhite, 36.0f, 192.0f, 230.0f);
		WindowModeCombo = MakeRowCombo(Page, TEXT("BVWindowModeCombo"), 276.0f, 188.0f, 220.0f);
		WindowModeCombo->OnSelectionChanged.AddDynamic(this, &UBVSettingsWidget::OnWindowModeComboChanged);
		WindowModeCombo->AddOption(TEXT("Pantalla completa"));
		WindowModeCombo->AddOption(TEXT("Sin bordes"));
		WindowModeCombo->AddOption(TEXT("Ventana"));

		VSyncCheck = MakeRowCheckBox(Page, TEXT("BVSyncCheck"), TEXT("Sincronizacion vertical (VSync)"), 276.0f, 224.0f, 320.0f);
		VSyncCheck->OnCheckStateChanged.AddDynamic(this, &UBVSettingsWidget::OnVSyncChanged);

		MakeLabel(Page, TEXT("BVFpsLimitLabel"), TEXT("LIMITE DE FPS"), 15, BVSettingsWidgetPrivate::BvOffWhite, 36.0f, 262.0f, 230.0f);
		FpsLimitCombo = MakeRowCombo(Page, TEXT("BVFpsLimitCombo"), 276.0f, 258.0f, 180.0f);
		FpsLimitCombo->OnSelectionChanged.AddDynamic(this, &UBVSettingsWidget::OnFpsLimitComboChanged);
		FpsLimitOptions = { TEXT("Ilimitado"), TEXT("30 FPS"), TEXT("60 FPS"), TEXT("120 FPS"), TEXT("144 FPS"), TEXT("240 FPS") };
		FpsLimitValues = { 0.0f, 30.0f, 60.0f, 120.0f, 144.0f, 240.0f };
		for (const FString& Option : FpsLimitOptions)
		{
			FpsLimitCombo->AddOption(Option);
		}

		MakeLabel(Page, TEXT("BVResScaleLabel"), TEXT("ESCALA DE RESOLUCION"), 15, BVSettingsWidgetPrivate::BvOffWhite, 36.0f, 296.0f, 230.0f);
		ResolutionScaleSlider = MakeRowSlider(Page, TEXT("BVResScaleSlider"), 276.0f, 296.0f, 260.0f, 50.0f, 120.0f, 5.0f);
		ResolutionScaleSlider->OnValueChanged.AddDynamic(this, &UBVSettingsWidget::OnResolutionScaleChanged);
		ResolutionScaleValueText = MakeLabel(Page, TEXT("BVResScaleValue"), TEXT("100 %"), 15, BVSettingsWidgetPrivate::BvGreen, 546.0f, 296.0f, 90.0f);

		MakeLabel(Page, TEXT("BVScalabilityHeader"), TEXT("CALIDAD INDIVIDUAL - \"AUTO\" sigue el preajuste"), 14, BVSettingsWidgetPrivate::BvAmber, 36.0f, 336.0f, 620.0f);

		for (int32 i = 0; i < 9; ++i)
		{
			const bool bLeftColumn = i < 5;
			const float LabelX = bLeftColumn ? 36.0f : 404.0f;
			const float ComboX = bLeftColumn ? 214.0f : 602.0f;
			const int32 Row = bLeftColumn ? i : i - 5;
			const float Y = 366.0f + Row * 34.0f;
			MakeLabel(Page, *FString::Printf(TEXT("BVScalLabel%d"), i), ScalabilityNames[i], 14, BVSettingsWidgetPrivate::BvOffWhite, LabelX, Y + 4.0f, 190.0f);
			UComboBoxString* Combo = MakeRowCombo(Page, *FString::Printf(TEXT("BVScalCombo%d"), i), ComboX, Y, 150.0f);
			Combo->AddOption(TEXT("AUTO"));
			Combo->AddOption(TEXT("BAJO"));
			Combo->AddOption(TEXT("MEDIO"));
			Combo->AddOption(TEXT("ALTO"));
			Combo->AddOption(TEXT("EPICO"));
			Combo->OnSelectionChanged.AddDynamic(this, &UBVSettingsWidget::OnScalabilityComboChanged);
			ScalabilityCombos.Add(Combo);
		}
	}

	// ---- Gameplay page ----
	{
		UCanvasPanel* Page = GameplayPage;
		float Y = 116.0f;
		const float Step = 40.0f;

		MakeLabel(Page, TEXT("BVSensitivityLabel"), TEXT("SENSIBILIDAD DE MIRADA"), 15, BVSettingsWidgetPrivate::BvOffWhite, 36.0f, Y, 300.0f);
		SensitivitySlider = MakeRowSlider(Page, TEXT("BVSensitivitySlider"), 346.0f, Y, 260.0f, 0.1f, 3.0f, 0.05f);
		SensitivitySlider->OnValueChanged.AddDynamic(this, &UBVSettingsWidget::OnSensitivityChanged);
		SensitivityValueText = MakeLabel(Page, TEXT("BVSensitivityValue"), TEXT("1.00"), 15, BVSettingsWidgetPrivate::BvGreen, 616.0f, Y, 80.0f);
		Y += Step;

		MakeLabel(Page, TEXT("BVAimLabel"), TEXT("MULTIPLICADOR AL APUNTAR"), 15, BVSettingsWidgetPrivate::BvOffWhite, 36.0f, Y, 300.0f);
		AimSlider = MakeRowSlider(Page, TEXT("BVAimSlider"), 346.0f, Y, 260.0f, 0.1f, 1.5f, 0.05f);
		AimSlider->OnValueChanged.AddDynamic(this, &UBVSettingsWidget::OnAimChanged);
		AimValueText = MakeLabel(Page, TEXT("BVAimValue"), TEXT("0.60"), 15, BVSettingsWidgetPrivate::BvGreen, 616.0f, Y, 80.0f);
		Y += Step;

		InvertYCheck = MakeRowCheckBox(Page, TEXT("BVInvertYCheck"), TEXT("Invertir eje Y (vertical)"), 346.0f, Y, 320.0f);
		InvertYCheck->OnCheckStateChanged.AddDynamic(this, &UBVSettingsWidget::OnInvertYChanged);
		Y += Step;

		MakeLabel(Page, TEXT("BVFovLabel"), TEXT("CAMPO DE VISION (FOV)"), 15, BVSettingsWidgetPrivate::BvOffWhite, 36.0f, Y, 300.0f);
		FovSlider = MakeRowSlider(Page, TEXT("BVFovSlider"), 346.0f, Y, 260.0f, 60.0f, 120.0f, 1.0f);
		FovSlider->OnValueChanged.AddDynamic(this, &UBVSettingsWidget::OnFovChanged);
		FovValueText = MakeLabel(Page, TEXT("BVFovValue"), TEXT("90"), 15, BVSettingsWidgetPrivate::BvGreen, 616.0f, Y, 80.0f);
		Y += Step;

		HeadBobCheck = MakeRowCheckBox(Page, TEXT("BVHeadBobCheck"), TEXT("Balanceo de cabeza al andar"), 346.0f, Y, 360.0f);
		HeadBobCheck->OnCheckStateChanged.AddDynamic(this, &UBVSettingsWidget::OnHeadBobChanged);
		Y += Step;

		ShakeCheck = MakeRowCheckBox(Page, TEXT("BVShakeCheck"), TEXT("Sacudida de camara (impactos)"), 346.0f, Y, 360.0f);
		ShakeCheck->OnCheckStateChanged.AddDynamic(this, &UBVSettingsWidget::OnShakeChanged);
		Y += Step;

		ReduceShakeCheck = MakeRowCheckBox(Page, TEXT("BVReduceShakeCheck"), TEXT("Reducir sacudida e inclinacion"), 346.0f, Y, 380.0f);
		ReduceShakeCheck->OnCheckStateChanged.AddDynamic(this, &UBVSettingsWidget::OnReduceShakeChanged);
		Y += Step;

		MakeLabel(Page, TEXT("BVHudModeLabel"), TEXT("MODO DE HUD"), 15, BVSettingsWidgetPrivate::BvOffWhite, 36.0f, Y, 300.0f);
		HudModeCombo = MakeRowCombo(Page, TEXT("BVHudModeCombo"), 346.0f, Y - 4.0f, 200.0f);
		HudModeCombo->OnSelectionChanged.AddDynamic(this, &UBVSettingsWidget::OnHudModeComboChanged);
		HudModeCombo->AddOption(TEXT("Completo"));
		HudModeCombo->AddOption(TEXT("Minimo"));
		HudModeCombo->AddOption(TEXT("Limpio"));
		Y += Step;

		FpsCounterCheck = MakeRowCheckBox(Page, TEXT("BVFpsCheck"), TEXT("Mostrar contador FPS"), 346.0f, Y, 340.0f);
		FpsCounterCheck->OnCheckStateChanged.AddDynamic(this, &UBVSettingsWidget::OnFpsCounterChanged);
	}

	// ---- Audio page ----
	{
		UCanvasPanel* Page = AudioPage;
		MakeLabel(Page, TEXT("BVMasterLabel"), TEXT("VOLUMEN GENERAL"), 15, BVSettingsWidgetPrivate::BvOffWhite, 36.0f, 116.0f, 300.0f);
		MasterSlider = MakeRowSlider(Page, TEXT("BVMasterSlider"), 346.0f, 116.0f, 260.0f, 0.0f, 1.0f, 0.01f);
		MasterSlider->OnValueChanged.AddDynamic(this, &UBVSettingsWidget::OnMasterVolumeChanged);
		MasterValueText = MakeLabel(Page, TEXT("BVMasterValue"), TEXT("100 %"), 15, BVSettingsWidgetPrivate::BvGreen, 616.0f, 116.0f, 90.0f);

		MakeLabel(Page, TEXT("BVEffectsLabel"), TEXT("VOLUMEN DE EFECTOS"), 15, BVSettingsWidgetPrivate::BvOffWhite, 36.0f, 156.0f, 300.0f);
		EffectsSlider = MakeRowSlider(Page, TEXT("BVEffectsSlider"), 346.0f, 156.0f, 260.0f, 0.0f, 1.0f, 0.01f);
		EffectsSlider->OnValueChanged.AddDynamic(this, &UBVSettingsWidget::OnEffectsVolumeChanged);
		EffectsValueText = MakeLabel(Page, TEXT("BVEffectsValue"), TEXT("100 %"), 15, BVSettingsWidgetPrivate::BvGreen, 616.0f, 156.0f, 90.0f);

		MakeLabel(Page, TEXT("BVMusicLabel"), TEXT("MUSICA"), 15, BVSettingsWidgetPrivate::BvGrey, 36.0f, 196.0f, 300.0f);
		MakeLabel(Page, TEXT("BVMusicState"), TEXT("PENDIENTE - esta beta no incluye musica"), 14, BVSettingsWidgetPrivate::BvGrey, 346.0f, 196.0f, 420.0f);

		UTextBlock* Note = MakeLabel(Page, TEXT("BVAudioNote"),
			TEXT("El volumen general afecta a todo el audio del juego. El volumen de efectos ajusta los disparos, impactos y recargas."),
			13, BVSettingsWidgetPrivate::BvGrey, 36.0f, 236.0f, 760.0f, 40.0f);
		Note->SetAutoWrapText(true);
	}

	// ---- Resolution confirmation bar ----
	ConfirmBar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(TEXT("BVConfirmBar")));
	Inner->AddChildToCanvas(ConfirmBar);
	ConfirmBar->SetBrushColor(BVSettingsWidgetPrivate::BvBarColor);
	ConfirmBar->SetPadding(FMargin(0.0f));
	ConfirmBar->SetVisibility(ESlateVisibility::Collapsed);
	BVSettingsWidgetPrivate::ConfigureSlot(ConfirmBar, FVector2D(24.0f, 544.0f), FVector2D(972.0f, 42.0f));

	UCanvasPanel* ConfirmCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(TEXT("BVConfirmCanvas")));
	ConfirmBar->AddChild(ConfirmCanvas);
	ConfirmText = MakeLabel(ConfirmCanvas, TEXT("BVConfirmText"), TEXT("Resolucion pendiente de confirmacion."), 14, BVSettingsWidgetPrivate::BvOffWhite, 14.0f, 10.0f, 600.0f);
	KeepResolutionButton = MakeRowButton(ConfirmCanvas, TEXT("BVKeepResolution"), TEXT("MANTENER"), 632.0f, 6.0f, 150.0f, 30.0f);
	KeepResolutionButton->OnClicked.AddDynamic(this, &UBVSettingsWidget::OnKeepResolutionClicked);
	RevertResolutionButton = MakeRowButton(ConfirmCanvas, TEXT("BVRevertResolution"), TEXT("REVERTIR"), 796.0f, 6.0f, 150.0f, 30.0f);
	RevertResolutionButton->OnClicked.AddDynamic(this, &UBVSettingsWidget::OnRevertResolutionClicked);

	// ---- Bottom bar ----
	StatusText = MakeLabel(Inner, TEXT("BVSettingsStatus"), TEXT(""), 13, BVSettingsWidgetPrivate::BvGreen, 36.0f, 602.0f, 560.0f, 22.0f);
	BackButton = MakeRowButton(Inner, TEXT("BVSettingsBack"), TEXT("VOLVER"), 612.0f, 594.0f, 110.0f, 36.0f);
	BackButton->OnClicked.AddDynamic(this, &UBVSettingsWidget::OnBackClicked);
	ResetButton = MakeRowButton(Inner, TEXT("BVSettingsReset"), TEXT("RESTABLECER"), 730.0f, 594.0f, 140.0f, 36.0f);
	ResetButton->OnClicked.AddDynamic(this, &UBVSettingsWidget::OnResetClicked);
	ApplyButton = MakeRowButton(Inner, TEXT("BVSettingsApply"), TEXT("APLICAR"), 878.0f, 594.0f, 110.0f, 36.0f);
	ApplyButton->OnClicked.AddDynamic(this, &UBVSettingsWidget::OnApplyClicked);

	SetVisibility(ESlateVisibility::Collapsed);
}

void UBVSettingsWidget::ShowPage(int32 PageIndex)
{
	ActivePage = FMath::Clamp(PageIndex, 0, 2);
	if (GraphicsPage)
	{
		GraphicsPage->SetVisibility(ActivePage == 0 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (GameplayPage)
	{
		GameplayPage->SetVisibility(ActivePage == 1 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (AudioPage)
	{
		AudioPage->SetVisibility(ActivePage == 2 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	RebuildFocusList();
}

void UBVSettingsWidget::RebuildFocusList()
{
	FocusList.Reset();
	auto AddWidget = [this](UWidget* Widget)
	{
		if (Widget)
		{
			FocusList.Add(Widget);
		}
	};

	AddWidget(GraphicsTabButton);
	AddWidget(GameplayTabButton);
	AddWidget(AudioTabButton);

	if (ActivePage == 0)
	{
		for (UButton* Button : PresetButtons)
		{
			AddWidget(Button);
		}
		AddWidget(ResolutionCombo);
		AddWidget(WindowModeCombo);
		AddWidget(VSyncCheck);
		AddWidget(FpsLimitCombo);
		AddWidget(ResolutionScaleSlider);
		for (UComboBoxString* Combo : ScalabilityCombos)
		{
			AddWidget(Combo);
		}
	}
	else if (ActivePage == 1)
	{
		AddWidget(SensitivitySlider);
		AddWidget(AimSlider);
		AddWidget(InvertYCheck);
		AddWidget(FovSlider);
		AddWidget(HeadBobCheck);
		AddWidget(ShakeCheck);
		AddWidget(ReduceShakeCheck);
		AddWidget(HudModeCombo);
		AddWidget(FpsCounterCheck);
	}
	else
	{
		AddWidget(MasterSlider);
		AddWidget(EffectsSlider);
	}

	if (ConfirmBar && ConfirmBar->GetVisibility() == ESlateVisibility::Visible)
	{
		AddWidget(KeepResolutionButton);
		AddWidget(RevertResolutionButton);
	}
	AddWidget(BackButton);
	AddWidget(ResetButton);
	AddWidget(ApplyButton);
}

void UBVSettingsWidget::MoveFocus(int32 Direction)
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

void UBVSettingsWidget::FocusWidgetAt(int32 Index)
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

void UBVSettingsWidget::SetButtonHighlighted(UButton* Button, bool bHighlighted)
{
	if (!Button)
	{
		return;
	}
	if (bHighlighted)
	{
		BVSettingsWidgetPrivate::StyleButton(Button, BVSettingsWidgetPrivate::BvButtonHighlighted, BVSettingsWidgetPrivate::BvButtonHighlighted, BVSettingsWidgetPrivate::BvButtonPressed);
	}
	else
	{
		BVSettingsWidgetPrivate::StyleButton(Button, BVSettingsWidgetPrivate::BvButtonNormal, BVSettingsWidgetPrivate::BvButtonHovered, BVSettingsWidgetPrivate::BvButtonPressed);
	}
}

void UBVSettingsWidget::SetStatus(const FString& Text)
{
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(Text));
	}
}

void UBVSettingsWidget::UpdateConfirmBarVisibility()
{
	UBVSettingsSubsystem* Subsystem = GetSettingsSubsystem();
	const bool bPending = Subsystem && Subsystem->HasPendingResolutionConfirmation();
	if (ConfirmBar)
	{
		ConfirmBar->SetVisibility(bPending ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (bPending && ConfirmText)
	{
		ConfirmText->SetText(FText::FromString(
			TEXT("Resolucion pendiente: pulsa MANTENER para quedarla o REVERTIR para volver (10 segundos).")));
	}
	if (bPanelOpen)
	{
		RebuildFocusList();
	}
}

void UBVSettingsWidget::SetPreset(int32 Preset)
{
	WorkingCopy.QualityPreset = FMath::Clamp(Preset, 0, 4);
	if (WorkingCopy.QualityPreset < 4)
	{
		for (int32 i = 0; i < 9; ++i)
		{
			SetLevel(WorkingCopy, i, -1);
		}
		if (!bRefreshing)
		{
			for (UComboBoxString* Combo : ScalabilityCombos)
			{
				if (Combo)
				{
					Combo->SetSelectedOption(TEXT("AUTO"));
				}
			}
		}
	}
	RefreshPresetButtons();
}

void UBVSettingsWidget::RefreshPresetButtons()
{
	for (int32 i = 0; i < PresetButtons.Num(); ++i)
	{
		if (UButton* Button = PresetButtons[i])
		{
			SetButtonHighlighted(Button, i == WorkingCopy.QualityPreset && HighlightedButton != Button);
			if (i == WorkingCopy.QualityPreset && HighlightedButton == Button)
			{
				SetButtonHighlighted(Button, true);
			}
		}
	}
}

int32 UBVSettingsWidget::GetLevel(const FBVGameSettings& Settings, int32 Index) const
{
	switch (Index)
	{
	case 0: return Settings.TextureLevel;
	case 1: return Settings.ShadowLevel;
	case 2: return Settings.EffectsLevel;
	case 3: return Settings.PostProcessLevel;
	case 4: return Settings.ViewDistanceLevel;
	case 5: return Settings.AntiAliasingLevel;
	case 6: return Settings.ReflectionLevel;
	case 7: return Settings.GlobalIlluminationLevel;
	case 8: return Settings.FoliageLevel;
	default: return -1;
	}
}

void UBVSettingsWidget::SetLevel(FBVGameSettings& Settings, int32 Index, int32 Level) const
{
	const int32 Clamped = FMath::Clamp(Level, -1, 3);
	switch (Index)
	{
	case 0: Settings.TextureLevel = Clamped; break;
	case 1: Settings.ShadowLevel = Clamped; break;
	case 2: Settings.EffectsLevel = Clamped; break;
	case 3: Settings.PostProcessLevel = Clamped; break;
	case 4: Settings.ViewDistanceLevel = Clamped; break;
	case 5: Settings.AntiAliasingLevel = Clamped; break;
	case 6: Settings.ReflectionLevel = Clamped; break;
	case 7: Settings.GlobalIlluminationLevel = Clamped; break;
	case 8: Settings.FoliageLevel = Clamped; break;
	default: break;
	}
}

void UBVSettingsWidget::RefreshControls(const FBVGameSettings& Source)
{
	WorkingCopy = Source;
	bRefreshing = true;

	if (ResolutionCombo)
	{
		const FString ResString = FString::Printf(TEXT("%dx%d"),
			FMath::RoundToInt(Source.Resolution.X), FMath::RoundToInt(Source.Resolution.Y));
		if (!ResolutionOptions.Contains(ResString))
		{
			ResolutionOptions.Add(ResString);
			ResolutionCombo->AddOption(ResString);
		}
		ResolutionCombo->SetSelectedOption(ResString);
	}
	if (WindowModeCombo)
	{
		const TCHAR* ModeOption = (Source.WindowMode == 0) ? TEXT("Ventana")
			: (Source.WindowMode == 1 ? TEXT("Sin bordes") : TEXT("Pantalla completa"));
		WindowModeCombo->SetSelectedOption(ModeOption);
	}
	if (VSyncCheck)
	{
		VSyncCheck->SetIsChecked(Source.bVSync);
	}
	if (FpsLimitCombo)
	{
		int32 BestIndex = 0;
		float BestDiff = 3.4e38f;
		for (int32 i = 0; i < FpsLimitValues.Num(); ++i)
		{
			const float Diff = FMath::Abs(FpsLimitValues[i] - Source.FrameRateLimit);
			if (Diff < BestDiff)
			{
				BestDiff = Diff;
				BestIndex = i;
			}
		}
		if (FpsLimitOptions.IsValidIndex(BestIndex))
		{
			FpsLimitCombo->SetSelectedOption(FpsLimitOptions[BestIndex]);
		}
	}
	if (ResolutionScaleSlider)
	{
		ResolutionScaleSlider->SetValue(Source.ResolutionScale);
	}
	if (ResolutionScaleValueText)
	{
		ResolutionScaleValueText->SetText(FText::FromString(FString::Printf(TEXT("%d %%"), FMath::RoundToInt(Source.ResolutionScale))));
	}

	RefreshPresetButtons();
	for (int32 i = 0; i < ScalabilityCombos.Num(); ++i)
	{
		if (ScalabilityCombos[i])
		{
			ScalabilityCombos[i]->SetSelectedOption(BVSettingsWidgetPrivate::LevelOptionName(GetLevel(Source, i)));
		}
	}

	if (SensitivitySlider)
	{
		SensitivitySlider->SetValue(Source.LookSensitivity);
	}
	if (SensitivityValueText)
	{
		SensitivityValueText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), Source.LookSensitivity)));
	}
	if (AimSlider)
	{
		AimSlider->SetValue(Source.AimSensitivityMultiplier);
	}
	if (AimValueText)
	{
		AimValueText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), Source.AimSensitivityMultiplier)));
	}
	if (InvertYCheck)
	{
		InvertYCheck->SetIsChecked(Source.bInvertLookPitch);
	}
	if (FovSlider)
	{
		FovSlider->SetValue(Source.FieldOfView);
	}
	if (FovValueText)
	{
		FovValueText->SetText(FText::FromString(FString::Printf(TEXT("%d"), FMath::RoundToInt(Source.FieldOfView))));
	}
	if (HeadBobCheck)
	{
		HeadBobCheck->SetIsChecked(Source.bEnableHeadBob);
	}
	if (ShakeCheck)
	{
		ShakeCheck->SetIsChecked(Source.bEnableCameraShake);
	}
	if (ReduceShakeCheck)
	{
		ReduceShakeCheck->SetIsChecked(Source.bReduceShake);
	}
	if (HudModeCombo)
	{
		const TCHAR* HudOption = (Source.HudMode == EBVHudMode::Minimal) ? TEXT("Minimo")
			: (Source.HudMode == EBVHudMode::Clean ? TEXT("Limpio") : TEXT("Completo"));
		HudModeCombo->SetSelectedOption(HudOption);
	}
	if (FpsCounterCheck)
	{
		FpsCounterCheck->SetIsChecked(Source.bShowFpsCounter);
	}
	if (MasterSlider)
	{
		MasterSlider->SetValue(Source.MasterVolume);
	}
	if (MasterValueText)
	{
		MasterValueText->SetText(FText::FromString(FString::Printf(TEXT("%d %%"), FMath::RoundToFloat(Source.MasterVolume * 100.0f))));
	}
	if (EffectsSlider)
	{
		EffectsSlider->SetValue(Source.EffectsVolume);
	}
	if (EffectsValueText)
	{
		EffectsValueText->SetText(FText::FromString(FString::Printf(TEXT("%d %%"), FMath::RoundToFloat(Source.EffectsVolume * 100.0f))));
	}

	bRefreshing = false;
}

void UBVSettingsWidget::HandleSettingsChangedExternal()
{
	UBVSettingsSubsystem* Subsystem = GetSettingsSubsystem();
	if (!Subsystem)
	{
		return;
	}
	if (Subsystem->HasPendingResolutionConfirmation())
	{
		UpdateConfirmBarVisibility();
		return;
	}
	if (ConfirmBar && ConfirmBar->GetVisibility() == ESlateVisibility::Visible)
	{
		UpdateConfirmBarVisibility();
		if (bPanelOpen)
		{
			RefreshControls(Subsystem->GetSettings());
			SetStatus(TEXT("La configuracion volvio a los valores anteriores."));
		}
	}
}

// ---------------------------------------------------------------------------
// Action handlers
// ---------------------------------------------------------------------------

void UBVSettingsWidget::OnApplyClicked()
{
	UBVSettingsSubsystem* Subsystem = GetSettingsSubsystem();
	if (!Subsystem)
	{
		SetStatus(TEXT("Ajustes no disponibles en este momento."));
		return;
	}

	const FBVGameSettings Current = Subsystem->GetSettings();
	const bool bResolutionChanged = !WorkingCopy.Resolution.Equals(Current.Resolution)
		|| WorkingCopy.WindowMode != Current.WindowMode;

	if (bResolutionChanged)
	{
		Subsystem->ApplyResolutionWithConfirmation(WorkingCopy.Resolution, WorkingCopy.WindowMode);
		Subsystem->SetSettings(WorkingCopy);
		SetStatus(TEXT("Resolucion aplicada. Confirma o se revertira en 10 segundos."));
	}
	else
	{
		Subsystem->SetSettings(WorkingCopy);
		SetStatus(TEXT("Ajustes aplicados."));
	}
	UpdateConfirmBarVisibility();
}

void UBVSettingsWidget::OnResetClicked()
{
	WorkingCopy = FBVGameSettings();
	RefreshControls(WorkingCopy);
	SetStatus(TEXT("Valores por defecto cargados (sin aplicar). Pulsa APLICAR para guardarlos."));
}

void UBVSettingsWidget::OnBackClicked()
{
	ClosePanel();
}

void UBVSettingsWidget::OnKeepResolutionClicked()
{
	if (UBVSettingsSubsystem* Subsystem = GetSettingsSubsystem())
	{
		Subsystem->ConfirmPendingResolution();
	}
	UpdateConfirmBarVisibility();
	SetStatus(TEXT("Resolucion confirmada."));
}

void UBVSettingsWidget::OnRevertResolutionClicked()
{
	if (UBVSettingsSubsystem* Subsystem = GetSettingsSubsystem())
	{
		Subsystem->RevertPendingResolution();
		RefreshControls(Subsystem->GetSettings());
	}
	UpdateConfirmBarVisibility();
	SetStatus(TEXT("Resolucion revertida a la anterior."));
}

void UBVSettingsWidget::OnGraphicsTabClicked() { ShowPage(0); }
void UBVSettingsWidget::OnGameplayTabClicked() { ShowPage(1); }
void UBVSettingsWidget::OnAudioTabClicked() { ShowPage(2); }
void UBVSettingsWidget::OnPreset0Clicked() { SetPreset(0); }
void UBVSettingsWidget::OnPreset1Clicked() { SetPreset(1); }
void UBVSettingsWidget::OnPreset2Clicked() { SetPreset(2); }
void UBVSettingsWidget::OnPreset3Clicked() { SetPreset(3); }
void UBVSettingsWidget::OnPreset4Clicked() { SetPreset(4); }

// ---------------------------------------------------------------------------
// Control handlers (staged edits only; nothing persists until APLICAR)
// ---------------------------------------------------------------------------

void UBVSettingsWidget::OnResolutionComboChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bRefreshing)
	{
		return;
	}
	const int32 SepIndex = SelectedItem.Find(TEXT("x"));
	if (SepIndex == INDEX_NONE)
	{
		return;
	}
	const int32 ResX = FCString::Atoi(*SelectedItem.Left(SepIndex));
	const int32 ResY = FCString::Atoi(*SelectedItem.Mid(SepIndex + 1));
	if (ResX > 0 && ResY > 0)
	{
		WorkingCopy.Resolution = FVector2D((float)ResX, (float)ResY);
	}
}

void UBVSettingsWidget::OnWindowModeComboChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bRefreshing)
	{
		return;
	}
	if (SelectedItem == TEXT("Ventana"))
	{
		WorkingCopy.WindowMode = 0;
	}
	else if (SelectedItem == TEXT("Sin bordes"))
	{
		WorkingCopy.WindowMode = 1;
	}
	else if (SelectedItem == TEXT("Pantalla completa"))
	{
		WorkingCopy.WindowMode = 2;
	}
	WorkingCopy.bFullScreen = (WorkingCopy.WindowMode == 2);
}

void UBVSettingsWidget::OnFpsLimitComboChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bRefreshing)
	{
		return;
	}
	const int32 Index = FpsLimitOptions.Find(SelectedItem);
	if (FpsLimitValues.IsValidIndex(Index))
	{
		WorkingCopy.FrameRateLimit = FpsLimitValues[Index];
	}
}

void UBVSettingsWidget::OnHudModeComboChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bRefreshing)
	{
		return;
	}
	if (SelectedItem == TEXT("Minimo"))
	{
		WorkingCopy.HudMode = EBVHudMode::Minimal;
	}
	else if (SelectedItem == TEXT("Limpio"))
	{
		WorkingCopy.HudMode = EBVHudMode::Clean;
	}
	else
	{
		WorkingCopy.HudMode = EBVHudMode::Full;
	}
}

void UBVSettingsWidget::OnScalabilityComboChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bRefreshing)
	{
		return;
	}
	// The combo box does not report which sender fired; diff every combo
	// against the staged copy instead (only the edited one can differ).
	for (int32 i = 0; i < ScalabilityCombos.Num(); ++i)
	{
		if (ScalabilityCombos[i])
		{
			SetLevel(WorkingCopy, i, BVSettingsWidgetPrivate::LevelFromOptionName(ScalabilityCombos[i]->GetSelectedOption()));
		}
	}
	WorkingCopy.QualityPreset = 4; // Custom
	RefreshPresetButtons();
}

void UBVSettingsWidget::OnResolutionScaleChanged(float Value)
{
	if (bRefreshing)
	{
		return;
	}
	WorkingCopy.ResolutionScale = Value;
	if (ResolutionScaleValueText)
	{
		ResolutionScaleValueText->SetText(FText::FromString(FString::Printf(TEXT("%d %%"), FMath::RoundToInt(Value))));
	}
}

void UBVSettingsWidget::OnSensitivityChanged(float Value)
{
	if (bRefreshing)
	{
		return;
	}
	WorkingCopy.LookSensitivity = Value;
	if (SensitivityValueText)
	{
		SensitivityValueText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), Value)));
	}
}

void UBVSettingsWidget::OnAimChanged(float Value)
{
	if (bRefreshing)
	{
		return;
	}
	WorkingCopy.AimSensitivityMultiplier = Value;
	if (AimValueText)
	{
		AimValueText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), Value)));
	}
}

void UBVSettingsWidget::OnFovChanged(float Value)
{
	if (bRefreshing)
	{
		return;
	}
	WorkingCopy.FieldOfView = Value;
	if (FovValueText)
	{
		FovValueText->SetText(FText::FromString(FString::Printf(TEXT("%d"), FMath::RoundToInt(Value))));
	}
}

void UBVSettingsWidget::OnMasterVolumeChanged(float Value)
{
	if (bRefreshing)
	{
		return;
	}
	WorkingCopy.MasterVolume = Value;
	if (MasterValueText)
	{
		MasterValueText->SetText(FText::FromString(FString::Printf(TEXT("%d %%"), FMath::RoundToFloat(Value * 100.0f))));
	}
}

void UBVSettingsWidget::OnEffectsVolumeChanged(float Value)
{
	if (bRefreshing)
	{
		return;
	}
	WorkingCopy.EffectsVolume = Value;
	if (EffectsValueText)
	{
		EffectsValueText->SetText(FText::FromString(FString::Printf(TEXT("%d %%"), FMath::RoundToFloat(Value * 100.0f))));
	}
}

void UBVSettingsWidget::OnVSyncChanged(ECheckBoxState State)
{
	if (!bRefreshing)
	{
		WorkingCopy.bVSync = (State == ECheckBoxState::Checked);
	}
}

void UBVSettingsWidget::OnInvertYChanged(ECheckBoxState State)
{
	if (!bRefreshing)
	{
		WorkingCopy.bInvertLookPitch = (State == ECheckBoxState::Checked);
	}
}

void UBVSettingsWidget::OnHeadBobChanged(ECheckBoxState State)
{
	if (!bRefreshing)
	{
		WorkingCopy.bEnableHeadBob = (State == ECheckBoxState::Checked);
	}
}

void UBVSettingsWidget::OnShakeChanged(ECheckBoxState State)
{
	if (!bRefreshing)
	{
		WorkingCopy.bEnableCameraShake = (State == ECheckBoxState::Checked);
	}
}

void UBVSettingsWidget::OnReduceShakeChanged(ECheckBoxState State)
{
	if (!bRefreshing)
	{
		WorkingCopy.bReduceShake = (State == ECheckBoxState::Checked);
	}
}

void UBVSettingsWidget::OnFpsCounterChanged(ECheckBoxState State)
{
	if (!bRefreshing)
	{
		WorkingCopy.bShowFpsCounter = (State == ECheckBoxState::Checked);
	}
}
