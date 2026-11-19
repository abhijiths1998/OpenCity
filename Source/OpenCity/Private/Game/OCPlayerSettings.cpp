#include "Game/OCPlayerSettings.h"

#include "AudioDevice.h"
#include "Engine/Engine.h"
#include "Misc/ConfigCacheIni.h"

namespace OCSettings
{
	namespace
	{
		const TCHAR* Section = TEXT("OpenCity.Player");
		FValues Values;
		bool bLoaded = false;
	}

	const FValues& Get()
	{
		if (!bLoaded && GConfig)
		{
			bLoaded = true;
			GConfig->GetFloat(Section, TEXT("LookSensitivity"), Values.LookSensitivity, GGameUserSettingsIni);
			GConfig->GetBool(Section, TEXT("InvertY"), Values.bInvertY, GGameUserSettingsIni);
			GConfig->GetFloat(Section, TEXT("Volume"), Values.Volume, GGameUserSettingsIni);
			Values.LookSensitivity = FMath::Clamp(Values.LookSensitivity, 0.25f, 3.f);
			Values.Volume = FMath::Clamp(Values.Volume, 0.f, 1.f);
		}
		return Values;
	}

	void Set(const FValues& In)
	{
		Values = In;
		bLoaded = true;
		if (GConfig)
		{
			GConfig->SetFloat(Section, TEXT("LookSensitivity"), Values.LookSensitivity, GGameUserSettingsIni);
			GConfig->SetBool(Section, TEXT("InvertY"), Values.bInvertY, GGameUserSettingsIni);
			GConfig->SetFloat(Section, TEXT("Volume"), Values.Volume, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		Apply();
	}

	void Apply()
	{
		if (GEngine)
		{
			if (FAudioDevice* Audio = GEngine->GetMainAudioDeviceRaw())
			{
				Audio->SetTransientPrimaryVolume(Get().Volume);
			}
		}
	}
}
