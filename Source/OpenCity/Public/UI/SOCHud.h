#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UWorld;
class SOCMapView;

/**
 * The in-game HUD (M9): money (top left), the heat meter (top right, five bars that blink while
 * the police search), mission title / objective / time left (top centre), the minimap with the
 * route (bottom left), health and ammo (bottom right), subtitles (bottom centre), and big
 * messages in the middle. Values are read straight from the subsystems each paint.
 */
class OPENCITY_API SOCHud : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOCHud) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UWorld>, World)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void ShowBigMessage(const FText& Title, const FText& Subtitle, float Seconds);
	void ShowSubtitle(const FText& Speaker, const FText& Line, float Seconds);
	void ShowWarning(const FText& Message, float Seconds = 4.f);

private:
	FText MoneyText() const;
	FText MissionTitle() const;
	FText ObjectiveText() const;
	FText TimerText() const;
	FText DistanceText() const;
	FText AmmoText() const;
	TOptional<float> HealthFraction() const;
	FSlateColor HealthColor() const;
	FSlateColor HeatBarColor(int32 Bar) const;
	EVisibility HeatVisibility() const;
	EVisibility BigVisibility() const;
	EVisibility SubtitleVisibility() const;
	EVisibility WarningVisibility() const;
	double Now() const;

	TWeakObjectPtr<UWorld> World;
	FText BigTitle, BigSubtitle, SubSpeaker, SubLine, Warning;
	double BigUntil = 0.0, SubUntil = 0.0, WarningUntil = 0.0;
};
