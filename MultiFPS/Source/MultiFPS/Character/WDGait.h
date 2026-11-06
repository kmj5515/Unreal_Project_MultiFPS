// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UAnimSequence;

/**
 * 이동 클립을 발 디딤으로 맞춘다. 클립마다 왼발이 앞에 오는 시점 · 한 클립 안의 걸음 수가 달라,
 * 클립 길이 비율로 같은 위상을 샘플하면 섞을 때(방향 · 걷기↔달리기) 한쪽은 왼발, 한쪽은 오른발을 디딘다.
 * 위상은 걸음 주기 기준: 0 = 왼발 디딤(싱크 마커 L), 0.5 = 오른발 디딤(R), 1 = 다음 왼발.
 * 마커가 없는 클립은 클립 전체를 한 주기로 본다(Tools/Animation/add_foot_sync_markers.py로 넣음).
 */
namespace WDGait
{
	struct FCycle
	{
		/** 루트 모션 속도, cm/s. */
		float Speed = 0.f;
		/** 한 걸음 주기 동안 루트가 가는 거리, cm. */
		float Length = 0.f;
	};

	/** 루트 모션으로 잰 속도와 주기 거리. 루트 모션이 없으면 DefaultSpeed로 가정. 게임 스레드 전용(루트 모션 추출). */
	FCycle Measure(const UAnimSequence* Clip, float DefaultSpeed);

	/** 걸음 위상 Phase(0~1)에 해당하는 클립 시간. */
	float ClipTime(const UAnimSequence& Clip, float Phase);
}
