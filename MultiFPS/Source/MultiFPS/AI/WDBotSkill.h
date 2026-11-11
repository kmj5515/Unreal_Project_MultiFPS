// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WDBotSkill.generated.h"

/** 봇 난이도. 로비에서 방장이 고르고 매치 URL 옵션 BotSkill로 넘어간다(WDBotSkill::Option). */
UENUM()
enum class EWDBotSkill : uint8
{
	Easy,
	Normal,
	Hard,
	Expert,
};

/** 난이도 한 단계의 수치 묶음. 반응 · 조준 · 전술 사용. 뜻은 AWDBotController의 같은 이름 값. */
USTRUCT()
struct FWDBotSkillLevel
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Reaction", meta = (ClampMin = "0", Units = "s"))
	float ReactionTime = 0.3f;

	UPROPERTY(EditAnywhere, Category = "Aim", meta = (ClampMin = "1", Units = "deg/s"))
	float MaxTurnRate = 540.f;

	/** 새 목표를 겨눌 때 조준이 흔들리는 원뿔 반각과, 오래 쏜 뒤 좁아진 반각. */
	UPROPERTY(EditAnywhere, Category = "Aim", meta = (ClampMin = "0", Units = "deg"))
	float AimErrorAngle = 2.5f;

	UPROPERTY(EditAnywhere, Category = "Aim", meta = (ClampMin = "0", Units = "deg"))
	float SettledAimErrorAngle = 0.6f;

	UPROPERTY(EditAnywhere, Category = "Aim", meta = (ClampMin = "0", ClampMax = "1"))
	float HeadAimChance = 0.35f;

	/** 능력 사이 최소 간격. 길수록 능력을 덜 쓴다. */
	UPROPERTY(EditAnywhere, Category = "Tactics", meta = (ClampMin = "0", Units = "s"))
	float AbilityPause = 4.f;

	/**
	 * 분대 전술: 모였다 진입 · 페이크, 지원 이동 · 지점 바꾸기, 본 적 알리기, 사람 핑 따르기.
	 * 끄면 봇은 바로 돌격하고 각자 본 것만 안다(폭탄 줍기 · 설치 뒤 자리 · 해체 엄호 같은 기본 역할은 남음).
	 */
	UPROPERTY(EditAnywhere, Category = "Tactics")
	bool bTeamTactics = true;
};

/** 난이도별 수치. 프로젝트 세팅 > Game > MultiFPS Bots, DefaultGame.ini에 저장. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "MultiFPS Bots"))
class MULTIFPS_API UWDBotSkillSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UWDBotSkillSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** Skill의 수치. 없으면 기본값(보통). */
	const FWDBotSkillLevel& GetLevel(EWDBotSkill Skill) const;

	UPROPERTY(Config, EditAnywhere, Category = "Bots")
	TMap<EWDBotSkill, FWDBotSkillLevel> Levels;

	/** URL에 난이도가 없을 때(에디터에서 바로 플레이 등). */
	UPROPERTY(Config, EditAnywhere, Category = "Bots")
	EWDBotSkill DefaultSkill = EWDBotSkill::Normal;
};

namespace WDBotSkill
{
	inline const TCHAR* Option = TEXT("BotSkill");
	constexpr int32 Num = 4;

	MULTIFPS_API const TCHAR* ToOptionValue(EWDBotSkill Skill);
	/** 모르는 값이나 빈 값이면 Fallback. */
	MULTIFPS_API EWDBotSkill Parse(const FString& Value, EWDBotSkill Fallback);
	MULTIFPS_API FText GetDisplayName(EWDBotSkill Skill);
}
