#include "ZztBoard.h"

#include "ZztBlockShapes.h"
#include "ZztFont.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// The 16 DOS text colors.
	const FColor DosPalette[16] = {
		FColor(0x00, 0x00, 0x00), FColor(0x00, 0x00, 0xAA), FColor(0x00, 0xAA, 0x00), FColor(0x00, 0xAA, 0xAA),
		FColor(0xAA, 0x00, 0x00), FColor(0xAA, 0x00, 0xAA), FColor(0xAA, 0x55, 0x00), FColor(0xAA, 0xAA, 0xAA),
		FColor(0x55, 0x55, 0x55), FColor(0x55, 0x55, 0xFF), FColor(0x55, 0xFF, 0x55), FColor(0x55, 0xFF, 0xFF),
		FColor(0xFF, 0x55, 0x55), FColor(0xFF, 0x55, 0xFF), FColor(0xFF, 0xFF, 0x55), FColor(0xFF, 0xFF, 0xFF),
	};

	// The engine's basic cube is 100 cm on a side.
	constexpr float BasicMeshSize = 100.f;

	struct FStatShape
	{
		UStaticMesh* Mesh = nullptr;
		float Height = 0.6f;
		float Width = 0.6f;
	};
}

AZztBoard::AZztBoard()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	CubeMesh = Cube.Object;
	SphereMesh = Sphere.Object;
	CylinderMesh = Cylinder.Object;
	BaseMaterial = Material.Object;

	Floor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Floor"));
	Floor->SetupAttachment(Root);
	Floor->SetStaticMesh(CubeMesh);
	Floor->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	for (int32 Color = 0; Color < 16; ++Color)
	{
		UInstancedStaticMeshComponent* Layer =
			CreateDefaultSubobject<UInstancedStaticMeshComponent>(*FString::Printf(TEXT("Blocks%02d"), Color));
		Layer->SetupAttachment(Root);
		Layer->SetStaticMesh(CubeMesh);
		Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BlockLayers.Add(Layer);
	}

}

void AZztBoard::BeginPlay()
{
	Super::BeginPlay();

	// The floor: the board's 60 x 25 squares, a little below the blocks.
	const FVector Center = BoardToWorld((Zzt::BoardWidth + 1) * 0.5f, (Zzt::BoardHeight + 1) * 0.5f, -5.f);
	Floor->SetRelativeLocation(Center);
	Floor->SetRelativeScale3D(FVector(Zzt::BoardHeight * TileSize / BasicMeshSize, Zzt::BoardWidth * TileSize / BasicMeshSize, 0.1f));
	if (UMaterialInstanceDynamic* FloorMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this))
	{
		FloorMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.02f, 0.02f, 0.025f));
		Floor->SetMaterial(0, FloorMaterial);
	}

	// The engine's basic-shape material takes its color from a "Color"
	// parameter; if a version names it differently the blocks stay gray.
	for (int32 Color = 0; Color < BlockLayers.Num(); ++Color)
	{
		if (UMaterialInstanceDynamic* LayerMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this))
		{
			LayerMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(DosPalette[Color]));
			BlockLayers[Color]->SetMaterial(0, LayerMaterial);
		}
	}
}

FVector AZztBoard::BoardToWorld(float BoardX, float BoardY, float Z) const
{
	return FVector(-(BoardY - 1.f) * TileSize, (BoardX - 1.f) * TileSize, Z);
}

void AZztBoard::ApplyFrame(const FZztFrame& Frame)
{
	const FZztBoardChanges Changes = Model.Apply(Frame);

	for (uint32 Id : Changes.Removed)
	{
		DestroyStat(Id);
	}
	for (uint32 Id : Changes.Added)
	{
		// A stat both listed and gone in one frame is not drawn at all.
		const FZztStatView* View = Model.FindStat(Id);
		if (!View)
		{
			continue;
		}
		FStatTween& Tween = Tweens.Add(Id);
		Tween.From = Tween.To = StatTarget(*View);
		StatMeshes.Add(Id, MakeStatMesh(*View));
	}
	for (uint32 Id : Changes.Moved)
	{
		const FZztStatView* View = Model.FindStat(Id);
		if (!View)
		{
			continue;
		}
		const FVector Target = StatTarget(*View);
		FVector Current;
		FStatTween& Tween = Tweens.FindOrAdd(Id);
		Tween.From = GetStatLocation(Id, Current) ? GetActorTransform().InverseTransformPosition(Current) : Target;
		Tween.To = Target;
		Tween.Alpha = 0.f;
	}
	for (uint32 Id : Changes.Restyled)
	{
		const FZztStatView* View = Model.FindStat(Id);
		TObjectPtr<UStaticMeshComponent>* Mesh = StatMeshes.Find(Id);
		if (View && Mesh)
		{
			StyleStatMesh(*Mesh, *View);
		}
	}

	// Blocks hide under stats, so any stat change can uncover or cover one.
	if (Changes.bCellsChanged || Changes.Added.Num() || Changes.Moved.Num() || Changes.Removed.Num())
	{
		bBlocksDirty = true;
	}
	if (RenderMode == EZztRenderMode::PhotorealDos)
	{
		RefreshStatGlyphs();
	}
}

void AZztBoard::SetRenderMode(EZztRenderMode Mode)
{
	if (Mode == RenderMode)
	{
		return;
	}
	RenderMode = Mode;
	RecreateStatVisuals();
	bBlocksDirty = true;
}

void AZztBoard::ToggleRenderMode()
{
	SetRenderMode(RenderMode == EZztRenderMode::GrayBox ? EZztRenderMode::PhotorealDos : EZztRenderMode::GrayBox);
}

void AZztBoard::RecreateStatVisuals()
{
	for (TPair<uint32, TObjectPtr<UStaticMeshComponent>>& Pair : StatMeshes)
	{
		if (Pair.Value)
		{
			Pair.Value->DestroyComponent();
		}
	}
	StatMeshes.Reset();
	StatGlyphs.Reset();
	for (const TPair<uint32, FZztStatView>& Pair : Model.GetStats())
	{
		StatMeshes.Add(Pair.Key, MakeStatMesh(Pair.Value));
	}
	if (RenderMode == EZztRenderMode::PhotorealDos)
	{
		RefreshStatGlyphs();
	}
}

void AZztBoard::RefreshStatGlyphs()
{
	for (const TPair<uint32, FZztStatView>& Pair : Model.GetStats())
	{
		const FZztCell& Cell = Model.CellUnder(Pair.Value.X, Pair.Value.Y);
		const uint32 Key = ((static_cast<uint32>(Cell.Ch) << 8) | Cell.Color) + 1;
		if (StatGlyphs.FindRef(Pair.Key) == Key)
		{
			continue;
		}
		if (TObjectPtr<UStaticMeshComponent>* Mesh = StatMeshes.Find(Pair.Key))
		{
			StyleStatMesh(*Mesh, Pair.Value);
			StatGlyphs.Add(Pair.Key, Key);
		}
	}
}

void AZztBoard::DestroyStat(uint32 Id)
{
	if (TObjectPtr<UStaticMeshComponent>* Mesh = StatMeshes.Find(Id))
	{
		if (*Mesh)
		{
			(*Mesh)->DestroyComponent();
		}
	}
	StatMeshes.Remove(Id);
	StatGlyphs.Remove(Id);
	Tweens.Remove(Id);
}

FVector AZztBoard::StatTarget(const FZztStatView& View) const
{
	return BoardToWorld(static_cast<float>(View.X), static_cast<float>(View.Y), 0.f);
}

bool AZztBoard::GetStatLocation(uint32 Id, FVector& OutLocation) const
{
	const FStatTween* Tween = Tweens.Find(Id);
	if (!Tween)
	{
		return false;
	}
	const float A = FMath::SmoothStep(0.f, 1.f, Tween->Alpha);
	OutLocation = GetActorTransform().TransformPosition(FMath::Lerp(Tween->From, Tween->To, A));
	return true;
}

FLinearColor AZztBoard::CellForeground(int32 BoardX, int32 BoardY) const
{
	return FLinearColor(DosPalette[Model.CellUnder(BoardX, BoardY).Color & 0x0F]);
}

UStaticMeshComponent* AZztBoard::MakeStatMesh(const FZztStatView& View)
{
	UStaticMeshComponent* Mesh = nullptr;
	if (RenderMode == EZztRenderMode::PhotorealDos)
	{
		// The stat's glyph as blocks that move together; RefreshStatGlyphs
		// fills them in once the cell under the stat is known.
		UInstancedStaticMeshComponent* Glyph = NewObject<UInstancedStaticMeshComponent>(this);
		Glyph->SetStaticMesh(CubeMesh);
		Mesh = Glyph;
	}
	else
	{
		Mesh = NewObject<UStaticMeshComponent>(this);
	}
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->RegisterComponent();
	if (RenderMode == EZztRenderMode::GrayBox)
	{
		StyleStatMesh(Mesh, View);
	}
	return Mesh;
}

void AZztBoard::StyleStatMesh(UStaticMeshComponent* Mesh, const FZztStatView& View)
{
	using namespace Zzt;
	if (UInstancedStaticMeshComponent* Glyph = Cast<UInstancedStaticMeshComponent>(Mesh))
	{
		const FZztCell& Cell = Model.CellUnder(View.X, View.Y);
		TArray<FTransform> Blocks;
		AddGlyph(Blocks, Cell.Ch, FVector::ZeroVector, 0.f, ZztBlockShapes::DosHeight(Cell) * TileSize);
		Glyph->ClearInstances();
		if (Blocks.Num() > 0)
		{
			Glyph->AddInstances(Blocks, false);
		}
		if (UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(BaseMaterial, this))
		{
			Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(DosPalette[Cell.Color & 0x0F]));
			Glyph->SetMaterial(0, Material);
		}
		return;
	}
	FStatShape Shape;
	Shape.Mesh = CubeMesh;
	switch (View.Element)
	{
	case Player:
		Shape = {CylinderMesh, 0.9f, 0.6f};
		break;
	case Bullet:
	case Star:
		Shape = {SphereMesh, 0.25f, 0.25f};
		break;
	case Bear:
	case Ruffian:
	case Slime:
	case Shark:
	case Lion:
	case Tiger:
	case CentipedeHead:
	case CentipedeSegment:
		Shape = {SphereMesh, 0.7f, 0.7f};
		break;
	case Passage:
	case Transporter:
		Shape = {CubeMesh, 1.f, 0.9f};
		break;
	case Object:
		Shape = {CubeMesh, 0.75f, 0.75f};
		break;
	default:
		break;
	}
	Mesh->SetStaticMesh(Shape.Mesh);
	const float Scale = TileSize / BasicMeshSize;
	Mesh->SetRelativeScale3D(FVector(Shape.Width * Scale, Shape.Width * Scale, Shape.Height * Scale));
	if (UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(BaseMaterial, this))
	{
		Material->SetVectorParameterValue(TEXT("Color"), CellForeground(View.X, View.Y));
		Mesh->SetMaterial(0, Material);
	}
}

void AZztBoard::RebuildBlocks()
{
	if (RenderMode == EZztRenderMode::PhotorealDos)
	{
		RebuildDos();
	}
	else
	{
		RebuildGrayBox();
	}
}

void AZztBoard::AddGlyph(TArray<FTransform>& Out, uint8 Ch, const FVector& Center, float Base, float Height) const
{
	if (Ch == 0 || Ch == ' ' || Ch == 255 || Height <= 0.f)
	{
		return;
	}
	// A glyph pixel is a board square split 8 ways east-west and 14 ways
	// north-south. East is +Y and south is -X, matching BoardToWorld.
	const float PixelEast = TileSize / ZztFont::GlyphWidth;
	const float PixelSouth = TileSize / ZztFont::GlyphHeight;
	for (const FZztGlyphRect& Rect : ZztFont::Rects(Ch))
	{
		const float East = (Rect.X + Rect.W * 0.5f) * PixelEast - TileSize * 0.5f;
		const float South = (Rect.Y + Rect.H * 0.5f) * PixelSouth - TileSize * 0.5f;
		const FVector Location = Center + FVector(-South, East, Base + Height * 0.5f);
		const FVector Size(Rect.H * PixelSouth / BasicMeshSize, Rect.W * PixelEast / BasicMeshSize, Height / BasicMeshSize);
		Out.Add(FTransform(FRotator::ZeroRotator, Location, Size));
	}
}

void AZztBoard::RebuildDos()
{
	TSet<int32> StatSquares;
	for (const TPair<uint32, FZztStatView>& Pair : Model.GetStats())
	{
		StatSquares.Add((Pair.Value.Y - 1) * Zzt::BoardWidth + (Pair.Value.X - 1));
	}

	TArray<TArray<FTransform>> PerLayer;
	PerLayer.SetNum(BlockLayers.Num());
	const float SlabCm = ZztBlockShapes::DosSlabHeight * TileSize;
	for (int32 Index = 0; Index < Zzt::BoardWidth * Zzt::BoardHeight; ++Index)
	{
		if (StatSquares.Contains(Index))
		{
			continue;
		}
		const FZztCell& Cell = Model.CellAt(Index % Zzt::BoardWidth, Index / Zzt::BoardWidth);
		const FVector Center = BoardToWorld(static_cast<float>(Index % Zzt::BoardWidth + 1), static_cast<float>(Index / Zzt::BoardWidth + 1), 0.f);
		const int32 Background = (Cell.Color >> 4) & 0x07;
		float Base = 0.f;
		if (Background != 0)
		{
			const FVector Slab = Center + FVector(0.f, 0.f, SlabCm * 0.5f);
			PerLayer[Background].Add(FTransform(FRotator::ZeroRotator, Slab,
				FVector(TileSize / BasicMeshSize, TileSize / BasicMeshSize, SlabCm / BasicMeshSize)));
			Base = SlabCm;
		}
		AddGlyph(PerLayer[Cell.Color & 0x0F], Cell.Ch, Center, Base, ZztBlockShapes::DosHeight(Cell) * TileSize);
	}

	for (int32 Layer = 0; Layer < BlockLayers.Num(); ++Layer)
	{
		BlockLayers[Layer]->ClearInstances();
		if (PerLayer[Layer].Num() > 0)
		{
			BlockLayers[Layer]->AddInstances(PerLayer[Layer], false);
		}
	}
}

void AZztBoard::RebuildGrayBox()
{
	TSet<int32> StatSquares;
	for (const TPair<uint32, FZztStatView>& Pair : Model.GetStats())
	{
		StatSquares.Add((Pair.Value.Y - 1) * Zzt::BoardWidth + (Pair.Value.X - 1));
	}

	TArray<TArray<FTransform>> PerLayer;
	PerLayer.SetNum(BlockLayers.Num());
	const float Scale = TileSize / BasicMeshSize;
	for (int32 Index = 0; Index < Zzt::BoardWidth * Zzt::BoardHeight; ++Index)
	{
		if (StatSquares.Contains(Index))
		{
			continue;
		}
		const FZztCell& Cell = Model.CellAt(Index % Zzt::BoardWidth, Index / Zzt::BoardWidth);
		const FZztBlockShape Shape = ZztBlockShapes::ShapeFor(Cell);
		if (!Shape.bDraw)
		{
			continue;
		}
		const int32 BoardX = Index % Zzt::BoardWidth + 1;
		const int32 BoardY = Index / Zzt::BoardWidth + 1;
		const float HeightCm = Shape.Height * TileSize;
		const FVector Location = BoardToWorld(static_cast<float>(BoardX), static_cast<float>(BoardY), HeightCm * 0.5f);
		const FVector Size(Shape.Width * Scale, Shape.Width * Scale, Shape.Height * Scale);
		PerLayer[ZztBlockShapes::LayerFor(Cell, Shape)].Add(FTransform(FRotator::ZeroRotator, Location, Size));
	}

	for (int32 Layer = 0; Layer < BlockLayers.Num(); ++Layer)
	{
		BlockLayers[Layer]->ClearInstances();
		if (PerLayer[Layer].Num() > 0)
		{
			BlockLayers[Layer]->AddInstances(PerLayer[Layer], false);
		}
	}
}

void AZztBoard::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bBlocksDirty)
	{
		bBlocksDirty = false;
		RebuildBlocks();
	}

	for (TPair<uint32, FStatTween>& Pair : Tweens)
	{
		FStatTween& Tween = Pair.Value;
		if (Tween.Alpha < 1.f)
		{
			Tween.Alpha = FMath::Min(1.f, Tween.Alpha + DeltaSeconds / Zzt::TickSeconds);
		}
		if (TObjectPtr<UStaticMeshComponent>* Mesh = StatMeshes.Find(Pair.Key))
		{
			const float A = FMath::SmoothStep(0.f, 1.f, Tween.Alpha);
			FVector Location = FMath::Lerp(Tween.From, Tween.To, A);
			// A glyph's blocks carry their own height; a gray-box mesh is
			// centered, so it is lifted by half its height.
			Location.Z = Cast<UInstancedStaticMeshComponent>(*Mesh) ? 0.f : (*Mesh)->GetRelativeScale3D().Z * BasicMeshSize * 0.5f;
			(*Mesh)->SetRelativeLocation(Location);
		}
	}
}
