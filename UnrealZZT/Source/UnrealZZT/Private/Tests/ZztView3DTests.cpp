// The rules ported from zztmmo's 3D view: classify.ts, zoom.ts and
// input3d.ts's facingMask, checked against the same cases zztmmo's own node
// tests read them by.
#include "Misc/AutomationTest.h"
#include "ZztCameraRig.h"
#include "ZztClassify.h"
#include "ZztProtocol.h"

#if WITH_DEV_AUTOMATION_TESTS

#define ZZT_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztClassifyCells, "UnrealZZT.View3D.Classify", ZZT_TEST_FLAGS)
bool FZztClassifyCells::RunTest(const FString& Parameters)
{
	auto Kind = [](uint8 Ch, uint8 Color, uint8 Element = 0) { return static_cast<int32>(ZztClassify::Classify(Ch, Color, Element).Kind); };
	TestEqual(TEXT("blank on black is empty floor"), Kind(0x20, 0x0F), static_cast<int32>(EZztCellKind::Empty));
	TestEqual(TEXT("blank on blue is a coloured floor"), Kind(0x20, 0x1F), static_cast<int32>(EZztCellKind::Floor));
	TestEqual(TEXT("normal wall"), Kind(0xB2, 0x0E), static_cast<int32>(EZztCellKind::Wall));
	TestEqual(TEXT("fake wall lies flat, told apart by element"), Kind(0xB2, 0x0E, ZztClassify::ElementFake), static_cast<int32>(EZztCellKind::Fake));
	TestEqual(TEXT("dark room fog"), Kind(0xB0, 0x07), static_cast<int32>(EZztCellKind::Fog));
	TestEqual(TEXT("forest is black on green"), Kind(0xB0, 0x20), static_cast<int32>(EZztCellKind::Forest));
	TestEqual(TEXT("water is light blue on blinking white"), Kind(0xB0, 0xF9), static_cast<int32>(EZztCellKind::Water));
	TestEqual(TEXT("boulder is low"), Kind(0xFE, 0x07), static_cast<int32>(EZztCellKind::Low));
	TestEqual(TEXT("passage is a gate"), Kind(0xF0, 0x1F), static_cast<int32>(EZztCellKind::Gate));
	TestEqual(TEXT("door is a gate"), Kind(0x0A, 0x6F), static_cast<int32>(EZztCellKind::Gate));
	TestEqual(TEXT("player stands as a card"), Kind(0x02, 0x1F), static_cast<int32>(EZztCellKind::Sprite));
	TestEqual(TEXT("lion stands as a card"), Kind(0xEA, 0x0C), static_cast<int32>(EZztCellKind::Sprite));

	const FZztCellShape Cross = ZztClassify::Classify(0xCE, 0x0F, 0);
	TestEqual(TEXT("four-way line is a line"), static_cast<int32>(Cross.Kind), static_cast<int32>(EZztCellKind::Line));
	TestEqual(TEXT("four-way line runs every way"), Cross.Lines, 15);
	TestEqual(TEXT("0xCA is the north-west-east tee"), ZztClassify::LineShape(0xCA), 13);
	TestEqual(TEXT("0xCF is not a line the Line element draws"), ZztClassify::LineShape(0xCF), -1);

	TestTrue(TEXT("dithers tile"), ZztClassify::Classify(0xB1, 0x0E, 0).bTiles);
	TestFalse(TEXT("a door is a symbol"), ZztClassify::Classify(0x0A, 0x6F, 0).bTiles);
	TestFalse(TEXT("a line is not a block"), ZztClassify::IsBlock(Cross));
	TestTrue(TEXT("a wall is a block"), ZztClassify::IsBlock(ZztClassify::Classify(0xDB, 0x0F, 0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztZoomAxis, "UnrealZZT.View3D.ZoomAxis", ZZT_TEST_FLAGS)
bool FZztZoomAxis::RunTest(const FString& Parameters)
{
	FZztCameraRig Rig;
	TestEqual(TEXT("opens on the classic screen"), static_cast<int32>(Rig.Mode), static_cast<int32>(EZztViewMode::Classic));
	Rig.Cycle();
	TestEqual(TEXT("V goes to the world"), static_cast<int32>(Rig.Mode), static_cast<int32>(EZztViewMode::World));
	TestTrue(TEXT("arriving in the world is first person"), Rig.IsFirstPerson());
	TestFalse(TEXT("and not isometric"), Rig.bIsometric);
	Rig.Cycle();
	TestTrue(TEXT("V again is the isometric view"), Rig.bIsometric && Rig.Mode == EZztViewMode::World);
	Rig.Cycle();
	TestEqual(TEXT("and again the text screen"), static_cast<int32>(Rig.Mode), static_cast<int32>(EZztViewMode::Classic));
	TestFalse(TEXT("leaving isometric behind"), Rig.bIsometric);
	Rig.Cycle();

	// Pull out of first person: lands at FIRST_EXIT or the kept distance.
	TestTrue(TEXT("a pull out leaves first person"), Rig.Zoom(100.f));
	TestFalse(TEXT("now orbiting"), Rig.IsFirstPerson());
	TestTrue(TEXT("at least FIRST_EXIT out"), Rig.Distance() >= FZztCameraRig::FirstExit);

	// Pulling out never passes ORBIT_MAX, even with a fling.
	for (int32 I = 0; I < 50; ++I)
	{
		Rig.Zoom(5000.f);
	}
	TestEqual(TEXT("clamped at ORBIT_MAX"), Rig.Distance(), FZztCameraRig::OrbitMax);

	// Pushing in past ORBIT_MIN stands you up.
	bool bEntered = false;
	for (int32 I = 0; I < 50 && !bEntered; ++I)
	{
		bEntered = Rig.Zoom(-100.f) && Rig.IsFirstPerson();
	}
	TestTrue(TEXT("pushing in enters first person"), bEntered);
	TestFalse(TEXT("pushing further in from first person changes nothing"), Rig.Zoom(-100.f));

	// F keeps the distance: a peek, not a journey.
	Rig.StandUp();
	const float Kept = Rig.Distance();
	Rig.StandUp();
	Rig.StandUp();
	TestEqual(TEXT("F keeps the orbit distance"), Rig.Distance(), Kept);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztFacingMask, "UnrealZZT.View3D.FacingMask", ZZT_TEST_FLAGS)
bool FZztFacingMask::RunTest(const FString& Parameters)
{
	using namespace ZztInput3D;
	TestEqual(TEXT("facing north is the identity"), static_cast<int32>(FacingMask(Zzt::MaskLeft, 0)), static_cast<int32>(Zzt::MaskLeft));
	TestEqual(TEXT("facing east, up walks east"), static_cast<int32>(FacingMask(Zzt::MaskUp, 1)), static_cast<int32>(Zzt::MaskRight));
	TestEqual(TEXT("facing east, down walks west"), static_cast<int32>(FacingMask(Zzt::MaskDown, 1)), static_cast<int32>(Zzt::MaskLeft));
	TestEqual(TEXT("facing south, left steps east"), static_cast<int32>(FacingMask(Zzt::MaskLeft, 2)), static_cast<int32>(Zzt::MaskRight));
	TestEqual(TEXT("facing west, right steps north"), static_cast<int32>(FacingMask(Zzt::MaskRight, 3)), static_cast<int32>(Zzt::MaskUp));
	TestEqual(TEXT("shift passes through and turns with the step"),
		static_cast<int32>(FacingMask(Zzt::MaskShift | Zzt::MaskLeft, 1)), static_cast<int32>(Zzt::MaskShift | Zzt::MaskUp));
	TestEqual(TEXT("a stray high bit cannot leave"), static_cast<int32>(FacingMask(0x8000, 0)), 0);
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztIsometricView, "UnrealZZT.View3D.IsometricView", ZZT_TEST_FLAGS)
bool FZztIsometricView::RunTest(const FString&)
{
	FZztCameraRig Rig;
	Rig.SetMode(EZztViewMode::World);
	Rig.ToggleIsometric();
	FZztCameraPose Pose = Rig.Update(0.016f, 30.f, 20.f);
	TestTrue(TEXT("flat lens"), Pose.bOrthographic);
	TestEqual(TEXT("default frame"), Pose.OrthoWidth, FZztCameraRig::IsoWidthDefault);
	TestTrue(TEXT("quarter 0 looks from the south-east"), Pose.Eye.X > Pose.Look.X && Pose.Eye.Z > Pose.Look.Z);
	TestEqual(TEXT("follows the player"), Pose.Look.X, 30.0, 0.01);
	// A wheel event at most halves the frame (zoom.ts), so lean on it.
	for (int32 I = 0; I < 10; ++I)
	{
		TestFalse(TEXT("the wheel never enters first person"), Rig.Zoom(-5000.f));
	}
	TestEqual(TEXT("zoom stops at the closest frame"), Rig.IsoWidth, FZztCameraRig::IsoWidthMin);
	// The frame glides there: the next picture is on the way, not at the end.
	Pose = Rig.Update(0.016f, 30.f, 20.f);
	TestTrue(TEXT("the zoom is gradual"), Pose.OrthoWidth < FZztCameraRig::IsoWidthDefault && Pose.OrthoWidth > FZztCameraRig::IsoWidthMin * 2.f);
	Rig.RotateIsometric(1);
	for (int32 I = 0; I < 200; ++I)
	{
		Pose = Rig.Update(0.05f, 30.f, 20.f);
	}
	TestTrue(TEXT("quarter 1 looks from the south-west"), Pose.Eye.X < Pose.Look.X && Pose.Eye.Z > Pose.Look.Z);
	Rig.RotateIsometric(-2);
	TestEqual(TEXT("wraps"), Rig.IsoQuarter, 3);
	// Up in quarter 3 (looking from the north-east) walks west.
	TestEqual(TEXT("arrows turn with the view"), static_cast<int32>(ZztInput3D::FacingMask(Zzt::MaskUp, Rig.IsoQuarter)), static_cast<int32>(Zzt::MaskLeft));
	return true;
}

#undef ZZT_TEST_FLAGS

#endif
