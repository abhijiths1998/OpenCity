#include "Game/OCEconomySubsystem.h"

#include "OCLog.h"

void UOCEconomySubsystem::Earn(int64 Amount, const TCHAR* Why)
{
	if (Amount <= 0) return;
	Wallet.Earn(Amount);
	UE_LOG(LogOpenCity, Log, TEXT("Economy: +%lld (%s) = %lld"), Amount, Why, Wallet.Money);
	OnMoneyChanged.Broadcast(Wallet.Money, Amount);
}

bool UOCEconomySubsystem::Pay(int64 Amount, const TCHAR* Why)
{
	if (!Wallet.Pay(Amount)) return false;
	UE_LOG(LogOpenCity, Log, TEXT("Economy: -%lld (%s) = %lld"), Amount, Why, Wallet.Money);
	OnMoneyChanged.Broadcast(Wallet.Money, -Amount);
	return true;
}

void UOCEconomySubsystem::Spend(int64 Amount, const TCHAR* Why)
{
	const int64 Taken = Wallet.Take(Amount);
	if (Taken > 0)
	{
		UE_LOG(LogOpenCity, Log, TEXT("Economy: -%lld (%s) = %lld"), Taken, Why, Wallet.Money);
		OnMoneyChanged.Broadcast(Wallet.Money, -Taken);
	}
}

void UOCEconomySubsystem::SetWallet(const FOCWallet& In)
{
	const int64 Delta = In.Money - Wallet.Money;
	Wallet = In;
	OnMoneyChanged.Broadcast(Wallet.Money, Delta);
}
