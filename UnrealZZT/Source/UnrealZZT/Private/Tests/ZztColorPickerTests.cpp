// The title's colour picker (color_picker.ts): where it opens, how the
// arrows walk its rows, and what Enter would pick.
#include "Misc/AutomationTest.h"
#include "ZztColorPicker.h"

#if WITH_DEV_AUTOMATION_TESTS

#define ZZT_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztColorPickerWalk, "UnrealZZT.ColorPicker.Walk", ZZT_TEST_FLAGS)
bool FZztColorPickerWalk::RunTest(const FString&)
{
	FZztColorPicker P = FZztColorPicker::Open(FString());
	TestEqual(TEXT("opens on vanilla"), P.Selected, FZztColorPicker::VanillaIndex);
	FString Value = TEXT("x");
	TestTrue(TEXT("vanilla is a value"), P.Value(Value));
	TestTrue(TEXT("vanilla is empty"), Value.IsEmpty());
	P.Down();
	TestEqual(TEXT("into the grid"), P.Selected, 0);
	P.Right();
	TestEqual(TEXT("right column"), P.Selected, 8);
	for (int32 I = 0; I < 7; ++I)
	{
		P.Down();
	}
	TestEqual(TEXT("foot of the column"), P.Selected, 15);
	P.Down();
	TestEqual(TEXT("then the hex row"), P.Selected, FZztColorPicker::CustomIndex);
	P.Up();
	TestEqual(TEXT("up from hex: foot of the left column"), P.Selected, 7);
	TestEqual(TEXT("opens on a quick pick"), FZztColorPicker::Open(TEXT("#FF5555")).Selected, 12);
	FZztColorPicker Custom = FZztColorPicker::Open(TEXT("#123456"));
	TestEqual(TEXT("opens on the hex row"), Custom.Selected, FZztColorPicker::CustomIndex);
	TestEqual(TEXT("holding it"), Custom.Custom, FString(TEXT("123456")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztColorPickerTyping, "UnrealZZT.ColorPicker.Typing", ZZT_TEST_FLAGS)
bool FZztColorPickerTyping::RunTest(const FString&)
{
	FZztColorPicker P;
	TestFalse(TEXT("not hex"), P.Type(TEXT('g')));
	for (const TCHAR Ch : FString(TEXT("#FF88")))
	{
		P.Type(Ch);
	}
	FString Value;
	TestFalse(TEXT("half a colour"), P.Value(Value));
	P.Type(TEXT('0'));
	P.Type(TEXT('0'));
	TestTrue(TEXT("whole"), P.Value(Value));
	TestEqual(TEXT("lower case"), Value, FString(TEXT("#ff8800")));
	P.Type(TEXT('a'));
	TestEqual(TEXT("seventh digit restarts"), P.Custom, FString(TEXT("a")));
	return true;
}

#undef ZZT_TEST_FLAGS

#endif
