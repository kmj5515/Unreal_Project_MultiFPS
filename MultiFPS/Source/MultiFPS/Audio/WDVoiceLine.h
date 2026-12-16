// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WDVoiceLine.generated.h"

class USoundBase;

/** 요원이 하는 대사 한 줄: 목소리와 같은 내용의 자막. */
USTRUCT(BlueprintType)
struct FWDVoiceLine
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Voice")
	TObjectPtr<USoundBase> Sound;

	/** 나 · 팀원(궁극기는 모두) 화면 아래에 말한 사람 이름과 함께 보인다. 비우면 자막 없음. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Voice")
	FText Subtitle;
};

/** 자막 한 줄을 HUD에 띄우는 로컬 이벤트 내용(AWDPlayerController::OnVoiceSubtitle). */
struct FWDVoiceSubtitle
{
	FString SpeakerName;
	FText AgentName;
	int32 SpeakerTeam = INDEX_NONE;
	FText Text;
	/** 목소리 길이. 자막은 이보다 조금 더 남는다. */
	float Duration = 0.f;
};
