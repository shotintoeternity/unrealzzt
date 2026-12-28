#include "ZztView3D.h"

#include "Engine/Texture2D.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "ZztFont.h"

namespace
{
	using RGB = FVector; // display (sRGB) values, 0..1, as zztmmo's shader writes them

	// palette.ts: the sixteen EGA colors, in DOS attribute order.
	const uint32 Ega[16] = {
		0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
		0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF,
	};

	RGB PaletteRgb(int32 Index)
	{
		const uint32 Hex = Ega[Index & 0x0F];
		return RGB(((Hex >> 16) & 0xFF) / 255.f, ((Hex >> 8) & 0xFF) / 255.f, (Hex & 0xFF) / 255.f);
	}

	// scene.ts constants.
	constexpr float TileDepth = AZztView3D::TileDepth;
	constexpr float SpriteHeight = TileDepth;
	constexpr uint8 ChBlank = 0x20;
	constexpr uint8 ChFill = 0xDB;
	constexpr float LineHX = 0.16f;
	constexpr float LineHZ = 0.16f * TileDepth;
	constexpr int32 LineN = 1;
	constexpr int32 LineS = 2;
	constexpr int32 LineW = 4;
	constexpr int32 LineE = 8;
	constexpr float FaceLift = 0.004f;
	constexpr float WaterDepth = -0.08f;
	constexpr uint8 CharPlayer = 0x02;
	constexpr uint8 ColorPlayer = 0x1F;

	constexpr float ShadeTop = 1.0f;
	constexpr float ShadeSouth = 0.88f;
	constexpr float ShadeEast = 0.74f;
	constexpr float ShadeWest = 0.74f;
	constexpr float ShadeNorth = 0.58f;

	const RGB FloorBg(0.075f, 0.075f, 0.095f);
	const RGB FloorDotFg(0.42f, 0.42f, 0.5f);
	const RGB FogBg(0.f, 0.f, 0.f);
	const RGB FogFg(0.13f, 0.13f, 0.15f);
	const RGB GroundBg(0.012f, 0.012f, 0.018f);
	const RGB RimTop(0.22f, 0.22f, 0.26f);
	const RGB RimSide(0.14f, 0.14f, 0.17f);
	const RGB Black(0.f, 0.f, 0.f);

	RGB Dim(const RGB& Color, float K)
	{
		return Color * K;
	}

	// The exact sRGB curve, display to linear.
	float ToLinear(float C)
	{
		C = FMath::Clamp(C, 0.f, 1.f);
		return C <= 0.04045f ? C / 12.92f : FMath::Pow((C + 0.055f) / 1.055f, 2.4f);
	}

	FVector ToLinear(const RGB& C)
	{
		return FVector(ToLinear(C.X), ToLinear(C.Y), ToLinear(C.Z));
	}

	bool ParseHexColor(const FString& Hex, RGB& Out)
	{
		if (Hex.Len() != 7 || Hex[0] != TEXT('#'))
		{
			return false;
		}
		for (int32 I = 1; I < 7; ++I)
		{
			if (!FChar::IsHexDigit(Hex[I]))
			{
				return false;
			}
		}
		const uint32 V = FCString::Strtoui64(*Hex.Mid(1), nullptr, 16);
		Out = RGB(((V >> 16) & 0xFF) / 255.f, ((V >> 8) & 0xFF) / 255.f, (V & 0xFF) / 255.f);
		return true;
	}

	using P4 = FVector[4];

	// The part of a quad from A to B of the way along its top edge (0 is the
	// left side, 1 the right), as a quad of its own.
	struct FQuadPoints
	{
		FVector P[4];
		operator const P4&() const { return P; }
	};
	FQuadPoints Lerp4(const P4& Q, float A, float B)
	{
		FQuadPoints Out;
		Out.P[0] = FMath::Lerp(Q[0], Q[1], A);
		Out.P[1] = FMath::Lerp(Q[0], Q[1], B);
		Out.P[2] = FMath::Lerp(Q[3], Q[2], B);
		Out.P[3] = FMath::Lerp(Q[3], Q[2], A);
		return Out;
	}
}

namespace
{
	// How far a flat sign sits above the floor, in tiles: enough to win the
	// depth test against the floor quad under it.
	constexpr float SignLift = 0.02f;
}

void AZztView3D::FQuads::Reset()
{
	Positions.Reset();
	Triangles.Reset();
	UV0.Reset();
	UV1.Reset();
	UV2.Reset();
	UV3.Reset();
	Colors.Reset();
	Normals.Reset();
	Tangents.Reset();
}

void AZztView3D::FQuads::Quad(const FVector (&Points)[4], uint8 Glyph, const FVector& Fg, const FVector& Bg, bool bOpaque, float Shade,
	float SpanFrom, float SpanTo)
{
	// scene.ts QuadBuffer.quad: the glyph's cell of the 32x8 atlas.
	const float G0 = (Glyph % 32) / 32.f;
	const float V0 = (Glyph / 32) / 8.f;
	const float U0 = G0 + SpanFrom / 32.f;
	const float U1 = G0 + SpanTo / 32.f;
	const float V1 = V0 + 1.f / 8.f;
	const FVector2D UV[4] = {FVector2D(U0, V0), FVector2D(U1, V0), FVector2D(U1, V1), FVector2D(U0, V1)};
	// The shade multiplies the display color, as the shader does, before the
	// conversion to linear the unlit material expects.
	const float FaceShade = bLit ? 1.f : Shade;
	const FVector FgLin = ToLinear(Fg * FaceShade);
	const FVector BgLin = ToLinear(Bg * FaceShade);
	const int32 Base = Positions.Num();
	// The face's frame for the lit look: the tangent runs along the glyph's
	// U (left to right), the bitangent down its V, and the normal points out
	// of the block, at whoever can read the glyph, as RealQuads' normals do.
	// Turned the other way, floors and the tops of walls are lit from below
	// and go black under the sun.
	const FVector P0 = AZztView3D::ToUnreal(Points[0]);
	const FVector Tangent = (AZztView3D::ToUnreal(Points[1]) - P0).GetSafeNormal();
	const FVector Bitangent = (AZztView3D::ToUnreal(Points[3]) - P0).GetSafeNormal();
	const FVector Normal = (FVector::CrossProduct(Tangent, Bitangent).GetSafeNormal() + NormalBias).GetSafeNormal();
	for (int32 I = 0; I < 4; ++I)
	{
		Positions.Add(AZztView3D::ToUnreal(Points[I]));
		UV0.Add(UV[I]);
		UV1.Add(FVector2D(FgLin.X, FgLin.Y));
		UV2.Add(FVector2D(FgLin.Z, BgLin.X));
		UV3.Add(FVector2D(BgLin.Y, BgLin.Z));
		Colors.Add(FLinearColor(Glow, bOpaque ? 1.f : 0.f, 0.f, bLit ? Variation : 1.f));
		Normals.Add(Normal);
		Tangents.Add(FProcMeshTangent(Tangent, false));
	}
	Triangles.Append({Base, Base + 2, Base + 1, Base, Base + 3, Base + 2});
}

AZztView3D::AZztView3D()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // after the camera has moved

	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Board"));
	RootComponent = Mesh;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->bUseAsyncCooking = true;
	Mesh->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> View3DMaterial(TEXT("/Game/ZZT/M_View3D.M_View3D"));
	if (View3DMaterial.Succeeded())
	{
		BaseMaterial = View3DMaterial.Object;
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> LitView3DMaterial(TEXT("/Game/ZZT/M_View3DLit.M_View3DLit"));
	if (LitView3DMaterial.Succeeded())
	{
		LitBaseMaterial = LitView3DMaterial.Object;
	}
}

void AZztView3D::CreateAtlas()
{
	// font.ts loadFont: Zeta's sheet, 32 columns by 8 rows of 8x14 glyphs in
	// CP437 order, with the ink forced to pure white and the rest transparent,
	// so a tint is the palette color undarkened. Nearest filtering, no mips.
	const int32 W = 32 * ZztFont::GlyphWidth;
	const int32 H = 8 * ZztFont::GlyphHeight;
	Atlas = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8, TEXT("ZztAtlas"));
	if (!Atlas)
	{
		return;
	}
	Atlas->Filter = TF_Nearest;
	Atlas->SRGB = true;
	Atlas->NeverStream = true;
	FTexture2DMipMap& Mip = Atlas->GetPlatformData()->Mips[0];
	FColor* Pixels = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	for (int32 Code = 0; Code < 256; ++Code)
	{
		const int32 GX = (Code % 32) * ZztFont::GlyphWidth;
		const int32 GY = (Code / 32) * ZztFont::GlyphHeight;
		for (int32 Y = 0; Y < ZztFont::GlyphHeight; ++Y)
		{
			for (int32 X = 0; X < ZztFont::GlyphWidth; ++X)
			{
				const bool bInk = ZztFont::IsLit(static_cast<uint8>(Code), X, Y);
				Pixels[(GY + Y) * W + GX + X] = bInk ? FColor(255, 255, 255, 255) : FColor(0, 0, 0, 0);
			}
		}
	}
	Mip.BulkData.Unlock();
	Atlas->UpdateResource();
}

void AZztView3D::BeginPlay()
{
	Super::BeginPlay();
	CreateAtlas();
	if (BaseMaterial)
	{
		Material = UMaterialInstanceDynamic::Create(BaseMaterial, this);
		if (Atlas)
		{
			Material->SetTextureParameterValue(TEXT("Atlas"), Atlas);
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("ZZT: /Game/ZZT/M_View3D is missing; run tools/make_view3d_material.py"));
	}
	if (LitBaseMaterial)
	{
		LitMaterial = UMaterialInstanceDynamic::Create(LitBaseMaterial, this);
		if (Atlas)
		{
			LitMaterial->SetTextureParameterValue(TEXT("Atlas"), Atlas);
		}
		// The sun, sky and bounced light do the shading, so the ink glows only
		// a little, and the empty floor is dark stone rather than near black:
		// light enough for shadows and bounced colour to show on it.
		LitMaterial->SetScalarParameterValue(TEXT("InkGlow"), 0.06f);
		LitMaterial->SetScalarParameterValue(TEXT("MinAlbedo"), 0.09f);
		// Matt ground: a glossy floor goes white where it mirrors the sun.
		LitMaterial->SetScalarParameterValue(TEXT("GroundRoughness"), 0.85f);
	}
}

bool AZztView3D::SetPhotoreal(bool bOn)
{
	const bool bNext = bOn && LitMaterial != nullptr;
	if (bNext != bPhotoreal)
	{
		bPhotoreal = bNext;
		Mesh->SetCastShadow(bPhotoreal);
		bDirty = true;
	}
	return bPhotoreal == bOn;
}

void AZztView3D::ApplyFrame(const FZztFrame& Frame)
{
	const FZztBoardChanges Changes = Model.Apply(Frame);
	if (Frame.bSnapshot)
	{
		bBoardDark = Frame.bDark;
	}
	if (Changes.bCellsChanged || Changes.bBoardChanged)
	{
		bDirty = true;
	}
	if (Changes.bBoardChanged)
	{
		// A bomb on the board left behind did not go off.
		LastLitBombs.Reset();
		TransporterYaw.Reset();
	}
}

void AZztView3D::SetRoster(const TArray<FZztPlayer>& Players)
{
	TMap<int32, FVector> Next;
	for (const FZztPlayer& Player : Players)
	{
		RGB Tint;
		if (Player.X > 0 && Player.Y > 0 && ParseHexColor(Player.Color, Tint))
		{
			Next.Add((Player.Y - 1) * Zzt::BoardWidth + (Player.X - 1), Tint);
		}
	}
	if (!Next.OrderIndependentCompareEqual(Tints))
	{
		Tints = MoveTemp(Next);
		bDirty = true;
	}
}

void AZztView3D::SetHiddenCell(int32 X, int32 Y)
{
	if (X != HiddenX || Y != HiddenY)
	{
		HiddenX = X;
		HiddenY = Y;
		bDirty = true;
	}
}

void AZztView3D::SetFog(float NearUnits, float FarUnits)
{
	if (Material)
	{
		Material->SetScalarParameterValue(TEXT("FogNear"), NearUnits * UnitCm);
		Material->SetScalarParameterValue(TEXT("FogFar"), FarUnits * UnitCm);
	}
}

void AZztView3D::Surroundings(FQuads& Solid) const
{
	// scene.ts surroundings: a dark ground plane far past the edge, below the
	// water, and a low rim marking the board's edge.
	const float G = 120.f;
	const float D = Zzt::BoardHeight * TileDepth;
	const float BW = Zzt::BoardWidth;
	const float GroundY = WaterDepth - 0.04f;
	Solid.Quad({FVector(-G, GroundY, -G), FVector(BW + G, GroundY, -G), FVector(BW + G, GroundY, D + G), FVector(-G, GroundY, D + G)},
		0x20, Black, GroundBg, true, ShadeTop);
	if (bReal)
	{
		// The true photoreal look lays a stone kerb of its own.
		return;
	}
	const float Rim = 0.2f;
	const float RimW = 0.5f;
	auto Box = [&](float X0, float X1, float Z0, float Z1)
	{
		Solid.Quad({FVector(X0, Rim, Z0), FVector(X1, Rim, Z0), FVector(X1, Rim, Z1), FVector(X0, Rim, Z1)}, 0x20, Black, RimTop, true, ShadeTop);
		Solid.Quad({FVector(X0, Rim, Z1), FVector(X1, Rim, Z1), FVector(X1, 0, Z1), FVector(X0, 0, Z1)}, 0x20, Black, RimSide, true, ShadeSouth);
		Solid.Quad({FVector(X1, Rim, Z0), FVector(X0, Rim, Z0), FVector(X0, 0, Z0), FVector(X1, 0, Z0)}, 0x20, Black, RimSide, true, ShadeNorth);
		Solid.Quad({FVector(X1, Rim, Z1), FVector(X1, Rim, Z0), FVector(X1, 0, Z0), FVector(X1, 0, Z1)}, 0x20, Black, RimSide, true, ShadeEast);
		Solid.Quad({FVector(X0, Rim, Z0), FVector(X0, Rim, Z1), FVector(X0, 0, Z1), FVector(X0, 0, Z0)}, 0x20, Black, RimSide, true, ShadeWest);
	};
	Box(-RimW, BW + RimW, -RimW, 0);
	Box(-RimW, BW + RimW, D, D + RimW);
	Box(-RimW, 0, 0, D);
	Box(BW, BW + RimW, 0, D);
}

void AZztView3D::Block(FQuads& Solid, int32 X, int32 Y, const FZztCellShape& S, const FVector& Fg, const FVector& Bg, const bool (&Open)[4]) const
{
	// A wall is one continuous piece: neighbouring blocks join flush, and
	// only the edges that face open ground are bevelled to catch the light.
	// Open is north, south, west, east: whether that side faces something
	// lower than this block.
	constexpr float Bevel = 0.07f;
	const bool bN = Open[0];
	const bool bS = Open[1];
	const bool bW = Open[2];
	const bool bE = Open[3];
	const float H = S.Height * TileDepth;
	const float HB = H - Bevel;
	const float X0 = X;
	const float X1 = X + 1.f;
	const float Z0 = Y * TileDepth;
	const float Z1 = (Y + 1) * TileDepth;
	const float IX0 = X0 + (bW ? Bevel : 0.f);
	const float IX1 = X1 - (bE ? Bevel : 0.f);
	const float IZ0 = Z0 + (bN ? Bevel : 0.f);
	const float IZ1 = Z1 - (bS ? Bevel : 0.f);

	Solid.Quad({FVector(IX0, H, IZ0), FVector(IX1, H, IZ0), FVector(IX1, H, IZ1), FVector(IX0, H, IZ1)}, S.Glyph, Fg, Bg, true, ShadeTop);

	// The bevels, in the pattern's overall colour: its ink's share of the cell.
	float Ink = 0.5f;
	switch (S.Glyph)
	{
	case 0xB0: Ink = 0.25f; break;
	case 0xB1: Ink = 0.5f; break;
	case 0xB2: Ink = 0.75f; break;
	case ChFill: Ink = 1.f; break;
	default: Ink = S.bTiles ? 0.5f : 0.f; break;
	}
	const RGB Edge = Bg + (Fg - Bg) * Ink;
	if (bS) { Solid.Quad({FVector(IX0, H, IZ1), FVector(IX1, H, IZ1), FVector(X1, HB, Z1), FVector(X0, HB, Z1)}, ChBlank, Edge, Edge, true, ShadeSouth); }
	if (bN) { Solid.Quad({FVector(IX1, H, IZ0), FVector(IX0, H, IZ0), FVector(X0, HB, Z0), FVector(X1, HB, Z0)}, ChBlank, Edge, Edge, true, ShadeNorth); }
	if (bE) { Solid.Quad({FVector(IX1, H, IZ1), FVector(IX1, H, IZ0), FVector(X1, HB, Z0), FVector(X1, HB, Z1)}, ChBlank, Edge, Edge, true, ShadeEast); }
	if (bW) { Solid.Quad({FVector(IX0, H, IZ0), FVector(IX0, H, IZ1), FVector(X0, HB, Z1), FVector(X0, HB, Z0)}, ChBlank, Edge, Edge, true, ShadeWest); }

	// The open sides: a pattern runs round them; a symbol block shows its
	// background with the symbol set on the middle of each side.
	auto Side = [&](const P4& Points, float Across)
	{
		if (!S.bTiles)
		{
			Solid.Quad(Points, ChBlank, Fg, Bg, true, ShadeSouth);
			return;
		}
		// A face about a glyph wide shows it once; a deep face runs on into
		// part of a second, as the flat look's deep faces do.
		if (Across < 1.25f)
		{
			Solid.Quad(Points, S.Glyph, Fg, Bg, true, ShadeSouth);
			return;
		}
		const float Split = 1.f / Across;
		Solid.Quad(Lerp4(Points, 0.f, Split), S.Glyph, Fg, Bg, true, ShadeSouth);
		Solid.Quad(Lerp4(Points, Split, 1.f), S.Glyph, Fg, Bg, true, ShadeSouth, 0.f, Across - 1.f);
	};
	if (bS) { Side({FVector(X0, HB, Z1), FVector(X1, HB, Z1), FVector(X1, 0.f, Z1), FVector(X0, 0.f, Z1)}, 1.f); }
	if (bN) { Side({FVector(X1, HB, Z0), FVector(X0, HB, Z0), FVector(X0, 0.f, Z0), FVector(X1, 0.f, Z0)}, 1.f); }
	if (bE) { Side({FVector(X1, HB, Z1), FVector(X1, HB, Z0), FVector(X1, 0.f, Z0), FVector(X1, 0.f, Z1)}, TileDepth); }
	if (bW) { Side({FVector(X0, HB, Z0), FVector(X0, HB, Z1), FVector(X0, 0.f, Z1), FVector(X0, 0.f, Z0)}, TileDepth); }
	if (!S.bTiles)
	{
		const float L = FaceLift;
		const float CX0 = X + 0.1f;
		const float CX1 = X + 0.9f;
		const float CZ0 = (Y + 0.5f) * TileDepth - 0.4f;
		const float CZ1 = (Y + 0.5f) * TileDepth + 0.4f;
		if (bS) { Solid.Quad({FVector(CX0, HB, Z1 + L), FVector(CX1, HB, Z1 + L), FVector(CX1, 0.f, Z1 + L), FVector(CX0, 0.f, Z1 + L)}, S.Glyph, Fg, Bg, false, ShadeSouth); }
		if (bN) { Solid.Quad({FVector(CX1, HB, Z0 - L), FVector(CX0, HB, Z0 - L), FVector(CX0, 0.f, Z0 - L), FVector(CX1, 0.f, Z0 - L)}, S.Glyph, Fg, Bg, false, ShadeNorth); }
		if (bE) { Solid.Quad({FVector(X1 + L, HB, CZ1), FVector(X1 + L, HB, CZ0), FVector(X1 + L, 0.f, CZ0), FVector(X1 + L, 0.f, CZ1)}, S.Glyph, Fg, Bg, false, ShadeEast); }
		if (bW) { Solid.Quad({FVector(X0 - L, HB, CZ0), FVector(X0 - L, HB, CZ1), FVector(X0 - L, 0.f, CZ1), FVector(X0 - L, 0.f, CZ0)}, S.Glyph, Fg, Bg, false, ShadeWest); }
	}
	if (S.Height < 1.f)
	{
		// A short block stands on a visible floor.
		Solid.Quad({FVector(X0, 0.f, Z0), FVector(X1, 0.f, Z0), FVector(X1, 0.f, Z1), FVector(X0, 0.f, Z1)}, ChBlank, Black, FloorBg, true, ShadeTop);
	}
}

void AZztView3D::Build()
{
	const int32 Cols = Zzt::BoardWidth;
	const int32 Rows = Zzt::BoardHeight;
	// index.ts: the board message is written at the bottom of the screen
	// instead, so its cells are plain floor here rather than standing twice.
	Text = ZztTextRuns::BoardText(Model);
	SignGroups = ZztTextRuns::GroupSigns(Text.Signs);
	TSet<int32> TextCells;
	if (Text.bHasMessage)
	{
		TextCells.Append(Text.Message.Cells);
	}
	TArray<FZztCellShape> Shapes;
	Shapes.SetNum(Cols * Rows);
	for (int32 Y = 0; Y < Rows; ++Y)
	{
		for (int32 X = 0; X < Cols; ++X)
		{
			const FZztCell& Cell = Model.CellAt(X, Y);
			FZztCellShape Shape = ZztClassify::Classify(Cell.Ch, Cell.Color, Cell.Element);
			if (Shape.Kind == EZztCellKind::Sprite && TextCells.Contains(Y * Cols + X))
			{
				Shape.Kind = EZztCellKind::Empty;
				Shape.bOpaqueBg = false;
			}
			Shapes[Y * Cols + X] = Shape;
		}
	}
	auto BlockAt = [&](int32 X, int32 Y) -> float
	{
		if (X < 0 || Y < 0 || X >= Cols || Y >= Rows)
		{
			return 0.f;
		}
		const FZztCellShape& S = Shapes[Y * Cols + X];
		return ZztClassify::IsBlock(S) ? S.Height : 0.f;
	};

	// Flat text (the isometric view): each connected patch of ZZT text
	// elements is one plaque, set at the height of the tallest block on its
	// border, so a sign framed by walls sits flush with their tops instead
	// of down in the channel between them, and text in the open stays on the
	// floor.
	TArray<float> PlaqueHeight;
	if (bFlatText)
	{
		auto IsText = [&](int32 X, int32 Y)
		{
			if (X < 0 || Y < 0 || X >= Cols || Y >= Rows)
			{
				return false;
			}
			const uint8 E = Model.CellAt(X, Y).Element;
			// A sign's letters and the coloured spaces that pad them.
			const EZztCellKind K = Shapes[Y * Cols + X].Kind;
			return E >= Zzt::TextBlue && E <= Zzt::TextWhite && (K == EZztCellKind::Sprite || K == EZztCellKind::Floor || K == EZztCellKind::Empty);
		};
		PlaqueHeight.Init(-1.f, Cols * Rows);
		TArray<int32> Patch;
		TArray<int32> Stack;
		for (int32 Start = 0; Start < Cols * Rows; ++Start)
		{
			if (PlaqueHeight[Start] >= 0.f || !IsText(Start % Cols, Start / Cols))
			{
				continue;
			}
			Patch.Reset();
			Stack.Reset();
			Stack.Add(Start);
			PlaqueHeight[Start] = 0.f;
			float Height = 0.f;
			while (Stack.Num() > 0)
			{
				const int32 I = Stack.Pop(EAllowShrinking::No);
				Patch.Add(I);
				const int32 CX = I % Cols;
				const int32 CY = I / Cols;
				const int32 DX[4] = {1, -1, 0, 0};
				const int32 DY[4] = {0, 0, 1, -1};
				for (int32 D = 0; D < 4; ++D)
				{
					const int32 NX = CX + DX[D];
					const int32 NY = CY + DY[D];
					if (IsText(NX, NY))
					{
						if (PlaqueHeight[NY * Cols + NX] < 0.f)
						{
							PlaqueHeight[NY * Cols + NX] = 0.f;
							Stack.Add(NY * Cols + NX);
						}
					}
					else
					{
						Height = FMath::Max(Height, BlockAt(NX, NY));
					}
				}
			}
			for (int32 I : Patch)
			{
				PlaqueHeight[I] = Height;
			}
		}
	}

	FQuads Solid;
	Solid.bLit = bPhotoreal;
	if (bReal)
	{
		for (FRealQuads& Q : RealQuads)
		{
			Q.Reset();
		}
		Props.Reset();
		LightSpots.Reset();
		FireCells.Reset();
		LitBombs.Reset();
		// A board a tenth forest or more is out in the woods: its open
		// ground is the forest's floor rather than paving.
		int32 Woods[16] = {};
		int32 WoodsTotal = 0;
		for (const FZztCellShape& Shape : Shapes)
		{
			if (Shape.Kind == EZztCellKind::Forest)
			{
				++Woods[Shape.Bg != 0 ? Shape.Bg : Shape.Fg];
				++WoodsTotal;
			}
		}
		RealWoods = 0;
		if (WoodsTotal * 10 >= Shapes.Num())
		{
			for (int32 I = 1; I < 16; ++I)
			{
				RealWoods = Woods[I] > Woods[RealWoods] ? I : RealWoods;
			}
		}
		RealSurroundings();
	}
	// The floor is plain, without the dot zztmmo's view draws on it.
	const uint8 Dot = ChBlank;
	Surroundings(Solid);
	Cards.Reset();

	FogCells = 0;

	for (int32 Y = 0; Y < Rows; ++Y)
	{
		for (int32 X = 0; X < Cols; ++X)
		{
			const FZztCellShape& S = Shapes[Y * Cols + X];
			const FZztCell& Cell = Model.CellAt(X, Y);
			// The things that give off light in the lit look.
			const bool bGlows = Cell.Element == Zzt::Energizer || Cell.Element == Zzt::Passage || Cell.Element == Zzt::Torch;
			Solid.Glow = bGlows ? 1.f : 0.f;
			if (S.Kind == EZztCellKind::Fog)
			{
				++FogCells;
			}
			const RGB Fg = PaletteRgb(S.Fg);
			const RGB Bg = PaletteRgb(S.Bg);
			const float X0 = X;
			const float X1 = X + 1.f;
			const float Z0 = Y * TileDepth;
			const float Z1 = (Y + 1) * TileDepth;
			const float ZM = Z0 + 1.f; // one glyph's width along a side face
			const float ZC0 = Z0 + (TileDepth - 1.f) / 2.f;
			const float ZC1 = ZC0 + 1.f;
			auto FloorQuad = [&](uint8 Glyph, const RGB& F, const RGB& B, float At = 0.f)
			{
				Solid.Quad({FVector(X0, At, Z0), FVector(X1, At, Z0), FVector(X1, At, Z1), FVector(X0, At, Z1)}, Glyph, F, B, true, ShadeTop);
			};

			// Only ZZT's text elements (E_TEXT_BLUE..E_TEXT_WHITE, GAMEVARS.PAS)
			// make plaques: lettering, never a creature or an item, whatever
			// the world puts in a row.
			if (bFlatText && PlaqueHeight.IsValidIndex(Y * Cols + X) && PlaqueHeight[Y * Cols + X] >= 0.f)
			{
				// A cell of a sign's plaque, painted on its own background a
				// hair above whatever the plaque rests on.
				FloorQuad(S.Glyph, Fg, Bg, PlaqueHeight[Y * Cols + X] * TileDepth + SignLift);
				continue;
			}

			if (bReal)
			{
				const bool Open[4] = {BlockAt(X, Y - 1) < S.Height, BlockAt(X, Y + 1) < S.Height, BlockAt(X - 1, Y) < S.Height,
					BlockAt(X + 1, Y) < S.Height};
				if (RealCell(X, Y, S, Cell, Open))
				{
					continue;
				}
			}

			switch (S.Kind)
			{
			case EZztCellKind::Empty:
				FloorQuad(Dot, FloorDotFg, FloorBg);
				break;
			case EZztCellKind::Fake:
				// The wall's own pattern, lying down: you walk over it.
				FloorQuad(S.Glyph, Fg, Bg);
				break;
			case EZztCellKind::Fog:
				FloorQuad(S.Glyph, FogFg, FogBg);
				break;
			case EZztCellKind::Floor:
				// A coloured floor is lit like ground, not dimmed to background.
				FloorQuad(Dot, Dim(Bg, 1.15f), Dim(Bg, 0.8f));
				break;
			case EZztCellKind::Water:
				// Drawn at full strength: you see across it but cannot walk on it.
				FloorQuad(S.Glyph, PaletteRgb(0x09), PaletteRgb(0x01), WaterDepth);
				break;
			case EZztCellKind::Line:
			{
				// A fence, built the shape its glyph names; a solid beam in the
				// line's own colour.
				const float H = S.Height * TileDepth;
				const float CX = X0 + 0.5f;
				const float CZ = Z0 + TileDepth / 2.f;
				auto Beam = [&](float BX0, float BX1, float BZ0, float BZ1)
				{
					Solid.Quad({FVector(BX0, H, BZ0), FVector(BX1, H, BZ0), FVector(BX1, H, BZ1), FVector(BX0, H, BZ1)}, ChFill, Fg, Fg, true, ShadeTop);
					Solid.Quad({FVector(BX0, H, BZ1), FVector(BX1, H, BZ1), FVector(BX1, 0, BZ1), FVector(BX0, 0, BZ1)}, ChFill, Fg, Fg, true, ShadeSouth);
					Solid.Quad({FVector(BX1, H, BZ0), FVector(BX0, H, BZ0), FVector(BX0, 0, BZ0), FVector(BX1, 0, BZ0)}, ChFill, Fg, Fg, true, ShadeNorth);
					Solid.Quad({FVector(BX1, H, BZ1), FVector(BX1, H, BZ0), FVector(BX1, 0, BZ0), FVector(BX1, 0, BZ1)}, ChFill, Fg, Fg, true, ShadeEast);
					Solid.Quad({FVector(BX0, H, BZ0), FVector(BX0, H, BZ1), FVector(BX0, 0, BZ1), FVector(BX0, 0, BZ0)}, ChFill, Fg, Fg, true, ShadeWest);
				};
				// The post is always there, so a lone line is still something
				// you can walk up to.
				Beam(CX - LineHX, CX + LineHX, CZ - LineHZ, CZ + LineHZ);
				if (S.Lines & LineN) { Beam(CX - LineHX, CX + LineHX, Z0, CZ + LineHZ); }
				if (S.Lines & LineS) { Beam(CX - LineHX, CX + LineHX, CZ - LineHZ, Z1); }
				if (S.Lines & LineW) { Beam(X0, CX + LineHX, CZ - LineHZ, CZ + LineHZ); }
				if (S.Lines & LineE) { Beam(CX - LineHX, X1, CZ - LineHZ, CZ + LineHZ); }
				// The floor under a fence is visible between the bars.
				FloorQuad(Dot, FloorDotFg, FloorBg);
				break;
			}
			case EZztCellKind::Wall:
			case EZztCellKind::Low:
			case EZztCellKind::Forest:
			case EZztCellKind::Gate:
			{
				if (bPhotoreal)
				{
					const bool Open[4] = {BlockAt(X, Y - 1) < S.Height, BlockAt(X, Y + 1) < S.Height, BlockAt(X - 1, Y) < S.Height,
						BlockAt(X + 1, Y) < S.Height};
					Block(Solid, X, Y, S, Fg, Bg, Open);
					break;
				}
				const float H = S.Height * TileDepth;
				// A block is always opaque: a see-through wall is a hole.
				Solid.Quad({FVector(X0, H, Z0), FVector(X1, H, Z0), FVector(X1, H, Z1), FVector(X0, H, Z1)}, S.Glyph, Fg, Bg, true, ShadeTop);
				if (BlockAt(X, Y + 1) < S.Height)
				{
					Solid.Quad({FVector(X0, H, Z1), FVector(X1, H, Z1), FVector(X1, 0, Z1), FVector(X0, 0, Z1)}, S.Glyph, Fg, Bg, true, ShadeSouth);
				}
				if (BlockAt(X, Y - 1) < S.Height)
				{
					Solid.Quad({FVector(X1, H, Z0), FVector(X0, H, Z0), FVector(X0, 0, Z0), FVector(X1, 0, Z0)}, S.Glyph, Fg, Bg, true, ShadeNorth);
				}
				// The deep faces are 1.75 glyphs wide: a pattern repeats (a whole
				// glyph, then three quarters of another); a symbol is drawn once,
				// centred, on a face of its own background colour.
				if (BlockAt(X + 1, Y) < S.Height)
				{
					if (S.bTiles)
					{
						Solid.Quad({FVector(X1, H, Z1), FVector(X1, H, ZM), FVector(X1, 0, ZM), FVector(X1, 0, Z1)}, S.Glyph, Fg, Bg, true, ShadeEast);
						Solid.Quad({FVector(X1, H, ZM), FVector(X1, H, Z0), FVector(X1, 0, Z0), FVector(X1, 0, ZM)}, S.Glyph, Fg, Bg, true, ShadeEast, 0.f, TileDepth - 1.f);
					}
					else
					{
						Solid.Quad({FVector(X1, H, Z1), FVector(X1, H, Z0), FVector(X1, 0, Z0), FVector(X1, 0, Z1)}, ChBlank, Fg, Bg, true, ShadeEast);
						const float XE = X1 + FaceLift;
						Solid.Quad({FVector(XE, H, ZC1), FVector(XE, H, ZC0), FVector(XE, 0, ZC0), FVector(XE, 0, ZC1)}, S.Glyph, Fg, Bg, false, ShadeEast);
					}
				}
				if (BlockAt(X - 1, Y) < S.Height)
				{
					if (S.bTiles)
					{
						Solid.Quad({FVector(X0, H, Z0), FVector(X0, H, ZM), FVector(X0, 0, ZM), FVector(X0, 0, Z0)}, S.Glyph, Fg, Bg, true, ShadeWest);
						Solid.Quad({FVector(X0, H, ZM), FVector(X0, H, Z1), FVector(X0, 0, Z1), FVector(X0, 0, ZM)}, S.Glyph, Fg, Bg, true, ShadeWest, 0.f, TileDepth - 1.f);
					}
					else
					{
						Solid.Quad({FVector(X0, H, Z0), FVector(X0, H, Z1), FVector(X0, 0, Z1), FVector(X0, 0, Z0)}, ChBlank, Fg, Bg, true, ShadeWest);
						const float XW = X0 - FaceLift;
						Solid.Quad({FVector(XW, H, ZC0), FVector(XW, H, ZC1), FVector(XW, 0, ZC1), FVector(XW, 0, ZC0)}, S.Glyph, Fg, Bg, false, ShadeWest);
					}
				}
				if (S.Height < 1.f)
				{
					// A short block stands on a visible floor.
					FloorQuad(Dot, FloorDotFg, FloorBg);
				}
				break;
			}
			case EZztCellKind::Sprite:
			{
				if (!bReal)
				{
					// The real look has already laid this square's floor.
					FloorQuad(Dot, FloorDotFg, FloorBg);
				}
				if (X == HiddenX && Y == HiddenY)
				{
					break;
				}
				FCard& Card = Cards.AddDefaulted_GetRef();
				Card.Center = FVector(X + 0.5f, 0.f, (Y + 0.5f) * TileDepth);
				Card.Glyph = S.Glyph;
				Card.Fg = Fg;
				Card.Bg = Bg;
				// In the true photoreal look a card is a tile of the screen
				// standing up: its glyph on its own background, so its thin
				// strokes are not lost against the ground behind. A figure's
				// tile is lit from within, so it keeps its DOS colour under the
				// sun; a sign's lettering is lit as the world is.
				const bool bLettering = Cell.Element >= Zzt::TextBlue && Cell.Element <= Zzt::TextWhite;
				Card.Glow = bReal && !bLettering ? FMath::Max(Solid.Glow, 0.6f) : Solid.Glow;
				Card.bSign = bLettering;
				Card.bOpaque = bReal || S.bOpaqueBg;
				const FVector* Tint = Tints.Find(Y * Cols + X);
				if (Tint && Cell.Ch == CharPlayer && Cell.Color == ColorPlayer)
				{
					Card.Bg = *Tint;
					Card.bOpaque = true;
				}
				break;
			}
			}
		}
	}

	Solid.Glow = 0.f;
	if (bReal)
	{
		UploadReal();
	}
	Mesh->CreateMeshSection_LinearColor(0, Solid.Positions, Solid.Triangles, Solid.Normals, Solid.UV0, Solid.UV1, Solid.UV2, Solid.UV3,
		Solid.Colors, Solid.Tangents, false);
	if (UMaterialInstanceDynamic* Face = FaceMaterial())
	{
		Mesh->SetMaterial(0, Face);
	}
}

void AZztView3D::BuildCards()
{
	// scene.ts BILLBOARD_VERTEX: a card is anchored at its base and spans the
	// camera's right and up vectors, so it faces the viewer from any angle and
	// its feet stay on the floor. Done here on the CPU each frame.
	APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!CameraManager)
	{
		return;
	}
	const FRotator CameraRotation = CameraManager->GetCameraRotation();
	const FVector Right = GetActorTransform().InverseTransformVectorNoScale(FRotationMatrix(CameraRotation).GetUnitAxis(EAxis::Y));
	// The true photoreal look leans its cards only part of the way back with
	// the camera: enough that a glyph faces an isometric view, not so far
	// that its top reaches into the wall behind. A level first-person view
	// sees them upright either way.
	const FVector CameraUp = GetActorTransform().InverseTransformVectorNoScale(FRotationMatrix(CameraRotation).GetUnitAxis(EAxis::Z));
	const FVector Up = bReal ? (FVector(0.f, 0.f, 0.4f) + CameraUp * 0.6f).GetSafeNormal() : CameraUp;
	CardQuads.Reset();
	CardQuads.bLit = bPhotoreal;
	// A card spans the camera's right and up, so its winding faces the
	// camera and its normal is used as given: lean it up toward the sky.
	CardQuads.NormalBias = FVector(0.f, 0.f, 1.f);
	const FVector2D Corners[4] = {FVector2D(-0.5f, SpriteHeight), FVector2D(0.5f, SpriteHeight), FVector2D(0.5f, 0.f), FVector2D(-0.5f, 0.f)};
	for (const FCard& Card : Cards)
	{
		const FVector Base = ToUnreal(Card.Center);
		auto Emit = [&](const FVector& Across, const FVector& Rise, uint8 Glyph, const FVector& Shift = FVector::ZeroVector)
		{
			FVector Points[4];
			for (int32 I = 0; I < 4; ++I)
			{
				const FVector World = Base + Shift + Across * (Corners[I].X * UnitCm) + Rise * (Corners[I].Y * UnitCm);
				// Quad maps from zztmmo units, so hand it the unit position back.
				Points[I] = FVector(World.X / UnitCm, World.Z / UnitCm, World.Y / UnitCm);
			}
			CardQuads.Glow = Card.Glow;
			CardQuads.Quad(Points, Glyph, Card.Fg, Card.Bg, Card.bOpaque, ShadeTop);
		};
		if (bReal && Card.bSign)
		{
			// A signboard across its square: lettered on the side facing
			// south, as the screen is read, and plain on the back, where the
			// row's words would run backwards. The two faces stand a board's
			// thickness apart, so neither shows through the other.
			Emit(FVector(1.f, 0.f, 0.f), FVector(0.f, 0.f, 1.f), Card.Glyph, FVector(0.f, 3.f, 0.f));
			Emit(FVector(-1.f, 0.f, 0.f), FVector(0.f, 0.f, 1.f), ChBlank, FVector(0.f, -3.f, 0.f));
			continue;
		}
		Emit(Right, Up, Card.Glyph);
	}
	if (CardQuads.Positions.Num() == 0)
	{
		Mesh->ClearMeshSection(1);
		return;
	}
	Mesh->CreateMeshSection_LinearColor(1, CardQuads.Positions, CardQuads.Triangles, CardQuads.Normals, CardQuads.UV0, CardQuads.UV1,
		CardQuads.UV2, CardQuads.UV3, CardQuads.Colors, CardQuads.Tangents, false);
	if (UMaterialInstanceDynamic* Face = FaceMaterial())
	{
		Mesh->SetMaterial(1, Face);
	}
}

void AZztView3D::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDirty)
	{
		bDirty = false;
		Build();
	}
	BuildCards();
}
