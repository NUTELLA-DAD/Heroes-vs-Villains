#pragma once

#include "CoreMinimal.h"
#include "RBCharacter.h"
#include "RBBoss.generated.h"

// THE LANDLORD: a giant who has come to evict the whole borough.
// Its shell shrugs off ordinary hits. A bounced beam or a hurled body cracks the shell for a few seconds.
UCLASS()
class ARBBoss : public ARBCharacter
{
	GENERATED_BODY()

public:
	ARBBoss();
	virtual void Tick(float DeltaSeconds) override;
	virtual void TakeHit(float Amount, const FVector& Launch, AActor* Source, bool bBouncedBeam) override;
	bool IsCracked() const { return CrackedLeft > 0.f; }

protected:
	virtual void BuildBody() override;
	virtual void OnKnockedOut(AActor* Source) override;

private:
	float CrackedLeft = 0.f;
	float StompIn = 4.f;
	float WarnLeft = 0.f;
	float LookIn = 0.f;
	TWeakObjectPtr<ARBCharacter> Prey;
	FVector BeamAt = FVector::ZeroVector;
	float ThrowIn = 6.f;
	float BeamIn = 7.f;
	float BeamLeft = 0.f;
	float BeamTick = 0.f;
};
