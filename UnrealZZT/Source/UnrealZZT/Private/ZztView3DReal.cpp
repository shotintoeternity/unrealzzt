// The true photoreal look of the 3D board: the same squares the glyph looks
// classify, built from real surfaces and things. Walls are brick or stone by
// their kind, floors cobbled, water a still pool, forest a bush on grass, a
// line wall a wooden fence, a door a wooden slab and a passage a glowing
// block; the items are small objects (a gem a crystal, a key a metal ring, a
// torch a burning stick); creatures and players stay standing glyph cards.
// Every surface keeps its DOS colour as a tint, so a blue door reads blue.
// The art is the engine's Starter Content, copied into /Game/StarterContent,
// and free Poly Haven models and textures under /Game/Free where they have
// been imported (infra/runpod/free-assets.sh); without them the Starter art
// stands in.
#include "ZztView3D.h"
#include "ZztFont.h"

#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/PackageName.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "ProceduralMeshComponent.h"

namespace
{
	struct FZztBoxGlyph
	{
		int32 Lines = 0;
		bool bDouble = false;
	};

	// The strokes of each code page 437 box-drawing glyph, as Lines bits
	// (1 north, 2 south, 4 west, 8 east), and whether any stroke is double.
	FZztBoxGlyph BoxGlyph(uint8 Ch)
	{
		struct FEntry { uint8 Ch; int32 Lines; bool bDouble; };
		static const FEntry Table[] = {
			{0xB3, 3, false}, {0xC4, 12, false}, {0xC5, 15, false}, {0xDA, 10, false}, {0xBF, 6, false},
			{0xC0, 9, false}, {0xD9, 5, false}, {0xC3, 11, false}, {0xB4, 7, false}, {0xC2, 14, false},
			{0xC1, 13, false},
			{0xBA, 3, true}, {0xCD, 12, true}, {0xCE, 15, true}, {0xC9, 10, true}, {0xBB, 6, true},
			{0xC8, 9, true}, {0xBC, 5, true}, {0xCC, 11, true}, {0xB9, 7, true}, {0xCB, 14, true},
			{0xCA, 13, true},
			{0xD5, 10, true}, {0xD6, 10, true}, {0xB8, 6, true}, {0xB7, 6, true}, {0xD4, 9, true},
			{0xD3, 9, true}, {0xBE, 5, true}, {0xBD, 5, true}, {0xC6, 11, true}, {0xC7, 11, true},
			{0xB5, 7, true}, {0xB6, 7, true}, {0xD1, 14, true}, {0xD2, 14, true}, {0xCF, 13, true},
			{0xD0, 13, true}, {0xD8, 15, true}, {0xD7, 15, true},
		};
		for (const FEntry& E : Table)
		{
			if (E.Ch == Ch)
			{
				return {E.Lines, E.bDouble};
			}
		}
		return {};
	}
	const uint32 RealEga[16] = {
		0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
		0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF,
	};

	// An EGA colour as a linear tint. Black, which would tint a surface to
	// nothing, is the darkest grey instead.
	FVector Tint(int32 Index)
	{
		const uint32 Hex = RealEga[(Index & 0x0F) == 0 ? 8 : Index & 0x0F];
		const FLinearColor C = FLinearColor::FromSRGBColor(FColor((Hex >> 16) & 0xFF, (Hex >> 8) & 0xFF, Hex & 0xFF));
		return FVector(C.R, C.G, C.B);
	}

	// The EGA colour nearest a display colour (0..1 sRGB), for a roster
	// colour on a prop whose finishes come in the sixteen.
	uint8 NearestEga(const FVector& Display)
	{
		uint8 Best = 0;
		double BestDistance = TNumericLimits<double>::Max();
		for (uint8 I = 0; I < 16; ++I)
		{
			const FVector E(((RealEga[I] >> 16) & 0xFF) / 255.0, ((RealEga[I] >> 8) & 0xFF) / 255.0, (RealEga[I] & 0xFF) / 255.0);
			const double Distance = FVector::DistSquared(E, Display);
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				Best = I;
			}
		}
		return Best;
	}

	const TCHAR* Starter = TEXT("/Game/StarterContent");

	struct FSurfaceSpec
	{
		const TCHAR* Base; // a texture under Textures, or null for plain
		const TCHAR* Normal;
		float Tiling; // texture repeats per metre
		float TintAmount;
		float Roughness;
		float Metallic;
		float Specular;
		float Emissive;
	};

	// In ERealSurface order.
	const FSurfaceSpec Surfaces[] = {
		{TEXT("T_Brick_Clay_New_D"), TEXT("T_Brick_Clay_New_N"), 0.3f, 0.6f, 0.8f, 0.f, 0.4f, 0.f}, // Brick: solid walls
		{TEXT("T_Brick_Clay_Old_D"), TEXT("T_Brick_Clay_Old_N"), 0.3f, 0.6f, 0.85f, 0.f, 0.4f, 0.f}, // OldBrick: normal walls
		{TEXT("T_Brick_Hewn_Stone_D"), TEXT("T_Brick_Hewn_Stone_N"), 0.3f, 0.5f, 0.9f, 0.f, 0.35f, 0.f}, // Stone: breakable
		{TEXT("T_Rock_Slate_D"), TEXT("T_Rock_Slate_N"), 0.3f, 0.45f, 0.7f, 0.f, 0.4f, 0.f}, // Slate: other walls, sliders
		{TEXT("T_CobbleStone_Pebble_D"), TEXT("T_CobbleStone_Pebble_N"), 0.3f, 0.f, 0.85f, 0.f, 0.4f, 0.f}, // Cobbles: the open floor
		{TEXT("T_Concrete_Tiles_D"), TEXT("T_Concrete_Tiles_N"), 0.3f, 0.7f, 0.6f, 0.f, 0.5f, 0.f}, // Tiles: coloured floors
		{TEXT("T_Ground_Grass_D"), TEXT("T_Ground_Grass_N"), 0.3f, 0.8f, 0.9f, 0.f, 0.3f, 0.f}, // Grass: under forest, in its colour
		{nullptr, TEXT("T_Water_N"), 0.15f, 1.f, 0.1f, 0.f, 0.5f, 0.f}, // Water: broad ripples, glinting rather than mirroring
		{TEXT("T_Wood_Pine_D"), TEXT("T_Wood_Pine_N"), 1.f, 0.6f, 0.6f, 0.f, 0.4f, 0.f}, // Wood: doors, fences
		{TEXT("T_Metal_Steel_D"), TEXT("T_Metal_Steel_N"), 0.5f, 0.4f, 0.35f, 1.f, 0.5f, 0.f}, // Metal: ricochets
		{nullptr, nullptr, 1.f, 1.f, 0.3f, 0.f, 0.5f, 3.f}, // Glow: passages
	};
	static_assert(UE_ARRAY_COUNT(Surfaces) == 11, "one spec per surface");

	// In ERealFinish order, after Own.
	const FSurfaceSpec Finishes[] = {
		{nullptr, nullptr, 1.f, 0.f, 0.f, 0.f, 0.f, 0.f}, // Own (unused)
		{TEXT("T_Metal_Gold_D"), TEXT("T_Metal_Gold_N"), 1.f, 0.f, 0.5f, 1.f, 0.5f, 0.f}, // Brass: ammo, satin so it reads as brass from above
		{TEXT("T_Metal_Gold_D"), TEXT("T_Metal_Gold_N"), 1.f, 0.85f, 0.25f, 1.f, 0.5f, 0.f}, // Gold: keys, in their colour
		{nullptr, nullptr, 1.f, 1.f, 0.05f, 0.f, 1.f, 0.4f}, // Crystal: gems
		{nullptr, nullptr, 1.f, 1.f, 0.9f, 0.f, 0.3f, 0.f}, // Paper: scrolls
		{TEXT("T_Metal_Steel_D"), TEXT("T_Metal_Steel_N"), 1.f, 0.f, 0.5f, 1.f, 0.5f, 0.f}, // Iron: bombs
		{TEXT("T_Wood_Oak_D"), TEXT("T_Wood_Oak_N"), 1.f, 0.f, 0.6f, 0.f, 0.4f, 0.f}, // Wood: torch handles
		{nullptr, nullptr, 1.f, 1.f, 0.2f, 0.f, 0.5f, 6.f}, // Orb: energizers, sparks, flames
		{TEXT("T_ground_Moss_D"), TEXT("T_Ground_Moss_N"), 2.f, 0.9f, 0.85f, 0.f, 0.3f, 0.f}, // Hide: creatures, in their colour
		{nullptr, nullptr, 1.f, 1.f, 0.08f, 0.f, 0.8f, 0.15f}, // Gloss: slime
		{TEXT("T_Wood_Pine_D"), TEXT("T_Wood_Pine_N"), 1.f, 0.75f, 0.45f, 0.f, 0.5f, 0.f}, // Paint: doors, in their colour
		{nullptr, nullptr, 1.f, 0.f, 0.f, 0.f, 0.f, 0.f}, // Tinted (unused: the mesh's own, turned)
	};

	const TCHAR* MeshPaths[] = {
		TEXT("/Props/SM_Bush.SM_Bush"),
		TEXT("/Props/SM_Rock.SM_Rock"),
		TEXT("/Shapes/Shape_Cube.Shape_Cube"),
		TEXT("/Shapes/Shape_Cylinder.Shape_Cylinder"),
		TEXT("/Shapes/Shape_Sphere.Shape_Sphere"),
		TEXT("/Shapes/Shape_QuadPyramid.Shape_QuadPyramid"),
		TEXT("/Shapes/Shape_Torus.Shape_Torus"),
		TEXT("/Shapes/Shape_Cone.Shape_Cone"),
		TEXT("/Shapes/Shape_WideCapsule.Shape_WideCapsule"),
		TEXT("/Shapes/Shape_Wedge_A.Shape_Wedge_A"),
		TEXT("/Props/SM_Door.SM_Door"),
	};

	// The free nature models after the Starter meshes, in ERealMesh order,
	// with the Starter mesh each falls back to (0 the bush, 1 the rock).
	const TPair<const TCHAR*, int32> FreeMeshes[] = {
		{TEXT("shrub_02_a"), 0},
		{TEXT("fir_sapling_a"), 0},
		{TEXT("fir_sapling_b"), 0},
		{TEXT("fir_sapling_c"), 0},
		{TEXT("boulder_01"), 1},
		{TEXT("rock_07"), 1},
		{TEXT("stone_01"), 1},
		{TEXT("pine_sapling_small_a"), 0},
	};

	// The free surface textures (Poly Haven, CC0), in ERealSurface order,
	// each with its repeats per metre from the texture's real size; null
	// keeps the Starter texture. Each has colour, normal and ARM maps under
	// /Game/Free/Textures.
	const TPair<const TCHAR*, float> FreeSurfaces[] = {
		{TEXT("castle_brick_02_white"), 0.4f}, // Brick
		{TEXT("castle_brick_07"), 0.4f}, // OldBrick
		{TEXT("castle_wall_varriation"), 0.5f}, // Stone
		{TEXT("castle_wall_slates"), 0.4f}, // Slate
		{TEXT("cobblestone_floor_08"), 0.5f}, // Cobbles
		{TEXT("floor_tiles_02"), 0.25f}, // Tiles
		{TEXT("leafy_grass"), 0.5f}, // Grass
		{nullptr, 0.f}, // Water
		{TEXT("brown_planks_05"), 1.f}, // Wood
		{TEXT("metal_plate"), 2.f}, // Metal
		{nullptr, 0.f}, // Glow
	};

	UTexture2D* FreeTexture(const TCHAR* Name, const TCHAR* Map)
	{
		const FString Asset = FString::Printf(TEXT("%s_%s"), Name, Map);
		const FString Package = FString::Printf(TEXT("/Game/Free/Textures/%s"), *Asset);
		if (!FPackageName::DoesPackageExist(Package))
		{
			return nullptr;
		}
		return LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("%s.%s"), *Package, *Asset));
	}

	UTexture2D* StarterTexture(const TCHAR* Name)
	{
		if (!Name)
		{
			return nullptr;
		}
		const FString Path = FString::Printf(TEXT("%s/Textures/%s.%s"), Starter, Name, Name);
		return LoadObject<UTexture2D>(nullptr, *Path);
	}

	void ApplySpec(UMaterialInstanceDynamic* M, const FSurfaceSpec& Spec)
	{
		if (UTexture2D* Base = StarterTexture(Spec.Base))
		{
			M->SetTextureParameterValue(TEXT("Base"), Base);
		}
		if (UTexture2D* Normal = StarterTexture(Spec.Normal))
		{
			M->SetTextureParameterValue(TEXT("Normal"), Normal);
		}
		M->SetScalarParameterValue(TEXT("Tiling"), Spec.Tiling);
		M->SetScalarParameterValue(TEXT("TintAmount"), Spec.TintAmount);
		M->SetScalarParameterValue(TEXT("Roughness"), Spec.Roughness);
		M->SetScalarParameterValue(TEXT("Metallic"), Spec.Metallic);
		M->SetScalarParameterValue(TEXT("Specular"), Spec.Specular);
		M->SetScalarParameterValue(TEXT("Emissive"), Spec.Emissive);
	}

	// Lights that cast from the board at once.
	constexpr int32 MaxLights = 24;

	// zztmmo scene.ts: water sits a little below the floor.
	constexpr float RealWaterDepth = -0.08f;
}

void AZztView3D::FRealQuads::Reset()
{
	Positions.Reset();
	Triangles.Reset();
	Normals.Reset();
	Tangents.Reset();
	UV0.Reset();
	UV1.Reset();
	UV2.Reset();
	Colors.Reset();
}

void AZztView3D::FRealQuads::Quad(const FVector (&Points)[4], const FVector& Color)
{
	FVector P[4];
	for (int32 I = 0; I < 4; ++I)
	{
		P[I] = AZztView3D::ToUnreal(Points[I]);
	}
	// FQuads::Quad's winding, (0, 2, 1), which Unreal draws as the front from
	// outside the block, with the normal pointing out of it the same way.
	const FVector Tangent = (P[1] - P[0]).GetSafeNormal();
	const FVector Bitangent = (P[3] - P[0]).GetSafeNormal();
	const FVector Normal = FVector::CrossProduct(Tangent, Bitangent).GetSafeNormal();
	const int32 Base = Positions.Num();
	for (int32 I = 0; I < 4; ++I)
	{
		Positions.Add(P[I]);
		// Metres along the face's own axes, measured from the world origin,
		// so two faces in one plane carry one continuous texture.
		UV0.Add(FVector2D(FVector::DotProduct(P[I], Tangent), FVector::DotProduct(P[I], Bitangent)) / 100.0);
		UV1.Add(FVector2D(Color.X, Color.Y));
		UV2.Add(FVector2D(Color.Z, 0.f));
		Colors.Add(FLinearColor::White);
		Normals.Add(Normal);
		Tangents.Add(FProcMeshTangent(Tangent, false));
	}
	Triangles.Append({Base, Base + 2, Base + 1, Base, Base + 3, Base + 2});
}

void AZztView3D::LoadReal()
{
	if (bRealLoaded)
	{
		return;
	}
	bRealLoaded = true;
	if (!RealBaseMaterial)
	{
		RealBaseMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/ZZT/M_ZztReal.M_ZztReal"));
	}
	if (!RealBaseMaterial)
	{
		UE_LOG(LogTemp, Error, TEXT("ZZT: /Game/ZZT/M_ZztReal is missing; run tools/make_real_material.py"));
		return;
	}
	static_assert(UE_ARRAY_COUNT(FreeSurfaces) == static_cast<int32>(ERealSurface::Count), "one free texture entry per surface");
	SurfaceMaterials.Reset();
	for (int32 I = 0; I < static_cast<int32>(ERealSurface::Count); ++I)
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(RealBaseMaterial, this);
		ApplySpec(M, Surfaces[I]);
		if (const TCHAR* Free = FreeSurfaces[I].Key)
		{
			UTexture2D* Base = FreeTexture(Free, TEXT("diff"));
			UTexture2D* Normal = FreeTexture(Free, TEXT("nor_dx"));
			UTexture2D* Arm = FreeTexture(Free, TEXT("arm"));
			if (Base && Normal && Arm)
			{
				M->SetTextureParameterValue(TEXT("Base"), Base);
				M->SetTextureParameterValue(TEXT("Normal"), Normal);
				M->SetTextureParameterValue(TEXT("ARM"), Arm);
				M->SetScalarParameterValue(TEXT("UseArm"), 1.f);
				M->SetScalarParameterValue(TEXT("Tiling"), FreeSurfaces[I].Value);
			}
		}
		M->SetScalarParameterValue(TEXT("UseVertexTint"), 1.f);
		if (I == static_cast<int32>(ERealSurface::Water))
		{
			M->SetScalarParameterValue(TEXT("Flow"), 0.04f);
		}
		// The tint keeps the texture's brightness, a little lifted.
		M->SetScalarParameterValue(TEXT("TintBoost"), 1.4f);
		SurfaceMaterials.Add(M);
	}
	RealMeshes.Reset();
	for (const TCHAR* Path : MeshPaths)
	{
		RealMeshes.Add(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s%s"), Starter, Path)));
	}
	static_assert(UE_ARRAY_COUNT(MeshPaths) + UE_ARRAY_COUNT(FreeMeshes) == static_cast<int32>(ERealMesh::Count), "one mesh per ERealMesh");
	for (const TPair<const TCHAR*, int32>& Free : FreeMeshes)
	{
		UStaticMesh* Mesh = nullptr;
		const FString Package = FString::Printf(TEXT("/Game/Free/Models/%s"), Free.Key);
		if (FPackageName::DoesPackageExist(Package))
		{
			Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s.%s"), *Package, Free.Key));
		}
		RealMeshes.Add(Mesh ? Mesh : RealMeshes[Free.Value].Get());
	}
	bRealTrees = RealMeshes[static_cast<int32>(ERealMesh::Pine)] != RealMeshes[static_cast<int32>(ERealMesh::Bush)];
	// Creature models, where they have been imported
	// (tools/import_creatures.py); the rest keep their figures.
	const TPair<uint8, const TCHAR*> CreatureNames[] = {
		{Zzt::Lion, TEXT("Lion")}, {Zzt::Tiger, TEXT("Tiger")}, {Zzt::Bear, TEXT("Bear")}, {Zzt::Ruffian, TEXT("Ruffian")},
		{Zzt::CentipedeHead, TEXT("CentipedeHead")}, {Zzt::CentipedeSegment, TEXT("CentipedeSegment")}, {Zzt::Shark, TEXT("Shark")},
		{Zzt::Slime, TEXT("Slime")}, {Zzt::SpinningGun, TEXT("SpinningGun")}, {Zzt::Pusher, TEXT("Pusher")},
	};
	CreatureModels.Reset();
	for (const TPair<uint8, const TCHAR*>& Creature : CreatureNames)
	{
		const FString Path = FString::Printf(TEXT("/Game/Creatures/%s.%s"), Creature.Value, Creature.Value);
		if (FPackageName::DoesPackageExist(FString::Printf(TEXT("/Game/Creatures/%s"), Creature.Value)))
		{
			if (UStaticMesh* Model = LoadObject<UStaticMesh>(nullptr, *Path))
			{
				CreatureModels.Add(Creature.Key, Model);
			}
		}
	}
	FireSystem = LoadObject<UParticleSystem>(nullptr, *FString::Printf(TEXT("%s/Particles/P_Fire.P_Fire"), Starter));
	ExplosionSystem = LoadObject<UParticleSystem>(nullptr, *FString::Printf(TEXT("%s/Particles/P_Explosion.P_Explosion"), Starter));
	if (!RealMeshes[static_cast<int32>(ERealMesh::Cube)])
	{
		UE_LOG(LogTemp, Error, TEXT("ZZT: Starter Content is missing from /Game/StarterContent"));
	}
}

bool AZztView3D::SetReal(bool bOn)
{
	if (bOn)
	{
		LoadReal();
	}
	const bool bNext = bOn && RealBaseMaterial != nullptr && RealMeshes.Num() > 0 && RealMeshes[static_cast<int32>(ERealMesh::Cube)] != nullptr;
	if (bNext != bReal)
	{
		bReal = bNext;
		if (!bReal)
		{
			ClearReal();
		}
		bDirty = true;
	}
	return bReal == bOn;
}

UMaterialInterface* AZztView3D::TintedMaterial(UMaterialInterface* Source, uint8 Color)
{
	if (!Source)
	{
		return nullptr;
	}
	int32 Index = TintedSources.IndexOfByKey(Source);
	if (Index == INDEX_NONE)
	{
		Index = TintedSources.Add(Source);
	}
	const int32 Key = Index * 16 + (Color & 0x0F);
	if (TObjectPtr<UMaterialInstanceDynamic>* Found = TintedMaterials.Find(Key))
	{
		return Found->Get();
	}
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Source, this);
	const FVector T = Tint(Color);
	M->SetVectorParameterValue(TEXT("TintColor"), FLinearColor(T.X, T.Y, T.Z));
	M->SetScalarParameterValue(TEXT("TintAmount"), 0.7f);
	TintedMaterials.Add(Key, M);
	return M;
}

UMaterialInstanceDynamic* AZztView3D::PropMaterial(ERealFinish Finish, uint8 Color)
{
	if (Finish == ERealFinish::Own || Finish == ERealFinish::Tinted || !RealBaseMaterial)
	{
		return nullptr;
	}
	const int32 Key = static_cast<int32>(Finish) * 16 + (Color & 0x0F);
	if (TObjectPtr<UMaterialInstanceDynamic>* Found = PropMaterials.Find(Key))
	{
		return Found->Get();
	}
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(RealBaseMaterial, this);
	ApplySpec(M, Finishes[static_cast<int32>(Finish)]);
	M->SetScalarParameterValue(TEXT("UseVertexTint"), 0.f);
	M->SetScalarParameterValue(TEXT("TintBoost"), 1.4f);
	const FVector T = Finish == ERealFinish::Paper ? FVector(0.8f, 0.78f, 0.7f) : Tint(Color);
	M->SetVectorParameterValue(TEXT("TintColor"), FLinearColor(T.X, T.Y, T.Z));
	PropMaterials.Add(Key, M);
	return M;
}

void AZztView3D::RealFloor(ERealSurface Surface, int32 X, int32 Y, const FVector& Color, float At)
{
	const float X0 = X;
	const float X1 = X + 1.f;
	const float Z0 = Y * TileDepth;
	const float Z1 = (Y + 1) * TileDepth;
	RealQuads[static_cast<int32>(Surface)].Quad({FVector(X0, At, Z0), FVector(X1, At, Z0), FVector(X1, At, Z1), FVector(X0, At, Z1)}, Color);
}

void AZztView3D::RealBox(ERealSurface Surface, int32 X, int32 Y, float Height, const FVector& Color, const bool (&Open)[4])
{
	FRealQuads& Q = RealQuads[static_cast<int32>(Surface)];
	const float H = Height * TileDepth;
	const float X0 = X;
	const float X1 = X + 1.f;
	const float Z0 = Y * TileDepth;
	const float Z1 = (Y + 1) * TileDepth;
	Q.Quad({FVector(X0, H, Z0), FVector(X1, H, Z0), FVector(X1, H, Z1), FVector(X0, H, Z1)}, Color);
	if (Open[1]) { Q.Quad({FVector(X0, H, Z1), FVector(X1, H, Z1), FVector(X1, 0.f, Z1), FVector(X0, 0.f, Z1)}, Color); }
	if (Open[0]) { Q.Quad({FVector(X1, H, Z0), FVector(X0, H, Z0), FVector(X0, 0.f, Z0), FVector(X1, 0.f, Z0)}, Color); }
	if (Open[3]) { Q.Quad({FVector(X1, H, Z1), FVector(X1, H, Z0), FVector(X1, 0.f, Z0), FVector(X1, 0.f, Z1)}, Color); }
	if (Open[2]) { Q.Quad({FVector(X0, H, Z0), FVector(X0, H, Z1), FVector(X0, 0.f, Z1), FVector(X0, 0.f, Z0)}, Color); }
}

void AZztView3D::RealSlab(ERealSurface Surface, float X0, float X1, float Z0, float Z1, float Height, const FVector& Color)
{
	FRealQuads& Q = RealQuads[static_cast<int32>(Surface)];
	const float H = Height * TileDepth;
	Q.Quad({FVector(X0, H, Z0), FVector(X1, H, Z0), FVector(X1, H, Z1), FVector(X0, H, Z1)}, Color);
	Q.Quad({FVector(X0, H, Z1), FVector(X1, H, Z1), FVector(X1, 0.f, Z1), FVector(X0, 0.f, Z1)}, Color);
	Q.Quad({FVector(X1, H, Z0), FVector(X0, H, Z0), FVector(X0, 0.f, Z0), FVector(X1, 0.f, Z0)}, Color);
	Q.Quad({FVector(X1, H, Z1), FVector(X1, H, Z0), FVector(X1, 0.f, Z0), FVector(X1, 0.f, Z1)}, Color);
	Q.Quad({FVector(X0, H, Z0), FVector(X0, H, Z1), FVector(X0, 0.f, Z1), FVector(X0, 0.f, Z0)}, Color);
}

void AZztView3D::RealSurroundings()
{
	// Four strips round the board, never under it, a hair below its floor,
	// reaching far enough that first person sees grass to the horizon and
	// the height fog takes the rest; and a low stone kerb along the board's
	// edge, where the other looks draw a dark rim.
	const float G = 150.f;
	const float D = Zzt::BoardHeight * TileDepth;
	const float BW = Zzt::BoardWidth;
	const float At = -0.01f;
	const FVector Meadow(0.12f, 0.24f, 0.06f);
	FRealQuads& Q = RealQuads[static_cast<int32>(ERealSurface::Grass)];
	auto Strip = [&](float X0, float X1, float Z0, float Z1)
	{
		Q.Quad({FVector(X0, At, Z0), FVector(X1, At, Z0), FVector(X1, At, Z1), FVector(X0, At, Z1)}, Meadow);
	};
	Strip(-G, BW + G, -G, 0.f);
	Strip(-G, BW + G, D, D + G);
	Strip(-G, 0.f, 0.f, D);
	Strip(BW, BW + G, 0.f, D);
	constexpr float KerbWidth = 0.35f;
	constexpr float KerbHeight = 0.1f;
	const FVector Kerb(0.55f, 0.53f, 0.5f);
	RealSlab(ERealSurface::Stone, -KerbWidth, BW + KerbWidth, -KerbWidth, 0.f, KerbHeight, Kerb);
	RealSlab(ERealSurface::Stone, -KerbWidth, BW + KerbWidth, D, D + KerbWidth, KerbHeight, Kerb);
	RealSlab(ERealSurface::Stone, -KerbWidth, 0.f, 0.f, D, KerbHeight, Kerb);
	RealSlab(ERealSurface::Stone, BW, BW + KerbWidth, 0.f, D, KerbHeight, Kerb);

	// Countryside on it: stands of young firs and the odd boulder, the same
	// every time, none nearer the board than Clear so that no view of the
	// board is hidden, thinning out with distance.
	constexpr float Clear = 4.f;
	constexpr float Reach = 40.f;
	for (int32 I = 0; I < 900; ++I)
	{
		auto Hash = [I](float Salt) { return FMath::Frac(FMath::Sin(I * 12.9898f + Salt * 78.233f) * 43758.5453f); };
		const float PX = -Reach + Hash(1.f) * (BW + 2.f * Reach);
		const float PZ = -Reach + Hash(2.f) * (D + 2.f * Reach);
		const float Out = FMath::Max(FMath::Max(-PX, PX - BW), FMath::Max(-PZ, PZ - D));
		if (Out < Clear || Hash(3.f) > 1.f - (Out - Clear) / (Reach - Clear) * 0.6f)
		{
			continue;
		}
		const FVector Base = ToUnreal(PX, At, PZ);
		const FRotator Turned(0.f, Hash(4.f) * 360.f, 0.f);
		const float Grow = 0.8f + Hash(5.f) * 0.8f;
		if (Hash(6.f) < 0.12f)
		{
			Props.Add({static_cast<ERealMesh>(static_cast<int32>(ERealMesh::BoulderA) + static_cast<int32>(Hash(7.f) * 3.f) % 3),
				ERealFinish::Own, 0, Base, FVector(90.f, 110.f, 70.f) * Grow, Turned});
		}
		else
		{
			Props.Add({static_cast<ERealMesh>(static_cast<int32>(ERealMesh::ForestA) + static_cast<int32>(Hash(7.f) * 3.f) % 3),
				ERealFinish::Own, 0, Base, FVector(110.f, 110.f, 170.f) * Grow, Turned});
		}
	}
}

bool AZztView3D::RealCell(int32 X, int32 Y, const FZztCellShape& S, const FZztCell& Cell, const bool (&Open)[4])
{
	const FVector Fg = Tint(S.Fg);
	const FVector Bg = Tint(S.Bg);
	const FVector White(1.f, 1.f, 1.f);
	// Where a prop on this square stands, in Unreal space.
	const FVector Middle = ToUnreal(X + 0.5f, 0.f, (Y + 0.5f) * TileDepth);
	// A little turn per square, so a row of the same thing is not stamped out.
	const float Turn = FMath::Frac(FMath::Sin(X * 12.9898f + Y * 78.233f) * 43758.5453f) * 360.f;
	auto Prop = [&](ERealMesh Mesh, ERealFinish Finish, uint8 Color, const FVector& Base, const FVector& Size, const FRotator& Rotation = FRotator::ZeroRotator)
	{
		Props.Add({Mesh, Finish, Color, Base, Size, Rotation});
	};
	// A glyph in relief on a south face at Front (the face's offset south of
	// the square's middle), its bottom row at Bottom: one block per run of lit
	// pixels in a row, painted Color.
	constexpr float GlyphPixel = 10.f;
	constexpr float GlyphPixelRise = 8.f;
	constexpr float GlyphRelief = 6.f;
	auto Carve = [&](uint8 Glyph, uint8 Color, float Bottom, float Front)
	{
		for (int32 Row = 0; Row < ZztFont::GlyphHeight; ++Row)
		{
			int32 Run = -1;
			for (int32 Col = 0; Col <= ZztFont::GlyphWidth; ++Col)
			{
				const bool bLit = Col < ZztFont::GlyphWidth && ZztFont::IsLit(Glyph, Col, Row);
				if (bLit && Run < 0)
				{
					Run = Col;
				}
				else if (!bLit && Run >= 0)
				{
					const float Across = ((Run + Col) * 0.5f - ZztFont::GlyphWidth * 0.5f) * GlyphPixel;
					const float Up = Bottom + (ZztFont::GlyphHeight - 1 - Row) * GlyphPixelRise;
					Prop(ERealMesh::Cube, ERealFinish::Paint, Color, Middle + FVector(Across, Front + GlyphRelief * 0.5f, Up),
						FVector((Col - Run) * GlyphPixel, GlyphRelief, GlyphPixelRise));
					Run = -1;
				}
			}
		}
	};
	// What a thing stands on: its own background where it has one and the
	// caller allows it, else the coloured floor round it where most of its
	// neighbours are one colour of floor, as ZZT shows a thing on coloured
	// ground, or the forest floor in a clearing; else cobbles.
	auto Ground = [&](bool bOwnBackground)
	{
		if (bOwnBackground && S.Bg != 0)
		{
			RealFloor(ERealSurface::Tiles, X, Y, Bg);
			return;
		}
		int32 Seen[16] = {};
		int32 Best = 0;
		int32 Woods = 0;
		uint8 WoodsColor = 2;
		for (const FIntPoint Step : {FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1)})
		{
			const int32 NX = X + Step.X;
			const int32 NY = Y + Step.Y;
			if (NX < 0 || NY < 0 || NX >= Zzt::BoardWidth || NY >= Zzt::BoardHeight)
			{
				continue;
			}
			const FZztCell& N = Model.CellAt(NX, NY);
			const FZztCellShape NS = ZztClassify::Classify(N.Ch, N.Color, N.Element);
			if (NS.Kind == EZztCellKind::Floor && NS.Bg != 0 && ++Seen[NS.Bg] > Seen[Best])
			{
				Best = NS.Bg;
			}
			if (NS.Kind == EZztCellKind::Forest)
			{
				++Woods;
				WoodsColor = NS.Bg != 0 ? NS.Bg : NS.Fg;
			}
		}
		if (Woods >= 2 && Woods > Seen[Best])
		{
			// A clearing in a forest: the forest's floor, as the forest lays it.
			RealFloor(ERealSurface::Grass, X, Y, Tint(WoodsColor) * 0.35f);
			return;
		}
		if (Best != 0 && Seen[Best] >= 2)
		{
			RealFloor(ERealSurface::Tiles, X, Y, Tint(Best));
			return;
		}
		RealFloor(RealWoods != 0 ? ERealSurface::Grass : ERealSurface::Cobbles, X, Y, RealWoods != 0 ? Tint(RealWoods) * 0.35f : White);
	};
	// A wall drawn thin: stone in the cell's colour, a post in the middle of
	// the square and an arm toward each side the Lines bits name (1 north,
	// 2 south, 4 west, 8 east). Double lines are thicker walls than single.
	auto LineWall = [&](int32 Lines, bool bDouble, float Height)
	{
		const float Half = bDouble ? 0.14f : 0.08f;
		const float CX = X + 0.5f;
		const float CZ = (Y + 0.5f) * TileDepth;
		const float HZ = Half * TileDepth;
		RealSlab(ERealSurface::Stone, CX - Half, CX + Half, CZ - HZ, CZ + HZ, Height, Fg);
		if (Lines & 1) { RealSlab(ERealSurface::Stone, CX - Half, CX + Half, Y * TileDepth, CZ - HZ, Height, Fg); }
		if (Lines & 2) { RealSlab(ERealSurface::Stone, CX - Half, CX + Half, CZ + HZ, (Y + 1) * TileDepth, Height, Fg); }
		if (Lines & 4) { RealSlab(ERealSurface::Stone, X, CX - Half, CZ - HZ, CZ + HZ, Height, Fg); }
		if (Lines & 8) { RealSlab(ERealSurface::Stone, CX + Half, X + 1.f, CZ - HZ, CZ + HZ, Height, Fg); }
	};
	// This look is exposed for the Starter Content's light textures, well
	// below the diorama, so its lights burn brighter to read the same.
	constexpr float RealLightScale = 4.f;
	auto Light = [&](const FVector& At, const FVector& Color, float Candelas, float Radius, bool bShadows = true)
	{
		LightSpots.Add({At, FLinearColor(Color.X, Color.Y, Color.Z), Candelas * RealLightScale, Radius, bShadows});
	};

	// The machines, known by their element: a blink wall's ray is drawn
	// with the line characters, but it is light, not a fence.
	switch (Cell.Element)
	{
	case Zzt::BlinkRayEW:
	case Zzt::BlinkRayNS:
	{
		Ground(true);
		FRealQuads& Q = RealQuads[static_cast<int32>(ERealSurface::Glow)];
		const bool bEW = Cell.Element == Zzt::BlinkRayEW;
		const float CX = X + 0.5f;
		const float CZ = (Y + 0.5f) * TileDepth;
		const float X0 = bEW ? X : CX - 0.06f;
		const float X1 = bEW ? X + 1.f : CX + 0.06f;
		const float Z0 = bEW ? CZ - 0.06f : Y * TileDepth;
		const float Z1 = bEW ? CZ + 0.06f : (Y + 1) * TileDepth;
		const float B0 = 0.75f;
		const float B1 = 0.87f;
		Q.Quad({FVector(X0, B1, Z0), FVector(X1, B1, Z0), FVector(X1, B1, Z1), FVector(X0, B1, Z1)}, Fg);
		Q.Quad({FVector(X0, B1, Z1), FVector(X1, B1, Z1), FVector(X1, B0, Z1), FVector(X0, B0, Z1)}, Fg);
		Q.Quad({FVector(X1, B1, Z0), FVector(X0, B1, Z0), FVector(X0, B0, Z0), FVector(X1, B0, Z0)}, Fg);
		Q.Quad({FVector(X1, B1, Z1), FVector(X1, B1, Z0), FVector(X1, B0, Z0), FVector(X1, B0, Z1)}, Fg);
		Q.Quad({FVector(X0, B1, Z0), FVector(X0, B1, Z1), FVector(X0, B0, Z1), FVector(X0, B0, Z0)}, Fg);
		return true;
	}
	case Zzt::BlinkWall:
		RealBox(ERealSurface::Metal, X, Y, ZztClassify::WallHeight, Fg, Open);
		return true;
	case Zzt::Transporter:
	{
		// A pad in its colour, lit by it, with an arrow on it pointing the way
		// it sends you.
		// Its frames tell the way: ( < west, ) > east, ^ ~ north, v _ south;
		// the bar each axis shares keeps the way last seen there.
		Ground(true);
		Prop(ERealMesh::Cylinder, ERealFinish::Iron, 8, Middle, FVector(86.f, 86.f, 10.f));
		Prop(ERealMesh::Cylinder, ERealFinish::Gloss, S.Fg, Middle + FVector(0.f, 0.f, 10.f), FVector(70.f, 70.f, 3.f));
		const int32 Square = Y * Zzt::BoardWidth + X;
		float Yaw = -1.f;
		switch (Cell.Ch)
		{
		case '(': case '<': Yaw = 180.f; break;
		case ')': case '>': Yaw = 0.f; break;
		case '^': case '~': Yaw = 270.f; break;
		case 'v': case '_': Yaw = 90.f; break;
		default: break;
		}
		if (Yaw >= 0.f)
		{
			TransporterYaw.Add(Square, Yaw);
		}
		else if (const float* Seen = TransporterYaw.Find(Square))
		{
			Yaw = *Seen;
		}
		else
		{
			Yaw = Cell.Ch == '-' ? 270.f : 0.f;
		}
		// The arrow is dark iron lying on the pad, so it reads against
		// it from above as the glyph's point does.
		Prop(ERealMesh::Pyramid, ERealFinish::Iron, 0, Middle + FVector(0.f, 0.f, 13.f), FVector(22.f, 64.f, 76.f), FRotator(-90.f, Yaw, 0.f));
		Light(Middle + FVector(0.f, 0.f, 40.f), Fg, 3.f, 250.f);
		return true;
	}
	case Zzt::Duplicator:
		Ground(true);
		Prop(ERealMesh::Torus, ERealFinish::Iron, S.Fg, Middle, FVector(80.f, 80.f, 18.f), FRotator(90.f, Turn, 0.f));
		Prop(ERealMesh::Sphere, ERealFinish::Orb, S.Fg, Middle + FVector(0.f, 0.f, 30.f), FVector(16.f, 16.f, 16.f));
		return true;
	case Zzt::ConveyorCW:
	case Zzt::ConveyorCCW:
		Ground(true);
		Prop(ERealMesh::Cylinder, ERealFinish::Iron, S.Fg, Middle, FVector(88.f, 88.f, 10.f));
		Prop(ERealMesh::Wedge, ERealFinish::Brass, S.Fg, Middle + FVector(0.f, 0.f, 10.f), FVector(60.f, 20.f, 10.f), FRotator(0.f, Turn, 0.f));
		return true;
	default:
		break;
	}

	switch (S.Kind)
	{
	case EZztCellKind::Empty:
		if (RealWoods != 0)
		{
			RealFloor(ERealSurface::Grass, X, Y, Tint(RealWoods) * 0.35f);
			return true;
		}
		RealFloor(ERealSurface::Cobbles, X, Y, White);
		return true;
	case EZztCellKind::Floor:
		RealFloor(ERealSurface::Tiles, X, Y, Bg);
		return true;
	case EZztCellKind::Fake:
		// A fake wall is walked over: its bricks laid as paving.
		RealFloor(ERealSurface::OldBrick, X, Y, Fg);
		return true;
	case EZztCellKind::Water:
		RealFloor(ERealSurface::Water, X, Y, FVector(0.02f, 0.08f, 0.22f), RealWaterDepth);
		return true;
	case EZztCellKind::Fog:
		// A square the dark hides: grey slate, which only light shows, so a
		// burning torch pools its light on the stone round it and the rest
		// stays dark. What is on the square stays hidden.
		RealFloor(ERealSurface::Slate, X, Y, FVector(0.25f, 0.25f, 0.27f));
		return true;
	case EZztCellKind::Line:
	{
		// A line wall is a wall, drawn thin: stone in the line's colour, at
		// a wall's height, running from the middle of its square toward
		// each neighbour the glyph reaches, so that a building outlined in
		// lines stands walled. Double lines are thicker walls than single.
		Ground(true);
		LineWall(S.Lines, BoxGlyph(Cell.Ch).bDouble, S.Height);
		return true;
	}
	case EZztCellKind::Forest:
	{
		// A close stand of young firs, four to the square in a jittered two
		// by two, each picked, sized and turned by the square, so that from
		// above their needles close into the solid green of a ZZT forest; on
		// ground in the forest's colour, shaded as a forest floor is: its
		// background where it has one, since forest is usually black on green.
		RealFloor(ERealSurface::Grass, X, Y, (S.Bg != 0 ? Bg : Fg) * 0.35f);
		for (int32 I = 0; I < 4; ++I)
		{
			const float H = FMath::Frac(FMath::Sin((X * 4 + I) * 12.9898f + Y * 78.233f) * 43758.5453f);
			const float Across = ((I & 1) ? 26.f : -26.f) + (H - 0.5f) * 18.f;
			const float Along = ((I & 2) ? 44.f : -44.f) + (FMath::Frac(H * 7.f) - 0.5f) * 30.f;
			const float Grow = 0.85f + 0.3f * FMath::Frac(H * 13.f);
			const ERealMesh Fir = static_cast<ERealMesh>(static_cast<int32>(ERealMesh::ForestA) + static_cast<int32>(H * 3.f) % 3);
			Prop(Fir, ERealFinish::Own, 0, Middle + FVector(Across, Along, 0.f), FVector(85.f, 95.f, 125.f) * Grow,
				FRotator(0.f, Turn + I * 97.f, 0.f));
		}
		return true;
	}
	case EZztCellKind::Gate:
	{
		// A doorway, turned across the way through it: where the squares to
		// the north or south are open, the way runs north-south.
		Ground(false);
		const bool bNorthSouth = Open[0] || Open[1];
		const FRotator Across(0.f, bNorthSouth ? 0.f : 90.f, 0.f);
		// A frame of two posts and a lintel, in iron, across the doorway.
		const FVector Along = Across.RotateVector(FVector(1.f, 0.f, 0.f));
		for (const float Sign : {-1.f, 1.f})
		{
			Prop(ERealMesh::Cube, ERealFinish::Iron, 8, Middle + Along * (46.f * Sign), FVector(12.f, 24.f, 175.f), Across);
		}
		Prop(ERealMesh::Cube, ERealFinish::Iron, 8, Middle + FVector(0.f, 0.f, 163.f), FVector(104.f, 24.f, 12.f), Across);
		if (Cell.Element == Zzt::Passage)
		{
			// A passage: a glowing portal in its colour, lighting the squares
			// round it.
			Prop(ERealMesh::Cube, ERealFinish::Orb, S.Bg, Middle, FVector(80.f, 6.f, 163.f), Across);
			Light(Middle + FVector(0.f, 0.f, 120.f), Bg, 6.f, 450.f);
		}
		else
		{
			// A door in its colour, shut in its frame.
			Prop(ERealMesh::Door, ERealFinish::Paint, S.Bg, Middle, FVector(80.f, 8.f, 163.f), Across);
		}
		return true;
	}
	case EZztCellKind::Low:
		if (Cell.Element == Zzt::Boulder)
		{
			Ground(true);
			const int32 Pick = static_cast<int32>(Turn * 7.f) % 3;
			Prop(static_cast<ERealMesh>(static_cast<int32>(ERealMesh::BoulderA) + Pick), ERealFinish::Tinted, S.Fg, Middle,
				FVector(85.f, 110.f, 80.f), FRotator(0.f, Turn, 0.f));
			return true;
		}
		Ground(true);
		if (Cell.Element == Zzt::SliderNS || Cell.Element == Zzt::SliderEW)
		{
			// A wooden crate in its colour, with brass runners along the way
			// it slides.
			const FRotator Way(0.f, Cell.Element == Zzt::SliderNS ? 90.f : 0.f, 0.f);
			const FVector Across = Way.RotateVector(FVector(0.f, 1.f, 0.f));
			Prop(ERealMesh::Cube, ERealFinish::Wood, S.Fg, Middle + FVector(0.f, 0.f, 6.f), FVector(84.f, 84.f * TileDepth * 0.9f, 74.f));
			for (const float Sign : {-1.f, 1.f})
			{
				Prop(ERealMesh::Cube, ERealFinish::Brass, 14, Middle + Across * (30.f * Sign), FVector(96.f, 8.f, 8.f), Way);
			}
			return true;
		}
		RealBox(Cell.Element == Zzt::Ricochet ? ERealSurface::Metal : ERealSurface::Slate, X, Y, S.Height, Fg, Open);
		return true;
	case EZztCellKind::Wall:
	{
		ERealSurface Surface = ERealSurface::Slate;
		switch (Cell.Element)
		{
		case Zzt::Solid: Surface = ERealSurface::Brick; break;
		case Zzt::Normal: Surface = ERealSurface::OldBrick; break;
		case Zzt::Breakable: Surface = ERealSurface::Stone; break;
		default: break;
		}
		RealBox(Surface, X, Y, S.Height, Fg, Open);
		return true;
	}
	case EZztCellKind::Sprite:
	{
		const bool bLettering = Cell.Element >= Zzt::TextBlue && Cell.Element <= Zzt::TextWhite;
		// A shark only swims in water, so water is what it is in.
		if (Cell.Element == Zzt::Shark)
		{
			RealFloor(ERealSurface::Water, X, Y, FVector(0.02f, 0.08f, 0.22f), RealWaterDepth);
		}
		else
		{
			Ground(Cell.Element != Zzt::Player && !bLettering);
		}
		const uint8 C = S.Fg;
		if (bLettering)
		{
			// A square of a sign: a section of a board painted in the text's
			// background, the full width of the square so that a row of them
			// joins into one signboard, with its letter raised on the side
			// facing south, as the screen is read, and plain behind.
			constexpr float Thickness = 6.f;
			constexpr float BoardHeight = 124.f;
			constexpr float Foot = 40.f;
			Prop(ERealMesh::Cube, ERealFinish::Paint, S.Bg, Middle + FVector(0.f, 0.f, Foot), FVector(100.f, Thickness, BoardHeight));
			for (const float Sign : {-1.f, 1.f})
			{
				// Two posts a square, evenly spaced along a row of them.
				Prop(ERealMesh::Cube, ERealFinish::Wood, 6, Middle + FVector(25.f * Sign, -Thickness, 0.f), FVector(6.f, 6.f, Foot + BoardHeight));
			}
			Carve(Cell.Ch, C, Foot + (BoardHeight - ZztFont::GlyphHeight * GlyphPixelRise) * 0.5f, Thickness * 0.5f);
			return true;
		}
		auto Person = [&](uint8 Color, ERealFinish Coat = ERealFinish::Paint)
		{
			// A person: legs, a body and arms in the given colour, a
			// pale head with eyes, facing south as a face on the screen
			// looks out of it.
			const FRotator Front(0.f, 90.f, 0.f);
			const FVector Fwd = Front.RotateVector(FVector(1.f, 0.f, 0.f));
			const FVector Across = Front.RotateVector(FVector(0.f, 1.f, 0.f));
			for (const float Sign : {-1.f, 1.f})
			{
				Prop(ERealMesh::Capsule, Coat, Color, Middle + Across * (8.f * Sign), FVector(12.f, 12.f, 50.f), Front);
				Prop(ERealMesh::Capsule, Coat, Color, Middle + Across * (21.f * Sign) + FVector(0.f, 0.f, 44.f), FVector(9.f, 9.f, 40.f),
					FRotator(0.f, 90.f, 8.f * Sign));
			}
			Prop(ERealMesh::Capsule, Coat, Color, Middle + FVector(0.f, 0.f, 42.f), FVector(32.f, 22.f, 46.f), Front);
			Prop(ERealMesh::Capsule, Coat, Color, Middle + FVector(0.f, 0.f, 78.f), FVector(40.f, 16.f, 10.f), Front);
			Prop(ERealMesh::Sphere, ERealFinish::Paper, 0, Middle + FVector(0.f, 0.f, 86.f), FVector(22.f, 22.f, 25.f));
			for (const float Sign : {-1.f, 1.f})
			{
				Prop(ERealMesh::Sphere, ERealFinish::Iron, 0, Middle + Fwd * 9.5f + Across * (4.5f * Sign) + FVector(0.f, 0.f, 99.f), FVector(4.f, 4.f, 4.f));
			}
		};
		switch (Cell.Element)
		{
		case Zzt::Player:
		{
			// A player in their colour (the roster's, or the
			// smiley's background), hidden from its own first-person eyes.
			if (X == HiddenX && Y == HiddenY)
			{
				return true;
			}
			uint8 Piece = S.Bg;
			if (const FVector* Chosen = Tints.Find(Y * Zzt::BoardWidth + X))
			{
				Piece = NearestEga(*Chosen);
			}
			// A person in that colour, as every face on the board is, standing
			// in a faint ring of it that marks a player.
			Person(Piece, ERealFinish::Gloss);
			Prop(ERealMesh::Torus, ERealFinish::Orb, Piece, Middle, FVector(70.f, 70.f, 4.f));
			return true;
		}
		case Zzt::Gem:
			// A crystal: two pyramids base to base.
			Prop(ERealMesh::Pyramid, ERealFinish::Crystal, C, Middle + FVector(0.f, 0.f, 40.f), FVector(54.f, 54.f, 40.f), FRotator(0.f, Turn, 0.f));
			Prop(ERealMesh::Pyramid, ERealFinish::Crystal, C, Middle + FVector(0.f, 0.f, 0.f), FVector(54.f, 54.f, 40.f), FRotator(0.f, Turn, 180.f));
			return true;
		case Zzt::Key:
		{
			// A key standing on its bit as the glyph stands: a thick ring on
			// its edge, a shaft below it, and two teeth off the shaft, all
			// facing south as the glyph faces out of the screen, so that it
			// reads as the glyph from above and ahead.
			const FRotator Along(0.f, 0.f, 0.f);
			const FVector Out(1.f, 0.f, 0.f);
			Prop(ERealMesh::Torus, ERealFinish::Gold, C, Middle + FVector(0.f, 0.f, 46.f), FVector(54.f, 54.f, 15.f), FRotator(90.f, 90.f, 0.f));
			Prop(ERealMesh::Cylinder, ERealFinish::Gold, C, Middle, FVector(12.f, 12.f, 50.f), Along);
			Prop(ERealMesh::Cube, ERealFinish::Gold, C, Middle + Out * 10.f + FVector(0.f, 0.f, 4.f), FVector(16.f, 6.f, 8.f), Along);
			Prop(ERealMesh::Cube, ERealFinish::Gold, C, Middle + Out * 8.f + FVector(0.f, 0.f, 16.f), FVector(12.f, 6.f, 7.f), Along);
		}
			return true;
		case Zzt::Ammo:
		{
			// A grey steel ammunition box filling the square as the glyph
			// does, banded in the glyph's colour, with a two by three block
			// of brass rounds standing in it.
			const FRotator Box(0.f, FMath::GridSnap(Turn, 90.f), 0.f);
			Prop(ERealMesh::Cube, ERealFinish::Iron, 7, Middle, FVector(62.f, 46.f, 22.f), Box);
			Prop(ERealMesh::Cube, ERealFinish::Paint, C, Middle + FVector(0.f, 0.f, 8.f), FVector(64.f, 48.f, 7.f), Box);
			// A stencilled stripe across the lid, between the rows, so the
			// colour shows from above too.
			Prop(ERealMesh::Cube, ERealFinish::Paint, C, Middle + FVector(0.f, 0.f, 22.f), FVector(62.f, 12.f, 1.f), Box);
			for (int32 I = 0; I < 6; ++I)
			{
				const FVector Offset = Box.RotateVector(FVector((I % 3 - 1) * 17.f, (I / 3 - 0.5f) * 18.f, 0.f));
				// A polished case with a copper point.
				Prop(ERealMesh::Cylinder, ERealFinish::Gold, 14, Middle + Offset + FVector(0.f, 0.f, 16.f), FVector(8.f, 8.f, 16.f));
				Prop(ERealMesh::Cone, ERealFinish::Brass, 6, Middle + Offset + FVector(0.f, 0.f, 32.f), FVector(8.f, 8.f, 9.f));
			}
			return true;
		}
		case Zzt::Torch:
			// A stout handle with a wrapped head, and a glowing flame on it,
			// so a torch reads from far off.
			Prop(ERealMesh::Cylinder, ERealFinish::Wood, C, Middle, FVector(13.f, 13.f, 62.f));
			Prop(ERealMesh::Cylinder, ERealFinish::Paper, 8, Middle + FVector(0.f, 0.f, 50.f), FVector(20.f, 20.f, 16.f));
			Prop(ERealMesh::Sphere, ERealFinish::Orb, 6, Middle + FVector(0.f, 0.f, 62.f), FVector(22.f, 22.f, 26.f));
			Light(Middle + FVector(0.f, 0.f, 75.f), FVector(1.f, 0.62f, 0.3f), 8.f, 550.f);
			FireCells.Add(Y * Zzt::BoardWidth + X);
			return true;
		case Zzt::Scroll:
		{
			// A rolled parchment lying on the ground, a wooden rod's knob at
			// each end.
			const FVector Axis = FRotator(0.f, Turn, 0.f).RotateVector(FVector(0.f, 1.f, 0.f));
			Prop(ERealMesh::Cylinder, ERealFinish::Paper, C, Middle, FVector(20.f, 20.f, 65.f), FRotator(0.f, Turn, 90.f));
			for (const float Sign : {-1.f, 1.f})
			{
				Prop(ERealMesh::Cylinder, ERealFinish::Wood, 6, Middle + Axis * (34.f * Sign), FVector(26.f, 26.f, 7.f), FRotator(0.f, Turn, 90.f));
			}
			return true;
		}
		case Zzt::Bomb:
			Prop(ERealMesh::Sphere, ERealFinish::Iron, C, Middle, FVector(52.f, 52.f, 52.f));
			Prop(ERealMesh::Cylinder, ERealFinish::Paper, 0, Middle + FVector(0.f, 0.f, 50.f), FVector(5.f, 5.f, 14.f));
			if (Cell.Ch >= '1' && Cell.Ch <= '9')
			{
				// Lit (it shows its countdown): the fuse sparks.
				Prop(ERealMesh::Sphere, ERealFinish::Orb, 14, Middle + FVector(0.f, 0.f, 64.f), FVector(10.f, 10.f, 10.f));
				Light(Middle + FVector(0.f, 0.f, 70.f), FVector(1.f, 0.7f, 0.3f), 4.f, 300.f, false);
				LitBombs.Add(Y * Zzt::BoardWidth + X, Cell.Ch - '0');
			}
			return true;
		case Zzt::Energizer:
			Prop(ERealMesh::Sphere, ERealFinish::Orb, C, Middle + FVector(0.f, 0.f, 30.f), FVector(46.f, 46.f, 46.f));
			Light(Middle + FVector(0.f, 0.f, 50.f), Tint(C), 10.f, 500.f);
			return true;
		default:
			break;
		}
		// The creatures, each a small figure in its DOS colour, facing a turn
		// of its own. Objects and players keep their glyph, which is who they
		// are, as standing cards.
		const FRotator Facing(0.f, Turn, 0.f);
		auto Ahead = [&](float Forward, float Up)
		{
			return Middle + Facing.RotateVector(FVector(Forward, 0.f, 0.f)) + FVector(0.f, 0.f, Up);
		};
		if (const TObjectPtr<UStaticMesh>* Model = CreatureModels.Find(Cell.Element))
		{
			// An imported model, fitted to its square: a bear stands larger.
			const float Fit = Cell.Element == Zzt::Bear ? 120.f : Cell.Element == Zzt::CentipedeSegment ? 60.f : 95.f;
			// In its DOS colour, which is how ZZT tells its creatures apart:
			// beasts and ruffians in a coat of that colour, slime glossy in it;
			// a shark keeps its own grey, and the machines are iron.
			const ERealFinish Coat = Cell.Element == Zzt::Slime ? ERealFinish::Gloss
				: Cell.Element == Zzt::Shark ? ERealFinish::Own
				: Cell.Element == Zzt::SpinningGun || Cell.Element == Zzt::Pusher ? ERealFinish::Iron : ERealFinish::Hide;
			FRealProp& P = Props.Add_GetRef({ERealMesh::Cube, Coat, C, Middle, FVector(Fit, Fit * TileDepth, Fit), Facing});
			P.Model = Model->Get();
			return true;
		}
		switch (Cell.Element)
		{
		case Zzt::Lion:
		case Zzt::Tiger:
		case Zzt::Bear:
		{
			// A four-legged beast: a long body on legs, and a head.
			const float K = Cell.Element == Zzt::Bear ? 1.25f : 1.f;
			Prop(ERealMesh::Capsule, ERealFinish::Hide, C, Ahead(0.f, 18.f * K), FVector(70.f, 34.f, 34.f) * K, FRotator(0.f, Turn, 0.f));
			for (const FVector2D Leg : {FVector2D(22.f, 11.f), FVector2D(22.f, -11.f), FVector2D(-22.f, 11.f), FVector2D(-22.f, -11.f)})
			{
				Prop(ERealMesh::Cylinder, ERealFinish::Hide, C, Middle + Facing.RotateVector(FVector(Leg.X, Leg.Y, 0.f) * K), FVector(9.f, 9.f, 22.f) * K);
			}
			Prop(ERealMesh::Sphere, ERealFinish::Hide, C, Ahead(40.f * K, 34.f * K), FVector(30.f, 30.f, 30.f) * K);
			// A face: snout, eyes, ears; and a tail behind.
			const FVector Side = Facing.RotateVector(FVector(0.f, 1.f, 0.f));
			Prop(ERealMesh::Sphere, ERealFinish::Hide, C, Ahead(54.f * K, 38.f * K), FVector(14.f, 14.f, 12.f) * K);
			for (const float Sign : {-1.f, 1.f})
			{
				Prop(ERealMesh::Sphere, ERealFinish::Iron, 0, Ahead(52.f * K, 52.f * K) + Side * (7.f * K * Sign), FVector(6.f, 6.f, 6.f) * K);
				Prop(ERealMesh::Cone, ERealFinish::Hide, C, Ahead(38.f * K, 60.f * K) + Side * (10.f * K * Sign), FVector(10.f, 10.f, 12.f) * K);
			}
			Prop(ERealMesh::Cylinder, ERealFinish::Hide, C, Ahead(-38.f * K, 30.f * K), FVector(5.f, 5.f, 34.f) * K, FRotator(-50.f, Turn, 0.f));
			if (Cell.Element == Zzt::Lion)
			{
				// A mane.
				Prop(ERealMesh::Torus, ERealFinish::Hide, 6, Ahead(34.f, 34.f), FVector(42.f, 42.f, 14.f), FRotator(90.f, Turn + 90.f, 0.f));
			}
			return true;
		}
		case Zzt::Ruffian:
		{
			// A hooded figure with arms, eyes glinting under the hood.
			Prop(ERealMesh::Cone, ERealFinish::Hide, C, Middle, FVector(42.f, 42.f, 70.f), Facing);
			Prop(ERealMesh::Sphere, ERealFinish::Hide, C, Middle + FVector(0.f, 0.f, 62.f), FVector(24.f, 24.f, 24.f));
			const FVector Side = Facing.RotateVector(FVector(0.f, 1.f, 0.f));
			for (const float Sign : {-1.f, 1.f})
			{
				Prop(ERealMesh::Capsule, ERealFinish::Hide, C, Middle + Side * (20.f * Sign) + FVector(0.f, 0.f, 22.f), FVector(10.f, 10.f, 34.f), FRotator(0.f, Turn, 15.f * Sign));
				Prop(ERealMesh::Sphere, ERealFinish::Orb, 14, Ahead(10.f, 72.f) + Side * (5.f * Sign), FVector(4.f, 4.f, 4.f));
			}
			return true;
		}
		case Zzt::CentipedeHead:
		case Zzt::CentipedeSegment:
		{
			// A centipede is a chain of squares, so each piece faces along its
			// chain: a segment toward the piece ahead of it (the head, when it
			// is beside one), a head away from the segment behind it. Its body
			// reaches the next square's, so the chain reads as one animal.
			const bool bHead = Cell.Element == Zzt::CentipedeHead;
			auto PieceAt = [&](int32 PX, int32 PY)
			{
				const uint8 E = Model.CellAt(PX, PY).Element;
				return E == Zzt::CentipedeHead ? 2 : E == Zzt::CentipedeSegment ? 1 : 0;
			};
			auto CentreOf = [&](int32 PX, int32 PY) { return ToUnreal(PX + 0.5f, 0.f, (PY + 0.5f) * TileDepth); };
			FVector Front = FVector::ZeroVector;
			float Reach = (ToUnreal(1.f, 0.f, 0.f) - ToUnreal(0.f, 0.f, 0.f)).Size();
			int32 Best = 0;
			for (const FIntPoint Step : {FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1)})
			{
				const int32 Piece = PieceAt(X + Step.X, Y + Step.Y);
				if (Piece == 0)
				{
					continue;
				}
				const FVector ToIt = CentreOf(X + Step.X, Y + Step.Y) - Middle;
				if (bHead)
				{
					// Away from whatever follows.
					if (Front.IsZero())
					{
						Front = -ToIt;
						Reach = ToIt.Size();
					}
				}
				else if (Piece > Best)
				{
					Best = Piece;
					Front = ToIt;
					Reach = ToIt.Size();
				}
			}
			const float Yaw = Front.IsNearlyZero() ? Turn : Front.Rotation().Yaw;
			const FRotator Along(0.f, Yaw, 0.f);
			const FVector Fwd = Along.RotateVector(FVector(1.f, 0.f, 0.f));
			const FVector Side = Along.RotateVector(FVector(0.f, 1.f, 0.f));
			constexpr float Lift = 14.f;
			// A leg is two sticks, body to knee and knee to foot.
			auto Stick = [&](const FVector& A, const FVector& B, float Thick)
			{
				const FVector Span = B - A;
				const FVector Mid = (A + B) * 0.5f;
				Prop(ERealMesh::Cylinder, ERealFinish::Iron, 0, FVector(Mid.X, Mid.Y, FMath::Min(A.Z, B.Z)), FVector(Thick, Thick, Span.Size()),
					FRotationMatrix::MakeFromZ(Span).Rotator());
			};
			const float Length = bHead ? 50.f : FMath::Max(Reach * 0.9f, 44.f);
			Prop(ERealMesh::Capsule, ERealFinish::Gloss, C, Middle + FVector(0.f, 0.f, Lift - 4.f),
				bHead ? FVector(Length, 46.f, 34.f) : FVector(Length, 40.f, 26.f), Along);
			TArray<float, TInlineAllocator<3>> LegsAt;
			if (bHead)
			{
				LegsAt.Add(-10.f);
			}
			else
			{
				LegsAt.Append({-Length * 0.3f, 0.f, Length * 0.3f});
			}
			for (const float Sign : {-1.f, 1.f})
			{
				for (const float Pos : LegsAt)
				{
					const FVector Hip = Middle + Fwd * Pos + Side * (16.f * Sign) + FVector(0.f, 0.f, Lift + 6.f);
					const FVector Knee = Middle + Fwd * (Pos + 4.f) + Side * (32.f * Sign) + FVector(0.f, 0.f, Lift + 16.f);
					const FVector Foot = Middle + Fwd * (Pos + 8.f) + Side * (40.f * Sign);
					Stick(Hip, Knee, 4.f);
					Stick(Knee, Foot, 3.f);
				}
			}
			if (bHead)
			{
				const FVector Nose = Middle + Fwd * 22.f;
				for (const float Sign : {-1.f, 1.f})
				{
					// Eyes, mandibles and feelers.
					Prop(ERealMesh::Sphere, ERealFinish::Iron, 0, Nose + Side * (10.f * Sign) + FVector(0.f, 0.f, Lift + 14.f), FVector(8.f, 8.f, 8.f));
					Stick(Nose + Side * (8.f * Sign) + FVector(0.f, 0.f, Lift), Nose + Fwd * 12.f + Side * (3.f * Sign) + FVector(0.f, 0.f, Lift - 6.f), 4.f);
					Stick(Nose + Side * (6.f * Sign) + FVector(0.f, 0.f, Lift + 24.f), Nose + Fwd * 26.f + Side * (22.f * Sign) + FVector(0.f, 0.f, Lift + 46.f), 2.5f);
				}
			}
			return true;
		}
		case Zzt::Shark:
			// Only its fin shows above the water.
			Prop(ERealMesh::Wedge, ERealFinish::Hide, C, Middle + FVector(0.f, 0.f, -8.f), FVector(50.f, 10.f, 40.f), Facing);
			return true;
		case Zzt::Slime:
			Prop(ERealMesh::Sphere, ERealFinish::Gloss, C, Middle, FVector(80.f, 80.f, 34.f));
			return true;
		case Zzt::SpinningGun:
			Prop(ERealMesh::Cylinder, ERealFinish::Iron, C, Middle, FVector(50.f, 50.f, 30.f));
			Prop(ERealMesh::Sphere, ERealFinish::Iron, C, Middle + FVector(0.f, 0.f, 22.f), FVector(36.f, 36.f, 36.f));
			Prop(ERealMesh::Cylinder, ERealFinish::Iron, 0, Ahead(26.f, 40.f), FVector(10.f, 10.f, 40.f), FRotator(90.f, Turn, 0.f));
			return true;
		case Zzt::Pusher:
			Prop(ERealMesh::Cube, ERealFinish::Iron, C, Middle, FVector(70.f, 70.f, 60.f));
			Prop(ERealMesh::Wedge, ERealFinish::Iron, C, Middle + FVector(0.f, 0.f, 60.f), FVector(70.f, 70.f, 25.f));
			return true;
		case Zzt::Star:
		case Zzt::Bullet:
		{
			// A spark that lights what it passes.
			const float Size = Cell.Element == Zzt::Star ? 30.f : 16.f;
			Prop(ERealMesh::Sphere, ERealFinish::Orb, C, Middle + FVector(0.f, 0.f, 45.f), FVector(Size, Size, Size));
			Light(Middle + FVector(0.f, 0.f, 50.f), Tint(C), 3.f, 250.f, false);
			return true;
		}
		case Zzt::Object:
		{
			// An object is whatever its glyph draws, so the glyph says what it
			// becomes: a face is a person, a club or spade a bush or tree, a
			// heart a crystal heart, a sun a lamp. Block glyphs are how worlds
			// build scenery out of objects; a full block is already a wall, and a
			// half block is solid over the half of the square it fills.
			// Anything else stays its glyph, standing.
			const FVector Side = Facing.RotateVector(FVector(0.f, 1.f, 0.f));
			const float BX0 = X;
			const float BX1 = X + 1.f;
			const float BZ0 = Y * TileDepth;
			const float BZ1 = (Y + 1) * TileDepth;
			const float BXM = X + 0.5f;
			const float BZM = (Y + 0.5f) * TileDepth;
			switch (Cell.Ch)
			{
			case 0xDC:
			case 0xDF:
			case 0xDD:
			case 0xDE:
			{
				// The glyph's half in its colour; on a coloured background,
				// the other half in that one, as the screen shows it.
				const bool bSouth = Cell.Ch == 0xDC;
				const bool bNorth = Cell.Ch == 0xDF;
				const bool bWest = Cell.Ch == 0xDD;
				auto Half = [&](bool bFirst, const FVector& Color)
				{
					if (bSouth || bNorth)
					{
						RealSlab(ERealSurface::Slate, BX0, BX1, bFirst ? BZ0 : BZM, bFirst ? BZM : BZ1, ZztClassify::WallHeight, Color);
					}
					else
					{
						RealSlab(ERealSurface::Slate, bFirst ? BX0 : BXM, bFirst ? BXM : BX1, BZ0, BZ1, ZztClassify::WallHeight, Color);
					}
				};
				const bool bFirstIsGlyph = bNorth || bWest;
				Half(bFirstIsGlyph, Fg);
				if (S.Bg != 0)
				{
					Half(!bFirstIsGlyph, Bg);
				}
				return true;
			}
			case 0x0F:
				// A lamp on an iron post, lit in its colour.
				Prop(ERealMesh::Cylinder, ERealFinish::Iron, 0, Middle, FVector(8.f, 8.f, 110.f));
				Prop(ERealMesh::Sphere, ERealFinish::Orb, C, Middle + FVector(0.f, 0.f, 106.f), FVector(26.f, 26.f, 26.f));
				Light(Middle + FVector(0.f, 0.f, 120.f), Tint(C), 12.f, 600.f);
				return true;
			case 0x01:
			case 0x02:
			case 0x0B:
			case 0x0C:
			case 0xEA:
			{
				Person(C);
				return true;
			}
			case 0x05:
				Prop(ERealMesh::Shrub, ERealFinish::Tinted, C, Middle, FVector(100.f, 140.f, 90.f), Facing);
				return true;
			case 0x06:
				if (bRealTrees)
				{
					Prop(ERealMesh::Pine, ERealFinish::Tinted, C, Middle, FVector(110.f, 110.f, 190.f), Facing);
					return true;
				}
				Prop(ERealMesh::Cylinder, ERealFinish::Wood, C, Middle, FVector(14.f, 14.f, 70.f));
				Prop(ERealMesh::Cone, ERealFinish::Hide, 2, Middle + FVector(0.f, 0.f, 50.f), FVector(80.f, 80.f, 110.f), Facing);
				return true;
			case 0x03:
				Prop(ERealMesh::Sphere, ERealFinish::Crystal, C, Middle + FVector(0.f, 0.f, 20.f) + Side * 9.f, FVector(26.f, 26.f, 26.f));
				Prop(ERealMesh::Sphere, ERealFinish::Crystal, C, Middle + FVector(0.f, 0.f, 20.f) - Side * 9.f, FVector(26.f, 26.f, 26.f));
				Prop(ERealMesh::Pyramid, ERealFinish::Crystal, C, Middle, FVector(36.f, 36.f, 30.f), FRotator(0.f, Turn, 180.f));
				return true;
			case 0x04:
				// A diamond: a cut crystal standing on its point.
				Prop(ERealMesh::Pyramid, ERealFinish::Crystal, C, Middle + FVector(0.f, 0.f, 36.f), FVector(48.f, 48.f, 26.f), FRotator(0.f, Turn + 45.f, 0.f));
				Prop(ERealMesh::Pyramid, ERealFinish::Crystal, C, Middle, FVector(48.f, 48.f, 36.f), FRotator(0.f, Turn + 45.f, 180.f));
				return true;
			case 0x07:
			case 0xF9:
			case 0xFA:
			case 'o':
			case 'O':
			{
				// A ball, or a pebble for the small dots.
				const float Size = Cell.Ch == 'O' ? 50.f : Cell.Ch == 0x07 ? 40.f : Cell.Ch == 'o' ? 32.f : 18.f;
				Prop(ERealMesh::Sphere, ERealFinish::Gloss, C, Middle, FVector(Size, Size, Size));
				return true;
			}
			case 0x09:
				// A ring lying on the ground.
				Prop(ERealMesh::Torus, ERealFinish::Gold, C, Middle, FVector(56.f, 56.f, 12.f));
				return true;
			case 0x08:
				// A crate.
				Prop(ERealMesh::Cube, ERealFinish::Wood, C, Middle, FVector(72.f, 72.f, 64.f), Facing);
				return true;
			case 0x10:
			case 0x11:
			case 0x1E:
			case 0x1F:
			case 0x18:
			case 0x19:
			case 0x1A:
			case 0x1B:
			{
				// An arrow, pointing where the glyph points, on a low plinth.
				const float Yaw = (Cell.Ch == 0x10 || Cell.Ch == 0x1A) ? 0.f
					: (Cell.Ch == 0x11 || Cell.Ch == 0x1B) ? 180.f
					: (Cell.Ch == 0x1E || Cell.Ch == 0x18) ? 270.f : 90.f;
				Prop(ERealMesh::Cylinder, ERealFinish::Iron, 8, Middle, FVector(60.f, 60.f, 12.f));
				Prop(ERealMesh::Pyramid, ERealFinish::Paint, C, Middle + FVector(0.f, 0.f, 12.f), FVector(50.f, 50.f, 70.f), FRotator(-90.f, Yaw, 0.f));
				return true;
			}
			case 0x16:
				// A bench: a thick plank on two blocks, the bar of the glyph.
				Prop(ERealMesh::Cube, ERealFinish::Wood, C, Middle + FVector(0.f, 0.f, 34.f), FVector(90.f, 34.f, 10.f));
				for (const float Sign : {-1.f, 1.f})
				{
					Prop(ERealMesh::Cube, ERealFinish::Wood, C, Middle + FVector(36.f * Sign, 0.f, 0.f), FVector(12.f, 30.f, 34.f));
				}
				return true;
			case 0xF0:
				// An iron grate set in the floor: three bars in a frame, as
				// the glyph's three strokes show from above.
				Prop(ERealMesh::Cube, ERealFinish::Iron, 8, Middle, FVector(84.f, 84.f * TileDepth * 0.6f, 4.f));
				for (const float Row : {-1.f, 0.f, 1.f})
				{
					Prop(ERealMesh::Cube, ERealFinish::Iron, C, Middle + FVector(0.f, Row * 28.f, 4.f), FVector(76.f, 12.f, 6.f));
				}
				return true;
			case 0x7F:
				// A little house: walls and a pitched roof.
				Prop(ERealMesh::Cube, ERealFinish::Paint, C, Middle, FVector(70.f, 70.f, 50.f));
				Prop(ERealMesh::Pyramid, ERealFinish::Wood, 4, Middle + FVector(0.f, 0.f, 50.f), FVector(88.f, 88.f, 40.f));
				return true;
			case 0xE3:
			{
				// A table: a top on four legs.
				Prop(ERealMesh::Cube, ERealFinish::Wood, C, Middle + FVector(0.f, 0.f, 52.f), FVector(84.f, 84.f, 8.f));
				for (const FVector2D Leg : {FVector2D(34.f, 34.f), FVector2D(34.f, -34.f), FVector2D(-34.f, 34.f), FVector2D(-34.f, -34.f)})
				{
					Prop(ERealMesh::Cube, ERealFinish::Wood, C, Middle + FVector(Leg.X, Leg.Y, 0.f), FVector(7.f, 7.f, 52.f));
				}
				return true;
			}
			default:
			{
				// A box-drawing glyph is a fence or a wall outline, and reaches
				// where its strokes go.
				const FZztBoxGlyph Box = BoxGlyph(Cell.Ch);
				if (Box.Lines > 0)
				{
					LineWall(Box.Lines, Box.bDouble, ZztClassify::WallHeight);
					return true;
				}
				// Any other glyph is carved: a dark stone tablet on a plinth,
				// facing south as the screen does, with the glyph's lit pixels
				// standing out from its face in the object's colour, one block
				// per run of a row. It is a thing in the world, lit and shadowed,
				// and from above and ahead it shows the glyph exactly.
				constexpr float PlinthHeight = 10.f;
				constexpr float Margin = 4.f;
				constexpr float Thickness = 8.f;
				const float TabletHeight = ZztFont::GlyphHeight * GlyphPixelRise + Margin * 2.f;
				Prop(ERealMesh::Cube, ERealFinish::Iron, 8, Middle, FVector(ZztFont::GlyphWidth * GlyphPixel + 14.f, 32.f, PlinthHeight));
				Prop(ERealMesh::Cube, ERealFinish::Iron, 0, Middle + FVector(0.f, 0.f, PlinthHeight),
					FVector(ZztFont::GlyphWidth * GlyphPixel + Margin, Thickness, TabletHeight));
				Carve(Cell.Ch, C, PlinthHeight + Margin, Thickness * 0.5f);
				return true;
			}
			}
		}
		default:
			// Players' cards aside, the rest stand as glyph cards.
			return false;
		}
	}
	}
	return false;
}

void AZztView3D::UploadReal()
{
	for (int32 I = 0; I < static_cast<int32>(ERealSurface::Count); ++I)
	{
		const FRealQuads& Q = RealQuads[I];
		const int32 Section = 2 + I;
		uint32 Sum = FCrc::MemCrc32(Q.Positions.GetData(), Q.Positions.Num() * Q.Positions.GetTypeSize());
		Sum = FCrc::MemCrc32(Q.UV1.GetData(), Q.UV1.Num() * Q.UV1.GetTypeSize(), Sum);
		Sum = FCrc::MemCrc32(Q.UV2.GetData(), Q.UV2.Num() * Q.UV2.GetTypeSize(), Sum) + 1;
		if (Sum == RealUploaded[I])
		{
			continue;
		}
		RealUploaded[I] = Sum;
		if (Q.Positions.Num() == 0)
		{
			Mesh->ClearMeshSection(Section);
			continue;
		}
		Mesh->CreateMeshSection_LinearColor(Section, Q.Positions, Q.Triangles, Q.Normals, Q.UV0, Q.UV1, Q.UV2, TArray<FVector2D>(), Q.Colors,
			Q.Tangents, false);
		if (SurfaceMaterials.IsValidIndex(I))
		{
			Mesh->SetMaterial(Section, SurfaceMaterials[I]);
		}
	}

	// The props: plain mesh components, so any material draws on them
	// (an instanced component needs materials marked for instancing, which
	// the Starter Content's are not).
	int32 Used = 0;
	for (const FRealProp& P : Props)
	{
		UStaticMesh* StaticMesh = P.Model ? P.Model
			: RealMeshes.IsValidIndex(static_cast<int32>(P.Mesh)) ? RealMeshes[static_cast<int32>(P.Mesh)].Get() : nullptr;
		if (!StaticMesh)
		{
			continue;
		}
		if (!PropComponents.IsValidIndex(Used))
		{
			UStaticMeshComponent* Made = NewObject<UStaticMeshComponent>(this);
			Made->SetMobility(EComponentMobility::Movable);
			Made->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Made->SetupAttachment(Mesh);
			Made->RegisterComponent();
			PropComponents.Add(Made);
		}
		// Each change below remakes the component's render state, so only
		// what differs from last time is set.
		UStaticMeshComponent* Component = PropComponents[Used++];
		if (Component->GetStaticMesh() != StaticMesh)
		{
			Component->SetStaticMesh(StaticMesh);
		}
		UMaterialInstanceDynamic* Finish = PropMaterial(P.Finish, P.Color);
		const TArray<FStaticMaterial>& MeshMaterials = StaticMesh->GetStaticMaterials();
		for (int32 Slot = 0; Slot < MeshMaterials.Num(); ++Slot)
		{
			// Own keeps the mesh's material: an override of null restores it.
			UMaterialInterface* Wanted = P.Finish == ERealFinish::Tinted
				? TintedMaterial(MeshMaterials[Slot].MaterialInterface, P.Color) : Finish;
			UMaterialInterface* Current = Component->OverrideMaterials.IsValidIndex(Slot) ? Component->OverrideMaterials[Slot].Get() : nullptr;
			if (Current != Wanted)
			{
				Component->SetMaterial(Slot, Wanted);
			}
		}
		// Scale the mesh to the size asked for, then stand its lowest point on
		// the base, whichever way it is turned.
		const FBox Bounds = StaticMesh->GetBoundingBox();
		const FVector Extent = Bounds.GetSize();
		FVector Size = P.Size;
		if (P.Mesh == ERealMesh::Door && Extent.X < Extent.Y)
		{
			// The door is modelled across Y: its width goes there.
			Size = FVector(Size.Y, Size.X, Size.Z);
		}
		FVector Scale(Size.X / FMath::Max(Extent.X, 1.0), Size.Y / FMath::Max(Extent.Y, 1.0), Size.Z / FMath::Max(Extent.Z, 1.0));
		if (P.Model)
		{
			Scale = FVector(Scale.GetMin());
		}
		const FTransform Shape(P.Rotation, FVector::ZeroVector, Scale);
		const FBox Placed = Bounds.TransformBy(Shape);
		const FVector Offset(-Placed.GetCenter().X, -Placed.GetCenter().Y, -Placed.Min.Z);
		const FTransform Wanted(P.Rotation, P.Base + Offset, Scale);
		if (!Component->GetRelativeTransform().Equals(Wanted, 0.01))
		{
			Component->SetRelativeTransform(Wanted);
		}
		if (!Component->IsVisible())
		{
			Component->SetVisibility(true);
		}
	}
	for (int32 I = Used; I < PropComponents.Num(); ++I)
	{
		if (PropComponents[I]->IsVisible())
		{
			PropComponents[I]->SetVisibility(false);
		}
	}

	// The lights, brightest first when there are more than the pool holds.
	// A light that stays keeps its slot from one rebuild to the next, as a
	// light changing slots redraws its shadow.
	LightSpots.StableSort([](const FRealLight& A, const FRealLight& B)
	{
		if (A.Candelas != B.Candelas)
		{
			return A.Candelas > B.Candelas;
		}
		return A.Location.X != B.Location.X ? A.Location.X < B.Location.X : A.Location.Y < B.Location.Y;
	});
	for (int32 I = 0; I < MaxLights; ++I)
	{
		if (!Lights.IsValidIndex(I))
		{
			UPointLightComponent* L = NewObject<UPointLightComponent>(this);
			L->SetMobility(EComponentMobility::Movable);
			L->SetIntensityUnits(ELightUnits::Candelas);
			L->SetCastShadows(true);
			L->SetupAttachment(Mesh);
			L->RegisterComponent();
			Lights.Add(L);
		}
		UPointLightComponent* L = Lights[I];
		if (I < LightSpots.Num())
		{
			const FRealLight& Spot = LightSpots[I];
			L->SetRelativeLocation(Spot.Location);
			L->SetLightColor(Spot.Color);
			L->SetIntensity(Spot.Candelas);
			L->SetAttenuationRadius(Spot.Radius);
			L->SetCastShadows(Spot.bShadows);
			L->SetVisibility(true);
		}
		else
		{
			L->SetVisibility(false);
		}
	}

	// A bomb that was about to go and is gone has gone off.
	if (ExplosionSystem)
	{
		for (const TPair<int32, uint8>& Was : LastLitBombs)
		{
			if (Was.Value <= 2 && !LitBombs.Contains(Was.Key))
			{
				const int32 X = Was.Key % Zzt::BoardWidth;
				const int32 Y = Was.Key / Zzt::BoardWidth;
				UParticleSystemComponent* Blast = NewObject<UParticleSystemComponent>(this);
				Blast->SetTemplate(ExplosionSystem);
				Blast->bAutoDestroy = true;
				Blast->SetupAttachment(Mesh);
				Blast->SetRelativeLocation(ToUnreal(X + 0.5f, 0.f, (Y + 0.5f) * TileDepth) + FVector(0.f, 0.f, 40.f));
				Blast->RegisterComponent();
				Blast->ActivateSystem();
			}
		}
	}
	LastLitBombs = LitBombs;

	// Fire on every torch, kept from one rebuild to the next.
	for (auto It = Fires.CreateIterator(); It; ++It)
	{
		if (!FireCells.Contains(It.Key()))
		{
			if (It.Value())
			{
				It.Value()->DestroyComponent();
			}
			It.RemoveCurrent();
		}
	}
	if (FireSystem)
	{
		for (const int32 Cell : FireCells)
		{
			if (Fires.Contains(Cell))
			{
				continue;
			}
			const int32 X = Cell % Zzt::BoardWidth;
			const int32 Y = Cell / Zzt::BoardWidth;
			UParticleSystemComponent* Fire = NewObject<UParticleSystemComponent>(this);
			Fire->SetTemplate(FireSystem);
			Fire->SetupAttachment(Mesh);
			Fire->SetRelativeLocation(ToUnreal(X + 0.5f, 0.f, (Y + 0.5f) * TileDepth) + FVector(0.f, 0.f, 62.f));
			Fire->SetRelativeScale3D(FVector(0.3f));
			Fire->RegisterComponent();
			Fire->ActivateSystem();
			Fires.Add(Cell, Fire);
		}
	}
}

void AZztView3D::ClearReal()
{
	for (int32 I = 0; I < static_cast<int32>(ERealSurface::Count); ++I)
	{
		RealQuads[I].Reset();
		RealUploaded[I] = 0;
		Mesh->ClearMeshSection(2 + I);
	}
	Props.Reset();
	LightSpots.Reset();
	FireCells.Reset();
	LitBombs.Reset();
	LastLitBombs.Reset();
	for (UStaticMeshComponent* Component : PropComponents)
	{
		Component->SetVisibility(false);
	}
	for (UPointLightComponent* L : Lights)
	{
		L->SetVisibility(false);
	}
	for (TPair<int32, TObjectPtr<UParticleSystemComponent>>& Pair : Fires)
	{
		if (Pair.Value)
		{
			Pair.Value->DestroyComponent();
		}
	}
	Fires.Reset();
}
