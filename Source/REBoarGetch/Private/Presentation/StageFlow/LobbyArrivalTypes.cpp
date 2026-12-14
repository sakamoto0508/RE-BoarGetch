#include "Presentation/StageFlow/LobbyArrivalTypes.h"

#include "Kismet/GameplayStatics.h"

FString BoarLobbyArrival::MakeTravelOptions(ELobbyArrivalSource Source)
{
	switch (Source)
	{
	case ELobbyArrivalSource::Title:
		return FString::Printf(TEXT("%s=%s"), TravelOptionKey, TitleOptionValue);
	case ELobbyArrivalSource::Stage:
		return FString::Printf(TEXT("%s=%s"), TravelOptionKey, StageOptionValue);
	default:
		return FString();
	}
}

ELobbyArrivalSource BoarLobbyArrival::ParseTravelOptions(const FString& Options)
{
	const FString Value = UGameplayStatics::ParseOption(Options, TravelOptionKey);
	if (Value.Equals(TitleOptionValue, ESearchCase::IgnoreCase))
		return ELobbyArrivalSource::Title;
	if (Value.Equals(StageOptionValue, ESearchCase::IgnoreCase))
		return ELobbyArrivalSource::Stage;
	return ELobbyArrivalSource::None;
}
