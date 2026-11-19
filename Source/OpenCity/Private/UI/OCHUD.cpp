#include "UI/OCHUD.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/OCEconomySubsystem.h"
#include "Game/OCGameFlowSubsystem.h"
#include "Game/OCPlayerSettings.h"
#include "Game/OCSaveSubsystem.h"
#include "Game/OCWaypointSubsystem.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Missions/OCMissionSubsystem.h"
#include "OCLog.h"
#include "Progression/OCProgressionSubsystem.h"
#include "UI/OCUIStyle.h"
#include "UI/SOCHud.h"
#include "UI/SOCMenu.h"
#include "Widgets/Layout/SBox.h"

#define LOCTEXT_NAMESPACE "OCHUDActor"

namespace OCScreens
{
	const TCHAR* QualityName(int32 Q)
	{
		static const TCHAR* Names[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic") };
		return Names[FMath::Clamp(Q, 0, 3)];
	}
}

void AOCHUD::BeginPlay()
{
	Super::BeginPlay();
	UGameViewportClient* Viewport = GEngine ? GEngine->GameViewport : nullptr;
	UWorld* World = GetWorld();
	if (!Viewport || !World)
	{
		return;
	}
	HudRoot = SAssignNew(Hud, SOCHud).World(World);
	MenuRoot = SAssignNew(MenuHost, SBox);
	Viewport->AddViewportWidgetContent(HudRoot.ToSharedRef(), 10);
	Viewport->AddViewportWidgetContent(MenuRoot.ToSharedRef(), 50);

	if (UOCGameFlowSubsystem* Flow = World->GetSubsystem<UOCGameFlowSubsystem>())
	{
		Flow->OnBigMessage.AddWeakLambda(this, [this](const FText& Title, const FText& Sub, float Seconds) { if (Hud) Hud->ShowBigMessage(Title, Sub, Seconds); });
		Flow->OnSubtitle.AddWeakLambda(this, [this](const FText& Speaker, const FText& Line, float Seconds) { if (Hud) Hud->ShowSubtitle(Speaker, Line, Seconds); });
	}
	if (UOCProgressionSubsystem* Prog = World->GetGameInstance()->GetSubsystem<UOCProgressionSubsystem>())
	{
		Prog->OnAreaWarning.AddWeakLambda(this, [this](const FText& Message) { if (Hud) Hud->ShowWarning(Message); });
	}
	OCSettings::Apply();

	// The title screen, unless this is a scripted run.
	const TCHAR* Cmd = FCommandLine::Get();
	if (!FCString::Stristr(Cmd, TEXT("ocdevscript")) && !FParse::Param(Cmd, TEXT("nomenu")))
	{
		OpenTitle();
	}
}

void AOCHUD::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UGameViewportClient* Viewport = GEngine ? GEngine->GameViewport : nullptr)
	{
		if (HudRoot) Viewport->RemoveViewportWidgetContent(HudRoot.ToSharedRef());
		if (MenuRoot) Viewport->RemoveViewportWidgetContent(MenuRoot.ToSharedRef());
	}
	Super::EndPlay(Reason);
}

// ---- Page stack ------------------------------------------------------------------------------

void AOCHUD::SetPaused(bool bPaused)
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC)
	{
		return;
	}
	UGameplayStatics::SetGamePaused(this, bPaused);
	PC->SetShowMouseCursor(bPaused);
	if (bPaused)
	{
		FInputModeUIOnly Mode;
		PC->SetInputMode(Mode);
	}
	else
	{
		PC->SetInputMode(FInputModeGameOnly());
	}
	if (Hud)
	{
		Hud->SetVisibility(bTitle ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	}
}

void AOCHUD::Push(FPageBuilder Page)
{
	Note = FText::GetEmpty();
	Pages.Add(MoveTemp(Page));
	ShowTop();
}

void AOCHUD::Back()
{
	if (!Pages.IsEmpty())
	{
		Pages.Pop();
	}
	if (Pages.IsEmpty())
	{
		if (bTitle)
		{
			OpenTitle(); // the title has nowhere to go back to
			return;
		}
		CloseMenus();
		return;
	}
	ShowTop();
}

void AOCHUD::ShowTop()
{
	if (!MenuHost || Pages.IsEmpty())
	{
		return;
	}
	TSharedRef<SWidget> Page = Pages.Last()();
	MenuHost->SetContent(Page);
	SetPaused(true);
	// Keyboard and gamepad focus on the page's first entry.
	TSharedPtr<SWidget> Focus = Page;
	if (Page->GetType() == TEXT("SOCMenu"))
	{
		Focus = StaticCastSharedRef<SOCMenu>(Page)->GetFocusTarget();
	}
	if (FSlateApplication::IsInitialized() && Focus)
	{
		FSlateApplication::Get().SetAllUserFocus(Focus, EFocusCause::SetDirectly);
	}
}

void AOCHUD::CloseMenus()
{
	Pages.Reset();
	bTitle = false;
	if (MenuHost)
	{
		MenuHost->SetContent(SNullWidget::NullWidget);
	}
	SetPaused(false);
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
}

void AOCHUD::OpenTitle()
{
	Pages.Reset();
	bTitle = true;
	Push([this]() { return TitlePage(); });
}

void AOCHUD::TogglePause()
{
	if (Pages.IsEmpty())
	{
		Push([this]() { return PausePage(); });
	}
	else
	{
		Back();
	}
}

void AOCHUD::ToggleMap()
{
	if (Pages.IsEmpty())
	{
		Push([this]() { return MapPage(); });
	}
	else if (!bTitle)
	{
		CloseMenus();
	}
}

// ---- Pages -----------------------------------------------------------------------------------

TSharedRef<SWidget> AOCHUD::TitlePage()
{
	UOCSaveSubsystem* Saves = GetGameInstance()->GetSubsystem<UOCSaveSubsystem>();
	const FString Newest = Saves ? Saves->NewestSlot() : FString();
	TArray<FOCMenuEntry> E;
	if (!Newest.IsEmpty())
	{
		E.Add(FOCMenuEntry::Button(LOCTEXT("Continue", "Continue"), [this, Newest]()
		{
			FText Error;
			if (UOCSaveSubsystem* S = GetGameInstance()->GetSubsystem<UOCSaveSubsystem>(); S && S->Load(GetWorld(), Newest, Error))
			{
				CloseMenus();
			}
			else
			{
				Note = Error;
			}
		}));
	}
	E.Add(FOCMenuEntry::Button(LOCTEXT("NewGame", "New game"), [this]()
	{
		auto Start = [this]()
		{
			if (UOCSaveSubsystem* S = GetGameInstance()->GetSubsystem<UOCSaveSubsystem>())
			{
				S->NewGame(GetWorld());
			}
			CloseMenus();
			if (UOCGameFlowSubsystem* Flow = GetWorld()->GetSubsystem<UOCGameFlowSubsystem>())
			{
				Flow->ShowBigMessage(LOCTEXT("Marevia", "MAREVIA"), LOCTEXT("Prologue", "The funeral is over. Beppe is waiting by the gold ring."), 6.f);
			}
		};
		if (UOCSaveSubsystem* S = GetGameInstance()->GetSubsystem<UOCSaveSubsystem>(); S && !S->NewestSlot().IsEmpty())
		{
			Push([this, Start]() { return ConfirmPage(LOCTEXT("NewGameQ", "Start a new game? Unsaved progress is lost; your save slots stay."), Start); });
		}
		else
		{
			Start();
		}
	}));
	E.Add(FOCMenuEntry::Button(LOCTEXT("Load", "Load game"), [this]() { Push([this]() { return SlotsPage(false); }); }, !Newest.IsEmpty()));
	E.Add(FOCMenuEntry::Button(LOCTEXT("Settings", "Settings"), [this]() { Push([this]() { return SettingsPage(); }); }));
	E.Add(FOCMenuEntry::Button(LOCTEXT("Quit", "Quit"), [this]() { UKismetSystemLibrary::QuitGame(this, GetOwningPlayerController(), EQuitPreference::Quit, false); }));
	return SNew(SOCMenu)
		.Title(LOCTEXT("TitleName", "MAREVIA"))
		.Subtitle(LOCTEXT("TitleSub", "a city by the sea, and a debt of blood"))
		.Note([this]() { return Note; })
		.Entries(E)
		.bFullScreen(true)
		.OnBack([]() {});
}

TSharedRef<SWidget> AOCHUD::PausePage()
{
	TArray<FOCMenuEntry> E;
	E.Add(FOCMenuEntry::Button(LOCTEXT("Resume", "Resume"), [this]() { CloseMenus(); }));
	E.Add(FOCMenuEntry::Button(LOCTEXT("Map", "Map"), [this]() { Push([this]() { return MapPage(); }); }));
	E.Add(FOCMenuEntry::Button(LOCTEXT("Missions", "Missions"), [this]() { Push([this]() { return MissionsPage(); }); }));
	const UOCMissionSubsystem* Missions = GetWorld()->GetSubsystem<UOCMissionSubsystem>();
	if (Missions && Missions->IsMissionActive())
	{
		E.Add(FOCMenuEntry::Button(LOCTEXT("Abandon", "Abandon mission"), [this]()
		{
			Push([this]() { return ConfirmPage(LOCTEXT("AbandonQ", "Give up this mission?"), [this]()
			{
				if (UOCMissionSubsystem* M = GetWorld()->GetSubsystem<UOCMissionSubsystem>()) M->AbortMission(TEXT("abandoned"));
				CloseMenus();
			}); });
		}));
	}
	else if (Missions && Missions->GetOutcome() == EOCMissionOutcome::Failed && Missions->GetActiveMission())
	{
		E.Add(FOCMenuEntry::Button(LOCTEXT("Retry", "Retry mission from checkpoint"), [this]()
		{
			if (UOCMissionSubsystem* M = GetWorld()->GetSubsystem<UOCMissionSubsystem>()) M->RetryFromCheckpoint();
			CloseMenus();
		}));
	}
	E.Add(FOCMenuEntry::Button(LOCTEXT("Save", "Save game"), [this]() { Push([this]() { return SlotsPage(true); }); }));
	E.Add(FOCMenuEntry::Button(LOCTEXT("LoadP", "Load game"), [this]() { Push([this]() { return SlotsPage(false); }); }));
	E.Add(FOCMenuEntry::Button(LOCTEXT("SettingsP", "Settings"), [this]() { Push([this]() { return SettingsPage(); }); }));
	E.Add(FOCMenuEntry::Button(LOCTEXT("TitleMenu", "Title menu"), [this]() { OpenTitle(); }));
	E.Add(FOCMenuEntry::Button(LOCTEXT("QuitP", "Quit to desktop"), [this]()
	{
		Push([this]() { return ConfirmPage(LOCTEXT("QuitQ", "Quit? Progress since your last save is lost."), [this]()
		{
			UKismetSystemLibrary::QuitGame(this, GetOwningPlayerController(), EQuitPreference::Quit, false);
		}); });
	}));
	const UOCEconomySubsystem* Eco = GetGameInstance()->GetSubsystem<UOCEconomySubsystem>();
	const UOCSaveSubsystem* Saves = GetGameInstance()->GetSubsystem<UOCSaveSubsystem>();
	const float Played = Saves ? Saves->GetPlaySeconds(GetWorld()) : 0.f;
	return SNew(SOCMenu)
		.Title(LOCTEXT("Paused", "PAUSA"))
		.Subtitle(FText::Format(LOCTEXT("PauseSub", "EUR {0}   -   played {1}h {2}m"), FText::AsNumber(Eco ? Eco->GetMoney() : 0),
			FText::AsNumber(FMath::FloorToInt32(Played / 3600.f)), FText::AsNumber(FMath::FloorToInt32(FMath::Fmod(Played, 3600.f) / 60.f))))
		.Note([this]() { return Note; })
		.Entries(E)
		.OnBack([this]() { Back(); });
}

TSharedRef<SWidget> AOCHUD::MissionsPage()
{
	TArray<FOCMenuEntry> E;
	UOCMissionSubsystem* Missions = GetWorld()->GetSubsystem<UOCMissionSubsystem>();
	if (Missions)
	{
		const TArray<UOCMissionData*> Available = Missions->GetAvailableMissions();
		for (UOCMissionData* M : Missions->GetCampaign())
		{
			const bool bDone = Missions->IsCompleted(M);
			const bool bOpen = Available.Contains(M);
			const FText Label = FText::FromString(FString::Printf(TEXT("%2d  %s   %s"), M->StoryIndex, *M->DisplayName.ToString(),
				bDone ? TEXT("- done") : bOpen ? TEXT("- go (sets a waypoint)") : TEXT("")));
			E.Add(FOCMenuEntry::Button(Label, [this, M]()
			{
				if (UOCWaypointSubsystem* Way = GetWorld()->GetSubsystem<UOCWaypointSubsystem>())
				{
					Way->SetWaypoint(M->StartLocation);
				}
				CloseMenus();
			}, bOpen));
		}
	}
	E.Add(FOCMenuEntry::Button(LOCTEXT("BackM", "Back"), [this]() { Back(); }));
	return SNew(SOCMenu)
		.Title(LOCTEXT("MissionsTitle", "MISSIONS"))
		.Subtitle(LOCTEXT("MissionsSub", "The story of the Castrovanni fire, in order. Gold rings on the map mark where each begins."))
		.Entries(E)
		.OnBack([this]() { Back(); });
}

TSharedRef<SWidget> AOCHUD::SlotsPage(bool bSave)
{
	UOCSaveSubsystem* Saves = GetGameInstance()->GetSubsystem<UOCSaveSubsystem>();
	TArray<FOCMenuEntry> E;
	TArray<FString> Slots = UOCSaveSubsystem::ManualSlots();
	if (!bSave)
	{
		Slots.Insert(UOCSaveSubsystem::AutosaveSlot, 0);
	}
	const FText Blocked = bSave && Saves ? Saves->CanSave(GetWorld()) : FText::GetEmpty();
	for (const FString& Slot : Slots)
	{
		const bool bHas = Saves && Saves->HasSave(Slot);
		const FText Label = FText::FromString(FString::Printf(TEXT("%s:  %s"), *Slot, Saves ? *Saves->DescribeSlot(Slot) : TEXT("")));
		E.Add(FOCMenuEntry::Button(Label, [this, Slot, bSave]()
		{
			UOCSaveSubsystem* S = GetGameInstance()->GetSubsystem<UOCSaveSubsystem>();
			if (!S)
			{
				return;
			}
			if (bSave)
			{
				Note = S->Save(GetWorld(), Slot) ? LOCTEXT("Saved", "Saved.") : LOCTEXT("SaveFailed", "Could not save.");
				ShowTop();
				return;
			}
			FText Error;
			if (S->Load(GetWorld(), Slot, Error))
			{
				CloseMenus();
			}
			else
			{
				Note = Error;
				ShowTop();
			}
		}, bSave ? Blocked.IsEmpty() : bHas));
	}
	E.Add(FOCMenuEntry::Button(LOCTEXT("BackS", "Back"), [this]() { Back(); }));
	const FText Shown = Note;
	return SNew(SOCMenu)
		.Title(bSave ? LOCTEXT("SaveTitle", "SAVE") : LOCTEXT("LoadTitle", "LOAD"))
		.Subtitle(bSave ? LOCTEXT("SaveSub", "Progress, money, ammo, the hour and your car.") : LOCTEXT("LoadSub", "The autosave is written after every mission."))
		.Note([Blocked, Shown]() { return Shown.IsEmpty() ? Blocked : Shown; })
		.Entries(E)
		.OnBack([this]() { Back(); });
}

TSharedRef<SWidget> AOCHUD::SettingsPage()
{
	UGameUserSettings* GUS = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	TArray<FOCMenuEntry> E;
	E.Add(FOCMenuEntry::Option([GUS]()
	{
		return FText::Format(LOCTEXT("Quality", "Graphics quality:  {0}"), FText::FromString(OCScreens::QualityName(GUS ? GUS->GetOverallScalabilityLevel() : 1)));
	}, [GUS](int32 Dir)
	{
		if (!GUS) return;
		const int32 Q = (FMath::Max(0, GUS->GetOverallScalabilityLevel()) + Dir + 4) % 4;
		GUS->SetOverallScalabilityLevel(Q);
		GUS->ApplySettings(false);
		GUS->SaveSettings();
	}));
	E.Add(FOCMenuEntry::Option([GUS]()
	{
		const float Cap = GUS ? GUS->GetFrameRateLimit() : 60.f;
		return FText::Format(LOCTEXT("Cap", "Frame rate limit:  {0}"), Cap <= 0.f ? LOCTEXT("Unlimited", "none") : FText::AsNumber(FMath::RoundToInt32(Cap)));
	}, [GUS](int32 Dir)
	{
		if (!GUS) return;
		static const float Caps[] = { 30.f, 60.f, 90.f, 120.f, 0.f };
		int32 I = 1;
		for (int32 i = 0; i < 5; ++i) { if (FMath::IsNearlyEqual(Caps[i], GUS->GetFrameRateLimit())) I = i; }
		GUS->SetFrameRateLimit(Caps[(I + Dir + 5) % 5]);
		GUS->ApplySettings(false);
		GUS->SaveSettings();
	}));
	E.Add(FOCMenuEntry::Option([GUS]()
	{
		return FText::Format(LOCTEXT("VSync", "VSync:  {0}"), GUS && GUS->IsVSyncEnabled() ? LOCTEXT("On", "on") : LOCTEXT("Off", "off"));
	}, [GUS](int32)
	{
		if (!GUS) return;
		GUS->SetVSyncEnabled(!GUS->IsVSyncEnabled());
		GUS->ApplySettings(false);
		GUS->SaveSettings();
	}));
	E.Add(FOCMenuEntry::Option([GUS]()
	{
		return FText::Format(LOCTEXT("ResScale", "Resolution scale:  {0}%"), FText::AsNumber(GUS ? FMath::RoundToInt32(GUS->GetResolutionScaleNormalized() * 100.f) : 100));
	}, [GUS](int32 Dir)
	{
		if (!GUS) return;
		GUS->SetResolutionScaleNormalized(FMath::Clamp(GUS->GetResolutionScaleNormalized() + 0.1f * Dir, 0.f, 1.f));
		GUS->ApplySettings(false);
		GUS->SaveSettings();
	}));
	E.Add(FOCMenuEntry::Option([]()
	{
		return FText::Format(LOCTEXT("Sens", "Look sensitivity:  {0}"), FText::AsNumber(OCSettings::Get().LookSensitivity, &FNumberFormattingOptions::DefaultNoGrouping()));
	}, [](int32 Dir)
	{
		OCSettings::FValues V = OCSettings::Get();
		V.LookSensitivity = FMath::Clamp(FMath::RoundToFloat((V.LookSensitivity + 0.25f * Dir) * 4.f) / 4.f, 0.25f, 3.f);
		OCSettings::Set(V);
	}));
	E.Add(FOCMenuEntry::Option([]()
	{
		return FText::Format(LOCTEXT("Invert", "Invert look up/down:  {0}"), OCSettings::Get().bInvertY ? LOCTEXT("Yes", "yes") : LOCTEXT("No", "no"));
	}, [](int32)
	{
		OCSettings::FValues V = OCSettings::Get();
		V.bInvertY = !V.bInvertY;
		OCSettings::Set(V);
	}));
	E.Add(FOCMenuEntry::Option([]()
	{
		return FText::Format(LOCTEXT("Volume", "Volume:  {0}%"), FText::AsNumber(FMath::RoundToInt32(OCSettings::Get().Volume * 100.f)));
	}, [](int32 Dir)
	{
		OCSettings::FValues V = OCSettings::Get();
		V.Volume = FMath::Clamp(V.Volume + 0.1f * Dir, 0.f, 1.f);
		OCSettings::Set(V);
	}));
	E.Add(FOCMenuEntry::Button(LOCTEXT("BackSet", "Back"), [this]() { Back(); }));
	return SNew(SOCMenu)
		.Title(LOCTEXT("SettingsTitle", "SETTINGS"))
		.Subtitle(LOCTEXT("SettingsSub", "Changes apply at once and are kept."))
		.Entries(E)
		.bFullScreen(bTitle)
		.OnBack([this]() { Back(); });
}

TSharedRef<SWidget> AOCHUD::MapPage()
{
	return SNew(SOCMapScreen).World(GetWorld()).OnBack([this]() { Back(); });
}

TSharedRef<SWidget> AOCHUD::ConfirmPage(const FText& Question, TFunction<void()> Yes)
{
	TArray<FOCMenuEntry> E;
	E.Add(FOCMenuEntry::Button(LOCTEXT("No", "No"), [this]() { Back(); }));
	E.Add(FOCMenuEntry::Button(LOCTEXT("YesC", "Yes"), [Yes]() { Yes(); }));
	return SNew(SOCMenu)
		.Title(LOCTEXT("Sure", "SURE?"))
		.Subtitle(Question)
		.Entries(E)
		.bFullScreen(bTitle)
		.OnBack([this]() { Back(); });
}

#undef LOCTEXT_NAMESPACE
