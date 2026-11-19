#pragma once

#include "CoreMinimal.h"

/** The player's money (M10). Pure, unit-tested (OpenCity.Core.Economy.Wallet). Whole euros, never negative. */
struct FOCWallet
{
	int64 Money = 0;
	int64 TotalEarned = 0;

	void Earn(int64 Amount)
	{
		if (Amount <= 0) return;
		Money += Amount;
		TotalEarned += Amount;
	}

	bool CanAfford(int64 Amount) const { return Amount <= Money; }

	/** Pay Amount if affordable; returns whether it was paid. */
	bool Pay(int64 Amount)
	{
		if (Amount < 0 || !CanAfford(Amount)) return false;
		Money -= Amount;
		return true;
	}

	/** Take up to Amount (fines, hospital bills): returns what was actually taken. */
	int64 Take(int64 Amount)
	{
		const int64 Taken = FMath::Clamp<int64>(Amount, 0, Money);
		Money -= Taken;
		return Taken;
	}
};
