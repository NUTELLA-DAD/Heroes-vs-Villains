#include "RBShowcase.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RBBuilding.h"
#include "RBCity.h"
#include "RBCombat.h"
#include "RBWorldFx.h"

DEFINE_LOG_CATEGORY_STATIC(LogRBShowcase, Log, All);

namespace
{
	constexpr float WarmUp = 1.5f;
	constexpr float GlideEnd = 5.f;
	constexpr float FirstSlam = 6.f;
	constexpr float BigSlam = 9.f;
	constexpr float SlowMotion = 2.f;
	constexpr float RetryFrom = 13.f;
	constexpr float SceneLength = 20.f;
}

ARBShowcase::ARBShowcase()
{
	PrimaryActorTick.bCanEverTick = true;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	SetRootComponent(Camera);
	Camera->SetFieldOfView(90.f);
}

bool ARBShowcase::IsRequested() { return FParse::Param(FCommandLine::Get(), TEXT("Showcase")); }

bool ARBShowcase::PickBuilding()
{
	// Prefer blocks approached through the city, seen from their sunlit corner.
	TArray<ARBBuilding*> Best, Fit;
	for (TActorIterator<ARBBuilding> It(GetWorld()); It; ++It)
	{
		const int32 Stories = FMath::RoundToInt32(It->Height() / RB::StoryHeight);
		if (It->IsDown() || It->Integrity() < 0.9f || Stories < 5 || Stories > 7 || It->GetLot().Corner() == 0) continue;
		Fit.Add(*It);
		if (It->GetActorLocation().X > 0.0 && It->GetLot().Corner() < 0 && It->GetActorLocation().Y > -RB::PitchY) Best.Add(*It);
	}
	if (Fit.Num() == 0) return false;
	const TArray<ARBBuilding*>& From = Best.Num() > 0 ? Best : Fit;
	Target = From[FMath::RandRange(0, From.Num() - 1)];
	const FVector At = Target->GetActorLocation();
	Side.X = Target->GetLot().Corner();
	Side.Y = At.Y > -RB::PitchY ? -1.0 : 1.0;

	Clock = Slams == 0 && DownAt < 0.f ? -WarmUp : 0.f;
	NextSlam = FirstSlam;
	Slams = 0;
	DownAt = -1.f;
	Frames = 0;
	FrameSeconds = WorstFrame = 0.f;
	bFadingOut = bReported = false;
	UE_LOG(LogRBShowcase, Display, TEXT("Target: %s, %d stories, at %s"), *Target->Label, FMath::RoundToInt32(Target->Height() / RB::StoryHeight), *At.ToCompactString());
	Fade(1.f, 0.f, 0.6f, false);
	return true;
}

void ARBShowcase::Fade(float From, float To, float Seconds, bool bHold)
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && PC->PlayerCameraManager) PC->PlayerCameraManager->StartCameraFade(From, To, Seconds, FLinearColor::Black, false, bHold);
}

void ARBShowcase::Slam(float FallHeight)
{
	const RB::FSlam Hit = RB::SlamFromFall(130.f, 3.f, FallHeight);
	// The first two land on one side. Once that side is gone a repeat would hit nothing, so each later slam moves round the building.
	const FVector Half = Target->HalfSize();
	const FVector Walls[] = { FVector(0, Side.Y, 0), FVector(Side.X, 0, 0), FVector(-Side.X, 0, 0), FVector(0, -Side.Y, 0) };
	const FVector Wall = Walls[FMath::Max(0, Slams - 1) % 4];
	const double Gap = Slams < 2 ? 60.0 : 160.0;
	const FVector Base = Target->GetActorLocation() + Wall * (FMath::Abs(Wall | Half) + Gap) + FVector(0, 0, 20);
	RBCombat::Blast(GetWorld(), Base, Hit.Power, Hit.Radius, nullptr);
	++Slams;
	UE_LOG(LogRBShowcase, Display, TEXT("%.1f s: slam %d, power %.0f, radius %.0f, integrity now %.0f%%"), Clock, Slams, Hit.Power, Hit.Radius, Target->Integrity() * 100.f);
}

void ARBShowcase::MeasureFrame(float RealSeconds)
{
	if (Clock < BigSlam || bReported) return;
	++Frames;
	FrameSeconds += RealSeconds;
	WorstFrame = FMath::Max(WorstFrame, RealSeconds);
	if (Clock < BigSlam + 5.f) return;
	bReported = true;
	UE_LOG(LogRBShowcase, Display, TEXT("Collapse frame rate: %.0f fps average, %.0f fps in the worst frame"), Frames / FrameSeconds, 1.f / WorstFrame);
}

void ARBShowcase::AimCamera()
{
	const FVector Centre = Target->GetActorLocation();
	const double Tall = Target->Height();
	const float T = FMath::Max(0.f, Clock);

	// The corner junction is the only spot far enough back with no other building in the way.
	const double Angle = FMath::DegreesToRadians(38.0 + T * 1.1);
	const double Back = 3000.0 + FMath::Max(0.0, Tall - 1600.0) * 0.6;
	const FVector Orbit = Centre + FVector(Side.X * FMath::Cos(Angle) * Back, Side.Y * FMath::Sin(Angle) * Back, Tall * 0.75);
	const FVector Start = Centre + FVector(Side.X * 9500.0, Side.Y * RB::PitchY * 0.5, Tall * 0.6);
	const double Ease = FMath::InterpEaseInOut(0.0, 1.0, FMath::Clamp(T / GlideEnd, 0.f, 1.f), 1.6f);
	const FVector At = FMath::Lerp(Start, Orbit, Ease);

	const FVector Ahead = Start + FVector(-Side.X * 9000.0, 0, -500);
	const FVector Look = FMath::Lerp(Ahead, Centre + FVector(0, 0, Tall * 0.5), FMath::SmoothStep(0.f, 1.f, FMath::Clamp(T / GlideEnd, 0.f, 1.f)));
	FRotator Turn = (Look - At).Rotation();
	if (const ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()))
	{
		const float Sway = Fx->Shake * Fx->Shake * 0.9f;
		Turn.Pitch += Sway * FMath::PerlinNoise1D(T * 14.f);
		Turn.Yaw += Sway * FMath::PerlinNoise1D(T * 14.f + 40.f);
	}
	SetActorLocationAndRotation(At, Turn);
}

void ARBShowcase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->bAutoManageActiveCameraTarget = false;
		if (PC->GetViewTarget() != this) PC->SetViewTarget(this);
		if (PC->MyHUD) PC->MyHUD->bShowHUD = false;
	}
	if (!Target.IsValid() && !PickBuilding())
	{
		// Everything suitable is rubble: build a fresh city and carry on.
		UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
		SetActorTickEnabled(false);
		return;
	}

	const float RealSeconds = static_cast<float>(FApp::GetDeltaTime());
	Clock += FMath::Min(RealSeconds, 0.1f);
	MeasureFrame(RealSeconds);
	AimCamera();

	if (Clock >= NextSlam && !Target->IsDown())
	{
		if (Slams == 0)
		{
			Slam(0.f);
			NextSlam = BigSlam;
		}
		else
		{
			Slam(6.f * RB::StoryHeight);
			NextSlam = FMath::Max(RetryFrom, Clock + 1.5f);
		}
	}
	const bool bSlow = Clock >= BigSlam && Clock < BigSlam + SlowMotion;
	const float Wanted = bSlow ? 0.4f : 1.f;
	if (GetWorldSettings()->TimeDilation != Wanted) UGameplayStatics::SetGlobalTimeDilation(this, Wanted);

	if (Target->IsDown() && DownAt < 0.f)
	{
		DownAt = Clock;
		UE_LOG(LogRBShowcase, Display, TEXT("%.1f s: building down after %d slams"), Clock, Slams);
	}
	const float End = DownAt < 0.f ? SceneLength : FMath::Max(SceneLength, DownAt + 4.f);
	if (DownAt >= 0.f && Clock > End - 0.6f && !bFadingOut)
	{
		bFadingOut = true;
		Fade(0.f, 1.f, 0.6f, true);
	}
	if (DownAt >= 0.f && Clock > End) Target.Reset();
}
