#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Rules/RBMotion.h"
#include "RBAnim.generated.h"

class UAnimSequence;

// One clip at one moment, handed to the animation thread.
struct FRBPlay
{
	const UAnimSequence* Clip = nullptr;
	double Time = 0.0;
	float Weight = 0.f; // hips and legs
	float Upper = 0.f;  // spine_01 and everything on it
	bool bLoop = true;
};

struct FRBAnimProxy : public FAnimInstanceProxy
{
	explicit FRBAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}
	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	TArray<FRBPlay> Plays;
};

// Plays a body's clips, blended by the rules in Rules/RBMotion.h. There is no animation blueprint to set up.
UCLASS(Transient)
class URBAnim : public UAnimInstance
{
	GENERATED_BODY()

public:
	// InClips is indexed by RB::EMove; missing clips are null.
	void Wear(const TArray<UAnimSequence*>& InClips, float WalkCycle, float RunCycle);
	void Ask(RB::EMove Move, float Speed, RB::EMove Arms) { Wanted = Move; WantedSpeed = Speed; WantedArms = Arms; }
	void Restart(RB::EMove Move, float At = 0.f) { Mix.Restart(Move, At); }
	bool Has(RB::EMove Move) const { return Mix.Length[static_cast<int32>(Move)] > 0.f; }

	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	void Collect(TArray<FRBPlay>& Out) const;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FRBAnimProxy(this); }

private:
	UPROPERTY() TArray<TObjectPtr<UAnimSequence>> Clips;
	RB::FMotionMix Mix;
	RB::EMove Wanted = RB::EMove::Idle;
	RB::EMove WantedArms = RB::EMove::Count;
	float WantedSpeed = 0.f;
};
