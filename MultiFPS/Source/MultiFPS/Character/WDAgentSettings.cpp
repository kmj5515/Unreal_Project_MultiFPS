// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDAgentSettings.h"
#include "Character/WDAgentDefinition.h"
#include "MultiFPS.h"

UWDAgentSettings::UWDAgentSettings()
{
	for (const TCHAR* AgentName : { TEXT("Entry"), TEXT("Strategist"), TEXT("Guardian") })
	{
		Agents.Emplace(FSoftObjectPath(FString::Printf(TEXT("/Game/Data/Agents/DA_Agent_%s.DA_Agent_%s"), AgentName, AgentName)));
	}
	DefaultAgent = TSoftObjectPtr<UWDAgentDefinition>(FSoftObjectPath(TEXT("/Game/Data/Agents/DA_Agent_Strategist.DA_Agent_Strategist")));
}

TArray<const UWDAgentDefinition*> UWDAgentSettings::LoadAgents() const
{
	TArray<const UWDAgentDefinition*> Loaded;
	for (const TSoftObjectPtr<UWDAgentDefinition>& Agent : Agents)
	{
		if (const UWDAgentDefinition* Definition = Agent.LoadSynchronous())
		{
			Loaded.AddUnique(Definition);
		}
		else
		{
			UE_LOGF(LogMultiFPS, Warning, "Agent %ls not found", *Agent.ToString());
		}
	}
	return Loaded;
}
