// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDFirstPersonArmsAnimInstance.h"
#include "Animation/AnimNodeBase.h"
#include "BonePose.h"
#include "Character/WDCharacter.h"
#include "Character/WDHandPose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "TwoBoneIK.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"

namespace WDFirstPersonArms
{
	// Elbows hang down and a little out to the side, in the mesh's component space (+X is the body's left)
	constexpr float ElbowOut = 15.f;
	constexpr float ElbowDown = 40.f;
	// How far each knuckle bends around the grip
	constexpr float FingerCurl = 45.f;
	const FName WeaponSocketName(TEXT("Weapon"));

	FCompactPoseBoneIndex FindBone(const FBoneContainer& Bones, const TCHAR* Name)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	}

	/** Bends upper arm and forearm so the hand lands on HandTransform, the elbow toward ElbowOffset from the limb's middle. */
	void SolveArm(FCSPose<FCompactPose>& Pose, const FBoneContainer& Bones, const TCHAR* UpperArmName, const TCHAR* LowerArmName,
		const TCHAR* HandName, const FTransform& HandTransform, const FVector& ElbowOffset)
	{
		const FCompactPoseBoneIndex UpperArm = FindBone(Bones, UpperArmName);
		const FCompactPoseBoneIndex LowerArm = FindBone(Bones, LowerArmName);
		const FCompactPoseBoneIndex Hand = FindBone(Bones, HandName);
		if (!UpperArm.IsValid() || !LowerArm.IsValid() || !Hand.IsValid())
		{
			return;
		}

		FTransform UpperArmTransform = Pose.GetComponentSpaceTransform(UpperArm);
		FTransform LowerArmTransform = Pose.GetComponentSpaceTransform(LowerArm);
		FTransform HandBoneTransform = Pose.GetComponentSpaceTransform(Hand);
		const FVector Elbow = (UpperArmTransform.GetLocation() + HandTransform.GetLocation()) * 0.5f + ElbowOffset;
		AnimationCore::SolveTwoBoneIK(UpperArmTransform, LowerArmTransform, HandBoneTransform, Elbow, HandTransform.GetLocation(), false, 1.0, 1.0);
		HandBoneTransform.SetRotation(HandTransform.GetRotation());

		const FBoneTransform Transforms[] = { { UpperArm, UpperArmTransform }, { LowerArm, LowerArmTransform }, { Hand, HandBoneTransform } };
		Pose.SafeSetCSBoneTransforms(MakeArrayView(Transforms));
	}
}

FAnimInstanceProxy* UWDFirstPersonArmsAnimInstance::CreateAnimInstanceProxy()
{
	return new FWDFirstPersonArmsAnimInstanceProxy(this);
}

void FWDFirstPersonArmsAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	bHasWeapon = false;
	const USkeletalMeshComponent* Mesh = InAnimInstance->GetSkelMeshComponent();
	const AWDCharacter* Character = Cast<AWDCharacter>(InAnimInstance->GetOwningActor());
	const AWDWeapon* CurrentWeapon = Character && Character->GetEquipment() ? Character->GetEquipment()->GetCurrentWeapon() : nullptr;
	const USkeletalMesh* MeshAsset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	const USkeletalMeshSocket* Socket = MeshAsset ? MeshAsset->FindSocket(WDFirstPersonArms::WeaponSocketName) : nullptr;
	if (!CurrentWeapon || !Socket)
	{
		return;
	}

	// Both hang off the first-person rig, so this holds steady however the rig moves
	bHasWeapon = true;
	Weapon = CurrentWeapon->GetFirstPersonMesh()->GetComponentTransform().GetRelativeTransform(Mesh->GetComponentTransform());
	Weapon.SetScale3D(FVector::OneVector);
	WeaponSocket = Socket->GetSocketLocalTransform();
	bTwoHanded = CurrentWeapon->bTwoHandedHold;
	LeftHandGrip = CurrentWeapon->LeftHandGripLocation;
}

bool FWDFirstPersonArmsAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	using namespace WDFirstPersonArms;

	// Without a weapon the arms hang in the reference pose, below the view
	Output.ResetToRefPose();
	if (!bHasWeapon)
	{
		return true;
	}

	WDHandPose::CurlFingers(Output.Pose, TEXT("r"), FingerCurl);
	if (bTwoHanded)
	{
		WDHandPose::CurlFingers(Output.Pose, TEXT("l"), FingerCurl);
	}

	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);

	// The weapon meshes face +Y with +Z up like the arms, so the hand socket fits the grip as it does on the body
	const FTransform SocketInverse = WeaponSocket.Inverse();
	SolveArm(Pose, Bones, TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), SocketInverse * Weapon, FVector(-ElbowOut, 0.f, -ElbowDown));

	if (bTwoHanded)
	{
		// The left hand grips like a right hand would, mirrored across the weapon. Mirrored left bones' axes are the
		// right bones' turned half a turn about X.
		const FVector GripPoint = Weapon.TransformPosition(LeftHandGrip);
		const FTransform RightLikeHand = SocketInverse * FTransform(Weapon.GetRotation(), GripPoint);
		const FVector Across = Weapon.GetRotation().GetAxisX();
		const FVector Offset = RightLikeHand.GetLocation() - GripPoint;
		const FVector HandLLocation = GripPoint + Offset - 2.f * FVector::DotProduct(Offset, Across) * Across;
		const FQuat HandLRotation = FQuat(Across, PI) * RightLikeHand.GetRotation();
		SolveArm(Pose, Bones, TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), FTransform(HandLRotation, HandLLocation), FVector(ElbowOut, 0.f, -ElbowDown));
	}

	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
	return true;
}
