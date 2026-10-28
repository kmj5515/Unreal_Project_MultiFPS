// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDMapWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Character/WDCharacter.h"
#include "Comms/WDPingComponent.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/WDControlZone.h"
#include "Game/WDGameState.h"
#include "GameFramework/PlayerStart.h"
#include "Input/WDInputConfig.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "Rendering/DrawElements.h"
#include "Squad/WDSquadComponent.h"
#include "TimerManager.h"
#include "UI/WDHUD.h"
#include "UI/WDUIStyle.h"

#define LOCTEXT_NAMESPACE "WDMap"

namespace WDMapStyle
{
	using namespace WDUIStyle;

	constexpr float MapSize = 820.f;
	constexpr float PanelWidth = 300.f;
	constexpr double GridSpacing = 100000.0;
	const FLinearColor Field(0.22f, 0.26f, 0.19f, 1.f);
	const FLinearColor Grid(1.f, 1.f, 1.f, 0.12f);
	const FLinearColor Picked(1.f, 1.f, 1.f, 1.f);
}

// ---- Map view

void UWDMapViewWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Takes clicks for spawn picks
	SetVisibility(ESlateVisibility::Visible);
	GatherWorld();
}

void UWDMapViewWidget::GatherWorld()
{
	Starts.Reset();
	Zones.Reset();
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		Starts.Add(*It);
	}
	for (TActorIterator<AWDControlZone> It(World); It; ++It)
	{
		Zones.Add(*It);
	}
	Image.Init(World);
}

TArray<AWDPlayerState*> UWDMapViewWidget::GetSpawnableSquadmates() const
{
	TArray<AWDPlayerState*> Result;
	const AWDPlayerState* LocalState = GetOwningPlayerState<AWDPlayerState>();
	const UWDSquadComponent* Squads = UWDSquadComponent::Get(this);
	const FWDSquad* LocalSquad = Squads && LocalState ? Squads->FindSquadOf(LocalState) : nullptr;
	if (!LocalSquad)
	{
		return Result;
	}
	for (AWDPlayerState* Member : LocalSquad->Members)
	{
		// In a vehicle the pawn is the vehicle, so only characters count
		const AWDCharacter* Character = Member ? Cast<AWDCharacter>(Member->GetPawn()) : nullptr;
		if (Member != LocalState && Character && Character->IsUp())
		{
			Result.Add(Member);
		}
	}
	return Result;
}

AWDControlZone* UWDMapViewWidget::GetSpawnableZone() const
{
	const AWDGameState* WDGameState = GetWDGameState();
	AWDControlZone* ActiveZone = bCanPickSpawn && WDGameState ? WDGameState->GetActiveZone() : nullptr;
	return ActiveZone && ActiveZone->IsSpawnableFor(GetLocalTeam()) ? ActiveZone : nullptr;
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

	// A line every kilometre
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

	const AWDGameState* WDGameState = GetWDGameState();
	const int32 LocalTeam = GetLocalTeam();
	const float Scale = Size / static_cast<float>(Image.Extent);

	// Control zones, the active one bright and coloured by who holds it, ringed while the team can spawn around it
	const AWDControlZone* SpawnableZone = GetSpawnableZone();
	const AWDPlayerState* PickingState = GetOwningPlayerState<AWDPlayerState>();
	const bool bZonePicked = PickingState && PickingState->IsZoneSpawnSelected();
	for (const TWeakObjectPtr<AWDControlZone>& Entry : Zones)
	{
		const AWDControlZone* Zone = Entry.Get();
		if (!Zone)
		{
			continue;
		}
		const bool bActive = WDGameState && WDGameState->GetActiveZone() == Zone;
		FLinearColor Color = Text;
		if (bActive)
		{
			DescribeZoneStatus(*Zone, LocalTeam, Color);
		}
		Color.A = bActive ? 1.f : 0.45f;
		const FVector2f Center = ToMap(Zone->GetActorLocation());
		const float ZoneRadius = FMath::Max(Zone->Radius * Scale, 8.f);
		DrawCircle(OutDrawElements, LayerId, AllottedGeometry, Center, ZoneRadius, Color, bActive ? 3.f : 1.5f);
		if (Zone == SpawnableZone)
		{
			DrawCircle(OutDrawElements, LayerId, AllottedGeometry, Center, ZoneRadius + (bZonePicked ? 7.f : 5.f), bZonePicked ? Picked : Color, 2.f, 24);
		}
		DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, Zone->ZoneName, bActive ? 16 : 12, Center - FVector2f(0.f, bActive ? 11.f : 8.f), Color);
	}

	// Spawns: the local team's points, the picked one filled, named under the lowest; other teams' bases as one
	// marker each
	const AWDPlayerState* LocalState = GetOwningPlayerState<AWDPlayerState>();
	const APlayerStart* Selected = LocalState ? LocalState->GetSelectedSpawn() : nullptr;
	TMap<int32, TPair<FVector, int32>> EnemyBases;
	FBox2f OwnBase(ForceInit);
	for (const TWeakObjectPtr<APlayerStart>& Entry : Starts)
	{
		const APlayerStart* Start = Entry.Get();
		if (!Start || !WDGameState)
		{
			continue;
		}
		if (WDGameState->IsTeamStart(Start, LocalTeam))
		{
			const FVector2f Center = ToMap(Start->GetActorLocation());
			OwnBase += Center;
			if (Start == Selected)
			{
				DrawBox(OutDrawElements, LayerId, AllottedGeometry, Center - FVector2f(5.f), FVector2f(10.f), Picked);
				DrawCircle(OutDrawElements, LayerId, AllottedGeometry, Center, 11.f, Picked, 2.f, 16);
			}
			else
			{
				DrawCircle(OutDrawElements, LayerId, AllottedGeometry, Center, 6.f, bCanPickSpawn ? Friendly : Friendly * FLinearColor(1.f, 1.f, 1.f, 0.6f), 2.f, 12);
			}
			continue;
		}
		for (int32 Team = 0; Team < WDGameState->GetNumTeams(); ++Team)
		{
			if (Team != LocalTeam && WDGameState->IsTeamStart(Start, Team))
			{
				TPair<FVector, int32>& Base = EnemyBases.FindOrAdd(Team, TPair<FVector, int32>(FVector::ZeroVector, 0));
				Base.Key += Start->GetActorLocation();
				++Base.Value;
			}
		}
	}
	if (OwnBase.bIsValid)
	{
		DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, LOCTEXT("YourBase", "YOUR BASE"), 12,
			FVector2f(OwnBase.GetCenter().X, OwnBase.Max.Y + 12.f), Friendly);
	}
	for (const TPair<int32, TPair<FVector, int32>>& Base : EnemyBases)
	{
		const FVector2f Center = ToMap(Base.Value.Key / FMath::Max(Base.Value.Value, 1));
		DrawBox(OutDrawElements, LayerId, AllottedGeometry, Center - FVector2f(7.f), FVector2f(14.f), Enemy);
		DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, AWDGameState::GetTeamName(Base.Key).ToUpper(), 12, Center + FVector2f(0.f, 9.f), Enemy);
	}
	++LayerId;

	// The local team's players; squadmates stand out, the downed show red. While picking a spawn, squadmates who
	// can be spawned on are ringed and named, the picked one in white.
	const UWDSquadComponent* Squads = UWDSquadComponent::Get(this);
	const FWDSquad* LocalSquad = Squads && LocalState ? Squads->FindSquadOf(LocalState) : nullptr;
	const TArray<AWDPlayerState*> Spawnable = bCanPickSpawn ? GetSpawnableSquadmates() : TArray<AWDPlayerState*>();
	const AWDPlayerState* SelectedSquadmate = LocalState ? LocalState->GetSelectedSquadmate() : nullptr;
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
			FLinearColor Color = LocalSquad && LocalSquad->HasMember(OtherState) ? SquadMark : Friendly;
			if (Character && Character->IsDowned())
			{
				Color = LowHealth;
			}
			const FVector2f Center = ToMap(Pawn->GetActorLocation());
			DrawBox(OutDrawElements, LayerId, AllottedGeometry, Center - FVector2f(3.f), FVector2f(6.f), Color);
			if (Spawnable.Contains(OtherState))
			{
				const bool bPicked = OtherState == SelectedSquadmate;
				DrawCircle(OutDrawElements, LayerId, AllottedGeometry, Center, bPicked ? 11.f : 8.f, bPicked ? Picked : SquadMark, 2.f, 16);
				DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, FText::AsCultureInvariant(OtherState->GetPlayerName()), 11, Center + FVector2f(0.f, 12.f), bPicked ? Picked : SquadMark);
			}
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
				DrawDiamond(OutDrawElements, LayerId, AllottedGeometry, ToMap(PingLocation), 7.f, GetPingColor(Shown.Ping, LocalState, this));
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
			ESlateDrawEffect::None, Picked, true, 2.5f);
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

FReply UWDMapViewWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!bCanPickSpawn || !WDGameState || InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Handled();
	}

	FVector2f Origin;
	float Size;
	GetMapSquare(InGeometry, Origin, Size);
	const FVector2f Click = InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition());
	const int32 LocalTeam = GetLocalTeam();

	APlayerStart* BestStart = nullptr;
	AWDPlayerState* BestSquadmate = nullptr;
	float BestDistance = PickRadius;
	for (const TWeakObjectPtr<APlayerStart>& Entry : Starts)
	{
		APlayerStart* Start = Entry.Get();
		if (!Start || !WDGameState->IsTeamStart(Start, LocalTeam))
		{
			continue;
		}
		const float Distance = FVector2f::Distance(Click, WorldToMap(Start->GetActorLocation(), Origin, Size));
		if (Distance <= BestDistance)
		{
			BestStart = Start;
			BestDistance = Distance;
		}
	}
	for (AWDPlayerState* Squadmate : GetSpawnableSquadmates())
	{
		const float Distance = FVector2f::Distance(Click, WorldToMap(Squadmate->GetPawn()->GetActorLocation(), Origin, Size));
		if (Distance <= BestDistance)
		{
			BestStart = nullptr;
			BestSquadmate = Squadmate;
			BestDistance = Distance;
		}
	}
	// The zone is big on the map: anywhere inside it counts, unless a point or squadmate there is closer
	AWDControlZone* BestZone = nullptr;
	if (AWDControlZone* SpawnableZone = GetSpawnableZone(); SpawnableZone && !BestStart && !BestSquadmate)
	{
		const float ZoneRadius = FMath::Max(SpawnableZone->Radius * Size / static_cast<float>(Image.Extent), PickRadius);
		if (FVector2f::Distance(Click, WorldToMap(SpawnableZone->GetActorLocation(), Origin, Size)) <= ZoneRadius)
		{
			BestZone = SpawnableZone;
		}
	}
	if (BestStart || BestSquadmate || BestZone)
	{
		OnSpawnPicked.ExecuteIfBound(BestStart, BestSquadmate, BestZone);
	}
	return FReply::Handled();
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
	if (MapView)
	{
		MapView->OnSpawnPicked.BindUObject(this, &ThisClass::HandleSpawnPicked);
	}
	if (DeployButton)
	{
		DeployButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleDeployClicked);
	}
	if (SpectateButton)
	{
		SpectateButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleSpectateClicked);
	}
	if (RandomSpawnButton)
	{
		RandomSpawnButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleRandomSpawnClicked);
	}
	if (LoadoutButton)
	{
		LoadoutButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleLoadoutClicked);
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

	UVerticalBox* Deploy = WidgetTree->ConstructWidget<UVerticalBox>();
	if (UVerticalBoxSlot* DeploySlot = Rows->AddChildToVerticalBox(Deploy))
	{
		DeploySlot->SetPadding(FMargin(0.f, PanelPadding, 0.f, 0.f));
	}
	DeployPanel = Deploy;

	StatusText = MakeText(*WidgetTree, 18, Warning);
	Deploy->AddChildToVerticalBox(StatusText);
	SpawnText = MakeText(*WidgetTree, 13, Text);
	SpawnText->SetAutoWrapText(true);
	if (UVerticalBoxSlot* SpawnSlot = Deploy->AddChildToVerticalBox(SpawnText))
	{
		SpawnSlot->SetPadding(FMargin(0.f, RowSpacing, 0.f, RowSpacing * 2.f));
	}

	DeployButton = MakeButton(*WidgetTree, LOCTEXT("Deploy", "DEPLOY"), 18);
	if (UVerticalBoxSlot* DeployButtonSlot = Deploy->AddChildToVerticalBox(DeployButton))
	{
		DeployButtonSlot->SetPadding(FMargin(0.f, 0.f, 0.f, RowSpacing));
	}
	SpectateButton = MakeButton(*WidgetTree, LOCTEXT("Spectate", "WATCH TEAMMATES"), 13);
	if (UVerticalBoxSlot* SpectateSlot = Deploy->AddChildToVerticalBox(SpectateButton))
	{
		SpectateSlot->SetPadding(FMargin(0.f, 0.f, 0.f, RowSpacing * 2.f));
	}

	RandomSpawnButton = MakeButton(*WidgetTree, LOCTEXT("RandomSpawn", "RANDOM SPAWN"), 13);
	if (UVerticalBoxSlot* RandomSlot = Deploy->AddChildToVerticalBox(RandomSpawnButton))
	{
		RandomSlot->SetPadding(FMargin(0.f, 0.f, 0.f, RowSpacing));
	}
	LoadoutButton = MakeButton(*WidgetTree, LOCTEXT("Loadout", "LOADOUT"), 13);
	Deploy->AddChildToVerticalBox(LoadoutButton);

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
	AddLegend(LOCTEXT("LegendYou", "▲  You"), Picked);
	AddLegend(LOCTEXT("LegendSquad", "■  Squad (ringed: can spawn on)"), SquadMark);
	AddLegend(LOCTEXT("LegendTeam", "■  Team"), Friendly);
	AddLegend(LOCTEXT("LegendSpawn", "○  Your spawn points"), Friendly);
	AddLegend(LOCTEXT("LegendEnemyBase", "■  Enemy base"), Enemy);
	AddLegend(LOCTEXT("LegendZone", "○  Control zone (active: bright, ringed: your team holds it and can spawn around it)"), Text);
}

const UInputAction* UWDMapWidget::GetToggleAction(const UWDPlayerInputConfig& Config) const
{
	return Config.MapAction;
}

void UWDMapWidget::NativeOnActivated()
{
	// Set up before activating, which moves focus to NativeGetDesiredFocusTarget
	Bind();
	Refresh();

	Super::NativeOnActivated();
}

void UWDMapWidget::NativeOnDeactivated()
{
	Unbind();
	Super::NativeOnDeactivated();
}

void UWDMapWidget::Bind()
{
	if (bBound)
	{
		return;
	}
	bBound = true;

	PlayerState = GetOwningPlayerState<AWDPlayerState>();
	if (AWDPlayerState* WDPlayerState = PlayerState.Get())
	{
		WDPlayerState->OnSpawnInfoChanged.AddUObject(this, &ThisClass::HandleSpawnInfoChanged);
	}
	if (APlayerController* Controller = GetOwningPlayer())
	{
		Controller->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}
	if (AWDPlayerController* WDController = GetOwningPlayer<AWDPlayerController>())
	{
		WDController->OnDeployStateChanged.AddUObject(this, &ThisClass::HandleDeployStateChanged);
	}
}

void UWDMapWidget::Unbind()
{
	if (!bBound)
	{
		return;
	}
	bBound = false;

	if (AWDPlayerState* WDPlayerState = PlayerState.Get())
	{
		WDPlayerState->OnSpawnInfoChanged.RemoveAll(this);
	}
	if (APlayerController* Controller = GetOwningPlayer())
	{
		Controller->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}
	if (AWDPlayerController* WDController = GetOwningPlayer<AWDPlayerController>())
	{
		WDController->OnDeployStateChanged.RemoveAll(this);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CountdownTimer);
	}
}

void UWDMapWidget::HandleSpawnInfoChanged(AWDPlayerState* InPlayerState)
{
	Refresh();
}

void UWDMapWidget::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	Refresh();
}

void UWDMapWidget::HandleSpawnPicked(APlayerStart* Start, AWDPlayerState* Squadmate, AWDControlZone* Zone)
{
	if (AWDPlayerController* Controller = GetOwningPlayer<AWDPlayerController>())
	{
		if (Squadmate)
		{
			Controller->ServerSelectSquadSpawn(Squadmate);
		}
		else if (Zone)
		{
			Controller->ServerSelectZoneSpawn();
		}
		else
		{
			Controller->ServerSelectSpawn(Start);
		}
	}
}

void UWDMapWidget::HandleDeployStateChanged()
{
	Refresh();
}

void UWDMapWidget::HandleDeployClicked()
{
	if (AWDPlayerController* Controller = GetOwningPlayer<AWDPlayerController>())
	{
		Controller->RequestDeploy();
	}
}

void UWDMapWidget::HandleSpectateClicked()
{
	if (AWDPlayerController* Controller = GetOwningPlayer<AWDPlayerController>())
	{
		// Keeps whoever is watched already
		if (!Controller->GetSpectatedPlayer())
		{
			Controller->CycleSpectate(1);
		}
		DeactivateWidget();
	}
}

void UWDMapWidget::HandleRandomSpawnClicked()
{
	HandleSpawnPicked(nullptr, nullptr, nullptr);
}

void UWDMapWidget::HandleLoadoutClicked()
{
	const APlayerController* Controller = GetOwningPlayer();
	if (AWDHUD* HUD = Controller ? Controller->GetHUD<AWDHUD>() : nullptr)
	{
		HUD->ToggleLoadout();
	}
}

bool UWDMapWidget::IsDeploying() const
{
	const APlayerController* Controller = GetOwningPlayer();
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	const AWDCharacter* Character = Cast<AWDCharacter>(Pawn);
	return !Pawn || (Character && Character->IsDead());
}

void UWDMapWidget::Refresh()
{
	const bool bDeploying = IsDeploying();
	const AWDPlayerState* WDPlayerState = PlayerState.Get();
	if (MapView)
	{
		MapView->SetCanPickSpawn(bDeploying && WDPlayerState);
	}
	if (TitleText)
	{
		TitleText->SetText(bDeploying ? LOCTEXT("DeployTitle", "DEPLOY") : LOCTEXT("MapTitle", "MAP"));
	}
	if (DeployPanel)
	{
		DeployPanel->SetVisibility(bDeploying ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}

	UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	const AWDPlayerController* Controller = GetOwningPlayer<AWDPlayerController>();
	const bool bRequested = Controller && Controller->HasRequestedDeploy();
	const double RespawnTime = WDPlayerState ? WDPlayerState->GetRespawnTime() : -1.0;
	const int32 Seconds = GameState && RespawnTime >= 0.0
		? FMath::Max(0, FMath::CeilToInt(static_cast<float>(RespawnTime - GameState->GetServerWorldTimeSeconds()))) : 0;
	const bool bCounting = bDeploying && Seconds > 0;
	if (StatusText)
	{
		if (bCounting)
		{
			StatusText->SetText(FText::Format(bRequested ? LOCTEXT("DeployingIn", "Deploying in {0}") : LOCTEXT("DeployIn", "Deploy in {0}"),
				FText::AsNumber(Seconds)));
		}
		else
		{
			StatusText->SetText(bRequested ? LOCTEXT("Deploying", "Deploying") : LOCTEXT("ReadyToDeploy", "Ready to deploy"));
		}
	}
	if (DeployButton)
	{
		DeployButton->SetIsEnabled(bDeploying && !bRequested);
		if (UTextBlock* DeployLabel = Cast<UTextBlock>(DeployButton->GetContent()))
		{
			DeployLabel->SetText(bRequested ? LOCTEXT("DeployQueued", "DEPLOYING...") : LOCTEXT("Deploy", "DEPLOY"));
		}
	}
	if (SpawnText)
	{
		const AWDPlayerState* Squadmate = WDPlayerState ? WDPlayerState->GetSelectedSquadmate() : nullptr;
		if (Squadmate)
		{
			SpawnText->SetText(FText::Format(LOCTEXT("SpawnSquadmate", "Spawning on {0}. If they are down, in a vehicle or near enemies by then, you spawn at your base."),
				FText::FromString(Squadmate->GetPlayerName())));
		}
		else if (WDPlayerState && WDPlayerState->IsZoneSpawnSelected())
		{
			SpawnText->SetText(LOCTEXT("SpawnZone", "Spawning around the active zone. If your team no longer holds it alone or enemies surround it by then, you spawn at your base."));
		}
		else
		{
			SpawnText->SetText(WDPlayerState && WDPlayerState->GetSelectedSpawn()
				? LOCTEXT("SpawnPicked", "Spawning at the point you picked. Click another spawn point, a ringed squadmate or a ringed zone to change it.")
				: LOCTEXT("SpawnRandom", "Spawning at a random point of your base. Click one of your spawn points, a ringed squadmate or a ringed zone on the map to pick it."));
		}
	}

	if (World)
	{
		FTimerManager& Timers = World->GetTimerManager();
		if (bCounting && !Timers.IsTimerActive(CountdownTimer))
		{
			Timers.SetTimer(CountdownTimer, this, &ThisClass::Refresh, CountdownInterval, true);
		}
		else if (!bCounting)
		{
			Timers.ClearTimer(CountdownTimer);
		}
	}
}

#undef LOCTEXT_NAMESPACE
