#include "ZztBoard.h"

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

	// How a text cell stands up as a block. Height and Width are fractions of
	// a board square. A cell that a stat stands on is drawn by the stat, not
	// here.
	struct FBlockShape
	{
		bool bDraw = false;
		float Height = 0.f;
		float Width = 1.f;
		bool bBackgroundColor = false;
	};

	FBlockShape ShapeFor(const FZztCell& Cell)
	{
		using namespace Zzt;
		FBlockShape S;
		switch (Cell.Element)
		{
		case Solid:
		case Normal:
		case Breakable:
		case BlinkWall:
		case Line:
		// A fake wall draws exactly like a normal wall: the player finds out
		// by walking through it.
		case Fake:
			S.bDraw = true;
			S.Height = 1.f;
			return S;
		case Boulder:
		case SliderNS:
		case SliderEW:
		case Ricochet:
			S.bDraw = true;
			S.Height = 0.55f;
			S.Width = 0.8f;
			return S;
		case Forest:
			S.bDraw = true;
			S.Height = 0.35f;
			return S;
		case Water:
			S.bDraw = true;
			S.Height = 0.04f;
			S.bBackgroundColor = true;
			return S;
		case Ammo:
		case Torch:
		case Gem:
		case Key:
		case Energizer:
			S.bDraw = true;
			S.Height = 0.25f;
			S.Width = 0.3f;
			return S;
		case Door:
			S.bDraw = true;
			S.Height = 1.f;
			S.Width = 0.9f;
			S.bBackgroundColor = true;
			return S;
		default:
			break;
		}
		if (Cell.Element >= TextBlue && Cell.Element <= TextWhite)
		{
			S.bDraw = true;
			S.Height = 0.06f;
			S.bBackgroundColor = true;
			return S;
		}
		if (Cell.Element == Empty && Cell.Ch == 0xB0 && Cell.Color == 0x07)
		{
			// An unlit square of a dark room: fog, and nothing else is known.
			S.bDraw = true;
			S.Height = 0.02f;
			return S;
		}
		return S;
	}

	int32 LayerFor(const FZztCell& Cell, const FBlockShape& Shape)
	{
		if (Cell.Element == Zzt::Empty && Cell.Ch == 0xB0)
		{
			return 0; // fog is black
		}
		return Shape.bBackgroundColor ? ((Cell.Color >> 4) & 0x07) : (Cell.Color & 0x0F);
	}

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

	Screen.SetNum(Zzt::BoardWidth * Zzt::BoardHeight);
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
	if (Frame.bSnapshot)
	{
		for (FZztCell& Cell : Screen)
		{
			Cell = FZztCell();
		}
		if (Frame.BoardId != CurrentBoardId)
		{
			// Identities are per board: drop every stat of the board we left
			// before an identity that happens to repeat can tween across.
			for (TPair<uint32, TObjectPtr<UStaticMeshComponent>>& Pair : StatMeshes)
			{
				if (Pair.Value)
				{
					Pair.Value->DestroyComponent();
				}
			}
			StatMeshes.Reset();
			Stats.Reset();
		}
		CurrentBoardId = Frame.BoardId;
	}

	for (const FZztCell& Cell : Frame.Cells)
	{
		if (Cell.X >= 0 && Cell.X < Zzt::BoardWidth && Cell.Y >= 0 && Cell.Y < Zzt::BoardHeight)
		{
			Screen[Cell.Y * Zzt::BoardWidth + Cell.X] = Cell;
			bBlocksDirty = true;
		}
	}

	ApplyStats(Frame);
}

void AZztBoard::ApplyStats(const FZztFrame& Frame)
{
	if (Frame.bStatsFull)
	{
		TSet<uint32> Present;
		for (const FZztStatView& View : Frame.Stats)
		{
			Present.Add(View.Id);
		}
		TArray<uint32> Gone;
		for (const TPair<uint32, FStatActor>& Pair : Stats)
		{
			if (!Present.Contains(Pair.Key))
			{
				Gone.Add(Pair.Key);
			}
		}
		for (uint32 Id : Gone)
		{
			if (TObjectPtr<UStaticMeshComponent>* Mesh = StatMeshes.Find(Id))
			{
				(*Mesh)->DestroyComponent();
			}
			StatMeshes.Remove(Id);
			Stats.Remove(Id);
		}
	}

	for (const FZztStatView& View : Frame.Stats)
	{
		const FVector Target = StatTarget(View);
		FStatActor* Existing = Stats.Find(View.Id);
		if (!Existing)
		{
			FStatActor& Added = Stats.Add(View.Id);
			Added.View = View;
			Added.From = Target;
			Added.To = Target;
			Added.Alpha = 1.f;
			StatMeshes.Add(View.Id, MakeStatMesh(View));
			bBlocksDirty = true;
			continue;
		}
		const bool bMoved = Existing->View.X != View.X || Existing->View.Y != View.Y;
		const bool bRestyle = Existing->View.Element != View.Element;
		if (bMoved)
		{
			FVector Current;
			GetStatLocation(View.Id, Current);
			Existing->From = Current;
			Existing->To = Target;
			Existing->Alpha = 0.f;
			bBlocksDirty = true;
		}
		Existing->View = View;
		if (bRestyle)
		{
			if (TObjectPtr<UStaticMeshComponent>* Mesh = StatMeshes.Find(View.Id))
			{
				StyleStatMesh(*Mesh, View);
			}
		}
	}

	for (uint32 Id : Frame.StatsGone)
	{
		if (TObjectPtr<UStaticMeshComponent>* Mesh = StatMeshes.Find(Id))
		{
			(*Mesh)->DestroyComponent();
		}
		StatMeshes.Remove(Id);
		Stats.Remove(Id);
		bBlocksDirty = true;
	}
}

FVector AZztBoard::StatTarget(const FZztStatView& View) const
{
	return BoardToWorld(static_cast<float>(View.X), static_cast<float>(View.Y), 0.f);
}

bool AZztBoard::GetStatLocation(uint32 Id, FVector& OutLocation) const
{
	const FStatActor* Stat = Stats.Find(Id);
	if (!Stat)
	{
		return false;
	}
	const float A = FMath::SmoothStep(0.f, 1.f, Stat->Alpha);
	OutLocation = GetActorTransform().TransformPosition(FMath::Lerp(Stat->From, Stat->To, A));
	return true;
}

FLinearColor AZztBoard::CellForeground(int32 BoardX, int32 BoardY) const
{
	const int32 SX = BoardX - 1;
	const int32 SY = BoardY - 1;
	if (SX < 0 || SX >= Zzt::BoardWidth || SY < 0 || SY >= Zzt::BoardHeight)
	{
		return FLinearColor::White;
	}
	return FLinearColor(DosPalette[Screen[SY * Zzt::BoardWidth + SX].Color & 0x0F]);
}

UStaticMeshComponent* AZztBoard::MakeStatMesh(const FZztStatView& View)
{
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->RegisterComponent();
	StyleStatMesh(Mesh, View);
	return Mesh;
}

void AZztBoard::StyleStatMesh(UStaticMeshComponent* Mesh, const FZztStatView& View)
{
	using namespace Zzt;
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
	TSet<int32> StatSquares;
	for (const TPair<uint32, FStatActor>& Pair : Stats)
	{
		StatSquares.Add((Pair.Value.View.Y - 1) * Zzt::BoardWidth + (Pair.Value.View.X - 1));
	}

	TArray<TArray<FTransform>> PerLayer;
	PerLayer.SetNum(BlockLayers.Num());
	const float Scale = TileSize / BasicMeshSize;
	for (int32 Index = 0; Index < Screen.Num(); ++Index)
	{
		if (StatSquares.Contains(Index))
		{
			continue;
		}
		const FZztCell& Cell = Screen[Index];
		const FBlockShape Shape = ShapeFor(Cell);
		if (!Shape.bDraw)
		{
			continue;
		}
		const int32 BoardX = Index % Zzt::BoardWidth + 1;
		const int32 BoardY = Index / Zzt::BoardWidth + 1;
		const float HeightCm = Shape.Height * TileSize;
		const FVector Location = BoardToWorld(static_cast<float>(BoardX), static_cast<float>(BoardY), HeightCm * 0.5f);
		const FVector Size(Shape.Width * Scale, Shape.Width * Scale, Shape.Height * Scale);
		PerLayer[LayerFor(Cell, Shape)].Add(FTransform(FRotator::ZeroRotator, Location, Size));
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

	for (TPair<uint32, FStatActor>& Pair : Stats)
	{
		FStatActor& Stat = Pair.Value;
		if (Stat.Alpha < 1.f)
		{
			Stat.Alpha = FMath::Min(1.f, Stat.Alpha + DeltaSeconds / Zzt::TickSeconds);
		}
		if (TObjectPtr<UStaticMeshComponent>* Mesh = StatMeshes.Find(Pair.Key))
		{
			const float A = FMath::SmoothStep(0.f, 1.f, Stat.Alpha);
			FVector Location = FMath::Lerp(Stat.From, Stat.To, A);
			Location.Z = (*Mesh)->GetRelativeScale3D().Z * BasicMeshSize * 0.5f;
			(*Mesh)->SetRelativeLocation(Location);
		}
	}
}
