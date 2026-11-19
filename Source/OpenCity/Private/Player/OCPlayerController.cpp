#include "Player/OCPlayerController.h"

#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Components/InputComponent.h"
#include "UI/OCHUD.h"

void AOCPlayerController::OnPossess(APawn* InPawn)
{
	// Start each pawn from a clean slate; the pawn adds its contexts in PawnClientRestart.
	if (ULocalPlayer* LP = GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			Subsystem->ClearAllMappings();
		}
	}
	Super::OnPossess(InPawn);
}

void AOCPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (!InputComponent)
	{
		return;
	}
	for (const FKey& Key : { EKeys::Escape, EKeys::P, EKeys::Gamepad_Special_Right })
	{
		InputComponent->BindKey(Key, IE_Pressed, this, &AOCPlayerController::HandlePause).bExecuteWhenPaused = true;
	}
	for (const FKey& Key : { EKeys::M, EKeys::Gamepad_Special_Left })
	{
		InputComponent->BindKey(Key, IE_Pressed, this, &AOCPlayerController::HandleMap).bExecuteWhenPaused = true;
	}
}

void AOCPlayerController::HandlePause()
{
	if (AOCHUD* Hud = Cast<AOCHUD>(GetHUD()))
	{
		Hud->TogglePause();
	}
}

void AOCPlayerController::HandleMap()
{
	if (AOCHUD* Hud = Cast<AOCHUD>(GetHUD()))
	{
		Hud->ToggleMap();
	}
}
