// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDWeaponShowcase.generated.h"

class AWDCharacter;
class AWDWeapon;
class UWDWeaponCatalog;

/**
 * 개발용 무기 진열대: 시작하면 카탈로그의 무기마다 캐릭터를 하나씩 세워 그 무기를 들린다(손 모양 확인용).
 * 액터의 오른쪽(+Y)으로 Spacing 간격으로 줄 서서 앞(+X)을 보고, 머리 위에 무기 이름이 뜬다.
 * 컨트롤러가 없어 움직이지 않고 시점 피치 0으로 든다. 서버(또는 단독)에서만 세운다.
 */
UCLASS()
class MULTIFPS_API AWDWeaponShowcase : public AActor
{
	GENERATED_BODY()

public:
	AWDWeaponShowcase();

protected:
	virtual void BeginPlay() override;

	/** 몸 메시 · 클립이 설정된 캐릭터 BP. */
	UPROPERTY(EditAnywhere, Category = "Showcase")
	TSubclassOf<AWDCharacter> CharacterClass;

	UPROPERTY(EditAnywhere, Category = "Showcase")
	TSoftObjectPtr<UWDWeaponCatalog> WeaponCatalog;

	/** 카탈로그 뒤에 이어 세울 무기(카탈로그에 없는 칼 · 권총 등). */
	UPROPERTY(EditAnywhere, Category = "Showcase")
	TArray<TSubclassOf<AWDWeapon>> ExtraWeapons;

	UPROPERTY(EditAnywhere, Category = "Showcase", meta = (Units = "cm", ClampMin = "50"))
	float Spacing = 200.f;

private:
	void SpawnHolder(TSubclassOf<AWDWeapon> WeaponClass, int32 Index);
};
