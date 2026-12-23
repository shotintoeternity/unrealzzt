// A dark board, recorded from ALLIEBRD.ZZT's starting board
// (tools/capture_dark.py): in the dark, then with a torch picked up, lit and
// carried three steps. The client must show fog where the board is unlit,
// and nothing it was never told about.
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ZztBlockShapes.h"
#include "ZztBoardModel.h"
#include "ZztProtocol.h"

#if WITH_DEV_AUTOMATION_TESTS

#define ZZT_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	bool LoadDarkFrame(FAutomationTestBase& Test, const FString& Name, FZztFrame& Out)
	{
		const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Tests"), TEXT("Frames"), Name);
		FString Json;
		FString Type;
		if (!FFileHelper::LoadFileToString(Json, *Path) || !ZztProtocol::ParseFrame(Json, Out, Type))
		{
			Test.AddError(FString::Printf(TEXT("cannot load %s"), *Path));
			return false;
		}
		return true;
	}

	int32 CountFog(const FZztBoardModel& Model)
	{
		int32 Fog = 0;
		for (int32 Y = 0; Y < Zzt::BoardHeight; ++Y)
		{
			for (int32 X = 0; X < Zzt::BoardWidth; ++X)
			{
				Fog += ZztBlockShapes::IsFog(Model.CellAt(X, Y)) ? 1 : 0;
			}
		}
		return Fog;
	}

	// Every stat the client tracks stands on a square the screen shows, and
	// shows as that stat's element.
	void CheckNothingInTheFog(FAutomationTestBase& Test, const FZztBoardModel& Model, const FZztFrame& Frame, const FString& Step)
	{
		for (const TPair<uint32, FZztStatView>& Pair : Model.GetStats())
		{
			const FZztCell& Under = Model.CellUnder(Pair.Value.X, Pair.Value.Y);
			Test.TestFalse(FString::Printf(TEXT("%s: stat %u is not on a fogged square"), *Step, Pair.Key), ZztBlockShapes::IsFog(Under));
			Test.TestEqual(FString::Printf(TEXT("%s: stat %u shows as itself"), *Step, Pair.Key),
				static_cast<int32>(Under.Element), static_cast<int32>(Pair.Value.Element));
		}
		for (const FZztWorldEvent& Ev : Frame.World)
		{
			Test.TestFalse(FString::Printf(TEXT("%s: %s event does not end in the fog"), *Step, *Ev.Type),
				ZztBlockShapes::IsFog(Model.CellUnder(Ev.X, Ev.Y)));
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztDarkBoard, "UnrealZZT.DarkRoom.RecordedDarkBoard", ZZT_TEST_FLAGS)
bool FZztDarkBoard::RunTest(const FString& Parameters)
{
	FZztBoardModel Model;
	FZztFrame Snapshot;
	if (!LoadDarkFrame(*this, TEXT("dark_snapshot.json"), Snapshot))
	{
		return false;
	}
	Model.Apply(Snapshot);

	// In the dark only the player, the passage beside them and the torches
	// show; the board's other stats are not listed at all.
	const int32 DarkFog = CountFog(Model);
	TestEqual(TEXT("unlit squares are fog"), DarkFog, 1483);
	TestEqual(TEXT("only the player and the passage are listed"), Model.GetStats().Num(), 2);
	CheckNothingInTheFog(*this, Model, Snapshot, TEXT("dark"));

	int32 Torches = 0;
	for (int32 Y = 0; Y < Zzt::BoardHeight; ++Y)
	{
		for (int32 X = 0; X < Zzt::BoardWidth; ++X)
		{
			const FZztCell& Cell = Model.CellAt(X, Y);
			Torches += Cell.Element == Zzt::Torch ? 1 : 0;
			// Fog carries no element, so nothing hidden can be drawn as
			// anything but fog.
			if (ZztBlockShapes::IsFog(Cell))
			{
				TestEqual(TEXT("fog has no element"), static_cast<int32>(Cell.Element), 0);
			}
		}
	}
	TestEqual(TEXT("torches show in the dark"), Torches, 15);

	// Pick up the torch, light it, walk three steps.
	const TCHAR* Steps[] = {TEXT("dark_pickup.json"), TEXT("dark_lit.json"),
		TEXT("dark_walk_1.json"), TEXT("dark_walk_2.json"), TEXT("dark_walk_3.json")};
	int32 FogBeforeLight = 0;
	for (const TCHAR* Name : Steps)
	{
		FZztFrame Diff;
		if (!LoadDarkFrame(*this, Name, Diff))
		{
			return false;
		}
		if (FCString::Strcmp(Name, TEXT("dark_lit.json")) == 0)
		{
			FogBeforeLight = CountFog(Model);
		}
		Model.Apply(Diff);
		CheckNothingInTheFog(*this, Model, Diff, Name);
		if (FCString::Strcmp(Name, TEXT("dark_pickup.json")) == 0)
		{
			// Picking up the torch writes "Torch - used for lighting in the
			// underground." over the bottom row. Its letters keep the element
			// of the walls beneath; none of them may be drawn as a wall.
			int32 Letters = 0;
			for (int32 X = 0; X < Zzt::BoardWidth; ++X)
			{
				const FZztCell& Cell = Model.CellAt(X, Zzt::BoardHeight - 1);
				if (Cell.Element != 0 && Cell.Ch >= 'A' && Cell.Ch <= 'z')
				{
					++Letters;
					TestFalse(TEXT("message letter is not drawn as the tile beneath"), ZztBlockShapes::ShapeFor(Cell).bDraw);
				}
			}
			TestTrue(TEXT("the message is on the bottom row"), Letters > 20);
		}
		if (FCString::Strcmp(Name, TEXT("dark_lit.json")) == 0)
		{
			TestTrue(TEXT("lighting the torch clears fog around the player"), CountFog(Model) < FogBeforeLight);
		}
	}
	TestTrue(TEXT("still mostly dark"), CountFog(Model) > DarkFog / 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztHiddenThingsDraw, "UnrealZZT.DarkRoom.HiddenThingsDrawAsTheyShow", ZZT_TEST_FLAGS)
bool FZztHiddenThingsDraw::RunTest(const FString& Parameters)
{
	FZztCell Fog;
	Fog.Ch = 0xB0;
	Fog.Color = 0x07;
	const FZztBlockShape FogShape = ZztBlockShapes::ShapeFor(Fog);
	TestTrue(TEXT("fog is drawn"), FogShape.bDraw);
	TestTrue(TEXT("fog lies flat"), FogShape.Height < 0.05f);
	TestEqual(TEXT("fog is black"), ZztBlockShapes::LayerFor(Fog, FogShape), 0);

	// An invisible wall arrives as a blank with no element until touched.
	FZztCell Blank;
	Blank.Ch = ' ';
	Blank.Color = 0x0F;
	TestFalse(TEXT("a blank draws nothing"), ZztBlockShapes::ShapeFor(Blank).bDraw);

	// A fake wall draws exactly as the normal wall it imitates.
	FZztCell Normal;
	Normal.Element = Zzt::Normal;
	Normal.Ch = 0xB2;
	Normal.Color = 0x0E;
	FZztCell Fake = Normal;
	Fake.Element = Zzt::Fake;
	const FZztBlockShape NormalShape = ZztBlockShapes::ShapeFor(Normal);
	const FZztBlockShape FakeShape = ZztBlockShapes::ShapeFor(Fake);
	TestTrue(TEXT("fake wall drawn"), FakeShape.bDraw);
	TestEqual(TEXT("fake wall height"), FakeShape.Height, NormalShape.Height);
	TestEqual(TEXT("fake wall width"), FakeShape.Width, NormalShape.Width);
	TestEqual(TEXT("fake wall color"), ZztBlockShapes::LayerFor(Fake, FakeShape), ZztBlockShapes::LayerFor(Normal, NormalShape));

	// A message letter over a wall shows the letter, not the wall.
	FZztCell Letter = Normal;
	Letter.Ch = 'T';
	TestFalse(TEXT("letter over a wall is not a wall"), ZztBlockShapes::ShapeFor(Letter).bDraw);
	FZztCell LineWall;
	LineWall.Element = Zzt::Line;
	LineWall.Ch = 0xCD;
	TestTrue(TEXT("a line wall's own glyph draws"), ZztBlockShapes::ShapeFor(LineWall).bDraw);
	LineWall.Ch = 'o';
	TestFalse(TEXT("a letter over a line wall does not"), ZztBlockShapes::ShapeFor(LineWall).bDraw);
	return true;
}

#undef ZZT_TEST_FLAGS

#endif
