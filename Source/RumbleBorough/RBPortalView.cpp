#include "RBPortalView.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "RBPortal.h"
#include "SceneView.h"

static const TCHAR* GlassPath = TEXT("/Game/RB/M_Portal");

URBPortalView::URBPortalView()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void URBPortalView::Setup(UStaticMeshComponent* InScreen, const TArray<UStaticMeshComponent*>& InSwirl)
{
	Screen = InScreen;
	for (UStaticMeshComponent* Part : InSwirl) Swirl.Add(Part);
	Screen->SetVisibility(false);
	Screen->SetCastShadow(false);
	// Without the material from setup_toon_look.py, portals keep their plain swirl.
	if (!FPackageName::DoesPackageExist(GlassPath)) { SetComponentTickEnabled(false); return; }

	Glass = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, *(FString(GlassPath) + TEXT(".M_Portal"))), this);
	Screen->SetMaterial(0, Glass);

	Picture = NewObject<UTextureRenderTarget2D>(this);
	Picture->RenderTargetFormat = RTF_RGBA16f;
	Picture->InitAutoFormat(960, 540);
	Glass->SetTextureParameterValue(TEXT("View"), Picture);

	Eye = NewObject<USceneCaptureComponent2D>(GetOwner());
	Eye->SetupAttachment(GetOwner()->GetRootComponent());
	Eye->TextureTarget = Picture;
	// Lit but not yet toned: the main picture tones it along with everything else.
	Eye->CaptureSource = SCS_SceneColorHDR;
	Eye->bCaptureEveryFrame = false;
	Eye->bCaptureOnMovement = false;
	Eye->bUseCustomProjectionMatrix = true;
	// The eye is behind the wall the other end sits on, so everything on its side of that wall is cut away.
	Eye->bEnableClipPlane = true;
	Eye->RegisterComponent();
}

void URBPortalView::MatchScreen(int32 Width, int32 Height)
{
	const int32 Wide = FMath::Max(64, FMath::RoundToInt32(Width * Sharpness)), High = FMath::Max(64, FMath::RoundToInt32(Height * Sharpness));
	if (Picture->SizeX != Wide || Picture->SizeY != High) Picture->ResizeTarget(Wide, High);
}

bool URBPortalView::Aim(const ARBPortal& Here, const ARBPortal& There)
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const ULocalPlayer* Local = Player ? Player->GetLocalPlayer() : nullptr;
	if (!Local || !Local->ViewportClient || !Local->ViewportClient->Viewport) return false;
	FSceneViewProjectionData Seen;
	if (!Local->GetProjectionData(Local->ViewportClient->Viewport, Seen)) return false;

	FVector From;
	FRotator Turn;
	Player->GetPlayerViewPoint(From, Turn);
	const RB::FGate& In = Here.GetGate();
	const RB::FGate& Out = There.GetGate();
	const RB::FVec3 At{ From.X, From.Y, From.Z };
	const double Ahead = (At - In.At).Dot(In.Out), Away = (At - In.At).Size();
	// From behind, a portal in the air is just an empty ring, so a portal shield never blocks its caster's view.
	Screen->SetVisibility(Ahead > 0.0);
	// Nothing to draw from far off, or when it is out of the picture.
	if (Ahead <= 0.0 || Away > SeenFrom || !Screen->WasRecentlyRendered(0.25f)) return false;

	auto Carry = [&](const FVector& V) { const RB::FVec3 R = RB::Through(In, Out, { V.X, V.Y, V.Z }); return FVector(R.X, R.Y, R.Z); };
	const RB::FVec3 Behind = RB::PointThrough(In, Out, At);
	const FRotationMatrix Axes(Turn);
	Eye->SetWorldLocationAndRotation(FVector(Behind.X, Behind.Y, Behind.Z), FRotationMatrix::MakeFromXZ(Carry(Axes.GetUnitAxis(EAxis::X)), Carry(Axes.GetUnitAxis(EAxis::Z))).Rotator());
	Eye->CustomProjectionMatrix = Seen.ProjectionMatrix;
	const FVector Way(Out.Out.X, Out.Out.Y, Out.Out.Z);
	Eye->ClipPlaneBase = There.GetActorLocation() + Way * 3.0;
	Eye->ClipPlaneNormal = Way;
	const FIntRect Rect = Seen.GetConstrainedViewRect();
	MatchScreen(Rect.Width(), Rect.Height());
	return true;
}

void URBPortalView::TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaSeconds, TickType, ThisTickFunction);
	if (!Glass) return;
	const ARBPortal* Here = Cast<ARBPortal>(GetOwner());
	const ARBPortal* There = Here->GetTwin();
	for (UStaticMeshComponent* Part : Swirl) Part->SetVisibility(!There);
	if (!There) Screen->SetVisibility(false);
	if (!There || !Aim(*Here, *There)) return;
	Eye->HiddenActors = { const_cast<ARBPortal*>(There) };
	Eye->CaptureSceneDeferred();
}
