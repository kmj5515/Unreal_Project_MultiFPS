// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDMapWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Character/WDCharacter.h"
#include "WDPingComponent.h"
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
#include "Weapon/WDDeviceWeapon.h"
#include "Weapon/WDEquipmentComponent.h"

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
	const FLinearColor TargetRange(0.55f, 0.75f, 1.f, 0.8f);
	const FLinearColor TargetOk(0.65f, 0.85f, 1.f, 1.f);
	const FLinearColor TargetBad(1.f, 0.3f, 0.25f, 1.f);
}

// ---- 지도 보기

void UWDMapViewWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 병사 · 핑 위치를 NativePaint로 직접 그려 Slate 전역 무효화에서도 매 프레임 다시 그려야 함
	ForceVolatile(true);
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

void UWDMapViewWidget::BeginTargeting(uint8 AbilitySlot, FSimpleDelegate OnChosen)
{
	TargetSlot = AbilitySlot;
	OnTargetChosen = MoveTemp(OnChosen);
	HoverWorld.Reset();
	// 기본 SelfHitTestInvisible이면 마우스가 지나쳐 간다
	SetVisibility(ESlateVisibility::Visible);
}

void UWDMapViewWidget::EndTargeting()
{
	TargetSlot = INDEX_NONE;
	OnTargetChosen.Unbind();
	HoverWorld.Reset();
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

const AWDDeviceWeapon* UWDMapViewWidget::GetTargetDevice() const
{
	const AWDCharacter* Character = IsTargeting() ? Cast<AWDCharacter>(GetOwningPlayerPawn()) : nullptr;
	const AWDDeviceWeapon* Device = Character ? Cast<AWDDeviceWeapon>(Character->GetEquipment()->GetWeapon(static_cast<EWDWeaponSlot>(TargetSlot))) : nullptr;
	return Device && Device->UsesMapTarget() && Device->GetAmmo() > 0 ? Device : nullptr;
}

bool UWDMapViewWidget::LocalToWorld(const FGeometry& Geometry, const FVector2f& LocalPosition, FVector2D& OutWorld) const
{
	FVector2f Origin;
	float Size;
	GetMapSquare(Geometry, Origin, Size);
	const FVector2f ImagePosition = (LocalPosition - Origin) / FMath::Max(Size, 1.f);
	if (ImagePosition.X < 0.f || ImagePosition.Y < 0.f || ImagePosition.X > 1.f || ImagePosition.Y > 1.f)
	{
		return false;
	}
	OutWorld = Image.FromImage(FVector2D(ImagePosition));
	return true;
}

bool UWDMapViewWidget::IsInTargetRange(const FVector2D& World) const
{
	const AWDDeviceWeapon* Device = GetTargetDevice();
	const APawn* Pawn = GetOwningPlayerPawn();
	if (!Device || !Pawn)
	{
		return false;
	}
	const float Range = Device->GetMapTargetRange();
	return Range <= 0.f || FVector2D::Distance(FVector2D(Pawn->GetActorLocation()), World) <= Range;
}

FVector UWDMapViewWidget::WorldXYToLocation(const FVector2D& World) const
{
	const APawn* Pawn = GetOwningPlayerPawn();
	return FVector(World, Pawn ? Pawn->GetActorLocation().Z : 0.0);
}

FReply UWDMapViewWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (!IsTargeting())
	{
		return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	}
	FVector2D World = FVector2D::ZeroVector;
	AWDPlayerController* Controller = GetOwningPlayer<AWDPlayerController>();
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && Controller
		&& LocalToWorld(InGeometry, InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()), World) && IsInTargetRange(World))
	{
		Controller->ServerUseMapTarget(static_cast<uint8>(TargetSlot), World);
		const FSimpleDelegate Chosen = OnTargetChosen;
		EndTargeting();
		Chosen.ExecuteIfBound();
	}
	return FReply::Handled();
}

FReply UWDMapViewWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	FVector2D World = FVector2D::ZeroVector;
	if (IsTargeting() && LocalToWorld(InGeometry, InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()), World))
	{
		HoverWorld = World;
	}
	else
	{
		HoverWorld.Reset();
	}
	return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

void UWDMapViewWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	HoverWorld.Reset();
	Super::NativeOnMouseLeave(InMouseEvent);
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

	// 지면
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

	// 레벨의 이름 붙은 구역
	for (const FWDMapCallout& Callout : Image.Callouts)
	{
		const FVector2f Point = ToMap(FVector(Callout.Center, 0.0));
		DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, Callout.Name, 13, Point - FVector2f(0.f, 8.f), CalloutName);
	}

	const AWDGameState* WDGameState = GetWDGameState();
	const int32 LocalTeam = GetLocalTeam();
	const AWDPlayerState* LocalState = GetOwningPlayerState<AWDPlayerState>();

	// 스폰: 로컬 팀 쪽은 점, 상대 쪽은 마커 하나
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

	// 로컬 팀의 살아 있는 플레이어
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

	// 팀 핑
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

	// 로컬 플레이어, 시선 방향 화살표
	const APawn* LocalPawn = Controller ? Controller->GetPawn() : nullptr;
	const AWDCharacter* LocalCharacter = Cast<AWDCharacter>(LocalPawn);
	if (LocalPawn && !(LocalCharacter && LocalCharacter->IsDead()))
	{
		const FVector2f Center = ToMap(LocalPawn->GetActorLocation());
		const float Yaw = FMath::DegreesToRadians(static_cast<float>(Controller->GetControlRotation().Yaw));
		// 지도에서 +X가 위, +Y가 오른쪽이므로 yaw 0은 위를 가리킨다
		const FVector2f Forward(FMath::Sin(Yaw), -FMath::Cos(Yaw));
		const FVector2f Side(-Forward.Y, Forward.X);
		const FVector2f Tip = Center + Forward * 10.f;
		const FVector2f Left = Center - Forward * 6.f + Side * 6.f;
		const FVector2f Right = Center - Forward * 6.f - Side * 6.f;
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), TArray<FVector2f>{ Tip, Left, Right, Tip },
			ESlateDrawEffect::None, OwnMarker, true, 2.5f);
	}

	// 지점 고르기: 사용자 둘레 사거리와 커서 자리
	if (const AWDDeviceWeapon* Device = GetTargetDevice(); Device && LocalPawn)
	{
		const float Range = Device->GetMapTargetRange();
		if (Range > 0.f)
		{
			// 사거리 원은 지도 밖으로 나가지 않게 자른다
			OutDrawElements.PushClip(FSlateClippingZone(AllottedGeometry.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(Origin))));
			DrawCircle(OutDrawElements, LayerId, AllottedGeometry, ToMap(LocalPawn->GetActorLocation()), Range / static_cast<float>(Image.Extent) * Size, TargetRange, 2.f, 64);
			OutDrawElements.PopClip();
		}
		if (HoverWorld.IsSet())
		{
			const FVector2f Point = ToMap(WorldXYToLocation(HoverWorld.GetValue()));
			const FLinearColor Color = IsInTargetRange(HoverWorld.GetValue()) ? TargetOk : TargetBad;
			DrawCircle(OutDrawElements, LayerId, AllottedGeometry, Point, 12.f, Color, 2.5f, 24);
			DrawLine(OutDrawElements, LayerId, AllottedGeometry, Point - FVector2f(18.f, 0.f), Point + FVector2f(18.f, 0.f), Color, 1.5f);
			DrawLine(OutDrawElements, LayerId, AllottedGeometry, Point - FVector2f(0.f, 18.f), Point + FVector2f(0.f, 18.f), Color, 1.5f);
		}
	}

	// 테두리
	const FLinearColor Frame(1.f, 1.f, 1.f, 0.3f);
	const FVector2f Corners[] = { Origin, Origin + FVector2f(Size, 0.f), Origin + FVector2f(Size), Origin + FVector2f(0.f, Size) };
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		DrawLine(OutDrawElements, LayerId, AllottedGeometry, Corners[Corner], Corners[(Corner + 1) % 4], Frame, 1.f);
	}
	return LayerId + 1;
}

// ---- 화면

UWDMapWidget::UWDMapWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UWDMapWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 블루프린트 서브클래스가 자체 레이아웃을 쓰면 이미 루트가 있다
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	UpdateTitle();
}

void UWDMapWidget::BeginTargeting(uint8 AbilitySlot)
{
	if (MapView)
	{
		MapView->BeginTargeting(AbilitySlot, FSimpleDelegate::CreateWeakLambda(this, [this]() { DeactivateWidget(); }));
	}
	UpdateTitle();
}

void UWDMapWidget::NativeOnDeactivated()
{
	// 닫으면 고르기를 취소한다. 다음에 지도 키로 열면 보통 지도
	if (MapView)
	{
		MapView->EndTargeting();
	}
	UpdateTitle();
	Super::NativeOnDeactivated();
}

void UWDMapWidget::UpdateTitle()
{
	if (TitleText)
	{
		TitleText->SetText(MapView && MapView->IsTargeting() ? LOCTEXT("TargetTitle", "CHOOSE A SPOT") : LOCTEXT("MapTitle", "MAP"));
	}
	if (TargetHintText)
	{
		TargetHintText->SetText(LOCTEXT("TargetHint", "Click inside the circle to place. Red is out of range."));
		TargetHintText->SetVisibility(MapView && MapView->IsTargeting() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UWDMapWidget::BuildDefaultLayout()
{
	using namespace WDMapStyle;

	// 뒤의 게임을 어둡게 하고 패널 바깥 클릭을 받는다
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
	TargetHintText = MakeText(*WidgetTree, 12, TargetOk);
	TargetHintText->SetAutoWrapText(true);
	if (UVerticalBoxSlot* HintSlot = Rows->AddChildToVerticalBox(TargetHintText))
	{
		HintSlot->SetPadding(FMargin(0.f, PanelPadding, 0.f, 0.f));
	}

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
