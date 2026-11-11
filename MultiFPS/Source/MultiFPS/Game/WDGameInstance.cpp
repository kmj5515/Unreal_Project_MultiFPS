// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDGameInstance.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "MultiFPS.h"
#include "Settings/WDGameUserSettings.h"

#define LOCTEXT_NAMESPACE "WDGameInstance"

void UWDGameInstance::Init()
{
	Super::Init();

	if (GEngine)
	{
		GEngine->OnNetworkFailure().AddUObject(this, &ThisClass::HandleNetworkFailure);
		GEngine->OnTravelFailure().AddUObject(this, &ThisClass::HandleTravelFailure);
	}

	// 에디터 PIE는 에디터 설정을 함께 쓰므로 건드리지 않는다
	if (!GIsEditor && !IsDedicatedServerInstance() && !IsRunningCommandlet())
	{
		if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
		{
			Settings->RunAutoDetectIfNeeded();
		}
	}
}

void UWDGameInstance::Shutdown()
{
	if (GEngine)
	{
		GEngine->OnNetworkFailure().RemoveAll(this);
		GEngine->OnTravelFailure().RemoveAll(this);
	}

	Super::Shutdown();
}

FText UWDGameInstance::TakeLastError()
{
	FText Error = LastError;
	LastError = FText::GetEmpty();
	return Error;
}

bool UWDGameInstance::IsOwnFailure(const UWorld* World, const UNetDriver* NetDriver) const
{
	if (World)
	{
		return World->GetGameInstance() == this;
	}
	// 자기 월드가 생기기 전에 실패한 접속: 대기 중인 월드와 맞춘다
	const FWorldContext* Context = GetWorldContext();
	return Context && Context->PendingNetGame && NetDriver && Context->PendingNetGame->NetDriver == NetDriver;
}

void UWDGameInstance::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	if (!IsOwnFailure(World, NetDriver))
	{
		return;
	}
	// 엔진이 만든 문구라 이유 자체는 번역하지 않는다
	UE_LOGF(LogMultiFPS, Warning, "Network failure %ls: %ls", ENetworkFailure::ToString(FailureType), *ErrorString);
	LastError = FText::Format(LOCTEXT("Disconnected", "Disconnected: {0}"), FText::AsCultureInvariant(ErrorString));
}

void UWDGameInstance::HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString)
{
	if (!IsOwnFailure(World, nullptr))
	{
		return;
	}
	UE_LOGF(LogMultiFPS, Warning, "Travel failure %ls: %ls", ETravelFailure::ToString(FailureType), *ErrorString);
	LastError = FText::Format(LOCTEXT("TravelFailed", "Could not connect: {0}"), FText::AsCultureInvariant(ErrorString));
}

#undef LOCTEXT_NAMESPACE
