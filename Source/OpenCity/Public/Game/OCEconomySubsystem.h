#pragma once

#include "CoreMinimal.h"
#include "Economy/OCWallet.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "OCEconomySubsystem.generated.h"

DECLARE_MULTICAST_DELEGATE_TwoParams(FOCOnMoneyChanged, int64 /*Money*/, int64 /*Delta*/);

/** The player's money across maps (M10): mission rewards, fines, hospital bills, the garage. Saved by UOCSaveSubsystem. */
UCLASS()
class OPENCITY_API UOCEconomySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	int64 GetMoney() const { return Wallet.Money; }
	int64 GetTotalEarned() const { return Wallet.TotalEarned; }

	void Earn(int64 Amount, const TCHAR* Why);
	/** Pay if affordable (shops). */
	bool Pay(int64 Amount, const TCHAR* Why);
	/** Take up to Amount (fines, bills). */
	void Spend(int64 Amount, const TCHAR* Why);

	/** Save/load. */
	const FOCWallet& GetWallet() const { return Wallet; }
	void SetWallet(const FOCWallet& In);

	FOCOnMoneyChanged OnMoneyChanged;

private:
	FOCWallet Wallet;
};
