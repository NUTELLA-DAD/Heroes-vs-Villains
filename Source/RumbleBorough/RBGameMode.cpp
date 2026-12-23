#include "RBGameMode.h"
#include "Camera/PlayerCameraManager.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GlobalRenderResources.h"
#include "InputCoreTypes.h"
#include "RBBoss.h"
#include "RBCity.h"
#include "RBDirector.h"
#include "RBGecko.h"
#include "RBHero.h"
#include "RBLightning.h"
#include "RBNpc.h"
#include "RBReel.h"
#include "RBShowcase.h"
#include "RBWorldFx.h"
#include "Misc/ConfigCacheIni.h"

ARBGameMode::ARBGameMode()
{
	DefaultPawnClass = nullptr;
	PlayerControllerClass = ARBPlayerController::StaticClass();
	HUDClass = ARBHud::StaticClass();
}

void ARBGameMode::StartPlay()
{
	Super::StartPlay();
	UWorld* World = GetWorld();
	World->SpawnActor<ARBWorldFx>();
	ARBCity* City = World->SpawnActor<ARBCity>();
	City->Raise();
	if (ARBShowcase::IsRequested())
	{
		World->SpawnActor<ARBShowcase>();
		return;
	}

	UClass* Classes[] = { ARBBulk::StaticClass(), ARBGecko::StaticClass(), ARBHero1::StaticClass(), ARBKite::StaticClass(), ARBLightning::StaticClass(), ARBKnox::StaticClass(),
		ARBMagnet::StaticClass(), ARBFrost::StaticClass(), ARBGiant::StaticClass() };
	for (int32 I = 0; I < static_cast<int32>(UE_ARRAY_COUNT(Classes)); ++I)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		// In a row on the sidewalk, between the trees and the shopfronts, as traffic stops for anyone in the road.
		Heroes.Add(World->SpawnActor<ARBHero>(Classes[I], FVector(RB::HalfAvenue + 200.0 + I * 190.0, RB::HalfStreet + 205.0, 150), FRotator::ZeroRotator, Params));
	}
	// Teammates never block each other's way.
	for (ARBHero* One : Heroes) for (ARBHero* Other : Heroes) if (One && Other && One != Other) One->MoveIgnoreActorAdd(Other);
	Director = World->SpawnActor<ARBDirector>();
	const bool bReel = ARBReel::IsRequested();
	if (bReel) World->SpawnActor<ARBReel>();
	else Director->Begin(City);
	if (ARBPlayerController* PC = Cast<ARBPlayerController>(World->GetFirstPlayerController())) { PC->bHandsOff = bReel; PC->bShowHelp = !bReel; PC->Play(0); }
}

void ARBPlayerController::Play(int32 HeroIndex)
{
	ARBGameMode* Mode = GetWorld()->GetAuthGameMode<ARBGameMode>();
	if (!Mode || !Mode->Heroes.IsValidIndex(HeroIndex) || Mode->Heroes[HeroIndex] == GetPawn()) return;
	const FRotator Facing = GetControlRotation();
	Possess(Mode->Heroes[HeroIndex]);
	SetControlRotation(Facing);
	SetInputMode(FInputModeGameOnly());
}

namespace
{
	const TCHAR* ViewSection = TEXT("HeroesVsVillains.Camera");
}

void ARBPlayerController::BeginPlay()
{
	Super::BeginPlay();
	SetInputMode(FInputModeGameOnly());
	GConfig->GetFloat(ViewSection, TEXT("Speed"), View.Speed, GGameUserSettingsIni);
	GConfig->GetBool(ViewSection, TEXT("Invert"), View.bInvert, GGameUserSettingsIni);
	GConfig->GetFloat(ViewSection, TEXT("Distance"), View.Distance, GGameUserSettingsIni);
	// Someone may have typed nonsense into the file.
	View.Faster(0);
	View.Closer(0);
}

// The camera keys: minus and plus for speed, I to invert, and the wheel for distance.
void ARBPlayerController::ChangeView()
{
	const int32 Speed = (WasInputKeyJustPressed(EKeys::Equals) || WasInputKeyJustPressed(EKeys::Add) ? 1 : 0) - (WasInputKeyJustPressed(EKeys::Hyphen) || WasInputKeyJustPressed(EKeys::Subtract) ? 1 : 0);
	const int32 Closer = (WasInputKeyJustPressed(EKeys::MouseScrollUp) ? 1 : 0) - (WasInputKeyJustPressed(EKeys::MouseScrollDown) ? 1 : 0);
	const bool bInvert = WasInputKeyJustPressed(EKeys::I);
	if (Speed == 0 && Closer == 0 && !bInvert) return;
	View.Faster(Speed);
	View.Closer(Closer);
	if (bInvert) View.bInvert = !View.bInvert;
	GConfig->SetFloat(ViewSection, TEXT("Speed"), View.Speed, GGameUserSettingsIni);
	GConfig->SetBool(ViewSection, TEXT("Invert"), View.bInvert, GGameUserSettingsIni);
	GConfig->SetFloat(ViewSection, TEXT("Distance"), View.Distance, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
	ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
	if (!Fx || !GetPawn() || (Speed == 0 && !bInvert)) return;
	Fx->Popup(bInvert ? FString(View.bInvert ? TEXT("Up and down inverted") : TEXT("Up and down normal")) : FString::Printf(TEXT("Mouse speed %.1f"), View.Speed), GetPawn()->GetActorLocation() + FVector(0, 0, 160), FLinearColor::White);
}

void ARBPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	const FKey Numbers[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
	const FKey Pad[] = { EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftThumbstick, EKeys::Gamepad_Special_Left };
	for (int32 I = 0; I < static_cast<int32>(UE_ARRAY_COUNT(Numbers)); ++I)
	{
		if (WasInputKeyJustPressed(Numbers[I]) || (I < static_cast<int32>(UE_ARRAY_COUNT(Pad)) && WasInputKeyJustPressed(Pad[I]))) Play(I);
	}
	ChangeView();
	if (WasInputKeyJustPressed(EKeys::H)) bShowHelp = !bShowHelp;

	ARBHero* Hero = Cast<ARBHero>(GetPawn());
	if (!Hero || bHandsOff) return;
	auto Down = [this](const FKey& A, const FKey& B) { return IsInputKeyDown(A) || IsInputKeyDown(B); };
	auto Pressed = [this](const FKey& A, const FKey& B) { return WasInputKeyJustPressed(A) || WasInputKeyJustPressed(B); };
	auto Released = [this](const FKey& A, const FKey& B) { return WasInputKeyJustReleased(A) || WasInputKeyJustReleased(B); };
	auto Stick = [this](const FKey& Axis) { const float Value = GetInputAnalogKeyState(Axis); return FMath::Abs(Value) > 0.2f ? Value : 0.f; };

	FRBInput In;
	In.Move.X = (IsInputKeyDown(EKeys::D) ? 1.f : 0.f) - (IsInputKeyDown(EKeys::A) ? 1.f : 0.f) + Stick(EKeys::Gamepad_LeftX);
	In.Move.Y = (IsInputKeyDown(EKeys::W) ? 1.f : 0.f) - (IsInputKeyDown(EKeys::S) ? 1.f : 0.f) + Stick(EKeys::Gamepad_LeftY);
	float MouseX = 0.f, MouseY = 0.f;
	GetInputMouseDelta(MouseX, MouseY);
	// In degrees. The mouse gives a distance moved, so only the stick depends on time.
	const float Up = View.bInvert ? -1.f : 1.f;
	In.Turn.X = View.Speed * (MouseX + RB::StickCurve(GetInputAnalogKeyState(EKeys::Gamepad_RightX)) * 210.f * DeltaTime);
	In.Turn.Y = View.Speed * Up * (MouseY * 0.85f + RB::StickCurve(GetInputAnalogKeyState(EKeys::Gamepad_RightY)) * 130.f * DeltaTime);

	In.bPrimary = Down(EKeys::LeftMouseButton, EKeys::Gamepad_RightTrigger);
	In.bPrimaryPressed = Pressed(EKeys::LeftMouseButton, EKeys::Gamepad_RightTrigger);
	In.bSecondary = Down(EKeys::RightMouseButton, EKeys::Gamepad_LeftTrigger);
	In.bSecondaryPressed = Pressed(EKeys::RightMouseButton, EKeys::Gamepad_LeftTrigger);
	In.bSecondaryReleased = Released(EKeys::RightMouseButton, EKeys::Gamepad_LeftTrigger);
	In.bGrab = Down(EKeys::E, EKeys::Gamepad_RightShoulder);
	In.bGrabPressed = Pressed(EKeys::E, EKeys::Gamepad_RightShoulder);
	In.bGrabReleased = Released(EKeys::E, EKeys::Gamepad_RightShoulder);
	In.bJump = Down(EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom);
	In.bJumpPressed = Pressed(EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom);
	// On a gamepad one button blocks on the ground and flies down in the air.
	const bool bAloft = Hero->GetCharacterMovement()->IsFlying();
	In.bDown = IsInputKeyDown(EKeys::LeftControl) || (bAloft && IsInputKeyDown(EKeys::Gamepad_FaceButton_Right));
	In.bGuard = Down(EKeys::LeftShift, EKeys::Gamepad_FaceButton_Right);
	In.bGuardPressed = Pressed(EKeys::LeftShift, EKeys::Gamepad_FaceButton_Right);
	In.bHeavyPressed = Pressed(EKeys::V, EKeys::MiddleMouseButton);
	In.bHelp = Down(EKeys::F, EKeys::Gamepad_FaceButton_Left);
	In.bPartnerPressed = Pressed(EKeys::Q, EKeys::Gamepad_LeftShoulder);
	In.bCommand = Down(EKeys::R, EKeys::Gamepad_FaceButton_Top);
	In.bCommandPressed = Pressed(EKeys::R, EKeys::Gamepad_FaceButton_Top);
	In.bLiftPressed = Pressed(EKeys::C, EKeys::Gamepad_RightThumbstick);
	Hero->Drive(In, DeltaTime);
}

void ARBHud::Centred(const FString& Text, float X, float Y, float Scale, const FLinearColor& Color)
{
	float W = 0.f, H = 0.f;
	UFont* Font = GEngine->GetLargeFont();
	GetTextSize(Text, W, H, Font, Scale);
	DrawText(Text, FLinearColor(0.03f, 0.02f, 0.06f, 0.9f), X - W * 0.5f + 2.f, Y + 2.f, Font, Scale);
	DrawText(Text, Color, X - W * 0.5f, Y, Font, Scale);
}

// A health bar over every enemy in view, and arrows at the edge of the screen for the nearest ones out of view.
void ARBHud::DrawFoes(const ARBHero* Hero, float W, float H, float U)
{
	int32 Arrows = 0;
	for (TActorIterator<ARBNpc> It(GetWorld()); It; ++It)
	{
		if (It->IsOut() || !Hero->IsFoe(*It)) continue;
		const double Away = FVector::Dist(It->GetActorLocation(), Hero->GetActorLocation());
		if (Away > 5000.0) continue;
		const FVector Spot = Project(It->GetActorLocation() + FVector(0, 0, It->GetSimpleCollisionHalfHeight() + 45.0), false);
		const float X = static_cast<float>(Spot.X), Y = static_cast<float>(Spot.Y);
		const bool bSeen = Spot.Z > 0.0 && X > 0.f && X < W && Y > 0.f && Y < H;
		const FLinearColor Red(0.95f, 0.22f, 0.12f);
		if (bSeen)
		{
			const float Wide = static_cast<float>(FMath::Clamp(80.0 - Away * 0.013, 26.0, 80.0)) * U;
			DrawRect(FLinearColor(0.05f, 0.04f, 0.1f, 0.75f), X - Wide * 0.5f - 2.f, Y - 2.f, Wide + 4.f, 7.f * U + 4.f);
			DrawRect(Red, X - Wide * 0.5f, Y, Wide * It->Health / It->MaxHealth, 7.f * U);
		}
		else if (Arrows < 4)
		{
			++Arrows;
			const float Side = Spot.Z > 0.0 ? X : W - X;
			const float EdgeY = Spot.Z > 0.0 ? FMath::Clamp(Y, 180.f * U, H - 320.f * U) : H * 0.55f;
			const bool bLeft = Side < W * 0.5f;
			Centred(bLeft ? TEXT("<") : TEXT(">"), bLeft ? 28.f * U : W - 28.f * U, EdgeY, 2.4f * U, Red);
		}
	}
}

// The POW, KLAM and POP bubbles. Their shapes come from Rules/RBBubble.h.
void ARBHud::DrawBubbles(const ARBWorldFx* Fx, float W, float H, float U)
{
	const APlayerController* PC = GetOwningPlayerController();
	if (Fx->Bubbles.Num() == 0 || !PC || !PC->PlayerCameraManager) return;
	FVector Eye;
	FRotator Facing;
	PC->GetPlayerViewPoint(Eye, Facing);
	const double Lens = W * 0.5 / FMath::Tan(FMath::DegreesToRadians(PC->PlayerCameraManager->GetFOVAngle() * 0.5));
	RB::FBubbleArt Art;
	for (const FRBBubble& Bubble : Fx->Bubbles)
	{
		const FVector Spot = Project(Bubble.At, false);
		float X = static_cast<float>(Spot.X), Y = static_cast<float>(Spot.Y);
		if (Spot.Z <= 0.0 || X < 0.f || X > W || Y < 0.f || Y > H) continue;
		// Smaller far away, but never too small to read, and never so big that it hides the fight.
		const RB::FHitLook Look = RB::HitLook(Bubble.Kind);
		const double Away = FMath::Max(100.0, (Bubble.At - Eye).Dot(Facing.Vector()));
		const float Cap = FMath::Clamp(static_cast<float>(Look.Cap * Lens / Away), 16.f * U, Look.Cap * 1.1f * U);
		const RB::FInkPoint Half = RB::FBubbleArt::Half(Bubble.Word, Cap);
		// Up and to one side of the blow, so both fighters stay in view, and all of it on the screen.
		X = FMath::Clamp(X + (Bubble.Seed & 1 ? 0.6f : -0.6f) * Half.X, Half.X, FMath::Max(Half.X, W - Half.X));
		Y = FMath::Clamp(Y - Half.Y * 0.9f, Half.Y, FMath::Max(Half.Y, H - Half.Y));
		Art.Draw(Bubble.Word, Bubble.Kind, Bubble.Seed, Bubble.Age, Bubble.Life, X, Y, Cap);
		if (Art.Tris.empty()) continue;

		TArray<FCanvasUVTri> Shapes;
		Shapes.Reserve(static_cast<int32>(Art.Tris.size()));
		for (const RB::FInkTri& Tri : Art.Tris)
		{
			const RB::FInkColor Ink = RB::InkColor(Tri.Ink, Bubble.Kind, Bubble.Side, Bubble.Seed);
			const FLinearColor Color(FColor(Ink.R, Ink.G, Ink.B));
			FCanvasUVTri& Shape = Shapes.AddDefaulted_GetRef();
			Shape.V0_Pos = FVector2D(Tri.P[0].X, Tri.P[0].Y);
			Shape.V1_Pos = FVector2D(Tri.P[1].X, Tri.P[1].Y);
			Shape.V2_Pos = FVector2D(Tri.P[2].X, Tri.P[2].Y);
			Shape.V0_Color = Color.CopyWithNewOpacity(Tri.Alpha[0]);
			Shape.V1_Color = Color.CopyWithNewOpacity(Tri.Alpha[1]);
			Shape.V2_Color = Color.CopyWithNewOpacity(Tri.Alpha[2]);
		}
		FCanvasTriangleItem Item(Shapes, GWhiteTexture);
		Item.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Item);
	}
}

void ARBHud::DrawHUD()
{
	Super::DrawHUD();
	const ARBPlayerController* PC = Cast<ARBPlayerController>(GetOwningPlayerController());
	const ARBHero* Hero = PC ? Cast<ARBHero>(PC->GetPawn()) : nullptr;
	const ARBGameMode* Mode = GetWorld()->GetAuthGameMode<ARBGameMode>();
	const ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
	if (!Hero || !Mode || !Mode->Director || !Fx || !Canvas) return;
	const float W = Canvas->ClipX, H = Canvas->ClipY, U = FMath::Max(H / 1080.f, 0.85f); // keep text readable in small windows
	const FLinearColor Ink(0.05f, 0.04f, 0.1f, 0.75f), Cream(1.f, 0.96f, 0.86f), Gold(1.f, 0.8f, 0.25f);
	const ARBDirector* Director = Mode->Director;

	Centred(Director->Headline, W * 0.5f, 28.f * U, 1.9f * U, Gold);
	Centred(Director->Detail, W * 0.5f, 74.f * U, 1.2f * U, Cream);
	Centred(FString::Printf(TEXT("Score %d     Rescued %d"), Fx->Score, Fx->Rescued), W - 190.f * U, 28.f * U, 1.2f * U, Cream);

	if (const ARBBoss* Boss = Director->GetBoss())
	{
		DrawRect(Ink, W * 0.25f, 112.f * U, W * 0.5f, 22.f * U);
		DrawRect(Boss->IsCracked() ? FLinearColor(0.4f, 1.f, 1.f) : FLinearColor(0.85f, 0.25f, 0.12f), W * 0.25f + 3.f, 112.f * U + 3.f, (W * 0.5f - 6.f) * Boss->Health / Boss->MaxHealth, 22.f * U - 6.f);
	}
	DrawFoes(Hero, W, H, U);
	DrawBubbles(Fx, W, H, U);
	if (Hero->GetComboHits() > 1)
	{
		Centred(FString::Printf(TEXT("%d HITS"), Hero->GetComboHits()), W * 0.5f, H * 0.5f + 150.f * U, FMath::Min(3.2f, 1.7f + 0.12f * Hero->GetComboHits()) * U, Gold);
	}
	if (Hero->GetGuardStrength() < 0.99f)
	{
		DrawRect(Ink, W * 0.5f - 72.f * U, H * 0.5f + 120.f * U, 144.f * U, 10.f * U);
		DrawRect(FLinearColor(0.5f, 0.85f, 1.f), W * 0.5f - 70.f * U, H * 0.5f + 122.f * U, 140.f * U * Hero->GetGuardStrength(), 6.f * U);
	}
	if (Director->bHasMarker)
	{
		const FVector Screen = Project(Director->Marker + FVector(0, 0, 220), false);
		const bool bAhead = Screen.Z > 0.0;
		const float X = FMath::Clamp(bAhead ? static_cast<float>(Screen.X) : W - static_cast<float>(Screen.X), 50.f, W - 50.f);
		const float Y = bAhead ? FMath::Clamp(static_cast<float>(Screen.Y), 150.f * U, H - 200.f * U) : H - 200.f * U;
		const int32 Metres = FMath::RoundToInt32(FVector::Dist(Director->Marker, Hero->GetActorLocation()) / 100.0);
		Centred(FString::Printf(TEXT("! %d m"), Metres), X, Y, 1.5f * U, FLinearColor(1.f, 0.4f, 0.25f));
	}
	for (const FRBPopup& Popup : Fx->Popups)
	{
		const FVector Screen = Project(Popup.At + FVector(0, 0, Popup.Age * 90.f), false);
		if (Screen.Z > 0.0) Centred(Popup.Text, static_cast<float>(Screen.X), static_cast<float>(Screen.Y), (Popup.Age < 0.12f ? 2.2f : 1.5f) * U, Popup.Color);
	}

	for (int32 I = 0; I < Mode->Heroes.Num(); ++I)
	{
		const ARBHero* One = Mode->Heroes[I];
		if (!One) continue;
		const float X = (30.f + I * 205.f) * U, Y = H - 86.f * U;
		DrawRect(Ink, X, Y, 200.f * U, 56.f * U);
		// Long names shrink just enough to stay clear of the stars.
		const FString Name = FString::Printf(TEXT("%d  %s"), I + 1, *One->Title);
		float Wide = 0.f, Tall = 0.f;
		GetTextSize(Name, Wide, Tall, GEngine->GetLargeFont(), 0.95f * U);
		const float Fit = FMath::Min(1.f, (184.f - One->Stars * 11.f) * U / FMath::Max(1.f, Wide));
		DrawText(Name, One == Hero ? Gold : Cream, X + 10.f * U, Y + 6.f * U + Tall * (1.f - Fit) * 0.5f, GEngine->GetLargeFont(), 0.95f * U * Fit);
		// Small gold squares, one per star; the engine font has no star shape.
		for (int32 Star = 0; Star < One->Stars; ++Star) DrawRect(Gold, X + (188.f - Star * 11.f) * U, Y + 12.f * U, 8.f * U, 8.f * U);
		DrawRect(One == Hero ? FLinearColor(0.35f, 0.9f, 0.45f) : FLinearColor(0.3f, 0.55f, 0.4f), X + 10.f * U, Y + 38.f * U, 180.f * U * One->Health / One->MaxHealth, 9.f * U);
	}
	if (PC->bShowHelp)
	{
		DrawRect(Ink, 0.f, H - 262.f * U, W, 160.f * U);
		// A gift replaces the hero's own power, so its buttons replace theirs.
		const URBPower* Gift = Hero->GetPower();
		Centred(Gift ? Gift->Blurb : Hero->Blurb, W * 0.5f, H - 254.f * U, 1.4f * U, Gold);
		// Long control lists wrap onto two lines, split at a divider near the middle.
		FString First = Gift ? Gift->Controls : Hero->Controls, Second;
		int32 Split = INDEX_NONE;
		for (int32 I = 0; I < First.Len(); ++I)
		{
			if (First[I] == TEXT('|') && (Split == INDEX_NONE || FMath::Abs(I - First.Len() / 2) < FMath::Abs(Split - First.Len() / 2))) Split = I;
		}
		if (Split != INDEX_NONE)
		{
			Second = First.Mid(Split + 2);
			First = First.Left(Split - 1);
		}
		Centred(First, W * 0.5f, H - 216.f * U, 1.2f * U, Cream);
		Centred(Second, W * 0.5f, H - 184.f * U, 1.2f * U, Cream);
		Centred(TEXT("V heavy, or hold the punch button | Shift block, Shift + direction dodge | Space jump | hold F to help | 1-9 switch hero | wheel zoom | - + mouse speed | I invert | H hide this"), W * 0.5f, H - 148.f * U, 1.1f * U, Cream);
	}
	DrawRect(Cream, W * 0.5f - 2.f, H * 0.5f - 2.f, 4.f, 4.f);
}
