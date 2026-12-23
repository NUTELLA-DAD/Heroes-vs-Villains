#pragma once

#include "CoreMinimal.h"
#include "RBHero.h"
#include "Rules/RBLightning.h"
#include "RBLightning.generated.h"

// Lightning Man. Fights with a long mallet: swings of it shoot lightning, throw him high into the air, and the large strike
// calls a bolt down from the sky. The numbers are in Rules/RBLightning.h.
UCLASS()
class ARBLightning : public ARBHero
{
	GENERATED_BODY()
public:
	ARBLightning();
	virtual void Tick(float DeltaSeconds) override;
	virtual bool StandsFirm() const override { return Super::StandsFirm() || (!IsOut() && Mallet.IsSet()); }
	// For the reel's log.
	int32 GetShots() const { return Shots; }
	int32 GetArcs() const { return Arcs; }
	int32 GetBolts() const { return Bolts; }
protected:
	virtual void BuildBody() override;
	virtual void UsePowers(const FRBInput& Input, float DeltaSeconds) override;
	virtual void PartnerMove() override;
	virtual void OnBlowLanded(const RB::FStrike& Blow, int32 Victims) override;
	virtual void OnKnockedOut(AActor* Source) override;
	virtual RB::EMove OwnMove() const override;
private:
	void Begin(RB::FMallet::EAct Act);
	void Shoot();
	// Jumps from someone to the next nearest foe, a few times, getting weaker.
	void Spread(const FVector& From, ARBCharacter* First);
	void Leap();
	void CallDown(const FVector& At);
	void Draw(const FVector& From, const FVector& To, float Width) const;

	RB::FMallet Mallet;
	FVector Push = FVector::ZeroVector; // the way he is asked to go
	TWeakObjectPtr<ARBBulk> Tossed;
	float BoltIn = 0.f;
	int32 SeenBlows = 0;
	int32 Shots = 0, Arcs = 0, Bolts = 0;
	bool bBackSwing = false;
};
