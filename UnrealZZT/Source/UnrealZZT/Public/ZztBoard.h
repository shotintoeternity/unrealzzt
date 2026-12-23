// The board in three dimensions, gray-box quality: one block per text cell
// shaped by its element, and one mesh per visible stat, keyed by the stat's
// identity and tweened from square to square over a tick.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ZztProtocol.h"
#include "ZztBoard.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class UNREALZZT_API AZztBoard : public AActor
{
	GENERATED_BODY()

public:
	AZztBoard();

	// Centimeters per board square (2 m).
	static constexpr float TileSize = 200.f;

	void ApplyFrame(const FZztFrame& Frame);

	// The center of board square (BoardX, BoardY), 1-based, at height Z.
	// North is +X and east is +Y.
	FVector BoardToWorld(float BoardX, float BoardY, float Z = 0.f) const;

	// Where the stat with this identity is drawn now, mid-tween included.
	bool GetStatLocation(uint32 Id, FVector& OutLocation) const;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FStatActor
	{
		FZztStatView View;
		FVector From = FVector::ZeroVector;
		FVector To = FVector::ZeroVector;
		float Alpha = 1.f;
	};

	void ApplyStats(const FZztFrame& Frame);
	void RebuildBlocks();
	UStaticMeshComponent* MakeStatMesh(const FZztStatView& View);
	void StyleStatMesh(UStaticMeshComponent* Mesh, const FZztStatView& View);
	FVector StatTarget(const FZztStatView& View) const;
	FLinearColor CellForeground(int32 BoardX, int32 BoardY) const;

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Floor;

	// One instanced layer per DOS color, so each block takes its color from
	// its layer's material.
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> BlockLayers;

	UPROPERTY()
	TMap<uint32, TObjectPtr<UStaticMeshComponent>> StatMeshes;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> SphereMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CylinderMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> BaseMaterial;

	TArray<FZztCell> Screen; // BoardWidth * BoardHeight, row-major
	TMap<uint32, FStatActor> Stats;
	int32 CurrentBoardId = -1;
	bool bBlocksDirty = false;
};
