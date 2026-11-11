// Copyright Epic Games, Inc. All Rights Reserved.

#include "AI/WDBotSkill.h"

#define LOCTEXT_NAMESPACE "WDBotSkill"

UWDBotSkillSettings::UWDBotSkillSettings()
{
	// 보통은 봇의 원래 수치. 쉬움은 늦게 반응하고 넓게 흔들리며 전술 없이 돌격한다
	FWDBotSkillLevel Easy;
	Easy.ReactionTime = 0.55f;
	Easy.MaxTurnRate = 300.f;
	Easy.AimErrorAngle = 5.f;
	Easy.SettledAimErrorAngle = 1.6f;
	Easy.HeadAimChance = 0.1f;
	Easy.AbilityPause = 10.f;
	Easy.bTeamTactics = false;

	FWDBotSkillLevel Hard;
	Hard.ReactionTime = 0.22f;
	Hard.MaxTurnRate = 720.f;
	Hard.AimErrorAngle = 1.8f;
	Hard.SettledAimErrorAngle = 0.4f;
	Hard.HeadAimChance = 0.5f;
	Hard.AbilityPause = 3.f;

	FWDBotSkillLevel Expert;
	Expert.ReactionTime = 0.16f;
	Expert.MaxTurnRate = 900.f;
	Expert.AimErrorAngle = 1.2f;
	Expert.SettledAimErrorAngle = 0.25f;
	Expert.HeadAimChance = 0.65f;
	Expert.AbilityPause = 2.5f;

	Levels.Add(EWDBotSkill::Easy, Easy);
	Levels.Add(EWDBotSkill::Normal, FWDBotSkillLevel());
	Levels.Add(EWDBotSkill::Hard, Hard);
	Levels.Add(EWDBotSkill::Expert, Expert);
}

const FWDBotSkillLevel& UWDBotSkillSettings::GetLevel(EWDBotSkill Skill) const
{
	static const FWDBotSkillLevel Fallback;
	const FWDBotSkillLevel* Level = Levels.Find(Skill);
	return Level ? *Level : Fallback;
}

namespace WDBotSkill
{
	const TCHAR* ToOptionValue(EWDBotSkill Skill)
	{
		switch (Skill)
		{
		case EWDBotSkill::Easy:
			return TEXT("Easy");
		case EWDBotSkill::Hard:
			return TEXT("Hard");
		case EWDBotSkill::Expert:
			return TEXT("Expert");
		default:
			return TEXT("Normal");
		}
	}

	EWDBotSkill Parse(const FString& Value, EWDBotSkill Fallback)
	{
		for (int32 Index = 0; Index < Num; ++Index)
		{
			const EWDBotSkill Skill = static_cast<EWDBotSkill>(Index);
			if (Value == ToOptionValue(Skill))
			{
				return Skill;
			}
		}
		return Fallback;
	}

	FText GetDisplayName(EWDBotSkill Skill)
	{
		switch (Skill)
		{
		case EWDBotSkill::Easy:
			return LOCTEXT("Easy", "Easy");
		case EWDBotSkill::Hard:
			return LOCTEXT("Hard", "Hard");
		case EWDBotSkill::Expert:
			return LOCTEXT("Expert", "Expert");
		default:
			return LOCTEXT("Normal", "Normal");
		}
	}
}

#undef LOCTEXT_NAMESPACE
