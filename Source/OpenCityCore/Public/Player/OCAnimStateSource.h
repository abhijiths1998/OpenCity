#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "OCAnimStateSource.generated.h"

/** Lets a non-player character (combatants, story NPCs) tell the shared anim instance it is aiming. */
UINTERFACE(MinimalAPI)
class UOCAnimStateSource : public UInterface
{
	GENERATED_BODY()
};

class OPENCITYCORE_API IOCAnimStateSource
{
	GENERATED_BODY()

public:
	virtual bool IsAimingForAnim() const = 0;
};
