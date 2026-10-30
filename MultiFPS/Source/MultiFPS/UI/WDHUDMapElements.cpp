// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDHUDMapElements.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/PlayerCameraManager.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "Character/WDFirstPersonAnimComponent.h"
#include "Comms/WDChatComponent.h"
#include "Comms/WDPingComponent.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CapsuleComponent.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/FontMeasure.h"
#include "Game/WDBomb.h"
#include "Game/WDBombSite.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/WDGameState.h"
#include "GameFramework/GameMode.h"
#include "GameplayEffectTypes.h"
#include "Input/WDInputConfig.h"
#include "Input/WDInputHelpers.h"
#include "InputAction.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "Rendering/DrawElements.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"
#include "Settings/WDGameUserSettings.h"
#include "Styling/CoreStyle.h"
#include "UI/WDUIStyle.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"

#define LOCTEXT_NAMESPACE "WDHUD"

namespace WDHUD
{
	/** 로컬 팀의 핑. 보관할 컨트롤러가 없으면 null. */
	const UWDPingComponent* GetPings(const APlayerController* Controller)
	{
		const AWDPlayerController* WDController = Cast<AWDPlayerController>(Controller);
		return WDController ? WDController->GetPingComponent() : nullptr;
	}

	/** 핑은 마지막 1초 동안 페이드한다. */
	float GetPingOpacity(const UWDPingComponent::FShownPing& Shown, double Now)
	{
		return FMath::Clamp(static_cast<float>(Shown.ExpireTime - Now), 0.f, 1.f);
	}
}

// ---- 월드 표시

void UWDWorldMarkersWidget::NativeConstruct()
{
	Super::NativeConstruct();
	UpdateVisibility();
}

void UWDWorldMarkersWidget::BindController(AWDPlayerController& Controller)
{
	Controller.GetPingComponent()->OnPingsChanged.AddUObject(this, &ThisClass::HandlePingsChanged);
	UpdateVisibility();
}

void UWDWorldMarkersWidget::UnbindController(AWDPlayerController& Controller)
{
	Controller.GetPingComponent()->OnPingsChanged.RemoveAll(this);
}

void UWDWorldMarkersWidget::OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState)
{
	UpdateVisibility();
}

void UWDWorldMarkersWidget::OnLocalTeamChanged()
{
	UpdateVisibility();
}

void UWDWorldMarkersWidget::HandlePingsChanged()
{
	UpdateVisibility();
}

void UWDWorldMarkersWidget::UpdateVisibility()
{
	const UWDPingComponent* Pings = WDHUD::GetPings(GetOwningPlayer());
	const bool bAnyPing = Pings && !Pings->GetPings().IsEmpty();
	const bool bOnTeam = GetLocalTeam() != INDEX_NONE;
	SetVisibility(bAnyPing || bOnTeam ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}

void UWDWorldMarkersWidget::PaintTeammates(const APlayerController& Controller, const FVector& ViewLocation, const FRotator& ViewRotation,
	const FGeometry& Geometry, FSlateWindowElementList& OutDrawElements, int32 LayerId) const
{
	const AWDGameState* WDGameState = GetWDGameState();
	const int32 LocalTeam = GetLocalTeam();
	if (!WDGameState || LocalTeam == INDEX_NONE)
	{
		return;
	}
	// 카메라가 붙은 대상은 제외한다: 플레이어 본인의 병사, 또는 관전 중인 팀원
	const AActor* Viewed = Controller.GetViewTarget();
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 11);
	constexpr float Radius = 5.f;
	for (const APlayerState* Other : WDGameState->PlayerArray)
	{
		const AWDPlayerState* OtherState = Cast<AWDPlayerState>(Other);
		const AWDCharacter* Teammate = OtherState ? Cast<AWDCharacter>(OtherState->GetPawn()) : nullptr;
		if (!Teammate || Teammate->IsDead() || OtherState->GetTeamIndex() != LocalTeam || Teammate == Viewed || Teammate == Controller.GetPawn())
		{
			continue;
		}
		const FVector Head = Teammate->GetActorLocation() + FVector(0.f, 0.f, Teammate->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 25.f);
		FVector2D Projected;
		if (ViewRotation.UnrotateVector(Head - ViewLocation).X <= 0.0
			|| !UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(&Controller, Head, Projected, false))
		{
			continue;
		}
		const FVector2f Point(Projected);
		WDUIStyle::DrawDiamond(OutDrawElements, LayerId, Geometry, Point, Radius, WDUIStyle::Friendly);
		const FText Name = FText::AsCultureInvariant(OtherState->GetPlayerName());
		const float NameHeight = static_cast<float>(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Name, Font).Y);
		WDUIStyle::DrawCenteredText(OutDrawElements, LayerId, Geometry, Name, 11, Point - FVector2f(0.f, Radius + 2.f + NameHeight), WDUIStyle::Friendly);
	}
}

int32 UWDWorldMarkersWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const APlayerController* Controller = GetOwningPlayer();
	if (!Controller)
	{
		return LayerId;
	}
	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector ViewDirection = ViewRotation.Vector();
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const APawn* Pawn = Controller->GetPawn();
	const FVector From = Pawn ? Pawn->GetActorLocation() : ViewLocation;

	PaintTeammates(*Controller, ViewLocation, ViewRotation, AllottedGeometry, OutDrawElements, LayerId);

	// 팀 핑: 위에 찍은 사람, 아래에 가리키는 것과 거리. 가장자리에 걸쳐 화면 안에 유지한다
	if (const UWDPingComponent* Pings = WDHUD::GetPings(Controller))
	{
		const double Now = GetWorldTime();
		for (const UWDPingComponent::FShownPing& Shown : Pings->GetPings())
		{
			FVector MarkerLocation;
			if (!Shown.Ping.GetShownLocation(MarkerLocation))
			{
				continue;
			}

			constexpr float Radius = 10.f;
			FVector2f Center;
			FVector2f EdgeDirection;
			const bool bAtEdge = PlaceMarker(*Controller, ViewLocation, ViewRotation, MarkerLocation, Size, WDUIStyle::HUDMargin + Radius + 20.f, Center, EdgeDirection);
			const float Opacity = WDHUD::GetPingOpacity(Shown, Now);
			FLinearColor Color = WDUIStyle::GetPingColor(Shown.Ping, GetWDPlayerState());
			Color.A *= Opacity;
			WDUIStyle::DrawDiamond(OutDrawElements, LayerId, AllottedGeometry, Center, Radius, Color);
			if (bAtEdge)
			{
				DrawEdgeArrow(OutDrawElements, LayerId, AllottedGeometry, Center, Radius, EdgeDirection, Color);
			}

			if (const AWDPlayerState* Pinger = Shown.Ping.Pinger.Get())
			{
				const FText Name = FText::AsCultureInvariant(Pinger->GetPlayerName());
				const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 11);
				const float NameHeight = static_cast<float>(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Name, Font).Y);
				WDUIStyle::DrawCenteredText(OutDrawElements, LayerId + 1, AllottedGeometry, Name, 11, Center - FVector2f(0.f, Radius + 2.f + NameHeight), Color);
			}
			const FText Distance = WDUIStyle::FormatDistance(FMath::RoundToInt(FVector::Dist(From, MarkerLocation) / 100.f));
			const FText What = WDUIStyle::DescribePing(Shown.Ping.Kind);
			const FText Line = What.IsEmpty() ? Distance : FText::Format(LOCTEXT("PingLine", "{0} {1}"), What, Distance);
			FLinearColor LineColor = WDUIStyle::Text;
			LineColor.A *= Opacity;
			WDUIStyle::DrawCenteredText(OutDrawElements, LayerId + 1, AllottedGeometry, Line, 12, Center + FVector2f(0.f, Radius + 2.f), LineColor);
		}
	}
	return LayerId + 2;
}

bool UWDWorldMarkersWidget::PlaceMarker(const APlayerController& Controller, const FVector& ViewLocation, const FRotator& ViewRotation, const FVector& Location,
	const FVector2f& Size, float Inset, FVector2f& OutCenter, FVector2f& OutDirection)
{
	// 하단 나침반을 피한다
	constexpr float BottomReserve = 60.f;
	const FVector2f Min(Inset, Inset);
	const FVector2f Max = Size - FVector2f(Inset, Inset + BottomReserve);
	const FVector Local = ViewRotation.UnrotateVector(Location - ViewLocation);
	FVector2D Projected;
	if (Local.X > 0.0 && UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(&Controller, Location, Projected, false))
	{
		OutCenter = FVector2f(Projected);
		if (OutCenter.X >= Min.X && OutCenter.X <= Max.X && OutCenter.Y >= Min.Y && OutCenter.Y <= Max.Y)
		{
			OutDirection = FVector2f::ZeroVector;
			return false;
		}
	}

	// 시야 밖: 화면을 가로지르는 방향(오른쪽 아래). 뒤쪽은 돌아야 할 쪽의 아래로 보내, 위쪽에 놓여 앞에 있는 것처럼 보이지
	// 않게 한다
	OutDirection = Local.X > 0.0
		? FVector2f(static_cast<float>(Local.Y), static_cast<float>(-Local.Z)).GetSafeNormal()
		: FVector2f(static_cast<float>(Local.Y), static_cast<float>(-Local.X)).GetSafeNormal();
	if (OutDirection.IsNearlyZero())
	{
		OutDirection = FVector2f(0.f, 1.f);
	}
	// 중심에서 안쪽 가장자리까지
	const FVector2f HalfSpan = (Max - Min) * 0.5f;
	const float ToEdge = FMath::Min(
		FMath::Abs(OutDirection.X) > UE_KINDA_SMALL_NUMBER ? HalfSpan.X / FMath::Abs(OutDirection.X) : UE_BIG_NUMBER,
		FMath::Abs(OutDirection.Y) > UE_KINDA_SMALL_NUMBER ? HalfSpan.Y / FMath::Abs(OutDirection.Y) : UE_BIG_NUMBER);
	OutCenter = (Min + Max) * 0.5f + OutDirection * ToEdge;
	return true;
}

void UWDWorldMarkersWidget::DrawEdgeArrow(FSlateWindowElementList& OutDrawElements, int32 LayerId, const FGeometry& Geometry, const FVector2f& Center, float Radius,
	const FVector2f& Direction, const FLinearColor& Color)
{
	constexpr float Length = 10.f;
	const FVector2f Back = Center + Direction * (Radius + 6.f);
	const FVector2f Tip = Back + Direction * Length;
	const FVector2f Across(-Direction.Y, Direction.X);
	WDUIStyle::DrawLine(OutDrawElements, LayerId, Geometry, Back + Across * (Length * 0.7f), Tip, Color, 3.f);
	WDUIStyle::DrawLine(OutDrawElements, LayerId, Geometry, Back - Across * (Length * 0.7f), Tip, Color, 3.f);
}

// ---- 미니맵

namespace WDHUD
{
	/** 로컬 플레이어의 살아 있는 폰과 시선 yaw. 없으면 false. */
	bool GetLivingView(const APlayerController* Controller, FVector& OutLocation, float& OutYaw)
	{
		const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		const AWDCharacter* Character = Cast<AWDCharacter>(Pawn);
		if (!Pawn || (Character && Character->IsDead()))
		{
			return false;
		}
		OutLocation = Pawn->GetActorLocation();
		OutYaw = static_cast<float>(Controller->GetControlRotation().Yaw);
		return true;
	}
}

void UWDMinimapWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (UWorld* World = GetWorld())
	{
		Image.Init(World);
	}
}

int32 UWDMinimapWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace WDUIStyle;
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const APlayerController* Controller = GetOwningPlayer();
	FVector Here;
	float YawDegrees;
	if (!WDHUD::GetLivingView(Controller, Here, YawDegrees))
	{
		return LayerId;
	}

	const FVector2f Origin(HUDMargin);
	const float Half = MinimapSize * 0.5f;
	const FVector2f Center = Origin + FVector2f(Half);
	const float Scale = Half / MinimapRange;
	const float Yaw = FMath::DegreesToRadians(YawDegrees);
	const float Cos = FMath::Cos(Yaw);
	const float Sin = FMath::Sin(Yaw);
	// 시야가 위를 향한다: 앞은 미니맵 위, 오른쪽은 오른쪽
	const auto ToMinimap = [&Here, &Center, Scale, Cos, Sin](const FVector& Location)
	{
		const FVector Offset = Location - Here;
		const float Ahead = static_cast<float>(Offset.X * Cos + Offset.Y * Sin);
		const float Right = static_cast<float>(-Offset.X * Sin + Offset.Y * Cos);
		return Center + FVector2f(Right, -Ahead) * Scale;
	};
	const auto ClampInside = [&Origin, this](const FVector2f& Point, float Inset)
	{
		return FVector2f(FMath::Clamp(Point.X, Origin.X + Inset, Origin.X + MinimapSize - Inset), FMath::Clamp(Point.Y, Origin.Y + Inset, Origin.Y + MinimapSize - Inset));
	};

	OutDrawElements.PushClip(FSlateClippingZone(AllottedGeometry.ToPaintGeometry(FVector2f(MinimapSize), FSlateLayoutTransform(Origin))));

	// 지면. 플레이어 기준으로 회전
	DrawBox(OutDrawElements, LayerId, AllottedGeometry, Origin, FVector2f(MinimapSize), FLinearColor(0.12f, 0.14f, 0.11f, 0.85f));
	if (Image.Texture)
	{
		const float ImageSize = static_cast<float>(Image.Extent) * Scale;
		const FVector2f Pivot(Image.ToImage(Here));
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(FVector2f(ImageSize), FSlateLayoutTransform(Center - Pivot * ImageSize), FSlateRenderTransform(FQuat2f(-Yaw)), Pivot),
			&Image.Brush, ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, 0.85f));
	}
	LayerId += 2;

	const AWDGameState* WDGameState = GetWDGameState();
	const int32 LocalTeam = GetLocalTeam();
	// 로컬 팀의 살아 있는 플레이어
	const AWDPlayerState* LocalState = GetWDPlayerState();
	if (WDGameState && LocalTeam != INDEX_NONE)
	{
		for (const APlayerState* Other : WDGameState->PlayerArray)
		{
			const AWDPlayerState* OtherState = Cast<AWDPlayerState>(Other);
			const APawn* OtherPawn = OtherState ? OtherState->GetPawn() : nullptr;
			if (!OtherPawn || OtherState == LocalState || OtherState->GetTeamIndex() != LocalTeam)
			{
				continue;
			}
			const AWDCharacter* OtherCharacter = Cast<AWDCharacter>(OtherPawn);
			if (OtherCharacter && OtherCharacter->IsDead())
			{
				continue;
			}
			const FVector2f Point = ToMinimap(OtherPawn->GetActorLocation());
			DrawBox(OutDrawElements, LayerId, AllottedGeometry, Point - FVector2f(3.f), FVector2f(6.f), Friendly);
		}

		// 스캔에 드러난 적. 범위 밖이면 가장자리에
		for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
		{
			const AWDCharacter* Revealed = *It;
			const FGenericTeamId RevealedTeam = Revealed->GetGenericTeamId();
			if (RevealedTeam != FGenericTeamId::NoTeam && RevealedTeam.GetId() != LocalTeam && Revealed->IsRevealed())
			{
				DrawDiamond(OutDrawElements, LayerId, AllottedGeometry, ClampInside(ToMinimap(Revealed->GetActorLocation()), 6.f), 4.f, GetEnemyColor());
			}
		}
	}

	// 폭탄: 공격팀은 위치와 무관하게 따라가고 설치된 위치는 모두가 안다
	const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	if (Bomb)
	{
		const bool bAttacker = WDGameState->IsAttacking(LocalTeam);
		const AWDCharacter* Carrier = Bomb->GetCarrier();
		const FVector BombLocation = Carrier ? Carrier->GetActorLocation() : Bomb->GetActorLocation();
		const FVector2f Point = ClampInside(ToMinimap(BombLocation), 7.f);
		switch (Bomb->GetState())
		{
		case EWDBombState::Carried:
			// 운반자 표시 둘레의 링. 로컬 플레이어는 가운데 화살표
			if (bAttacker && (!Carrier || Carrier->GetPlayerState() != LocalState))
			{
				DrawCircle(OutDrawElements, LayerId, AllottedGeometry, Point, 6.f, BombMark, 2.f, 12);
			}
			break;
		case EWDBombState::Dropped:
			if (bAttacker)
			{
				DrawBox(OutDrawElements, LayerId, AllottedGeometry, Point - FVector2f(4.f), FVector2f(8.f), BombMark);
			}
			break;
		case EWDBombState::Planted:
			DrawDiamond(OutDrawElements, LayerId, AllottedGeometry, Point, 7.f, BombMark);
			break;
		default:
			break;
		}
	}

	// 팀 핑. 범위 밖이면 가장자리에
	if (const UWDPingComponent* Pings = WDHUD::GetPings(Controller))
	{
		const double Now = GetWorldTime();
		for (const UWDPingComponent::FShownPing& Shown : Pings->GetPings())
		{
			FVector PingLocation;
			if (Shown.Ping.GetShownLocation(PingLocation))
			{
				FLinearColor Color = GetPingColor(Shown.Ping, LocalState);
				Color.A *= WDHUD::GetPingOpacity(Shown, Now);
				DrawDiamond(OutDrawElements, LayerId, AllottedGeometry, ClampInside(ToMinimap(PingLocation), 6.f), 5.f, Color);
			}
		}
	}
	LayerId += 2;

	// 북쪽, 가장자리 근처의 원 위에
	const FVector2f North = Center + FVector2f(-Sin, -Cos) * (Half - 12.f);
	DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, GetCompassDirection(0), 12, North - FVector2f(0.f, 9.f), Warning);

	// 플레이어, 위를 향함
	const FVector2f Tip = Center + FVector2f(0.f, -9.f);
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(),
		TArray<FVector2f>{ Tip, Center + FVector2f(-6.f, 6.f), Center + FVector2f(6.f, 6.f), Tip }, ESlateDrawEffect::None, FLinearColor::White, true, 2.f);

	OutDrawElements.PopClip();

	const FLinearColor Frame(1.f, 1.f, 1.f, 0.3f);
	const FVector2f Corners[] = { Origin, Origin + FVector2f(MinimapSize, 0.f), Origin + FVector2f(MinimapSize), Origin + FVector2f(0.f, MinimapSize) };
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		DrawLine(OutDrawElements, LayerId, AllottedGeometry, Corners[Corner], Corners[(Corner + 1) % 4], Frame, 1.f);
	}

	if (const FWDMapCallout* Callout = FWDMapCallout::Find(Image.Callouts, Here))
	{
		DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, Callout->Name, 13, FVector2f(Center.X, Origin.Y + MinimapSize + 4.f), Text);
	}
	return LayerId + 1;
}

// ---- 나침반

int32 UWDCompassWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace WDUIStyle;
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	FVector Here;
	float Yaw;
	if (!WDHUD::GetLivingView(GetOwningPlayer(), Here, Yaw))
	{
		return LayerId;
	}

	// Yaw 0은 +X를 보며 지도에서는 위, 즉 북쪽이다
	const float Heading = FMath::Fmod(Yaw + 360.f, 360.f);
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const FVector2f Origin((Size.X - CompassWidth) * 0.5f, Size.Y - HUDMargin - CompassHeight);
	const float MiddleX = Size.X * 0.5f;
	const float HalfSpan = CompassSpan * 0.5f;
	const float PixelsPerDegree = CompassWidth / CompassSpan;

	DrawBox(OutDrawElements, LayerId, AllottedGeometry, Origin, FVector2f(CompassWidth, CompassHeight), HUDPanel);
	++LayerId;

	// 15도마다 눈금: 8방위는 이름, 나머지는 숫자. 양끝으로 갈수록 흐려진다
	constexpr int32 Step = 15;
	for (int32 Degrees = FMath::CeilToInt((Heading - HalfSpan) / Step) * Step; Degrees <= Heading + HalfSpan; Degrees += Step)
	{
		const float Delta = Degrees - Heading;
		const float X = MiddleX + Delta * PixelsPerDegree;
		if (X < Origin.X + 6.f || X > Origin.X + CompassWidth - 6.f)
		{
			continue;
		}
		const float Fade = 1.f - 0.8f * FMath::Square(Delta / HalfSpan);
		const int32 Bearing = (Degrees % 360 + 360) % 360;
		const bool bNamed = Bearing % 45 == 0;
		FLinearColor Color = Bearing == 0 ? Warning : (bNamed ? Text : DimText);
		Color.A *= Fade;
		DrawLine(OutDrawElements, LayerId, AllottedGeometry, FVector2f(X, Origin.Y + 2.f), FVector2f(X, Origin.Y + (bNamed ? 10.f : 6.f)), Color, bNamed ? 2.f : 1.f);
		const FText Label = bNamed ? GetCompassDirection(Bearing / 45) : FText::AsNumber(Bearing);
		DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, Label, bNamed ? 13 : 9, FVector2f(X, Origin.Y + (bNamed ? 11.f : 12.f)), Color);
	}

	// 팀 핑은 띠 아래에. 뒤쪽이면 양끝에 붙인다
	if (const UWDPingComponent* Pings = WDHUD::GetPings(GetOwningPlayer()))
	{
		const double Now = GetWorldTime();
		for (const UWDPingComponent::FShownPing& Shown : Pings->GetPings())
		{
			FVector PingLocation;
			if (!Shown.Ping.GetShownLocation(PingLocation))
			{
				continue;
			}
			const FVector ToPing = PingLocation - Here;
			const float Bearing = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(ToPing.Y), static_cast<float>(ToPing.X)));
			const float Delta = FMath::Clamp(FMath::FindDeltaAngleDegrees(Heading, Bearing), -HalfSpan, HalfSpan);
			const float X = FMath::Clamp(MiddleX + Delta * PixelsPerDegree, Origin.X + 6.f, Origin.X + CompassWidth - 6.f);
			FLinearColor Color = GetPingColor(Shown.Ping, GetWDPlayerState());
			Color.A *= WDHUD::GetPingOpacity(Shown, Now);
			DrawDiamond(OutDrawElements, LayerId, AllottedGeometry, FVector2f(X, Origin.Y + CompassHeight - 6.f), 4.f, Color);
		}
	}
	LayerId += 2;

	// 시선 방향과 띠 아래의 방위각
	DrawLine(OutDrawElements, LayerId, AllottedGeometry, FVector2f(MiddleX, Origin.Y), FVector2f(MiddleX, Origin.Y + CompassHeight), FLinearColor::White, 2.f);
	DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, FText::AsCultureInvariant(FString::Printf(TEXT("%03d"), FMath::RoundToInt(Heading) % 360)), 12,
		FVector2f(MiddleX, Origin.Y + CompassHeight + 2.f), Text);
	return LayerId + 1;
}

#undef LOCTEXT_NAMESPACE
