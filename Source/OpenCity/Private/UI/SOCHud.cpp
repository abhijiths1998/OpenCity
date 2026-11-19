#include "UI/SOCHud.h"

#include "Combat/OCWeaponComponent.h"
#include "Damage/OCDamageable.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/OCEconomySubsystem.h"
#include "Game/OCWaypointSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Missions/OCMissionSubsystem.h"
#include "Player/OCCharacter.h"
#include "Styling/CoreStyle.h"
#include "UI/OCUIStyle.h"
#include "UI/SOCMapView.h"
#include "Vehicles/OCVehicle.h"
#include "Wanted/OCWantedSubsystem.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "OCHud"

namespace OCHud
{
	const APawn* Player(const UWorld* W)
	{
		const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
		return PC ? PC->GetPawn() : nullptr;
	}

	/** Plain bars: the engine's default fill image tints every colour blue. */
	const FProgressBarStyle& BarStyle()
	{
		static FProgressBarStyle Style = []()
		{
			FProgressBarStyle S = FCoreStyle::Get().GetWidgetStyle<FProgressBarStyle>("ProgressBar");
			FSlateBrush Back = *FCoreStyle::Get().GetBrush("GenericWhiteBox");
			Back.TintColor = FLinearColor(0.f, 0.f, 0.f, 0.6f);
			S.SetBackgroundImage(Back);
			S.SetFillImage(*FCoreStyle::Get().GetBrush("GenericWhiteBox"));
			return S;
		}();
		return Style;
	}

	TSharedRef<SWidget> Panel(TSharedRef<SWidget> Content, const FMargin& Padding = FMargin(14.f, 8.f))
	{
		return SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.BorderBackgroundColor(OCUI::Panel)
			.Padding(Padding)
			[Content];
	}
}

void SOCHud::Construct(const FArguments& InArgs)
{
	World = InArgs._World;
	TSharedRef<SHorizontalBox> Heat = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
		[SNew(STextBlock).Text(LOCTEXT("Heat", "CALORE")).Font(OCUI::Font(13, true)).ColorAndOpacity(OCUI::Text)];
	for (int32 i = 0; i < 5; ++i)
	{
		Heat->AddSlot().AutoWidth().Padding(2.f, 0.f)
		[
			SNew(SBox).WidthOverride(16.f).HeightOverride(8.f + 4.f * i)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
				.BorderBackgroundColor(this, &SOCHud::HeatBarColor, i)
			]
		];
	}

	ChildSlot
	[
		SNew(SOverlay)
		// Money, top left.
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(28.f, 24.f)
		[
			OCHud::Panel(SNew(STextBlock).Text(this, &SOCHud::MoneyText).Font(OCUI::Font(20, true)).ColorAndOpacity(OCUI::Text))
		]
		// Heat, top right.
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(28.f, 24.f)
		[
			SNew(SBox).Visibility(this, &SOCHud::HeatVisibility)
			[OCHud::Panel(Heat)]
		]
		// Mission, top centre.
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, 24.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[SNew(STextBlock).Text(this, &SOCHud::MissionTitle).Font(OCUI::Font(14, true)).ColorAndOpacity(OCUI::Accent).ShadowOffset(FVector2D(1.0, 1.0))]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 2.f)
			[SNew(STextBlock).Text(this, &SOCHud::ObjectiveText).Font(OCUI::Font(18)).ColorAndOpacity(OCUI::Text).ShadowOffset(FVector2D(1.0, 1.0))]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[SNew(STextBlock).Text(this, &SOCHud::TimerText).Font(OCUI::Font(16, true)).ColorAndOpacity(OCUI::Gold).ShadowOffset(FVector2D(1.0, 1.0))]
		]
		// Minimap, bottom left.
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(28.f, 28.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox")).BorderBackgroundColor(OCUI::Accent).Padding(3.f)
				[
					SNew(SBox).WidthOverride(260.f).HeightOverride(260.f).Clipping(EWidgetClipping::ClipToBounds)
					[SNew(SOCMapView).World(World).bMinimap(true)]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
			[SNew(STextBlock).Text(this, &SOCHud::DistanceText).Font(OCUI::Font(13)).ColorAndOpacity(OCUI::Text).ShadowOffset(FVector2D(1.0, 1.0))]
		]
		// Health and ammo, bottom right.
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(28.f, 28.f)
		[
			OCHud::Panel(
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[SNew(STextBlock).Text(this, &SOCHud::AmmoText).Font(OCUI::Font(22, true)).ColorAndOpacity(OCUI::Text)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
				[
					SNew(SBox).WidthOverride(240.f).HeightOverride(10.f)
					[SNew(SProgressBar).Style(&OCHud::BarStyle()).Percent(this, &SOCHud::HealthFraction).FillColorAndOpacity(this, &SOCHud::HealthColor)]
				])
		]
		// Subtitles, bottom centre.
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, 120.f)
		[
			SNew(SBox).MaxDesiredWidth(1100.f).Visibility(this, &SOCHud::SubtitleVisibility)
			[
				OCHud::Panel(
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)
					[SNew(STextBlock).Text_Lambda([this]() { return SubSpeaker; }).Font(OCUI::Font(18, true)).ColorAndOpacity(OCUI::Accent)]
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[SNew(STextBlock).Text_Lambda([this]() { return SubLine; }).Font(OCUI::Font(18)).ColorAndOpacity(OCUI::Text).AutoWrapText(true)],
					FMargin(18.f, 10.f))
			]
		]
		// Area warnings, above the subtitles.
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, 200.f)
		[
			SNew(STextBlock).Visibility(this, &SOCHud::WarningVisibility).Text_Lambda([this]() { return Warning; })
			.Font(OCUI::Font(20, true)).ColorAndOpacity(OCUI::Gold).ShadowOffset(FVector2D(2.0, 2.0))
		]
		// Big messages, centre.
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.f, 0.f, 0.f, 140.f)
		[
			SNew(SVerticalBox).Visibility(this, &SOCHud::BigVisibility)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[SNew(STextBlock).Text_Lambda([this]() { return BigTitle; }).Font(OCUI::Font(54, true)).ColorAndOpacity(OCUI::Accent).ShadowOffset(FVector2D(3.0, 3.0))]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f)
			[SNew(STextBlock).Text_Lambda([this]() { return BigSubtitle; }).Font(OCUI::Font(22)).ColorAndOpacity(OCUI::Text).ShadowOffset(FVector2D(2.0, 2.0))]
		]
	];
}

double SOCHud::Now() const
{
	return FPlatformTime::Seconds(); // real time: messages keep timing while the game is paused
}

void SOCHud::ShowBigMessage(const FText& Title, const FText& Subtitle, float Seconds)
{
	BigTitle = Title;
	BigSubtitle = Subtitle;
	BigUntil = Now() + Seconds;
}

void SOCHud::ShowSubtitle(const FText& Speaker, const FText& Line, float Seconds)
{
	SubSpeaker = Speaker.IsEmpty() ? FText::GetEmpty() : FText::Format(LOCTEXT("Speaker", "{0}:"), Speaker);
	SubLine = Line;
	SubUntil = Now() + Seconds;
}

void SOCHud::ShowWarning(const FText& Message, float Seconds)
{
	Warning = Message;
	WarningUntil = Now() + Seconds;
}

EVisibility SOCHud::BigVisibility() const { return Now() < BigUntil ? EVisibility::HitTestInvisible : EVisibility::Collapsed; }
EVisibility SOCHud::SubtitleVisibility() const { return Now() < SubUntil ? EVisibility::HitTestInvisible : EVisibility::Collapsed; }
EVisibility SOCHud::WarningVisibility() const { return Now() < WarningUntil ? EVisibility::HitTestInvisible : EVisibility::Collapsed; }

FText SOCHud::MoneyText() const
{
	const UWorld* W = World.Get();
	const UOCEconomySubsystem* E = W && W->GetGameInstance() ? W->GetGameInstance()->GetSubsystem<UOCEconomySubsystem>() : nullptr;
	return FText::Format(LOCTEXT("Money", "EUR {0}"), FText::AsNumber(E ? E->GetMoney() : 0));
}

EVisibility SOCHud::HeatVisibility() const
{
	const UWorld* W = World.Get();
	const UOCWantedSubsystem* Wanted = W ? W->GetSubsystem<UOCWantedSubsystem>() : nullptr;
	return Wanted && Wanted->GetHeat() > 0.f ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
}

FSlateColor SOCHud::HeatBarColor(int32 Bar) const
{
	const UWorld* W = World.Get();
	const UOCWantedSubsystem* Wanted = W ? W->GetSubsystem<UOCWantedSubsystem>() : nullptr;
	if (!Wanted)
	{
		return OCUI::TextDim;
	}
	const int32 Level = (int32)Wanted->GetHeatLevel();
	if (Bar >= Level)
	{
		return FLinearColor(0.2f, 0.2f, 0.2f, 0.8f);
	}
	// Blink while the police are searching for you.
	const bool bSearching = !Wanted->GetSearchZones().IsEmpty();
	const bool bOn = !bSearching || FMath::Fmod(Now(), 0.8) < 0.5;
	return bOn ? OCUI::Accent : OCUI::AccentDim;
}

FText SOCHud::MissionTitle() const
{
	const UWorld* W = World.Get();
	const UOCMissionSubsystem* M = W ? W->GetSubsystem<UOCMissionSubsystem>() : nullptr;
	return M && M->IsMissionActive() ? FText::FromString(M->GetActiveMission()->DisplayName.ToString().ToUpper()) : FText::GetEmpty();
}

FText SOCHud::ObjectiveText() const
{
	const UWorld* W = World.Get();
	const UOCMissionSubsystem* M = W ? W->GetSubsystem<UOCMissionSubsystem>() : nullptr;
	const UOCObjective* Obj = M && M->IsMissionActive() ? M->GetCurrentObjective() : nullptr;
	return Obj ? Obj->Description : FText::GetEmpty();
}

FText SOCHud::TimerText() const
{
	const UWorld* W = World.Get();
	const UOCMissionSubsystem* M = W ? W->GetSubsystem<UOCMissionSubsystem>() : nullptr;
	const UOCObjective* Obj = M && M->IsMissionActive() ? M->GetCurrentObjective() : nullptr;
	float Left = -1.f;
	if (Obj && Obj->TimeLimitSeconds > 0.f)
	{
		Left = Obj->TimeLimitSeconds - Obj->ActiveSeconds;
	}
	else if (const UOCObjectiveSurvive* S = Cast<UOCObjectiveSurvive>(Obj))
	{
		Left = S->DurationSeconds - S->ActiveSeconds;
	}
	if (Left < 0.f)
	{
		return FText::GetEmpty();
	}
	const int32 Sec = FMath::CeilToInt32(Left);
	return FText::FromString(FString::Printf(TEXT("%d:%02d"), Sec / 60, Sec % 60));
}

FText SOCHud::DistanceText() const
{
	const UWorld* W = World.Get();
	const UOCWaypointSubsystem* Way = W ? W->GetSubsystem<UOCWaypointSubsystem>() : nullptr;
	FVector T;
	if (!Way || !Way->GetTarget(T) || Way->GetRouteMetres() <= 0.f)
	{
		return FText::GetEmpty();
	}
	const float M = Way->GetRouteMetres();
	return M >= 1000.f ? FText::FromString(FString::Printf(TEXT("%.1f km"), M / 1000.f)) : FText::FromString(FString::Printf(TEXT("%.0f m"), M));
}

FText SOCHud::AmmoText() const
{
	const APawn* P = OCHud::Player(World.Get());
	if (const AOCVehicle* Car = Cast<AOCVehicle>(P))
	{
		return FText::FromString(FString::Printf(TEXT("%.0f km/h"), Car->GetSpeedKmh()));
	}
	const AOCCharacter* C = Cast<AOCCharacter>(P);
	const UOCWeaponComponent* Wpn = C ? C->GetWeapon() : nullptr;
	if (!Wpn || !Wpn->GetEquippedWeapon())
	{
		return FText::GetEmpty();
	}
	return Wpn->IsReloading() ? LOCTEXT("Reloading", "reloading")
		: FText::FromString(FString::Printf(TEXT("%d / %d"), Wpn->GetAmmoInMagazine(), Wpn->GetAmmoReserve()));
}

TOptional<float> SOCHud::HealthFraction() const
{
	const APawn* P = OCHud::Player(World.Get());
	if (const AOCVehicle* Car = Cast<AOCVehicle>(P))
	{
		if (const IOCDamageable* Driver = Cast<IOCDamageable>(Car->GetDriverPawn()))
		{
			return Driver->GetHealthFraction();
		}
	}
	const IOCDamageable* D = Cast<IOCDamageable>(P);
	return D ? D->GetHealthFraction() : 1.f;
}

FSlateColor SOCHud::HealthColor() const
{
	const float F = HealthFraction().Get(1.f);
	return F > 0.35f ? OCUI::Good : OCUI::Bad;
}

#undef LOCTEXT_NAMESPACE
