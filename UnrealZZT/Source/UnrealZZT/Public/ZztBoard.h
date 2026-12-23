// The board in three dimensions, gray-box quality: one block per text cell
// shaped by its element, and one mesh per visible stat, keyed by the stat's
// identity and tweened from square to square over a tick.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ZztBoardModel.h"
#include "ZztProtocol.h"
#include "ZztBoard.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

// How the board is drawn. Both read the same frames; only the look differs.
enum class EZztRenderMode : uint8
{
	// One plain block per cell, shaped by element.
	GrayBox,
	// Every cell is its glyph from the 8x14 EGA font, extruded in its DOS
	// colors: the text screen as a physical object.
	PhotorealDos,
};

UCLASS()
class UNREALZZT_API AZztBoard : public AActor
{
	GENERATED_BODY()

public:
	AZztBoard();

	// Centimeters per board square (2 m).
	static constexpr float TileSize = 200.f;

	void ApplyFrame(const FZztFrame& Frame);

	EZztRenderMode GetRenderMode() const { return RenderMode; }
	void SetRenderMode(EZztRenderMode Mode);
	void ToggleRenderMode();

	// The center of board square (BoardX, BoardY), 1-based, at height Z.
	// North is +X and east is +Y.
	FVector BoardToWorld(float BoardX, float BoardY, float Z = 0.f) const;

	// Where the stat with this identity is drawn now, mid-tween included.
	bool GetStatLocation(uint32 Id, FVector& OutLocation) const;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	// Where a stat's mesh is going: tweened from From to To over one tick.
	struct FStatTween
	{
		FVector From = FVector::ZeroVector;
		FVector To = FVector::ZeroVector;
		float Alpha = 1.f;
	};

	void RebuildBlocks();
	void RebuildGrayBox();
	void RebuildDos();
	// Adds the blocks of glyph Ch, centered on Center (actor space), standing
	// on Base and extruded Height centimeters, to Out.
	void AddGlyph(TArray<FTransform>& Out, uint8 Ch, const FVector& Center, float Base, float Height) const;
	// Photoreal DOS: restyles every stat whose glyph or color changed.
	void RefreshStatGlyphs();
	void RecreateStatVisuals();
	UStaticMeshComponent* MakeStatMesh(const FZztStatView& View);
	void StyleStatMesh(UStaticMeshComponent* Mesh, const FZztStatView& View);
	void DestroyStat(uint32 Id);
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

	EZztRenderMode RenderMode = EZztRenderMode::PhotorealDos;
	// The glyph and color each stat is drawn with now, as (Ch << 8 | Color) + 1.
	TMap<uint32, uint32> StatGlyphs;

	FZztBoardModel Model;
	TMap<uint32, FStatTween> Tweens;
	bool bBlocksDirty = false;
};
