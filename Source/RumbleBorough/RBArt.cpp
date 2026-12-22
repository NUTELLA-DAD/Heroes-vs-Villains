#include "RBArt.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/WeakObjectPtr.h"

UStaticMesh* RBArt::Mesh(EShape Shape)
{
	static const TCHAR* Paths[] = {
		TEXT("/Engine/BasicShapes/Cube.Cube"), TEXT("/Engine/BasicShapes/Sphere.Sphere"),
		TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), TEXT("/Engine/BasicShapes/Cone.Cone") };
	return LoadObject<UStaticMesh>(nullptr, Paths[static_cast<int32>(Shape)]);
}

static UMaterialInterface* Tinted(TMap<FColor, TWeakObjectPtr<UMaterialInstanceDynamic>>& Cache, const TCHAR* BasePath, const FLinearColor& Color)
{
	const FColor Key = Color.ToFColor(true);
	if (const TWeakObjectPtr<UMaterialInstanceDynamic>* Found = Cache.Find(Key))
	{
		if (Found->IsValid()) return Found->Get();
	}
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, BasePath);
	UMaterialInstanceDynamic* Made = UMaterialInstanceDynamic::Create(Base, GetTransientPackage());
	Made->SetVectorParameterValue(TEXT("Color"), Color);
	Cache.Add(Key, Made);
	return Made;
}

UMaterialInterface* RBArt::Paint(const FLinearColor& Color)
{
	static TMap<FColor, TWeakObjectPtr<UMaterialInstanceDynamic>> Cache;
	static const bool bHasToon = FPackageName::DoesPackageExist(TEXT("/Game/RB/M_Toon"));
	return Tinted(Cache, bHasToon ? TEXT("/Game/RB/M_Toon.M_Toon") : TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"), Color);
}

UMaterialInterface* RBArt::Smoke(const FLinearColor& Color)
{
	static TMap<FColor, TWeakObjectPtr<UMaterialInstanceDynamic>> Cache;
	static const bool bHasSmoke = FPackageName::DoesPackageExist(TEXT("/Game/RB/M_Smoke"));
	return bHasSmoke ? Tinted(Cache, TEXT("/Game/RB/M_Smoke.M_Smoke"), Color) : Paint(Color);
}

TArray<UStaticMesh*> RBArt::Shards(EBlock Block)
{
	static const TCHAR* Names[] = { TEXT("Window"), TEXT("Shop"), TEXT("Corner"), TEXT("Floor") };
	static const int32 Sets[] = { 3, 2, 2, 2 };
	constexpr int32 MaxPieces = 5;
	const int32 Kind = static_cast<int32>(Block);

	// Which pieces exist is worked out once; missing ones are never looked up again.
	static TMap<int32, TArray<FString>> Known;
	const int32 Set = FMath::RandRange(0, Sets[Kind] - 1);
	const int32 Key = Kind * 10 + Set;
	if (!Known.Contains(Key))
	{
		TArray<FString>& Paths = Known.Add(Key);
		for (int32 Piece = 0; Piece < MaxPieces; ++Piece)
		{
			const FString Name = FString::Printf(TEXT("%s_%d_%d"), Names[Kind], Set, Piece);
			const FString Package = TEXT("/Game/RB/Debris/") + Name;
			if (FPackageName::DoesPackageExist(Package)) Paths.Add(Package + TEXT(".") + Name);
		}
	}
	TArray<UStaticMesh*> Found;
	for (const FString& Path : Known[Key])
	{
		if (UStaticMesh* Piece = LoadObject<UStaticMesh>(nullptr, *Path)) Found.Add(Piece);
	}
	return Found;
}

UStaticMesh* RBArt::Ground(const TCHAR* Kind, int32 Count)
{
	static const bool bHasGround = FPackageName::DoesPackageExist(TEXT("/Game/RB/Debris/Crater_0"));
	if (!bHasGround) return nullptr;
	const FString Name = FString::Printf(TEXT("%s_%d"), Kind, FMath::RandRange(0, Count - 1));
	return LoadObject<UStaticMesh>(nullptr, *(TEXT("/Game/RB/Debris/") + Name + TEXT(".") + Name));
}

USceneComponent* RBArt::Pivot(AActor* Actor, USceneComponent* Parent, const FVector& Location)
{
	USceneComponent* Made = NewObject<USceneComponent>(Actor);
	Made->SetupAttachment(Parent);
	Made->SetRelativeLocation(Location);
	Made->RegisterComponent();
	return Made;
}

void RBArt::Discard(USceneComponent* Pivot)
{
	TArray<USceneComponent*> Parts;
	Pivot->GetChildrenComponents(true, Parts);
	for (USceneComponent* One : Parts) One->DestroyComponent();
	Pivot->DestroyComponent();
}

UStaticMeshComponent* RBArt::Part(AActor* Actor, USceneComponent* Parent, EShape Shape, const FVector& Location, const FVector& Size,
	const FLinearColor& Color, const FRotator& Rotation, bool bCollide)
{
	UStaticMeshComponent* Made = NewObject<UStaticMeshComponent>(Actor);
	Made->SetupAttachment(Parent);
	Made->SetStaticMesh(Mesh(Shape));
	Made->SetMaterial(0, Paint(Color));
	Made->SetRelativeTransform(FTransform(Rotation, Location, Size / 100.0));
	Made->SetCollisionProfileName(bCollide ? TEXT("BlockAll") : TEXT("NoCollision"));
	Made->RegisterComponent();
	return Made;
}
