#pragma once

#include "CoreMinimal.h"
#include "RBLoose.h"
#include "RBProp.generated.h"

UENUM()
enum class ERBProp : uint8 { Tree, Lamp, Signal, Sign, Planter, Bin, Hydrant, Mailbox, Slab };

// Street furniture. Stands still until something hits it hard enough, then becomes a loose physics object.
UCLASS()
class ARBProp : public ARBLoose
{
	GENERATED_BODY()

public:
	ARBProp();
	void Assemble(ERBProp Kind, const FLinearColor& Color);
	void KnockLoose(const FVector& Velocity);
	// Lights the lamp that matches what traffic is told at this junction. Only signals do anything.
	void ShowSignal(double Time);

	virtual RB::ELoad LoadKind() const override { return Kind == ERBProp::Planter || Kind >= ERBProp::Bin ? RB::ELoad::Light : RB::ELoad::Pole; }
	virtual int32 LoadWeight() const override { return Kind == ERBProp::Bin || Kind == ERBProp::Hydrant ? 1 : Kind == ERBProp::Planter || Kind == ERBProp::Mailbox || Kind == ERBProp::Sign ? 2 : 3; }
	virtual bool IsMetal() const override { return Kind != ERBProp::Tree && Kind != ERBProp::Planter && Kind != ERBProp::Slab; }
	virtual void LetGoBy(ARBCharacter* By, const FVector& Velocity) override;

protected:
	virtual void Loosen() override;

private:
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Lamps; // red, amber and green, for each side
	int32 Lit = -1;
	ERBProp Kind = ERBProp::Bin;
	bool bLoose = false;
};
