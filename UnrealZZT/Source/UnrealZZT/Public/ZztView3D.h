// The 60x25 board in three dimensions: zztmmo's engine/web/src/view3d/scene.ts,
// ported. Every square is classified (ZztClassify) and becomes a floor tile, a
// block with its own glyph on every face, or a standing card that faces the
// camera. All of them sample Zeta's 8x14 EGA atlas: foreground where the glyph
// has ink, background elsewhere, in the exact EGA colors, unlit, with fixed
// face shades and distance fog.
//
// zztmmo's world units (x the column, z the row with south +z, y up, a tile 1
// wide and 1.75 deep) map to Unreal as X = x, Y = z, Z = y, 100 cm to the unit.
// Swapping y and z also turns three.js's right-handed space into Unreal's
// left-handed one, so nothing is mirrored.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ProceduralMeshComponent.h"
#include "ZztBoardModel.h"
#include "ZztClassify.h"
#include "ZztTextRuns.h"
#include "ZztView3D.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UParticleSystem;
class UParticleSystemComponent;
class UPointLightComponent;
class UProceduralMeshComponent;
class UStaticMesh;
class UTexture2D;

UCLASS()
class UNREALZZT_API AZztView3D : public AActor
{
	GENERATED_BODY()

public:
	AZztView3D();

	// Centimeters per zztmmo world unit.
	static constexpr float UnitCm = 100.f;
	static constexpr float TileDepth = 14.f / 8.f;

	// zztmmo units to Unreal space (actor-local).
	static FVector ToUnreal(float X, float Y, float Z) { return FVector(X * UnitCm, Z * UnitCm, Y * UnitCm); }
	static FVector ToUnreal(const FVector& V) { return ToUnreal(V.X, V.Y, V.Z); }

	void ApplyFrame(const FZztFrame& Frame);

	// The roster's colors, for tinting each player's card (scene.ts tints).
	void SetRoster(const TArray<FZztPlayer>& Players);

	// A 0-based board cell whose card is not drawn: the viewer's own, in first
	// person. (-1, -1) for none.
	void SetHiddenCell(int32 X, int32 Y);

	void SetFog(float NearUnits, float FarUnits);

	// The photoreal DOS look: the board drawn with M_View3DLit, lit and
	// shadowed by the scene, instead of zztmmo's flat-shaded unlit faces.
	// Returns whether the look is available (the material exists).
	bool SetPhotoreal(bool bOn);
	bool IsPhotoreal() const { return bPhotoreal; }
	// True photoreal, over the lit look: walls of brick and stone, cobbled
	// floors, water, bushes, and real things for the items, from the engine's
	// Starter Content, tinted by their DOS colours. Returns whether the look
	// is available (its material and the Starter Content are there).
	bool SetReal(bool bOn);
	bool IsReal() const { return bReal; }
	// Text elements lying flat on their squares, as a painted plaque, instead
	// of a standing card per letter: the isometric view (and only it) looks
	// down across the cards, where letters overlap and stop reading as words.
	void SetFlatText(bool bOn) { if (bOn != bFlatText) { bFlatText = bOn; bDirty = true; } }

	// A dark room: the board shows squares the player cannot see. Those
	// arrive as a grey light shade, which a wall can be drawn with too, so a
	// board counts as dark only when most of it is hidden (a torch shows
	// about fifty squares of the 1500).
	// The server says so in each snapshot; a server that does not send the
	// flag leaves the count of hidden squares to decide.
	bool IsDark() const { return bBoardDark || FogCells >= 200; }

	const FZztBoardModel& GetModel() const { return Model; }

	// The board's words (text_runs.ts), found at the last rebuild: the board
	// message is lifted out of the world and drawn as text by the HUD, and the
	// sign the viewer stands at is read out.
	const FZztBoardText& GetBoardText() const { return Text; }
	const TArray<FZztSignGroup>& GetSignGroups() const { return SignGroups; }
	UTexture2D* GetAtlas() const { return Atlas; }

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FQuads
	{
		TArray<FVector> Positions;
		TArray<int32> Triangles;
		TArray<FVector2D> UV0;
		TArray<FVector2D> UV1;
		TArray<FVector2D> UV2;
		TArray<FVector2D> UV3;
		TArray<FLinearColor> Colors;
		TArray<FVector> Normals;
		TArray<FProcMeshTangent> Tangents;
		// Lit by the scene (the photoreal look): faces carry their true
		// colors and a normal, and the light does the shading.
		bool bLit = false;
		// How strongly the next faces glow in the lit look (vertex color R):
		// energizers, passages and torches give off light.
		float Glow = 0.f;
		// Added to each face's normal before it is normalized (Unreal space):
		// a billboard leans its normal toward the sky so a sprite reads the
		// same from every side instead of falling into shade with the sun
		// behind it.
		FVector NormalBias = FVector::ZeroVector;
		// The lit look only: the material varies colour and gloss by this
		// (vertex color A); a half is neither lighter nor darker.
		float Variation = 0.5f;

		void Reset();
		// Four corners in top-left, top-right, bottom-right, bottom-left order
		// (zztmmo units), textured with one glyph; Span clips the glyph
		// horizontally, as fractions of its width.
		void Quad(const FVector (&Points)[4], uint8 Glyph, const FVector& Fg, const FVector& Bg, bool bOpaque, float Shade,
			float SpanFrom = 0.f, float SpanTo = 1.f);
	};

	// A standing card, rebuilt facing the camera every frame.
	struct FCard
	{
		FVector Center; // zztmmo units, on the floor
		uint8 Glyph = 0;
		FVector Fg;
		FVector Bg;
		bool bOpaque = false;
		float Glow = 0.f;
		// Lettering on a sign: in the true photoreal look it keeps one facing,
		// so a row of letters reads as one board rather than turning apart.
		bool bSign = false;
	};

	void Build();
	void Surroundings(FQuads& Solid) const;
	// A wall in the lit look: joined flush to its neighbours, bevelled where
	// it faces open ground (Open: north, south, west, east).
	void Block(FQuads& Solid, int32 X, int32 Y, const FZztCellShape& S, const FVector& Fg, const FVector& Bg, const bool (&Open)[4]) const;
	void BuildCards();
	void CreateAtlas();

	// The true photoreal look (ZztView3DReal.cpp).
	enum class ERealSurface : uint8 { Brick, OldBrick, Stone, Slate, Cobbles, Tiles, Grass, Water, Wood, Metal, Glow, Count };
	// Bush to Door are Starter Content; the rest are the free nature models
	// (infra/runpod/free-assets.sh), each standing in for a Starter one
	// where it has not been imported.
	enum class ERealMesh : uint8
	{
		Bush, Rock, Cube, Cylinder, Sphere, Pyramid, Torus, Cone, Capsule, Wedge, Door,
		Shrub, ForestA, ForestB, ForestC, BoulderA, BoulderB, BoulderC, Pine, Count
	};
	// A prop's finish; Own keeps the mesh's own material, and Tinted keeps it
	// but turns it toward the prop's colour (a free model, whose material is
	// an instance of /Game/Free/M_ZztNature).
	enum class ERealFinish : uint8 { Own, Brass, Gold, Crystal, Paper, Iron, Wood, Orb, Hide, Gloss, Paint, Tinted, Count };
	struct FRealQuads
	{
		TArray<FVector> Positions;
		TArray<int32> Triangles;
		TArray<FVector> Normals;
		TArray<FProcMeshTangent> Tangents;
		TArray<FVector2D> UV0;
		TArray<FVector2D> UV1;
		TArray<FVector2D> UV2;
		TArray<FLinearColor> Colors;
		void Reset();
		// Corners as FQuads::Quad takes them (zztmmo units); UV0 runs in
		// metres along the face, so neighbouring faces' textures meet.
		void Quad(const FVector (&Points)[4], const FVector& Tint);
	};
	struct FRealProp
	{
		ERealMesh Mesh;
		ERealFinish Finish;
		uint8 Color; // EGA index, the finish's tint
		FVector Base; // Unreal space, where the prop stands
		FVector Size; // centimetres across, deep and high, before rotation
		FRotator Rotation;
		// An imported model, drawn instead of Mesh and scaled evenly to fit
		// inside Size rather than stretched to it.
		UStaticMesh* Model = nullptr;
	};
	struct FRealLight
	{
		FVector Location;
		FLinearColor Color;
		float Candelas;
		float Radius;
		// A spark moves every tick, and a moving shadow is costly.
		bool bShadows = true;
	};
	void LoadReal();
	// The real version of one square; false leaves it to the glyph look.
	bool RealCell(int32 X, int32 Y, const FZztCellShape& S, const FZztCell& Cell, const bool (&Open)[4]);
	void RealFloor(ERealSurface Surface, int32 X, int32 Y, const FVector& Tint, float At = 0.f);
	void RealBox(ERealSurface Surface, int32 X, int32 Y, float Height, const FVector& Tint, const bool (&Open)[4]);
	// A closed box over part of a square, from (X0, Z0) to (X1, Z1) in board
	// units across the floor.
	void RealSlab(ERealSurface Surface, float X0, float X1, float Z0, float Z1, float Height, const FVector& Tint);
	// Meadow round the board out to the horizon, in place of the dark
	// ground the glyph looks stand on.
	void RealSurroundings();
	void UploadReal();
	void ClearReal();
	UMaterialInstanceDynamic* PropMaterial(ERealFinish Finish, uint8 Color);

	bool bReal = false;
	bool bRealLoaded = false;
	// Whether the free tree models were imported; without them a tree is
	// built from a trunk and a cone.
	bool bRealTrees = false;
	FRealQuads RealQuads[static_cast<int32>(ERealSurface::Count)];
	// What each surface section last uploaded, so a rebuild for a creature
	// that moved leaves the walls and floors (and their ray tracing
	// geometry) alone.
	uint32 RealUploaded[static_cast<int32>(ERealSurface::Count)] = {};
	TArray<FRealProp> Props;
	TArray<FRealLight> LightSpots;
	TSet<int32> FireCells;
	// Lit bombs by board cell, with the countdown each shows: one that was
	// about to go and is gone has gone off.
	TMap<int32, uint8> LitBombs;
	TMap<int32, uint8> LastLitBombs;
	// Each transporter's last known way, by square: two of the frames it
	// cycles through are the same either way along its axis.
	TMap<int32, float> TransporterYaw;
	// The forest's colour on a board mostly out in the woods, else 0.
	uint8 RealWoods = 0;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> RealBaseMaterial;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> SurfaceMaterials;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> RealMeshes;

	UPROPERTY()
	TMap<int32, TObjectPtr<UMaterialInstanceDynamic>> PropMaterials;

	// A mesh material turned toward an EGA colour, by the material and the
	// colour (index * 16 + colour into TintedSources).
	UMaterialInterface* TintedMaterial(UMaterialInterface* Source, uint8 Color);
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> TintedSources;
	UPROPERTY()
	TMap<int32, TObjectPtr<UMaterialInstanceDynamic>> TintedMaterials;

	// One component per prop on the board, reused from one rebuild to the
	// next; those past the board's count are hidden.
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> PropComponents;

	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> Lights;

	UPROPERTY()
	TMap<int32, TObjectPtr<UParticleSystemComponent>> Fires;

	UPROPERTY()
	TObjectPtr<UParticleSystem> FireSystem;

	UPROPERTY()
	TObjectPtr<UParticleSystem> ExplosionSystem;

	// Imported creature models under /Game/Creatures, by element.
	UPROPERTY()
	TMap<uint8, TObjectPtr<UStaticMesh>> CreatureModels;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Mesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> BaseMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> Material;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> LitBaseMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> LitMaterial;

	bool bPhotoreal = false;
	UMaterialInstanceDynamic* FaceMaterial() const { return bPhotoreal ? LitMaterial.Get() : Material.Get(); }

	UPROPERTY()
	TObjectPtr<UTexture2D> Atlas;

	FZztBoardModel Model;
	FZztBoardText Text;
	TArray<FZztSignGroup> SignGroups;
	TMap<int32, FVector> Tints; // board cell index -> card background
	TArray<FCard> Cards;
	FQuads CardQuads;
	int32 HiddenX = -1;
	int32 HiddenY = -1;
	bool bDirty = true;
	int32 FogCells = 0;
	bool bBoardDark = false;
	bool bFlatText = false;
};
