#pragma once

#include "CoreMinimal.h"
#include "RBHero.h"
#include "Rules/RBCrawl.h"
#include "Rules/RBLine.h"
#include "RBGecko.generated.h"

class UMaterialInterface;

// Gecko, the grapple hero. Swings from buildings by his tongue, crawls on walls, strikes and grabs from far away with the
// same tongue, and blends into the background. The numbers are in Rules/RBCrawl.h, and the swing itself in Rules/RBLine.h.
UCLASS()
class ARBGecko : public ARBHero
{
	GENERATED_BODY()
public:
	ARBGecko();
	virtual void Tick(float DeltaSeconds) override;
	virtual float Notice() const override { return Hide.IsOn() ? RB::FHide::Notice : Super::Notice(); }
	virtual void TakeHit(float Amount, const FVector& Launch, AActor* Source, bool bBouncedBeam) override;
	virtual FVector LineFrom() const override;
	virtual bool GoThrough(const ARBPortal* In, const FVector& Exit, double Yaw, const FVector& Velocity) override;
	ARBTether* FireLine(AActor* Target);

	bool IsClinging() const { return bClinging; }
	bool IsHidden() const { return Hide.IsOn(); }
	bool HasSomeone() const { return Snagged.IsValid(); }
	int32 GetLashes() const { return Lashes; }
protected:
	virtual void BuildBody() override;
	virtual void UsePowers(const FRBInput& Input, float DeltaSeconds) override;
	virtual void PartnerMove() override;
	virtual void Companion(float DeltaSeconds) override;
	virtual void OnKnockedOut(AActor* Source) override;
	virtual void Travel(const FRBInput& Input) override;
	// On a wall the punch button strikes with the tongue instead.
	virtual bool PunchPressed(const FRBInput& Input) const override { return Input.bPrimaryPressed && !bClinging; }
	virtual bool PunchHeld(const FRBInput& Input) const override { return Input.bPrimary && !bClinging; }
	virtual float Wallop() const override { return Hide.IsOn() ? RB::FHide::Ambush : 1.f; }
	virtual void OnBlowLanded(const RB::FStrike& Blow, int32 Victims) override;
	// On a wall the camera keeps out of the bricks, and looks past him when he turns to the street.
	virtual FVector CameraShift(const FVector& Usual) const override;
	virtual bool KeepsCameraShift() const override { return bClinging; }
	virtual RB::EMove OwnMove() const override;
	virtual float StepSpeed() const override;
	virtual void PoseBody(FQuat& Turn, FVector& Middle, float DeltaSeconds) override;
private:
	// Swinging. Finds the best place to swing from: under the crosshair if it will do, otherwise the best corner ahead and above.
	bool FindHook(const FVector& Ahead, FVector& OutHook) const;
	void Hang(const FVector& At);
	void LetGo(bool bJump);
	void Swing(const FRBInput& Input, float DeltaSeconds);
	// Hops over something low in the way, such as a hut on a roof, when there is nothing to hook.
	bool Vault(const FVector& Fore);
	// Trees, lamp posts and friends do not stop someone flying past at speed.
	void SlipPastProps();
	// Gravity and steering, off while something else moves him.
	void Weightless(bool bOn);

	// Walls. Jumping at one and pushing on sticks to it.
	void TryCling(const FRBInput& Input);
	void Cling(const FVector& Normal);
	void Unstick(const FVector& Velocity, float Rest);
	void Crawl(const FRBInput& Input, float DeltaSeconds);
	void RoundCorner(float DeltaSeconds);
	FVector PushOf(const FRBInput& Input) const;

	// The tongue as a weapon.
	void UseTongue(const FRBInput& Input, float DeltaSeconds);
	// At Foe, or at whatever is nearest the crosshair.
	void Lash(ARBCharacter* Foe);
	void Land(bool bHold);
	void Snag(ARBCharacter* Who);
	void ReelIn(const FRBInput& Input, float DeltaSeconds);
	void DropCatch();
	// Pulls himself to something that will not come to him.
	void Zip(const FRBInput& Input, float DeltaSeconds);
	void StopZip();
	void DrawTongue(float DeltaSeconds);

	void Reveal();
	void ShowSkin(bool bBlend);

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Cable;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Tip;
	UPROPERTY() TObjectPtr<UMaterialInterface> Paint;
	TWeakObjectPtr<ARBTether> Tether;

	FVector Hook = FVector::ZeroVector;
	RB::FLine Line;
	TArray<TWeakObjectPtr<AActor>> Passing;
	FVector Asked = FVector::ZeroVector; // the speed given to the engine last frame
	float SearchIn = 0.f;
	float LineOut = 0.f; // how much of the tongue has shot out so far, 0 to 1
	bool bHooked = false;

	bool bClinging = false;
	FVector Out = FVector::ForwardVector; // away from the wall, always level
	FVector Heading = FVector::UpVector;  // the way his head points along it
	double WallAway = RB::FCrawl::Perch;
	float StickIn = 0.f;
	bool bRounding = false;
	double Rounded = 0.0;
	FVector Corner = FVector::ZeroVector, FromFace = FVector::ZeroVector, ToFace = FVector::ZeroVector;
	FQuat Shown = FQuat::Identity; // the body as drawn, which eases into every new pose
	FVector ShownShift = FVector::ZeroVector;
	float ShownShare = 0.f;

	RB::FTongue Tongue;
	TWeakObjectPtr<AActor> Licked;
	FVector LickAt = FVector::ZeroVector;
	float LashLeft = 0.f;
	float LashIn = 0.f; // before he strikes again when someone else is being played
	int32 Lashes = 0;
	bool bLashHeld = false;
	bool bTongueStepped = false; // this frame
	TWeakObjectPtr<ARBCharacter> Snagged;
	float SnagFor = 0.f, Stalled = 0.f;
	bool bZipping = false;
	float ZipFor = 0.f;

	RB::FHide Hide;
	bool bSkinHidden = false;
	bool bTongueHidden = false;
};
