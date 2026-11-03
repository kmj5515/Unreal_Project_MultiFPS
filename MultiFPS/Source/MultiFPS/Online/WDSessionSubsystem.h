// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Game/WDMatchMode.h"
#include "WDSessionSubsystem.generated.h"

class FOnlineSessionSearch;

/** FindGames가 찾은 게임. */
struct FWDFoundGame
{
	FString HostName;
	int32 Players = 0;
	int32 MaxPlayers = 0;
	EWDMatchMode Mode = EWDMatchMode::Bots;

	bool IsFull() const { return Players >= MaxPlayers; }
};

DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnGamesFound, bool /*bSucceeded*/);
DECLARE_MULTICAST_DELEGATE(FWDOnJoinGameFailed);

/**
 * 온라인 서브시스템 세션(OnlineSubsystemNull, LAN)을 통한 로컬 네트워크 게임. 로비는 열려 있고 가득 차지
 * 않은 동안 스스로를 알리고(AWDLobbyGameMode) 시작한 매치 동안은 숨는다. 메인 메뉴가 이를 검색해
 * 접속하며, 열릴 때 있던 세션에서 나간다. 주소로 접속하는 방법은 이것과 상관없이 계속 되며 진행 중인
 * 매치도 포함한다.
 */
UCLASS()
class MULTIFPS_API UWDSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UWDSessionSubsystem* Get(const UObject* WorldContextObject);

	/** 서버: 이 게임을 알린다. 이미 알리고 있으면 하지 않는다. Mode는 매칭이 같은 모드의 로비를 고르는 데 쓴다. */
	void AdvertiseGame(int32 MaxPlayers, EWDMatchMode Mode);

	/** 이 게임이 호스트하거나 접속한 세션이 있으면 나간다. */
	void LeaveGame();

	/** 로컬 네트워크를 검색한다. 끝나면 OnGamesFound가 알린다. */
	void FindGames();
	bool IsSearching() const { return bSearching; }
	const TArray<FWDFoundGame>& GetFoundGames() const { return FoundGames; }
	FWDOnGamesFound OnGamesFound;

	/** Index의 찾은 게임에 접속해 이동한다. 실패하면 OnJoinGameFailed. */
	bool JoinGame(int32 Index);
	FWDOnJoinGameFailed OnJoinGameFailed;

private:
	void HandleFindComplete(bool bSucceeded);
	void JoinFound(int32 Index);

	TSharedPtr<FOnlineSessionSearch> Search;
	TArray<FWDFoundGame> FoundGames;
	FDelegateHandle FindHandle;
	FDelegateHandle JoinHandle;
	bool bSearching = false;
};
