#include "UI/SOCMenu.h"

#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/OCWaypointSubsystem.h"
#include "Styling/CoreStyle.h"
#include "UI/OCUIStyle.h"
#include "UI/SOCMapView.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "OCMenu"

namespace OCMenu
{
	bool IsBack(const FKey& K)
	{
		return K == EKeys::Escape || K == EKeys::Gamepad_FaceButton_Right || K == EKeys::BackSpace || K == EKeys::Gamepad_Special_Right;
	}

	const FButtonStyle& EntryStyle()
	{
		static FButtonStyle Style = []()
		{
			FButtonStyle S = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
			const FSlateBrush* White = FCoreStyle::Get().GetBrush("GenericWhiteBox");
			// One white brush; the button's colour lambda lights it for focus (keyboard, gamepad) or hover (mouse).
			S.SetNormal(*White).SetHovered(*White).SetPressed(*White);
			S.SetNormalPadding(FMargin(16.f, 8.f)).SetPressedPadding(FMargin(16.f, 8.f));
			return S;
		}();
		return Style;
	}
}

FReply SOCMenuButton::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (OnAdjust)
	{
		const FKey K = Event.GetKey();
		if (K == EKeys::Left || K == EKeys::Gamepad_DPad_Left || K == EKeys::Gamepad_LeftStick_Left || K == EKeys::A)
		{
			OnAdjust(-1);
			return FReply::Handled();
		}
		if (K == EKeys::Right || K == EKeys::Gamepad_DPad_Right || K == EKeys::Gamepad_LeftStick_Right || K == EKeys::D)
		{
			OnAdjust(1);
			return FReply::Handled();
		}
	}
	return SButton::OnKeyDown(Geometry, Event);
}

void SOCMenu::Construct(const FArguments& InArgs)
{
	OnBack = InArgs._OnBack;
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	for (const FOCMenuEntry& E : InArgs._Entries)
	{
		// Filled in once the button exists (the colour lambda is built before it is).
		const TSharedRef<TWeakPtr<SOCMenuButton>> Self = MakeShared<TWeakPtr<SOCMenuButton>>();
		TSharedRef<SOCMenuButton> Button = SNew(SOCMenuButton)
			.ButtonStyle(&OCMenu::EntryStyle())
			.ButtonColorAndOpacity_Lambda([Self]()
			{
				const TSharedPtr<SOCMenuButton> B = Self->Pin();
				const bool bLit = B.IsValid() && (B->HasAnyUserFocus().IsSet() || B->IsHovered());
				return bLit ? FSlateColor(OCUI::Accent) : FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.f));
			})
			.IsEnabled(E.bEnabled)
			.OnClicked_Lambda([Pick = E.OnPick]() { if (Pick) Pick(); return FReply::Handled(); })
			[
				SNew(STextBlock).Text_Lambda([Label = E.Label]() { return Label ? Label() : FText::GetEmpty(); }).Font(OCUI::Font(22))
				.ColorAndOpacity(E.bEnabled ? OCUI::Text : OCUI::TextDim)
			];
		*Self = Button;
		Button->OnAdjust = E.OnAdjust;
		if (!FirstButton.IsValid() && E.bEnabled)
		{
			FirstButton = Button;
		}
		List->AddSlot().AutoHeight().Padding(0.f, 2.f)[Button];
	}

	TSharedRef<SWidget> Card = SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
		.BorderBackgroundColor(OCUI::PanelLight)
		.Padding(FMargin(40.f, 30.f))
		[
			SNew(SBox).MinDesiredWidth(560.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[SNew(STextBlock).Text(InArgs._Title).Font(OCUI::Font(40, true)).ColorAndOpacity(OCUI::Accent)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
				[SNew(STextBlock).Text(InArgs._Subtitle).Font(OCUI::Font(16)).ColorAndOpacity(OCUI::TextDim)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 14.f)
				[SNew(STextBlock).Text_Lambda([Note = InArgs._Note]() { return Note ? Note() : FText::GetEmpty(); })
					.Font(OCUI::Font(15)).ColorAndOpacity(OCUI::Gold).AutoWrapText(true)]
				+ SVerticalBox::Slot().AutoHeight()[List]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)
				[SNew(STextBlock).Text(LOCTEXT("Hint", "Up/Down  select    Enter / A  choose    Left/Right  change    Esc / B  back"))
					.Font(OCUI::Font(12)).ColorAndOpacity(OCUI::TextDim)]
			]
		];

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, InArgs._bFullScreen ? 0.85f : 0.5f))
		]
		+ SOverlay::Slot().HAlign(InArgs._bFullScreen ? HAlign_Left : HAlign_Center).VAlign(VAlign_Center).Padding(InArgs._bFullScreen ? FMargin(140.f, 0.f) : FMargin(0.f))
		[Card]
	];
}

FReply SOCMenu::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (OCMenu::IsBack(Event.GetKey()) && OnBack)
	{
		OnBack();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

// ---- Map screen --------------------------------------------------------------------------------

void SOCMapScreen::Construct(const FArguments& InArgs)
{
	World = InArgs._World;
	OnBack = InArgs._OnBack;
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SAssignNew(Map, SOCMapView).World(World).bMinimap(false)
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(30.f)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox")).BorderBackgroundColor(OCUI::Panel).Padding(FMargin(18.f, 12.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("MapTitle", "MAREVIA")).Font(OCUI::Font(30, true)).ColorAndOpacity(OCUI::Accent)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
				[SNew(STextBlock).Text(LOCTEXT("MapLegend", "Gold: missions    Teal: Beppe's officina and ammo    Orange: your route    Dark red: closed roads"))
					.Font(OCUI::Font(14)).ColorAndOpacity(OCUI::Text)]
				+ SVerticalBox::Slot().AutoHeight()
				[SNew(STextBlock).Text(LOCTEXT("MapKeys", "Move: arrows / WASD / stick / mouse    Waypoint: Enter / A / click    Clear: X / Delete    Zoom: +/- / wheel / triggers    Centre: C    Back: Esc / B"))
					.Font(OCUI::Font(12)).ColorAndOpacity(OCUI::TextDim)]
			]
		]
	];
}

void SOCMapScreen::Pick()
{
	if (UWorld* W = World.Get())
	{
		if (UOCWaypointSubsystem* Way = W->GetSubsystem<UOCWaypointSubsystem>())
		{
			Way->SetWaypoint(Map->CursorWorld());
		}
	}
}

void SOCMapScreen::Clear()
{
	if (UWorld* W = World.Get())
	{
		if (UOCWaypointSubsystem* Way = W->GetSubsystem<UOCWaypointSubsystem>())
		{
			Way->ClearWaypoint();
		}
	}
}

FReply SOCMapScreen::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey K = Event.GetKey();
	if (OCMenu::IsBack(K) || K == EKeys::M || K == EKeys::Gamepad_Special_Left)
	{
		if (OnBack) OnBack();
		return FReply::Handled();
	}
	if (K == EKeys::Enter || K == EKeys::SpaceBar || K == EKeys::Gamepad_FaceButton_Bottom) { Pick(); return FReply::Handled(); }
	if (K == EKeys::X || K == EKeys::Delete || K == EKeys::Gamepad_FaceButton_Left) { Clear(); return FReply::Handled(); }
	if (K == EKeys::C || K == EKeys::Gamepad_RightThumbstick) { Map->CentreOnPlayer(); Map->SetCursorToCentre(); return FReply::Handled(); }
	if (K == EKeys::Add || K == EKeys::Equals || K == EKeys::Gamepad_RightTrigger) { Map->Zoom(0.8f); return FReply::Handled(); }
	if (K == EKeys::Subtract || K == EKeys::Hyphen || K == EKeys::Gamepad_LeftTrigger) { Map->Zoom(1.25f); return FReply::Handled(); }
	if (K == EKeys::Left || K == EKeys::A || K == EKeys::Gamepad_DPad_Left) { Move.X = -1.0; return FReply::Handled(); }
	if (K == EKeys::Right || K == EKeys::D || K == EKeys::Gamepad_DPad_Right) { Move.X = 1.0; return FReply::Handled(); }
	if (K == EKeys::Up || K == EKeys::W || K == EKeys::Gamepad_DPad_Up) { Move.Y = -1.0; return FReply::Handled(); }
	if (K == EKeys::Down || K == EKeys::S || K == EKeys::Gamepad_DPad_Down) { Move.Y = 1.0; return FReply::Handled(); }
	return FReply::Unhandled();
}

FReply SOCMapScreen::OnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey K = Event.GetKey();
	if (K == EKeys::Left || K == EKeys::A || K == EKeys::Gamepad_DPad_Left || K == EKeys::Right || K == EKeys::D || K == EKeys::Gamepad_DPad_Right) { Move.X = 0.0; }
	if (K == EKeys::Up || K == EKeys::W || K == EKeys::Gamepad_DPad_Up || K == EKeys::Down || K == EKeys::S || K == EKeys::Gamepad_DPad_Down) { Move.Y = 0.0; }
	return FReply::Handled();
}

FReply SOCMapScreen::OnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event)
{
	const float V = FMath::Abs(Event.GetAnalogValue()) > 0.2f ? Event.GetAnalogValue() : 0.f;
	if (Event.GetKey() == EKeys::Gamepad_LeftX) { Stick.X = V; return FReply::Handled(); }
	if (Event.GetKey() == EKeys::Gamepad_LeftY) { Stick.Y = -V; return FReply::Handled(); }
	return FReply::Unhandled();
}

void SOCMapScreen::Tick(const FGeometry& Geometry, const double CurrentTime, const float DeltaTime)
{
	SCompoundWidget::Tick(Geometry, CurrentTime, DeltaTime);
	const FVector2D Dir = Move + Stick;
	if (!Dir.IsNearlyZero())
	{
		// The view pans with the cursor so it can cross the whole city.
		const FVector2D Step = Dir * 600.0 * DeltaTime; // metres per second
		Map->Pan(Step);
		Map->MoveCursor(Step);
	}
}

#undef LOCTEXT_NAMESPACE
