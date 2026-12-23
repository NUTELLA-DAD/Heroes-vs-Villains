#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Rules/RBView.h"
#include "RBGameMode.generated.h"

class ARBDirector;
class ARBHero;
class ARBWorldFx;

UCLASS()
class ARBGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ARBGameMode();
	virtual void StartPlay() override;

	UPROPERTY() TArray<TObjectPtr<ARBHero>> Heroes;
	UPROPERTY() TObjectPtr<ARBDirector> Director;
};

UCLASS()
class ARBPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;
	void Play(int32 HeroIndex);
	bool bShowHelp = true;
	bool bHandsOff = false; // the reel is playing
	RB::FViewChoice View;

private:
	void ChangeView();
};

UCLASS()
class ARBHud : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawBubbles(const ARBWorldFx* Fx, float W, float H, float U);
	void DrawFoes(const ARBHero* Hero, float W, float H, float U);
	void Centred(const FString& Text, float X, float Y, float Scale, const FLinearColor& Color);
};
