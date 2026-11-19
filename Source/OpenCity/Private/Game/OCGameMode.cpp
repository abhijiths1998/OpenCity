#include "Game/OCGameMode.h"

#include "Player/OCPlayerController.h"
#include "UI/OCHUD.h"

AOCGameMode::AOCGameMode()
{
	PlayerControllerClass = AOCPlayerController::StaticClass();
	HUDClass = AOCHUD::StaticClass();
}
