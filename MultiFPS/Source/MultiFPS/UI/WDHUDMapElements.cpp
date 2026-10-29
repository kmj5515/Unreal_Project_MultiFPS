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
	/** The local team's pings, or null without a controller to hold them. */
	const UWDPingComponent* GetPings(const APlayerController* Controller)
	{
		const AWDPlayerController* WDController = Cast<AWDPlayerController>(Controller);
		return WDController ? WDController->GetPingComponent() : nullptr;
	}

	/** A ping fades out over its last second. */
	float GetPingOpacity(const UWDPingComponent::FShownPing& Shown, double Now)
	{
		return FMath::Clamp(static_cast<float>(Shown.ExpireTime - Now), 0.f, 1.f);
	}
}

// --- World markers ---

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
	// Not the one the camera is in: the player's own soldier, or the teammate they watch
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

	// The team's pings: who placed it above, what it marks and how far below, kept on screen at the edge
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
	// Clear of the compass along the bottom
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

	// Out of view: the way to it across the screen (right and down). Behind goes to the bottom, toward the side to
	// turn to, so it never sits at the top looking like it is ahead
	OutDirection = Local.X > 0.0
		? FVector2f(static_cast<float>(Local.Y), static_cast<float>(-Local.Z)).GetSafeNormal()
		: FVector2f(static_cast<float>(Local.Y), static_cast<float>(-Local.X)).GetSafeNormal();
	if (OutDirection.IsNearlyZero())
	{
		OutDirection = FVector2f(0.f, 1.f);
	}
	// From the middle out to the inset edge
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

// --- Minimap ---

namespace WDHUD
{
	/** The local player's living pawn and the yaw they look along, or false while there is none. */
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
	// The view points up: ahead goes up the minimap, right goes right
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

	// The ground, turned about the player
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
	// The local team's living players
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

		// Enemies a scan shows, at the edge when out of range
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

	// The bomb: attackers follow it wherever it is, and everyone knows where it is planted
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
			// A ring round the carrier's mark; the local player is the arrow in the middle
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

	// The team's pings, kept at the edge when out of range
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

	// North, on a circle near the edge
	const FVector2f North = Center + FVector2f(-Sin, -Cos) * (Half - 12.f);
	DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, GetCompassDirection(0), 12, North - FVector2f(0.f, 9.f), Warning);

	// The player, pointing up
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

	// Where the player is
	if (const FWDMapCallout* Callout = FWDMapCallout::Find(Image.Callouts, Here))
	{
		DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, Callout->Name, 13, FVector2f(Center.X, Origin.Y + MinimapSize + 4.f), Text);
	}
	return LayerId + 1;
}

// --- Compass ---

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

	// Yaw 0 looks along +X, which the map puts at the top: north
	const float Heading = FMath::Fmod(Yaw + 360.f, 360.f);
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const FVector2f Origin((Size.X - CompassWidth) * 0.5f, Size.Y - HUDMargin - CompassHeight);
	const float MiddleX = Size.X * 0.5f;
	const float HalfSpan = CompassSpan * 0.5f;
	const float PixelsPerDegree = CompassWidth / CompassSpan;

	DrawBox(OutDrawElements, LayerId, AllottedGeometry, Origin, FVector2f(CompassWidth, CompassHeight), HUDPanel);
	++LayerId;

	// A tick every 15 degrees: the eight directions named, the rest numbered, fading towards the ends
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

	// The team's pings along the bottom of the strip, held to the ends when behind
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

	// Where the view points, and its bearing under the strip
	DrawLine(OutDrawElements, LayerId, AllottedGeometry, FVector2f(MiddleX, Origin.Y), FVector2f(MiddleX, Origin.Y + CompassHeight), FLinearColor::White, 2.f);
	DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, FText::AsCultureInvariant(FString::Printf(TEXT("%03d"), FMath::RoundToInt(Heading) % 360)), 12,
		FVector2f(MiddleX, Origin.Y + CompassHeight + 2.f), Text);
	return LayerId + 1;
}

#undef LOCTEXT_NAMESPACE
