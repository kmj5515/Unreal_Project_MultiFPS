// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDMapWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Character/WDCharacter.h"
#include "Comms/WDPingComponent.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/WDGameState.h"
#include "GameFramework/PlayerStart.h"
#include "Input/WDInputConfig.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "Rendering/DrawElements.h"
#include "UI/WDUIStyle.h"

#define LOCTEXT_NAMESPACE "WDMap"

namespace WDMapStyle
{
	using namespace WDUIStyle;

	constexpr float MapSize = 820.f;
	constexpr float PanelWidth = 300.f;
	const FLinearColor Field(0.22f, 0.26f, 0.19f, 1.f);
	const FLinearColor Grid(1.f, 1.f, 1.f, 0.12f);
	const FLinearColor OwnMarker(1.f, 1.f, 1.f, 1.f);
	const FLinearColor CalloutName(1.f, 1.f, 1.f, 0.6f);
}

// ---- Map view

void UWDMapViewWidget::NativeConstruct()
{
	Super::NativeConstruct();

	GatherWorld();
}

void UWDMapViewWidget::GatherWorld()
{
	Starts.Reset();
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		Starts.Add(*It);
	}
	Image.Init(World);
}

void UWDMapViewWidget::GetMapSquare(const FGeometry& Geometry, FVector2f& OutOrigin, float& OutSize) const
{
	const FVector2f Size = Geometry.GetLocalSize();
	OutSize = FMath::Min(Size.X, Size.Y);
	OutOrigin = (Size - FVector2f(OutSize)) * 0.5f;
}

FVector2f UWDMapViewWidget::WorldToMap(const FVector& Location, const FVector2f& Origin, float Size) const
{
	return Origin + FVector2f(Image.ToImage(Location)) * Size;
}

AWDGameState* UWDMapViewWidget::GetWDGameState() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetGameState<AWDGameState>() : nullptr;
}

int32 UWDMapViewWidget::GetLocalTeam() const
{
	const AWDPlayerState* WDPlayerState = GetOwningPlayerState<AWDPlayerState>();
	return WDPlayerState ? WDPlayerState->GetTeamIndex() : INDEX_NONE;
}

int32 UWDMapViewWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace WDMapStyle;
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	FVector2f Origin;
	float Size;
	GetMapSquare(AllottedGeometry, Origin, Size);
	const auto ToMap = [this, &Origin, Size](const FVector& Location) { return WorldToMap(Location, Origin, Size); };

	// The ground
	if (Image.Texture)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(Origin)),
			&Image.Brush, ESlateDrawEffect::None, FLinearColor::White);
	}
	else
	{
		DrawBox(OutDrawElements, LayerId, AllottedGeometry, Origin, FVector2f(Size), Field);
	}
	++LayerId;

	// A line every GridSpacing
	const double First = FMath::CeilToDouble((Image.Center.X - Image.Extent * 0.5) / GridSpacing) * GridSpacing;
	for (double Line = First; Line < Image.Center.X + Image.Extent * 0.5; Line += GridSpacing)
	{
		const float Y = ToMap(FVector(Line, Image.Center.Y, 0.0)).Y;
		DrawLine(OutDrawElements, LayerId, AllottedGeometry, FVector2f(Origin.X, Y), FVector2f(Origin.X + Size, Y), Grid, 1.f);
	}
	const double FirstY = FMath::CeilToDouble((Image.Center.Y - Image.Extent * 0.5) / GridSpacing) * GridSpacing;
	for (double Line = FirstY; Line < Image.Center.Y + Image.Extent * 0.5; Line += GridSpacing)
	{
		const float X = ToMap(FVector(Image.Center.X, Line, 0.0)).X;
		DrawLine(OutDrawElements, LayerId, AllottedGeometry, FVector2f(X, Origin.Y), FVector2f(X, Origin.Y + Size), Grid, 1.f);
	}

	// The level's named areas
	for (const FWDMapCallout& Callout : Image.Callouts)
	{
		const FVector2f Point = ToMap(FVector(Callout.Center, 0.0));
		DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, Callout.Name, 13, Point - FVector2f(0.f, 8.f), CalloutName);
	}

	const AWDGameState* WDGameState = GetWDGameState();
	const int32 LocalTeam = GetLocalTeam();
	const AWDPlayerState* LocalState = GetOwningPlayerState<AWDPlayerState>();

	// Spawns: the local team's side as points, the other side as one marker
	const FName OwnTag = WDGameState && WDGameState->IsAttacking(LocalTeam) ? AWDGameState::AttackStartTag : AWDGameState::DefenseStartTag;
	FBox2f OwnSpawn(ForceInit);
	FVector EnemySpawnSum = FVector::ZeroVector;
	int32 EnemySpawnCount = 0;
	for (const TWeakObjectPtr<APlayerStart>& Entry : Starts)
	{
		const APlayerStart* Start = Entry.Get();
		if (!Start || LocalTeam == INDEX_NONE)
		{
			continue;
		}
		if (Start->PlayerStartTag == OwnTag)
		{
			const FVector2f Center = ToMap(Start->GetActorLocation());
			OwnSpawn += Center;
			DrawCircle(OutDrawElements, LayerId, AllottedGeometry, Center, 5.f, Friendly, 2.f, 12);
		}
		else if (Start->PlayerStartTag == AWDGameState::AttackStartTag || Start->PlayerStartTag == AWDGameState::DefenseStartTag)
		{
			EnemySpawnSum += Start->GetActorLocation();
			++EnemySpawnCount;
		}
	}
	if (OwnSpawn.bIsValid)
	{
		DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, LOCTEXT("YourSpawn", "YOUR SPAWN"), 12,
			FVector2f(OwnSpawn.GetCenter().X, OwnSpawn.Max.Y + 10.f), Friendly);
	}
	if (EnemySpawnCount > 0)
	{
		const FVector2f Center = ToMap(EnemySpawnSum / EnemySpawnCount);
		DrawBox(OutDrawElements, LayerId, AllottedGeometry, Center - FVector2f(7.f), FVector2f(14.f), GetEnemyColor());
		DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, LOCTEXT("EnemySpawn", "ENEMY SPAWN"), 12, Center + FVector2f(0.f, 9.f), GetEnemyColor());
	}
	++LayerId;

	// The local team's living players
	if (WDGameState && LocalTeam != INDEX_NONE)
	{
		for (const APlayerState* Other : WDGameState->PlayerArray)
		{
			const AWDPlayerState* OtherState = Cast<AWDPlayerState>(Other);
			const APawn* Pawn = OtherState ? OtherState->GetPawn() : nullptr;
			if (!Pawn || OtherState == LocalState || OtherState->GetTeamIndex() != LocalTeam)
			{
				continue;
			}
			const AWDCharacter* Character = Cast<AWDCharacter>(Pawn);
			if (Character && Character->IsDead())
			{
				continue;
			}
			const FVector2f Center = ToMap(Pawn->GetActorLocation());
			DrawBox(OutDrawElements, LayerId, AllottedGeometry, Center - FVector2f(3.f), FVector2f(6.f), Friendly);
		}
	}

	// The team's pings
	const APlayerController* Controller = GetOwningPlayer();
	if (const AWDPlayerController* WDController = Cast<AWDPlayerController>(Controller))
	{
		for (const UWDPingComponent::FShownPing& Shown : WDController->GetPingComponent()->GetPings())
		{
			FVector PingLocation;
			if (Shown.Ping.GetShownLocation(PingLocation))
			{
				DrawDiamond(OutDrawElements, LayerId, AllottedGeometry, ToMap(PingLocation), 7.f, GetPingColor(Shown.Ping, LocalState));
			}
		}
	}
	LayerId += 2;

	// The local player, an arrow along the view
	const APawn* LocalPawn = Controller ? Controller->GetPawn() : nullptr;
	const AWDCharacter* LocalCharacter = Cast<AWDCharacter>(LocalPawn);
	if (LocalPawn && !(LocalCharacter && LocalCharacter->IsDead()))
	{
		const FVector2f Center = ToMap(LocalPawn->GetActorLocation());
		const float Yaw = FMath::DegreesToRadians(static_cast<float>(Controller->GetControlRotation().Yaw));
		// On the map +X is up and +Y right, so a yaw of 0 points up
		const FVector2f Forward(FMath::Sin(Yaw), -FMath::Cos(Yaw));
		const FVector2f Side(-Forward.Y, Forward.X);
		const FVector2f Tip = Center + Forward * 10.f;
		const FVector2f Left = Center - Forward * 6.f + Side * 6.f;
		const FVector2f Right = Center - Forward * 6.f - Side * 6.f;
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), TArray<FVector2f>{ Tip, Left, Right, Tip },
			ESlateDrawEffect::None, OwnMarker, true, 2.5f);
	}

	// Frame
	const FLinearColor Frame(1.f, 1.f, 1.f, 0.3f);
	const FVector2f Corners[] = { Origin, Origin + FVector2f(Size, 0.f), Origin + FVector2f(Size), Origin + FVector2f(0.f, Size) };
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		DrawLine(OutDrawElements, LayerId, AllottedGeometry, Corners[Corner], Corners[(Corner + 1) % 4], Frame, 1.f);
	}
	return LayerId + 1;
}

// ---- Screen

UWDMapWidget::UWDMapWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UWDMapWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// A Blueprint subclass with its own layout already has a root
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (TitleText)
	{
		TitleText->SetText(LOCTEXT("MapTitle", "MAP"));
	}
}

void UWDMapWidget::BuildDefaultLayout()
{
	using namespace WDMapStyle;

	// Dims the game behind and catches clicks beside the panels
	UBorder* Root = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Root"));
	Root->SetBrushColor(Backdrop);
	Root->SetHorizontalAlignment(HAlign_Center);
	Root->SetVerticalAlignment(VAlign_Center);
	WidgetTree->RootWidget = Root;

	UHorizontalBox* Columns = WidgetTree->ConstructWidget<UHorizontalBox>();
	Root->SetContent(Columns);

	USizeBox* MapBox = WidgetTree->ConstructWidget<USizeBox>();
	MapBox->SetWidthOverride(MapSize);
	MapBox->SetHeightOverride(MapSize);
	MapView = WidgetTree->ConstructWidget<UWDMapViewWidget>(UWDMapViewWidget::StaticClass(), TEXT("MapView"));
	MapBox->SetContent(MapView);
	Columns->AddChildToHorizontalBox(MapBox);

	UBorder* Side = WidgetTree->ConstructWidget<UBorder>();
	Side->SetBrushColor(WDUIStyle::Panel);
	Side->SetPadding(FMargin(PanelPadding));
	if (UHorizontalBoxSlot* SideSlot = Columns->AddChildToHorizontalBox(Side))
	{
		SideSlot->SetPadding(FMargin(RowSpacing * 2.f, 0.f, 0.f, 0.f));
		SideSlot->SetVerticalAlignment(VAlign_Fill);
	}
	USizeBox* SideWidth = WidgetTree->ConstructWidget<USizeBox>();
	SideWidth->SetWidthOverride(PanelWidth);
	Side->SetContent(SideWidth);
	UVerticalBox* Rows = WidgetTree->ConstructWidget<UVerticalBox>();
	SideWidth->SetContent(Rows);

	TitleText = MakeText(*WidgetTree, 22, Text);
	Rows->AddChildToVerticalBox(TitleText);
	CloseHintText = MakeText(*WidgetTree, 11, DimText);
	Rows->AddChildToVerticalBox(CloseHintText);

	// What the marks mean
	UVerticalBox* Legend = WidgetTree->ConstructWidget<UVerticalBox>();
	if (UVerticalBoxSlot* LegendSlot = Rows->AddChildToVerticalBox(Legend))
	{
		LegendSlot->SetPadding(FMargin(0.f, PanelPadding * 1.5f, 0.f, 0.f));
	}
	const auto AddLegend = [this, Legend](const FText& Label, const FLinearColor& Color)
	{
		UTextBlock* Line = MakeText(*WidgetTree, 12, Color);
		Line->SetText(Label);
		Legend->AddChildToVerticalBox(Line);
	};
	AddLegend(LOCTEXT("LegendYou", "▲  You"), OwnMarker);
	AddLegend(LOCTEXT("LegendTeam", "■  Team"), Friendly);
	AddLegend(LOCTEXT("LegendSpawn", "○  Your spawn"), Friendly);
	AddLegend(LOCTEXT("LegendEnemySpawn", "■  Enemy spawn"), GetEnemyColor());
}

const UInputAction* UWDMapWidget::GetToggleAction(const UWDPlayerInputConfig& Config) const
{
	return Config.MapAction;
}

#undef LOCTEXT_NAMESPACE
