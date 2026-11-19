#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "OCHUD.generated.h"

class SOCHud;
class SWidget;
class SBox;

/**
 * The game's screens (M9): the in-game HUD, the title menu, the pause menu (map, missions, save,
 * load, settings) and the full map. Built in Slate from C++, original design (OCUIStyle). A menu
 * pauses the game and takes keyboard/gamepad focus; Back walks up the page stack. The title menu
 * shows on launch unless the run is scripted (-ocdevscript, -nomenu).
 */
UCLASS()
class OPENCITY_API AOCHUD : public AHUD
{
	GENERATED_BODY()

public:
	void OpenTitle();
	/** Escape / Start: open the pause menu, or step back / close if a menu is open. */
	void TogglePause();
	/** M / Back: open the map (or close it). */
	void ToggleMap();
	void CloseMenus();
	bool IsMenuOpen() const { return !Pages.IsEmpty(); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	using FPageBuilder = TFunction<TSharedRef<SWidget>()>;
	void Push(FPageBuilder Page);
	void Back();
	void ShowTop();
	void SetPaused(bool bPaused);

	TSharedRef<SWidget> TitlePage();
	TSharedRef<SWidget> PausePage();
	TSharedRef<SWidget> MissionsPage();
	TSharedRef<SWidget> SlotsPage(bool bSave);
	TSharedRef<SWidget> SettingsPage();
	TSharedRef<SWidget> MapPage();
	TSharedRef<SWidget> ConfirmPage(const FText& Question, TFunction<void()> Yes);

	TSharedPtr<SOCHud> Hud;
	TSharedPtr<SBox> MenuHost;
	TSharedPtr<SWidget> HudRoot;
	TSharedPtr<SWidget> MenuRoot;
	TArray<FPageBuilder> Pages;
	FText Note;
	bool bTitle = false;
};
