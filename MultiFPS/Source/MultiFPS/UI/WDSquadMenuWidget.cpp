// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDSquadMenuWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "Game/WDGameState.h"
#include "Input/WDInputConfig.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "Squad/WDSquadComponent.h"
#include "UI/WDUIStyle.h"

namespace WDSquadMenuStyle
{
	using namespace WDUIStyle;

	constexpr float PanelWidth = 560.f;
	constexpr float ListHeight = 460.f;
	constexpr float MemberIndent = 16.f;
	constexpr float RoleWidth = 70.f;
	constexpr float CountWidth = 60.f;
	constexpr float StatusWidth = 110.f;
	constexpr float ButtonWidth = 80.f;
	constexpr float ButtonGap = 4.f;
}

// ---- Team

void UWDTeamButtonWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// A Blueprint subclass with its own layout already has a root
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (TeamButton)
	{
		TeamButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleButtonClicked);
	}
}

void UWDTeamButtonWidget::BuildDefaultLayout()
{
	using namespace WDSquadMenuStyle;

	TeamButton = MakeButton(*WidgetTree, FText::GetEmpty(), 12);
	WidgetTree->RootWidget = TeamButton;
	LabelText = Cast<UTextBlock>(TeamButton->GetContent());
}

void UWDTeamButtonWidget::SetTeam(int32 InTeam, int32 Players, bool bOwnTeam, bool bAllowed)
{
	Team = InTeam;
	if (LabelText)
	{
		const FText Name = AWDGameState::GetTeamName(InTeam).ToUpper();
		LabelText->SetText(FText::Format(bOwnTeam ? NSLOCTEXT("WDSquadMenu", "OwnTeamButton", "{0} ({1}) - YOURS") : NSLOCTEXT("WDSquadMenu", "TeamButton", "{0} ({1})"),
			Name, FText::AsNumber(Players)));
		LabelText->SetColorAndOpacity(FSlateColor(bOwnTeam ? WDUIStyle::Money : WDUIStyle::Text));
	}
	if (TeamButton)
	{
		TeamButton->SetIsEnabled(bAllowed);
	}
}

void UWDTeamButtonWidget::HandleButtonClicked()
{
	OnClicked.ExecuteIfBound(Team);
}

// ---- Member

void UWDSquadMemberWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// A Blueprint subclass with its own layout already has a root
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (PromoteButton)
	{
		PromoteButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandlePromoteButtonClicked);
	}
	if (KickButton)
	{
		KickButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleKickButtonClicked);
	}
}

void UWDSquadMemberWidget::NativeDestruct()
{
	UnbindMember();

	Super::NativeDestruct();
}

void UWDSquadMemberWidget::BuildDefaultLayout()
{
	using namespace WDSquadMenuStyle;

	UHorizontalBox* Columns = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Columns;

	NameText = MakeText(*WidgetTree, 12, Text);
	if (UHorizontalBoxSlot* NameSlot = Columns->AddChildToHorizontalBox(NameText))
	{
		NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		NameSlot->SetVerticalAlignment(VAlign_Center);
	}
	RoleText = MakeText(*WidgetTree, 11, Warning);
	AddColumn(*WidgetTree, Columns, RoleText, RoleWidth);

	PromoteButton = MakeButton(*WidgetTree, NSLOCTEXT("WDSquadMenu", "Promote", "LEAD"), 11);
	AddColumn(*WidgetTree, Columns, PromoteButton, ButtonWidth);
	KickButton = MakeButton(*WidgetTree, NSLOCTEXT("WDSquadMenu", "Kick", "KICK"), 11);
	AddColumn(*WidgetTree, Columns, KickButton, ButtonWidth);
}

void UWDSquadMemberWidget::SetMember(AWDPlayerState* InMember, bool bIsLeader, bool bIsLocalPlayer, bool bLeaderControls)
{
	if (InMember != Member.Get())
	{
		UnbindMember();
		Member = InMember;
		if (InMember)
		{
			// Names arrive after the player does
			InMember->OnInfoChanged.AddUObject(this, &ThisClass::HandleMemberInfoChanged);
		}
	}
	bLocalPlayer = bIsLocalPlayer;
	UpdateName();

	if (RoleText)
	{
		RoleText->SetText(bIsLeader ? NSLOCTEXT("WDSquadMenu", "Leader", "LEADER") : FText::GetEmpty());
	}
	const ESlateVisibility ControlVisibility = bLeaderControls ? ESlateVisibility::Visible : ESlateVisibility::Hidden;
	if (PromoteButton)
	{
		PromoteButton->SetVisibility(ControlVisibility);
	}
	if (KickButton)
	{
		KickButton->SetVisibility(ControlVisibility);
	}
}

void UWDSquadMemberWidget::UnbindMember()
{
	if (AWDPlayerState* OldMember = Member.Get())
	{
		OldMember->OnInfoChanged.RemoveAll(this);
	}
	Member.Reset();
}

void UWDSquadMemberWidget::HandleMemberInfoChanged(AWDPlayerState* InMember)
{
	UpdateName();
}

void UWDSquadMemberWidget::UpdateName()
{
	if (!NameText)
	{
		return;
	}
	const AWDPlayerState* WDMember = Member.Get();
	// Null until the member's PlayerState reaches this machine
	const FText Name = WDMember ? FText::FromString(WDMember->GetPlayerName()) : NSLOCTEXT("WDSquadMenu", "Joining", "...");
	NameText->SetText(bLocalPlayer ? FText::Format(NSLOCTEXT("WDSquadMenu", "LocalName", "{0} (you)"), Name) : Name);
	NameText->SetColorAndOpacity(FSlateColor(bLocalPlayer ? WDUIStyle::Money : WDUIStyle::Text));
}

void UWDSquadMemberWidget::HandlePromoteButtonClicked()
{
	OnPromoteClicked.ExecuteIfBound(Member.Get());
}

void UWDSquadMemberWidget::HandleKickButtonClicked()
{
	OnKickClicked.ExecuteIfBound(Member.Get());
}

// ---- Squad entry

UWDSquadEntryWidget::UWDSquadEntryWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	MemberClass = UWDSquadMemberWidget::StaticClass();
}

void UWDSquadEntryWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// A Blueprint subclass with its own layout already has a root
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (JoinButton)
	{
		JoinButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleJoinButtonClicked);
	}
}

void UWDSquadEntryWidget::BuildDefaultLayout()
{
	using namespace WDSquadMenuStyle;

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Root"));
	Background->SetBrushColor(Row);
	Background->SetPadding(FMargin(RowPadding));
	WidgetTree->RootWidget = Background;

	UVerticalBox* Rows = WidgetTree->ConstructWidget<UVerticalBox>();
	Background->SetContent(Rows);

	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
	NameText = MakeText(*WidgetTree, 14, Text);
	if (UHorizontalBoxSlot* NameSlot = Header->AddChildToHorizontalBox(NameText))
	{
		NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		NameSlot->SetVerticalAlignment(VAlign_Center);
	}
	CountText = MakeText(*WidgetTree, 12, DimText);
	AddColumn(*WidgetTree, Header, CountText, CountWidth);
	StatusText = MakeText(*WidgetTree, 12, DimText);
	AddColumn(*WidgetTree, Header, StatusText, StatusWidth);
	JoinButton = MakeButton(*WidgetTree, NSLOCTEXT("WDSquadMenu", "Join", "JOIN"));
	AddColumn(*WidgetTree, Header, JoinButton, ButtonWidth);
	Rows->AddChildToVerticalBox(Header);

	UVerticalBox* Members = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MemberList"));
	if (UVerticalBoxSlot* MembersSlot = Rows->AddChildToVerticalBox(Members))
	{
		MembersSlot->SetPadding(FMargin(MemberIndent, RowSpacing, 0.f, 0.f));
	}
	MemberList = Members;
}

void UWDSquadEntryWidget::SetSquad(const FWDSquad& Squad, const FText& Name, int32 MaxSize, const AWDPlayerState* LocalPlayer, EWDSquadResult JoinCheck)
{
	using namespace WDSquadMenuStyle;

	SquadId = Squad.Id;
	const bool bOwnSquad = Squad.HasMember(LocalPlayer);
	const bool bLocalLeads = LocalPlayer && Squad.GetLeader() == LocalPlayer;

	if (NameText)
	{
		NameText->SetText(Name);
		NameText->SetColorAndOpacity(FSlateColor(bOwnSquad ? Money : Text));
	}
	if (CountText)
	{
		CountText->SetText(FText::Format(NSLOCTEXT("WDSquadMenu", "Count", "{0}/{1}"), FText::AsNumber(Squad.Members.Num()), FText::AsNumber(MaxSize)));
	}
	if (StatusText)
	{
		FText Status;
		FLinearColor Color = DimText;
		if (bOwnSquad)
		{
			Status = NSLOCTEXT("WDSquadMenu", "YourSquad", "YOUR SQUAD");
			Color = Money;
		}
		else if (Squad.bLocked)
		{
			Status = NSLOCTEXT("WDSquadMenu", "Locked", "LOCKED");
			Color = Bad;
		}
		else if (JoinCheck == EWDSquadResult::Full)
		{
			Status = NSLOCTEXT("WDSquadMenu", "Full", "FULL");
			Color = Warning;
		}
		StatusText->SetText(Status);
		StatusText->SetColorAndOpacity(FSlateColor(Color));
	}
	if (JoinButton)
	{
		JoinButton->SetVisibility(bOwnSquad ? ESlateVisibility::Hidden : ESlateVisibility::Visible);
		JoinButton->SetIsEnabled(JoinCheck == EWDSquadResult::Success);
	}

	// Reuse the member lines; members change one at a time
	if (!MemberList || !MemberClass)
	{
		return;
	}
	while (MemberWidgets.Num() > Squad.Members.Num())
	{
		if (UWDSquadMemberWidget* Extra = MemberWidgets.Pop())
		{
			Extra->OnPromoteClicked.Unbind();
			Extra->OnKickClicked.Unbind();
			Extra->RemoveFromParent();
		}
	}
	while (MemberWidgets.Num() < Squad.Members.Num())
	{
		UWDSquadMemberWidget* Line = CreateWidget<UWDSquadMemberWidget>(this, MemberClass);
		if (!Line)
		{
			return;
		}
		Line->OnPromoteClicked.BindUObject(this, &ThisClass::HandlePromoteClicked);
		Line->OnKickClicked.BindUObject(this, &ThisClass::HandleKickClicked);
		if (UVerticalBoxSlot* LineSlot = Cast<UVerticalBoxSlot>(MemberList->AddChild(Line)))
		{
			LineSlot->SetPadding(FMargin(0.f, 0.f, 0.f, ButtonGap));
		}
		MemberWidgets.Add(Line);
	}
	for (int32 Index = 0; Index < Squad.Members.Num(); ++Index)
	{
		AWDPlayerState* SquadMember = Squad.Members[Index];
		const bool bLocal = SquadMember && SquadMember == LocalPlayer;
		MemberWidgets[Index]->SetMember(SquadMember, Index == 0, bLocal, bLocalLeads && !bLocal && SquadMember);
	}
}

void UWDSquadEntryWidget::HandleJoinButtonClicked()
{
	OnJoinClicked.ExecuteIfBound(SquadId);
}

void UWDSquadEntryWidget::HandlePromoteClicked(AWDPlayerState* Member)
{
	OnPromoteClicked.ExecuteIfBound(Member);
}

void UWDSquadEntryWidget::HandleKickClicked(AWDPlayerState* Member)
{
	OnKickClicked.ExecuteIfBound(Member);
}

// ---- Menu

UWDSquadMenuWidget::UWDSquadMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	EntryClass = UWDSquadEntryWidget::StaticClass();
	TeamButtonClass = UWDTeamButtonWidget::StaticClass();
}

const UInputAction* UWDSquadMenuWidget::GetToggleAction(const UWDPlayerInputConfig& Config) const
{
	return Config.SquadAction;
}

void UWDSquadMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// A Blueprint subclass with its own layout already has a root
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (CreateButton)
	{
		CreateButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCreateClicked);
	}
	if (LeaveButton)
	{
		LeaveButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleLeaveClicked);
	}
	if (LockButton)
	{
		LockButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleLockClicked);
	}
}

void UWDSquadMenuWidget::BuildDefaultLayout()
{
	using namespace WDSquadMenuStyle;

	// Dims the game behind and catches clicks beside the panel
	UBorder* Root = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Root"));
	Root->SetBrushColor(Backdrop);
	Root->SetHorizontalAlignment(HAlign_Center);
	Root->SetVerticalAlignment(VAlign_Center);
	WidgetTree->RootWidget = Root;

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrushColor(Panel);
	Background->SetPadding(FMargin(PanelPadding));
	Root->SetContent(Background);

	// Fixed width so the panel does not shift as squads come and go
	USizeBox* Width = WidgetTree->ConstructWidget<USizeBox>();
	Width->SetWidthOverride(PanelWidth);
	Background->SetContent(Width);

	UVerticalBox* Rows = WidgetTree->ConstructWidget<UVerticalBox>();
	Width->SetContent(Rows);

	TeamText = MakeText(*WidgetTree, 20, Text);
	Rows->AddChildToVerticalBox(TeamText);
	CloseHintText = MakeText(*WidgetTree, 11, DimText);
	Rows->AddChildToVerticalBox(CloseHintText);

	// The teams to move to, players in brackets
	UHorizontalBox* Teams = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TeamList"));
	if (UVerticalBoxSlot* TeamsSlot = Rows->AddChildToVerticalBox(Teams))
	{
		TeamsSlot->SetPadding(FMargin(0.f, PanelPadding * 0.5f, 0.f, 0.f));
	}
	TeamList = Teams;

	// A large team's squads scroll instead of growing past the screen
	USizeBox* ListHeightBox = WidgetTree->ConstructWidget<USizeBox>();
	ListHeightBox->SetMaxDesiredHeight(ListHeight);
	if (UVerticalBoxSlot* ListSlot = Rows->AddChildToVerticalBox(ListHeightBox))
	{
		ListSlot->SetPadding(FMargin(0.f, PanelPadding * 0.5f));
	}
	UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
	ListHeightBox->SetContent(Scroll);
	UVerticalBox* List = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("EntryList"));
	Scroll->AddChild(List);
	EntryList = List;

	UHorizontalBox* Footer = WidgetTree->ConstructWidget<UHorizontalBox>();
	CreateButton = MakeButton(*WidgetTree, NSLOCTEXT("WDSquadMenu", "Create", "NEW SQUAD"));
	LeaveButton = MakeButton(*WidgetTree, NSLOCTEXT("WDSquadMenu", "Leave", "LEAVE"));
	LockButton = MakeButton(*WidgetTree, NSLOCTEXT("WDSquadMenu", "Lock", "LOCK"));
	LockText = Cast<UTextBlock>(LockButton->GetContent());
	for (UButton* FooterButton : { CreateButton.Get(), LeaveButton.Get(), LockButton.Get() })
	{
		if (UHorizontalBoxSlot* ButtonSlot = Footer->AddChildToHorizontalBox(FooterButton))
		{
			ButtonSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			ButtonSlot->SetPadding(FMargin(ButtonGap, 0.f));
		}
	}
	Rows->AddChildToVerticalBox(Footer);

	MessageText = MakeText(*WidgetTree, 12, Text);
	if (UVerticalBoxSlot* MessageSlot = Rows->AddChildToVerticalBox(MessageText))
	{
		MessageSlot->SetPadding(FMargin(0.f, RowSpacing, 0.f, 0.f));
	}
}

void UWDSquadMenuWidget::NativeOnActivated()
{
	// Set up before activating, which moves focus to NativeGetDesiredFocusTarget
	Bind();
	ShowMessage(FText::GetEmpty(), WDUIStyle::Text);
	Refresh();

	Super::NativeOnActivated();
}

void UWDSquadMenuWidget::NativeOnDeactivated()
{
	Unbind();

	Super::NativeOnDeactivated();
}

UWidget* UWDSquadMenuWidget::NativeGetDesiredFocusTarget() const
{
	// The first squad that can be joined, then the footer, for gamepad navigation; without one the menu focuses itself
	for (const UWDSquadEntryWidget* Entry : Entries)
	{
		UButton* Button = Entry ? Entry->GetJoinButton() : nullptr;
		if (Button && Button->GetIsEnabled() && Button->IsVisible())
		{
			return Button;
		}
	}
	for (UButton* Button : { CreateButton.Get(), LeaveButton.Get() })
	{
		if (Button && Button->GetIsEnabled())
		{
			return Button;
		}
	}
	return Super::NativeGetDesiredFocusTarget();
}

void UWDSquadMenuWidget::Bind()
{
	if (bBound)
	{
		return;
	}
	bBound = true;

	Controller = GetOwningPlayer<AWDPlayerController>();
	PlayerState = GetOwningPlayerState<AWDPlayerState>();
	const UWorld* World = GetWorld();
	GameState = World ? World->GetGameState<AWDGameState>() : nullptr;
	Squads = UWDSquadComponent::Get(this);

	if (UWDSquadComponent* SquadComponent = Squads.Get())
	{
		SquadComponent->OnSquadsChanged.AddUObject(this, &ThisClass::HandleSquadsChanged);
	}
	if (AWDGameState* WDGameState = GameState.Get())
	{
		WDGameState->OnPlayersChanged.AddUObject(this, &ThisClass::HandlePlayersChanged);
	}
	if (AWDPlayerState* WDPlayerState = PlayerState.Get())
	{
		WDPlayerState->OnTeamChanged.AddUniqueDynamic(this, &ThisClass::HandleTeamChanged);
	}
	if (AWDPlayerController* WDController = Controller.Get())
	{
		WDController->OnSquadResult.AddUObject(this, &ThisClass::HandleSquadResult);
		WDController->OnTeamChangeResult.AddUObject(this, &ThisClass::HandleTeamChangeResult);
	}
}

void UWDSquadMenuWidget::Unbind()
{
	if (!bBound)
	{
		return;
	}
	bBound = false;

	if (UWDSquadComponent* SquadComponent = Squads.Get())
	{
		SquadComponent->OnSquadsChanged.RemoveAll(this);
	}
	if (AWDGameState* WDGameState = GameState.Get())
	{
		WDGameState->OnPlayersChanged.RemoveAll(this);
	}
	if (AWDPlayerState* WDPlayerState = PlayerState.Get())
	{
		WDPlayerState->OnTeamChanged.RemoveDynamic(this, &ThisClass::HandleTeamChanged);
	}
	if (AWDPlayerController* WDController = Controller.Get())
	{
		WDController->OnSquadResult.RemoveAll(this);
		WDController->OnTeamChangeResult.RemoveAll(this);
	}
}

void UWDSquadMenuWidget::HandleSquadsChanged(UWDSquadComponent* InSquads)
{
	Refresh();
}

void UWDSquadMenuWidget::HandlePlayersChanged(AWDGameState* InGameState)
{
	// Members' PlayerStates may have just arrived
	Refresh();
}

void UWDSquadMenuWidget::HandleTeamChanged(AWDPlayerState* InPlayerState, FGenericTeamId NewTeamId)
{
	Refresh();
}

void UWDSquadMenuWidget::HandleTeamChangeResult(EWDTeamChangeResult Result, int32 Team)
{
	const bool bMoved = Result == EWDTeamChangeResult::Changed || Result == EWDTeamChangeResult::Balanced;
	ShowMessage(AWDPlayerController::DescribeTeamChange(Result, Team), bMoved ? WDUIStyle::Text : WDUIStyle::Bad);
}

void UWDSquadMenuWidget::HandleTeamClicked(int32 Team)
{
	if (AWDPlayerController* WDController = Controller.Get())
	{
		WDController->ServerRequestTeamChange(static_cast<uint8>(Team));
	}
}

void UWDSquadMenuWidget::HandleSquadResult(EWDSquadResult Result)
{
	if (Result == EWDSquadResult::Success)
	{
		ShowMessage(FText::GetEmpty(), WDUIStyle::Text);
	}
	else
	{
		ShowMessage(DescribeResult(Result), WDUIStyle::Bad);
	}
	OnSquadResult(Result);
}

void UWDSquadMenuWidget::HandleJoinClicked(int32 SquadId)
{
	if (AWDPlayerController* WDController = Controller.Get())
	{
		WDController->ServerJoinSquad(SquadId);
	}
}

void UWDSquadMenuWidget::HandlePromoteClicked(AWDPlayerState* Member)
{
	AWDPlayerController* WDController = Controller.Get();
	if (WDController && Member)
	{
		WDController->ServerPromoteSquadMember(Member);
	}
}

void UWDSquadMenuWidget::HandleKickClicked(AWDPlayerState* Member)
{
	AWDPlayerController* WDController = Controller.Get();
	if (WDController && Member)
	{
		WDController->ServerKickSquadMember(Member);
	}
}

void UWDSquadMenuWidget::HandleCreateClicked()
{
	if (AWDPlayerController* WDController = Controller.Get())
	{
		WDController->ServerCreateSquad();
	}
}

void UWDSquadMenuWidget::HandleLeaveClicked()
{
	if (AWDPlayerController* WDController = Controller.Get())
	{
		WDController->ServerLeaveSquad();
	}
}

void UWDSquadMenuWidget::HandleLockClicked()
{
	const UWDSquadComponent* SquadComponent = Squads.Get();
	const FWDSquad* OwnSquad = SquadComponent ? SquadComponent->FindSquadOf(PlayerState.Get()) : nullptr;
	AWDPlayerController* WDController = Controller.Get();
	if (WDController && OwnSquad)
	{
		WDController->ServerSetSquadLocked(!OwnSquad->bLocked);
	}
}

void UWDSquadMenuWidget::Refresh()
{
	using namespace WDSquadMenuStyle;

	const UWDSquadComponent* SquadComponent = Squads.Get();
	const AWDPlayerState* WDPlayerState = PlayerState.Get();
	const int32 Team = WDPlayerState ? WDPlayerState->GetTeamIndex() : INDEX_NONE;

	if (TeamText)
	{
		TeamText->SetText(Team == INDEX_NONE
			? NSLOCTEXT("WDSquadMenu", "Title", "SQUADS")
			: FText::Format(NSLOCTEXT("WDSquadMenu", "TeamTitle", "SQUADS - {0}"), AWDGameState::GetTeamName(Team).ToUpper()));
	}

	RefreshTeams();

	const TArray<const FWDSquad*> TeamSquads = SquadComponent && Team != INDEX_NONE ? SquadComponent->GetTeamSquads(Team) : TArray<const FWDSquad*>();

	// Reuse the entries; squads change one at a time
	while (Entries.Num() > TeamSquads.Num())
	{
		if (UWDSquadEntryWidget* Extra = Entries.Pop())
		{
			Extra->OnJoinClicked.Unbind();
			Extra->OnPromoteClicked.Unbind();
			Extra->OnKickClicked.Unbind();
			Extra->RemoveFromParent();
		}
	}
	while (EntryList && EntryClass && Entries.Num() < TeamSquads.Num())
	{
		UWDSquadEntryWidget* Entry = CreateWidget<UWDSquadEntryWidget>(this, EntryClass);
		if (!Entry)
		{
			break;
		}
		Entry->OnJoinClicked.BindUObject(this, &ThisClass::HandleJoinClicked);
		Entry->OnPromoteClicked.BindUObject(this, &ThisClass::HandlePromoteClicked);
		Entry->OnKickClicked.BindUObject(this, &ThisClass::HandleKickClicked);
		if (UVerticalBoxSlot* EntrySlot = Cast<UVerticalBoxSlot>(EntryList->AddChild(Entry)))
		{
			EntrySlot->SetPadding(FMargin(0.f, 0.f, 0.f, RowSpacing));
		}
		Entries.Add(Entry);
	}
	for (int32 Index = 0; Index < Entries.Num(); ++Index)
	{
		const FWDSquad& Squad = *TeamSquads[Index];
		Entries[Index]->SetSquad(Squad, SquadComponent->GetSquadName(Squad), SquadComponent->GetMaxSquadSize(), WDPlayerState,
			SquadComponent->CanJoin(WDPlayerState, Squad));
	}

	const FWDSquad* OwnSquad = SquadComponent ? SquadComponent->FindSquadOf(WDPlayerState) : nullptr;
	const bool bLeader = OwnSquad && OwnSquad->GetLeader() == WDPlayerState;
	if (CreateButton)
	{
		// Leading a squad of one already is the same as a new squad
		CreateButton->SetIsEnabled(Team != INDEX_NONE && !(OwnSquad && OwnSquad->Members.Num() == 1));
	}
	if (LeaveButton)
	{
		LeaveButton->SetIsEnabled(OwnSquad != nullptr);
	}
	if (LockButton)
	{
		LockButton->SetIsEnabled(bLeader);
	}
	if (LockText)
	{
		LockText->SetText(OwnSquad && OwnSquad->bLocked ? NSLOCTEXT("WDSquadMenu", "Unlock", "UNLOCK") : NSLOCTEXT("WDSquadMenu", "Lock", "LOCK"));
	}
}

void UWDSquadMenuWidget::RefreshTeams()
{
	using namespace WDSquadMenuStyle;

	const AWDGameState* WDGameState = GameState.Get();
	const AWDPlayerState* WDPlayerState = PlayerState.Get();
	const TArray<int32> Counts = WDGameState ? WDGameState->GetTeamPlayerCounts() : TArray<int32>();

	while (TeamButtons.Num() > Counts.Num())
	{
		if (UWDTeamButtonWidget* Extra = TeamButtons.Pop())
		{
			Extra->OnClicked.Unbind();
			Extra->RemoveFromParent();
		}
	}
	while (TeamList && TeamButtonClass && TeamButtons.Num() < Counts.Num())
	{
		UWDTeamButtonWidget* TeamButton = CreateWidget<UWDTeamButtonWidget>(this, TeamButtonClass);
		if (!TeamButton)
		{
			break;
		}
		TeamButton->OnClicked.BindUObject(this, &ThisClass::HandleTeamClicked);
		if (UHorizontalBoxSlot* ButtonSlot = Cast<UHorizontalBoxSlot>(TeamList->AddChild(TeamButton)))
		{
			ButtonSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			ButtonSlot->SetPadding(FMargin(ButtonGap, 0.f));
		}
		TeamButtons.Add(TeamButton);
	}
	for (int32 Team = 0; Team < TeamButtons.Num(); ++Team)
	{
		const bool bOwnTeam = WDPlayerState && WDPlayerState->GetTeamIndex() == Team;
		const bool bAllowed = WDGameState && WDGameState->CheckTeamChange(WDPlayerState, Team) == EWDTeamChangeResult::Changed;
		TeamButtons[Team]->SetTeam(Team, Counts[Team], bOwnTeam, bAllowed);
	}
}

void UWDSquadMenuWidget::ShowMessage(const FText& Message, const FLinearColor& Color)
{
	if (MessageText)
	{
		MessageText->SetText(Message);
		MessageText->SetColorAndOpacity(FSlateColor(Color));
	}
}

FText UWDSquadMenuWidget::DescribeResult(EWDSquadResult Result)
{
	switch (Result)
	{
	case EWDSquadResult::Success:
		return FText::GetEmpty();
	case EWDSquadResult::NoTeam:
		return NSLOCTEXT("WDSquadMenu", "NoTeam", "You are not on a team yet.");
	case EWDSquadResult::NotFound:
		return NSLOCTEXT("WDSquadMenu", "NotFound", "That squad no longer exists.");
	case EWDSquadResult::WrongTeam:
		return NSLOCTEXT("WDSquadMenu", "WrongTeam", "That squad is on the other team.");
	case EWDSquadResult::Full:
		return NSLOCTEXT("WDSquadMenu", "SquadFull", "That squad is full.");
	case EWDSquadResult::Locked:
		return NSLOCTEXT("WDSquadMenu", "SquadLocked", "That squad's leader has locked it.");
	case EWDSquadResult::AlreadyMember:
		return NSLOCTEXT("WDSquadMenu", "AlreadyMember", "You are already in that squad.");
	case EWDSquadResult::NotLeader:
		return NSLOCTEXT("WDSquadMenu", "NotLeader", "Only the squad leader can do that.");
	case EWDSquadResult::NotMember:
		return NSLOCTEXT("WDSquadMenu", "NotMember", "That player is not in your squad.");
	case EWDSquadResult::BotCannotLead:
		return NSLOCTEXT("WDSquadMenu", "BotCannotLead", "A bot cannot lead a squad with players in it.");
	}
	return FText::GetEmpty();
}
