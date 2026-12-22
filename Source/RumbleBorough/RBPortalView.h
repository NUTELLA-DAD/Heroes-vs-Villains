#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RBPortalView.generated.h"

class ARBPortal;
class UMaterialInstanceDynamic;
class USceneCaptureComponent2D;
class UStaticMeshComponent;
class UTextureRenderTarget2D;

// The live picture inside a portal: what the player would see if it were a hole through to the other end.
// Ticks after the camera has moved, so the picture lines up with the frame it is drawn in.
UCLASS()
class URBPortalView : public UActorComponent
{
	GENERATED_BODY()

public:
	URBPortalView();
	virtual void TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// Screen is the disc that shows the picture. Swirl is what fills the ring until there is one.
	void Setup(UStaticMeshComponent* InScreen, const TArray<UStaticMeshComponent*>& InSwirl);

private:
	bool Aim(const ARBPortal& Here, const ARBPortal& There);
	void MatchScreen(int32 Width, int32 Height);

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Screen;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Swirl;
	UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Eye;
	UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Picture;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Glass;

	// Past this a portal is only a few pixels wide.
	static constexpr double SeenFrom = 9000.0;
	// The picture is a little softer than the screen, which costs about half as much.
	static constexpr float Sharpness = 0.7f;
};
