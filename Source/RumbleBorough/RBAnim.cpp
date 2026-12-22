#include "RBAnim.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AnimSequence.h"

void URBAnim::Wear(const TArray<UAnimSequence*>& InClips, float WalkCycle, float RunCycle)
{
	Clips.Empty();
	Mix = RB::FMotionMix();
	Mix.WalkCycle = WalkCycle;
	Mix.RunCycle = RunCycle;
	for (int32 I = 0; I < RB::MoveCount; ++I)
	{
		UAnimSequence* Clip = InClips.IsValidIndex(I) ? InClips[I] : nullptr;
		Clips.Add(Clip);
		Mix.Length[I] = Clip ? Clip->GetPlayLength() : 0.f;
	}
	// Start everyone at a different moment, so a crowd does not breathe in step.
	Mix.Time[0] = FMath::FRandRange(0.f, FMath::Max(0.01f, Mix.Length[0]));
}

void URBAnim::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	Mix.Update(Wanted, WantedSpeed, DeltaSeconds, WantedArms);
}

void URBAnim::Collect(TArray<FRBPlay>& Out) const
{
	for (int32 I = 0; I < Clips.Num(); ++I)
	{
		if (!Clips[I] || (Mix.Weight[I] <= 0.f && Mix.Upper[I] <= 0.f)) continue;
		FRBPlay Play;
		Play.Clip = Clips[I].Get();
		Play.Time = Mix.Time[I];
		Play.Weight = Mix.Weight[I];
		Play.Upper = Mix.Upper[I];
		Play.bLoop = !RB::IsOnce(static_cast<RB::EMove>(I));
		Out.Add(Play);
	}
}

void FRBAnimProxy::PreUpdate(UAnimInstance* Instance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
	Plays.Reset();
	if (const URBAnim* Anim = Cast<URBAnim>(Instance)) Anim->Collect(Plays);
}

bool FRBAnimProxy::Evaluate(FPoseContext& Output)
{
	// Bones come parents first, so one pass finds everything that hangs off the lower spine.
	static const FName Waist(TEXT("spine_01"));
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	TArray<bool, TInlineAllocator<64>> IsUpper;
	IsUpper.SetNumZeroed(Output.Pose.GetNumBones());
	for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
	{
		const FCompactPoseBoneIndex Parent = Output.Pose.GetParentBoneIndex(Bone);
		IsUpper[Bone.GetInt()] = (Parent.IsValid() && IsUpper[Parent.GetInt()]) || Bones.GetReferenceSkeleton().GetBoneName(Bones.MakeMeshPoseIndex(Bone).GetInt()) == Waist;
	}

	Output.ResetToRefPose();
	float Total[2] = {};
	for (const FRBPlay& Play : Plays)
	{
		FPoseContext Sample(Output);
		FAnimationPoseData Data(Sample);
		Play.Clip->GetAnimationPose(Data, FAnimExtractContext(Play.Time, false, FDeltaTimeRecord(), Play.bLoop));
		// Folding clips in one at a time, each by its share so far, gives the weighted average of them all.
		const float Weights[2] = { Play.Weight, Play.Upper };
		Total[0] += Weights[0];
		Total[1] += Weights[1];
		for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
		{
			const int32 Half = IsUpper[Bone.GetInt()] ? 1 : 0;
			if (Weights[Half] <= 0.f) continue;
			if (Total[Half] <= Weights[Half]) Output.Pose[Bone] = Sample.Pose[Bone];
			else Output.Pose[Bone].BlendWith(Sample.Pose[Bone], Weights[Half] / Total[Half]);
		}
	}
	// The skeletons are drawn in metres with a root bone 100 times life size, but the clips have a root of 1, which would shrink everyone to 2 cm.
	const FCompactPoseBoneIndex Root(0);
	if (Output.Pose.GetNumBones() > 0) Output.Pose[Root].SetScale3D(Bones.GetRefPoseTransform(Root).GetScale3D());
	Output.Pose.NormalizeRotations();
	return true;
}
