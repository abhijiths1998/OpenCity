#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Input/SButton.h"

class UWorld;
class SOCMapView;

/** One line of a menu: a button, or an option changed with Left/Right (or Enter to step). */
struct FOCMenuEntry
{
	TFunction<FText()> Label;
	TFunction<void()> OnPick;
	TFunction<void(int32)> OnAdjust;   // set for options
	bool bEnabled = true;

	static FOCMenuEntry Button(const FText& Text, TFunction<void()> Pick, bool bEnabled = true)
	{
		FOCMenuEntry E;
		E.Label = [Text]() { return Text; };
		E.OnPick = MoveTemp(Pick);
		E.bEnabled = bEnabled;
		return E;
	}
	static FOCMenuEntry Option(TFunction<FText()> Label, TFunction<void(int32)> Adjust)
	{
		FOCMenuEntry E;
		E.Label = MoveTemp(Label);
		E.OnAdjust = Adjust;
		E.OnPick = [Adjust]() { Adjust(1); };
		return E;
	}
};

/** A button that also takes Left/Right (options). */
class OPENCITY_API SOCMenuButton : public SButton
{
public:
	TFunction<void(int32)> OnAdjust;
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
};

/**
 * A menu page (M9): title, an optional note, and a column of entries. Keyboard and gamepad: Up/Down
 * move, Enter / A picks, Left/Right change options, Escape / B goes back (OnBack).
 */
class OPENCITY_API SOCMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOCMenu) : _bFullScreen(false) {}
		SLATE_ARGUMENT(FText, Title)
		SLATE_ARGUMENT(FText, Subtitle)
		SLATE_ARGUMENT(TFunction<FText()>, Note)
		SLATE_ARGUMENT(TArray<FOCMenuEntry>, Entries)
		SLATE_ARGUMENT(TFunction<void()>, OnBack)
		SLATE_ARGUMENT(bool, bFullScreen)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }

	/** The widget to give focus to (the first enabled entry). */
	TSharedPtr<SWidget> GetFocusTarget() const { return FirstButton.IsValid() ? FirstButton : SharedThis(const_cast<SOCMenu*>(this)); }

private:
	TFunction<void()> OnBack;
	TSharedPtr<SWidget> FirstButton;
};

/** The full-screen map (M9): pan, zoom, set or clear the waypoint. */
class OPENCITY_API SOCMapScreen : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOCMapScreen) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UWorld>, World)
		SLATE_ARGUMENT(TFunction<void()>, OnBack)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply OnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply OnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event) override;
	virtual void Tick(const FGeometry& Geometry, const double CurrentTime, const float DeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }

private:
	void Pick();
	void Clear();

	TWeakObjectPtr<UWorld> World;
	TFunction<void()> OnBack;
	TSharedPtr<SOCMapView> Map;
	FVector2D Move = FVector2D::ZeroVector;  // held keys / stick, -1..1
	FVector2D Stick = FVector2D::ZeroVector;
};
