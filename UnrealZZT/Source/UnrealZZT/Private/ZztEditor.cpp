#include "ZztEditor.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "InputCoreTypes.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "ZztTextScreen.h"

namespace
{
	int32 Int(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, int32 Default = 0)
	{
		double Value = Default;
		if (Obj.IsValid())
		{
			Obj->TryGetNumberField(Field, Value);
		}
		return static_cast<int32>(Value);
	}

	FString Str(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field)
	{
		FString Value;
		if (Obj.IsValid())
		{
			Obj->TryGetStringField(Field, Value);
		}
		return Value;
	}

	bool Bool(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field)
	{
		bool Value = false;
		if (Obj.IsValid())
		{
			Obj->TryGetBoolField(Field, Value);
		}
		return Value;
	}

	const TArray<TSharedPtr<FJsonValue>>* Arr(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field)
	{
		const TArray<TSharedPtr<FJsonValue>>* Out = nullptr;
		if (Obj.IsValid() && Obj->TryGetArrayField(Field, Out))
		{
			return Out;
		}
		return nullptr;
	}

	TSharedPtr<FJsonObject> ObjField(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field)
	{
		const TSharedPtr<FJsonObject>* Out = nullptr;
		if (Obj.IsValid() && Obj->TryGetObjectField(Field, Out) && Out)
		{
			return *Out;
		}
		return nullptr;
	}

	void ParseCells(const TArray<TSharedPtr<FJsonValue>>* Values, TArray<FZztCell>& Out)
	{
		if (!Values)
		{
			return;
		}
		Out.Reserve(Values->Num());
		for (const TSharedPtr<FJsonValue>& V : *Values)
		{
			const TSharedPtr<FJsonObject> C = V->AsObject();
			FZztCell Cell;
			Cell.X = Int(C, TEXT("x"));
			Cell.Y = Int(C, TEXT("y"));
			Cell.Ch = static_cast<uint8>(Int(C, TEXT("ch")));
			Cell.Color = static_cast<uint8>(Int(C, TEXT("color")));
			Cell.Element = static_cast<uint8>(Int(C, TEXT("element")));
			Out.Add(Cell);
		}
	}

	FZztEditorInspect ParseInspect(const TSharedPtr<FJsonObject>& Obj)
	{
		FZztEditorInspect I;
		I.X = Int(Obj, TEXT("x"));
		I.Y = Int(Obj, TEXT("y"));
		I.ElementId = Int(Obj, TEXT("elementId"));
		I.Element = Str(Obj, TEXT("element"));
		I.Character = static_cast<uint8>(Int(Obj, TEXT("character"), 32));
		I.Color = static_cast<uint8>(Int(Obj, TEXT("color"), 0x0F));
		I.bHasStat = Bool(Obj, TEXT("hasStat"));
		// statId is omitted when it is zero, so stat 0 (the player) reads as
		// no stat id, exactly as the browser reads it.
		I.StatId = Obj.IsValid() && Obj->HasField(TEXT("statId")) ? Int(Obj, TEXT("statId")) : -1;
		I.P1 = Int(Obj, TEXT("p1"));
		I.P2 = Int(Obj, TEXT("p2"));
		I.P3 = Int(Obj, TEXT("p3"));
		I.StepX = Int(Obj, TEXT("stepX"));
		I.StepY = Int(Obj, TEXT("stepY"));
		I.Cycle = Int(Obj, TEXT("cycle"));
		I.Param1Name = Str(Obj, TEXT("param1Name"));
		I.Param2Name = Str(Obj, TEXT("param2Name"));
		I.ParamBulletTypeName = Str(Obj, TEXT("paramBulletTypeName"));
		I.ParamBoardName = Str(Obj, TEXT("paramBoardName"));
		I.ParamDirName = Str(Obj, TEXT("paramDirName"));
		I.ParamTextName = Str(Obj, TEXT("paramTextName"));
		return I;
	}

	FZztEditorProperties ParseProperties(const TSharedPtr<FJsonObject>& Obj)
	{
		FZztEditorProperties P;
		P.BoardId = Int(Obj, TEXT("boardId"));
		P.BoardName = Str(Obj, TEXT("boardName"));
		P.WorldName = Str(Obj, TEXT("worldName"));
		P.MaxShots = Int(Obj, TEXT("maxShots"));
		P.bIsDark = Bool(Obj, TEXT("isDark"));
		if (const TArray<TSharedPtr<FJsonValue>>* N = Arr(Obj, TEXT("neighborBoards")))
		{
			for (int32 I = 0; I < 4 && I < N->Num(); ++I)
			{
				P.NeighborBoards[I] = static_cast<int32>((*N)[I]->AsNumber());
			}
		}
		P.bReenterWhenZapped = Bool(Obj, TEXT("reenterWhenZapped"));
		P.TimeLimitSec = Int(Obj, TEXT("timeLimitSec"));
		if (const TArray<TSharedPtr<FJsonValue>>* Boards = Arr(Obj, TEXT("boards")))
		{
			for (const TSharedPtr<FJsonValue>& V : *Boards)
			{
				const TSharedPtr<FJsonObject> B = V->AsObject();
				P.Boards.Add({Int(B, TEXT("id")), Str(B, TEXT("name"))});
			}
		}
		return P;
	}

	void ParsePresence(const TArray<TSharedPtr<FJsonValue>>* Values, TArray<FZztEditorPresence>& Out)
	{
		if (!Values)
		{
			return;
		}
		for (const TSharedPtr<FJsonValue>& V : *Values)
		{
			const TSharedPtr<FJsonObject> M = V->AsObject();
			FZztEditorPresence P;
			P.Id = Str(M, TEXT("id"));
			P.Name = Str(M, TEXT("name"));
			P.Color = static_cast<uint8>(Int(M, TEXT("color")));
			P.BoardId = M.IsValid() && M->HasField(TEXT("boardId")) ? Int(M, TEXT("boardId")) : -1;
			P.X = Int(M, TEXT("x"));
			P.Y = Int(M, TEXT("y"));
			Out.Add(P);
		}
	}

	void ParseMenus(const TArray<TSharedPtr<FJsonValue>>* Values, TArray<FZztEditorMenu>& Out)
	{
		if (!Values)
		{
			return;
		}
		for (const TSharedPtr<FJsonValue>& V : *Values)
		{
			const TSharedPtr<FJsonObject> M = V->AsObject();
			FZztEditorMenu Menu;
			Menu.Key = Str(M, TEXT("key"));
			Menu.Title = Str(M, TEXT("title"));
			if (const TArray<TSharedPtr<FJsonValue>>* Items = Arr(M, TEXT("items")))
			{
				for (const TSharedPtr<FJsonValue>& IV : *Items)
				{
					const TSharedPtr<FJsonObject> I = IV->AsObject();
					FZztEditorElementItem Item;
					Item.ElementId = Int(I, TEXT("elementId"));
					Item.Name = Str(I, TEXT("name"));
					Item.Shortcut = Str(I, TEXT("shortcut"));
					Item.Character = static_cast<uint8>(Int(I, TEXT("character")));
					Item.Color = static_cast<uint8>(Int(I, TEXT("color")));
					Item.CategoryName = Str(I, TEXT("categoryName"));
					Menu.Items.Add(Item);
				}
			}
			Out.Add(Menu);
		}
	}

	FString Write(const TSharedRef<FJsonObject>& Obj)
	{
		FString Out;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
			TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Obj, Writer);
		return Out;
	}

	TSharedRef<FJsonObject> Typed(const TCHAR* Type)
	{
		TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetStringField(TEXT("type"), Type);
		return Obj;
	}

	FString Chr(uint8 Code)
	{
		FString Out;
		Out.AppendChar(static_cast<TCHAR>(Code));
		return Out;
	}

	FString Trim(const FString& Text, int32 Width)
	{
		FString Out = Text.Left(Width);
		return Out.Len() < Width ? Out + FString::ChrN(Width - Out.Len(), TEXT(' ')) : Out;
	}

	FString PadEnd(const FString& Text, int32 Width)
	{
		return Text.Len() >= Width ? Text : Text + FString::ChrN(Width - Text.Len(), TEXT(' '));
	}

	const TCHAR* DosColors[16] = {
		TEXT("Black"), TEXT("Blue"), TEXT("Green"), TEXT("Cyan"), TEXT("Red"), TEXT("Purple"), TEXT("Brown"), TEXT("Gray"),
		TEXT("Dk Gray"), TEXT("Lt Blue"), TEXT("Lt Green"), TEXT("Lt Cyan"), TEXT("Lt Red"), TEXT("Lt Purple"), TEXT("Yellow"), TEXT("White"),
	};

	int32 ChoiceOffset(const TArray<FString>& Choices, int32 Selected)
	{
		int32 Offset = 0;
		for (int32 I = 0; I < Selected && I < Choices.Num(); ++I)
		{
			Offset += Choices[I].Len() + 1;
		}
		return Offset;
	}

	void DrawChoice(FZztTextScreen& S, int32 Y, const FString& Prompt, const TArray<FString>& Choices, int32 Selected, bool bActive)
	{
		S.SidebarClearLine(Y);
		S.SidebarClearLine(Y + 1);
		S.SidebarClearLine(Y + 2);
		S.Write(63, Y, bActive ? 0x1F : 0x1E, Prompt);
		S.Write(63, Y + 2, 0x1E, FString::Join(Choices, TEXT(" ")));
		S.Write(63 + ChoiceOffset(Choices, Selected), Y + 1, bActive ? 0x9F : 0x1F, Chr(0x1F));
	}

	void DrawSlider(FZztTextScreen& S, int32 Y, const FString& Prompt, int32 Value, bool bActive, const FString& StartChar, const FString& EndChar)
	{
		S.SidebarClearLine(Y);
		S.SidebarClearLine(Y + 1);
		S.SidebarClearLine(Y + 2);
		S.Write(63, Y, bActive ? 0x1F : 0x1E, Prompt);
		S.Write(63, Y + 2, 0x1E, StartChar + TEXT("....:....") + EndChar);
		S.Write(64 + FMath::Clamp(Value, 0, 8), Y + 1, bActive ? 0x9F : 0x1F, Chr(0x1F));
	}

	void DrawCharacter(FZztTextScreen& S, int32 Y, const FString& Prompt, int32 Value, bool bActive)
	{
		S.SidebarClearLine(Y);
		S.SidebarClearLine(Y + 1);
		S.SidebarClearLine(Y + 2);
		S.Write(63, Y, bActive ? 0x1F : 0x1E, Prompt);
		S.Write(68, Y + 1, bActive ? 0x9F : 0x1F, Chr(0x1F));
		FString Text;
		for (int32 I = Value - 4; I <= Value + 4; ++I)
		{
			Text.AppendChar(static_cast<TCHAR>((I + 0x100) % 0x100));
		}
		S.Write(63, Y + 2, 0x1E, Text);
	}

	void DrawStatPrompt(FZztTextScreen& S, const FZztStatPrompt& Prompt, const FZztEditorProperties* Properties)
	{
		for (int32 Y = 0; Y < 25; ++Y)
		{
			S.SidebarClearLine(Y);
		}
		S.Write(64, 6, 0x1E, Prompt.CategoryName);
		S.Write(64, 7, 0x1F, Prompt.ElementName);
		int32 Y = 9;
		for (int32 Index = 0; Index < Prompt.Items.Num(); ++Index)
		{
			const FZztStatPromptItem& Item = Prompt.Items[Index];
			const bool bActive = Index == Prompt.Active;
			switch (Item.Kind)
			{
			case EZztStatItemKind::Slider:
				DrawSlider(S, Y, Item.Label, Item.Value, bActive, Item.StartChar, Item.EndChar);
				Y += 4;
				break;
			case EZztStatItemKind::Character:
				DrawCharacter(S, Y, Item.Label, Item.Value, bActive);
				Y += 4;
				break;
			case EZztStatItemKind::Choice:
				DrawChoice(S, Y, Item.Label, Item.Choices, Item.Selected, bActive);
				Y += 4;
				break;
			case EZztStatItemKind::Board:
			{
				S.SidebarClearLine(Y);
				const FString Name = Properties ? ZztEditor::BoardName(*Properties, Item.Value) : FString(TEXT("None"));
				S.Write(63, Y, 0x1F, (FString(TEXT("Room: ")) + Trim(Name, 10)).Left(17));
				Y += 4;
				break;
			}
			case EZztStatItemKind::Program:
				break;
			}
		}
	}

	// The collaborator legend may use sidebar rows 3-20, as the picker does.
	constexpr int32 PresenceRowLast = 20;

	int32 PaintPresenceRows(FZztTextScreen& S, const TArray<ZztEditor::FLegendEntry>& Here,
		const TArray<ZztEditor::FLegendEntry>& Elsewhere, int32 LastRow)
	{
		for (int32 Y = 3; Y <= PresenceRowLast; ++Y)
		{
			S.SidebarClearLine(Y);
		}
		S.Write(62, 3, 0x70, TEXT("  Who's here   "));
		int32 Y = 5;
		int32 Rendered = 0;
		auto Section = [&](const TCHAR* Title, const TArray<ZztEditor::FLegendEntry>& Entries)
		{
			// A header with no room for an entry under it would read as an
			// empty section rather than as an overflow.
			if (Entries.Num() == 0 || Y >= LastRow)
			{
				return;
			}
			S.Write(62, Y, 0x1E, Title);
			++Y;
			for (const ZztEditor::FLegendEntry& Entry : Entries)
			{
				if (Y > LastRow)
				{
					return;
				}
				const uint8 Color = ZztEditor::MenuGlyphColor(Entry.Color);
				S.Write(62, Y, Color, Chr(ZztEditor::CursorChar));
				S.Write(64, Y, Color, (Entry.bSelf ? Entry.Name + TEXT(" (you)") : Entry.Name).Left(15));
				++Rendered;
				++Y;
			}
		};
		Section(TEXT("On this board:"), Here);
		if (Elsewhere.Num() > 0 && Y < LastRow)
		{
			++Y;
			Section(TEXT("On other boards:"), Elsewhere);
		}
		return Rendered;
	}

	FString PascalCopy(const FString& S, int32 Index, int32 Count)
	{
		if (Index < 1)
		{
			Index = 1;
		}
		if (Count < 0 || Count > S.Len() - Index + 1)
		{
			Count = S.Len() - Index + 1;
		}
		return Count <= 0 ? FString() : S.Mid(Index - 1, Count);
	}
}

bool ZztEditor::ParseMessage(const FString& Json, FZztEditorMessage& Out)
{
	TSharedPtr<FJsonObject> Obj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid())
	{
		return false;
	}
	if (!Obj->TryGetStringField(TEXT("type"), Out.Type) || !Out.Type.StartsWith(TEXT("editor")))
	{
		return false;
	}
	Out.MemberId = Str(Obj, TEXT("memberId"));
	Out.bReadOnly = Bool(Obj, TEXT("readOnly"));
	Out.bHasBoardId = Obj->HasField(TEXT("boardId"));
	Out.BoardId = Int(Obj, TEXT("boardId"));
	if (const TArray<TSharedPtr<FJsonValue>>* Screen = Arr(Obj, TEXT("screen")))
	{
		Out.bHasScreen = true;
		ParseCells(Screen, Out.Cells);
	}
	else if (const TArray<TSharedPtr<FJsonValue>>* Cells = Arr(Obj, TEXT("cells")))
	{
		ParseCells(Cells, Out.Cells);
	}
	if (const TSharedPtr<FJsonObject> Inspect = ObjField(Obj, TEXT("inspect")))
	{
		Out.bHasInspect = true;
		Out.Inspect = ParseInspect(Inspect);
	}
	if (const TSharedPtr<FJsonObject> Properties = ObjField(Obj, TEXT("properties")))
	{
		Out.bHasProperties = true;
		Out.Properties = ParseProperties(Properties);
	}
	if (const TArray<TSharedPtr<FJsonValue>>* Menus = Arr(Obj, TEXT("menus")))
	{
		Out.bHasMenus = true;
		ParseMenus(Menus, Out.Menus);
	}
	if (const TArray<TSharedPtr<FJsonValue>>* Presence = Arr(Obj, TEXT("presence")))
	{
		Out.bHasPresence = true;
		ParsePresence(Presence, Out.Presence);
	}
	else if (const TArray<TSharedPtr<FJsonValue>>* Members = Arr(Obj, TEXT("members")))
	{
		Out.bHasPresence = true;
		ParsePresence(Members, Out.Presence);
	}
	Out.ResumeToken = Str(Obj, TEXT("resumeToken"));
	Out.Lease.Op = Str(Obj, TEXT("op"));
	Out.Lease.Kind = Str(Obj, TEXT("kind"));
	Out.Lease.BoardId = Int(Obj, TEXT("boardId"));
	Out.Lease.StatId = Obj->HasField(TEXT("statId")) ? Int(Obj, TEXT("statId")) : -1;
	Out.Lease.HolderId = Str(Obj, TEXT("holderId"));
	Out.Lease.HolderName = Str(Obj, TEXT("holderName"));
	Out.Lease.Error = Str(Obj, TEXT("error"));
	Out.StatId = Int(Obj, TEXT("statId"));
	Out.Prompt = Str(Obj, TEXT("prompt"));
	if (const TArray<TSharedPtr<FJsonValue>>* Lines = Arr(Obj, TEXT("lines")))
	{
		for (const TSharedPtr<FJsonValue>& V : *Lines)
		{
			Out.Lines.Add(V->AsString());
		}
	}
	if (const TArray<TSharedPtr<FJsonValue>>* Labels = Arr(Obj, TEXT("labels")))
	{
		for (const TSharedPtr<FJsonValue>& V : *Labels)
		{
			const TSharedPtr<FJsonObject> L = V->AsObject();
			Out.Labels.Add({Str(L, TEXT("name")), Int(L, TEXT("line"))});
		}
	}
	if (const TArray<TSharedPtr<FJsonValue>>* Warnings = Arr(Obj, TEXT("warnings")))
	{
		for (const TSharedPtr<FJsonValue>& V : *Warnings)
		{
			const TSharedPtr<FJsonObject> W = V->AsObject();
			Out.Warnings.Add({Int(W, TEXT("line")), Str(W, TEXT("message"))});
		}
	}
	Out.Name = Str(Obj, TEXT("name"));
	Out.Data = Str(Obj, TEXT("data"));
	Out.World = Str(Obj, TEXT("world"));
	Out.Error = Str(Obj, TEXT("error"));
	return true;
}

FString ZztEditor::EnterMessage(const FString& World, const FString& Token)
{
	// resume.ts buildEditorEnterMessage: the token only when one is held.
	TSharedRef<FJsonObject> Obj = Typed(TEXT("editorEnter"));
	Obj->SetStringField(TEXT("world"), World);
	if (!Token.IsEmpty())
	{
		Obj->SetStringField(TEXT("resumeToken"), Token);
	}
	return Write(Obj);
}

FString ZztEditor::ExitMessage()
{
	return Write(Typed(TEXT("editorExit")));
}

FString ZztEditor::InspectMessage(int32 X, int32 Y)
{
	TSharedRef<FJsonObject> Obj = Typed(TEXT("editorInspect"));
	Obj->SetNumberField(TEXT("x"), X);
	Obj->SetNumberField(TEXT("y"), Y);
	return Write(Obj);
}

FString ZztEditor::EditMessage(const FString& Op, int32 X, int32 Y, const FZztEditorBrush& Brush, int32 Char)
{
	TSharedRef<FJsonObject> Obj = Typed(TEXT("editorEdit"));
	Obj->SetStringField(TEXT("op"), Op);
	Obj->SetNumberField(TEXT("x"), X);
	Obj->SetNumberField(TEXT("y"), Y);
	Obj->SetNumberField(TEXT("element"), Brush.Element);
	Obj->SetNumberField(TEXT("color"), Brush.Color);
	Obj->SetBoolField(TEXT("copied"), Brush.bCopied);
	Obj->SetNumberField(TEXT("char"), Char);
	return Write(Obj);
}

FString ZztEditor::LeaseMessage(const FString& Op, const FZztEditorLease& Lease)
{
	TSharedRef<FJsonObject> Obj = Typed(TEXT("editorLease"));
	Obj->SetStringField(TEXT("op"), Op);
	Obj->SetStringField(TEXT("kind"), Lease.Kind);
	Obj->SetNumberField(TEXT("boardId"), Lease.BoardId);
	if (Lease.StatId >= 0)
	{
		Obj->SetNumberField(TEXT("statId"), Lease.StatId);
	}
	return Write(Obj);
}

FString ZztEditor::StatMessage(int32 StatId, const FString& Field, int32 Value)
{
	TSharedRef<FJsonObject> Obj = Typed(TEXT("editorStat"));
	Obj->SetNumberField(TEXT("statId"), StatId);
	Obj->SetStringField(TEXT("field"), Field);
	Obj->SetNumberField(TEXT("value"), Value);
	return Write(Obj);
}

FString ZztEditor::ProgramMessage(int32 StatId)
{
	TSharedRef<FJsonObject> Obj = Typed(TEXT("editorProgram"));
	Obj->SetNumberField(TEXT("statId"), StatId);
	return Write(Obj);
}

FString ZztEditor::ProgramSaveMessage(int32 StatId, const TArray<FString>& Lines)
{
	TSharedRef<FJsonObject> Obj = Typed(TEXT("editorProgramSave"));
	Obj->SetNumberField(TEXT("statId"), StatId);
	TArray<TSharedPtr<FJsonValue>> Values;
	for (const FString& Line : Lines)
	{
		Values.Add(MakeShared<FJsonValueString>(Line));
	}
	Obj->SetArrayField(TEXT("lines"), Values);
	return Write(Obj);
}

FString ZztEditor::PropertyMessage(const FString& Field, const FString* Text, const int32* Value, const bool* BoolValue, const int32* Exit)
{
	TSharedRef<FJsonObject> Obj = Typed(TEXT("editorProperty"));
	Obj->SetStringField(TEXT("field"), Field);
	if (Text)
	{
		Obj->SetStringField(TEXT("text"), *Text);
	}
	if (Value)
	{
		Obj->SetNumberField(TEXT("value"), *Value);
	}
	if (BoolValue)
	{
		Obj->SetBoolField(TEXT("bool"), *BoolValue);
	}
	if (Exit)
	{
		Obj->SetNumberField(TEXT("exit"), *Exit);
	}
	return Write(Obj);
}

FString ZztEditor::BoardMessage(const FString& Op, const FString& Name, int32 BoardId, const FString& Data)
{
	TSharedRef<FJsonObject> Obj = Typed(TEXT("editorBoard"));
	Obj->SetStringField(TEXT("op"), Op);
	if (!Name.IsEmpty())
	{
		Obj->SetStringField(TEXT("name"), Name);
	}
	if (BoardId >= 0)
	{
		Obj->SetNumberField(TEXT("boardId"), BoardId);
	}
	if (!Data.IsEmpty())
	{
		Obj->SetStringField(TEXT("data"), Data);
	}
	return Write(Obj);
}

FString ZztEditor::WorldMessage(const FString& Op, const FString& Name, const FString& Data, const FString& AccountId)
{
	TSharedRef<FJsonObject> Obj = Typed(TEXT("editorWorld"));
	Obj->SetStringField(TEXT("op"), Op);
	if (!Name.IsEmpty())
	{
		Obj->SetStringField(TEXT("name"), Name);
	}
	if (!Data.IsEmpty())
	{
		Obj->SetStringField(TEXT("data"), Data);
	}
	if (!AccountId.IsEmpty())
	{
		Obj->SetStringField(TEXT("accountId"), AccountId);
	}
	return Write(Obj);
}

FString ZztEditor::TestPlayMessage()
{
	return Write(Typed(TEXT("editorTestPlay")));
}

bool ZztEditor::CursorShown(int32 Blink)
{
	return ((Blink % BlinkPhases) + BlinkPhases) % BlinkPhases != 0;
}

uint8 ZztEditor::TextRenderColor(uint8 BrushColor)
{
	const int32 Fg = FMath::Clamp(BrushColor & 0x0F, 9, 15);
	if (Fg == 15)
	{
		return 0x0F;
	}
	return static_cast<uint8>(((Fg - 9 + 1) << 4) + 0x0F);
}

uint8 ZztEditor::MenuGlyphColor(uint8 Color)
{
	if ((Color & 0x70) == 0)
	{
		return static_cast<uint8>((Color & 0x0F) + 0x10);
	}
	return Color;
}

FString ZztEditor::BoardName(const FZztEditorProperties& Properties, int32 Id)
{
	if (Id == 0)
	{
		return TEXT("None");
	}
	for (const FZztEditorBoardOption& Board : Properties.Boards)
	{
		if (Board.Id == Id)
		{
			return Board.Name;
		}
	}
	return TEXT("None");
}

TArray<FString> ZztEditor::BoardEntries(const FZztEditorProperties& Properties, bool bTitleScreenIsNone)
{
	TArray<FString> Out;
	for (const FZztEditorBoardOption& Board : Properties.Boards)
	{
		Out.Add(FString::Printf(TEXT("%d: %s"), Board.Id, (bTitleScreenIsNone && Board.Id == 0) ? TEXT("None") : *Board.Name));
	}
	return Out;
}

FString ZztEditor::StatCategoryName(const TArray<FZztEditorMenu>& Menus, const FZztEditorInspect& Inspect)
{
	for (const FZztEditorMenu& Menu : Menus)
	{
		FString Category;
		for (const FZztEditorElementItem& Item : Menu.Items)
		{
			if (!Item.CategoryName.IsEmpty())
			{
				Category = Item.CategoryName;
			}
			if (Item.ElementId == Inspect.ElementId)
			{
				return Category;
			}
		}
	}
	return FString();
}

FZztStatPrompt ZztEditor::BuildStatPrompt(const TArray<FZztEditorMenu>& Menus, const FZztEditorInspect& Inspect)
{
	// main.ts openEditorStatSettings.
	auto SplitSlider = [](const FString& Prompt, FZztStatPromptItem& Item)
	{
		// "Intelligence?;19" style prompts name the slider's two ends.
		if (Prompt.Len() >= 3 && Prompt[Prompt.Len() - 3] == TEXT(';'))
		{
			Item.Label = Prompt.Left(Prompt.Len() - 3);
			Item.StartChar = Prompt.Mid(Prompt.Len() - 2, 1);
			Item.EndChar = Prompt.Right(1);
		}
		else
		{
			Item.Label = Prompt;
		}
	};
	FZztStatPrompt Out;
	Out.CategoryName = StatCategoryName(Menus, Inspect);
	Out.ElementName = Inspect.Element;
	if (!Inspect.Param1Name.IsEmpty())
	{
		FZztStatPromptItem Item;
		Item.Field = TEXT("p1");
		SplitSlider(Inspect.Param1Name, Item);
		Item.Kind = Inspect.ParamTextName.IsEmpty() ? EZztStatItemKind::Slider : EZztStatItemKind::Character;
		Item.Value = Inspect.P1;
		Out.Items.Add(Item);
	}
	if (!Inspect.ParamTextName.IsEmpty())
	{
		FZztStatPromptItem Item;
		Item.Kind = EZztStatItemKind::Program;
		Item.StatId = Inspect.StatId;
		Out.Items.Add(Item);
	}
	if (!Inspect.Param2Name.IsEmpty())
	{
		FZztStatPromptItem Item;
		Item.Field = TEXT("p2");
		SplitSlider(Inspect.Param2Name, Item);
		Item.Value = Inspect.P2 & 0x7F;
		Out.Items.Add(Item);
	}
	if (!Inspect.ParamBulletTypeName.IsEmpty())
	{
		FZztStatPromptItem Item;
		Item.Kind = EZztStatItemKind::Choice;
		Item.Field = TEXT("bulletType");
		Item.Label = Inspect.ParamBulletTypeName;
		Item.Choices = {TEXT("Bullets"), TEXT("Stars")};
		Item.Values = {0, 1};
		Item.Selected = (Inspect.P2 & 0x80) == 0 ? 0 : 1;
		Out.Items.Add(Item);
	}
	if (!Inspect.ParamDirName.IsEmpty())
	{
		FZztStatPromptItem Item;
		Item.Kind = EZztStatItemKind::Choice;
		Item.Field = TEXT("direction");
		Item.Label = Inspect.ParamDirName;
		Item.Choices = {Chr(0x18), Chr(0x19), Chr(0x1B), Chr(0x1A)};
		Item.Values = {0, 1, 2, 3};
		Item.Selected = Inspect.StepY == -1 ? 0 : Inspect.StepY == 1 ? 1 : Inspect.StepX == -1 ? 2 : 3;
		Out.Items.Add(Item);
	}
	if (!Inspect.ParamBoardName.IsEmpty())
	{
		FZztStatPromptItem Item;
		Item.Kind = EZztStatItemKind::Board;
		Item.Label = Inspect.ParamBoardName;
		Item.Value = Inspect.P3;
		Out.Items.Add(Item);
	}
	return Out;
}

void ZztEditor::PresenceLegend(const TArray<FZztEditorPresence>& Presence, const FString& SelfId, int32 BoardId,
	TArray<FLegendEntry>& OutHere, TArray<FLegendEntry>& OutElsewhere)
{
	OutHere.Reset();
	OutElsewhere.Reset();
	bool bHaveSelf = false;
	FLegendEntry Self;
	for (const FZztEditorPresence& Member : Presence)
	{
		if (Member.Id == SelfId)
		{
			// The local cursor is always drawn white, whatever colour the
			// session gave this member.
			Self = {Member.Name, CursorColor, true};
			bHaveSelf = true;
			continue;
		}
		const FLegendEntry Entry{Member.Name, Member.Color, false};
		const bool bVisible = BoardId < 0 || Member.BoardId < 0 || Member.BoardId == BoardId;
		(bVisible ? OutHere : OutElsewhere).Add(Entry);
	}
	// The server builds presence from a map, so its order shuffles; sorted,
	// the list holds still under the reader.
	auto ByName = [](const FLegendEntry& A, const FLegendEntry& B) { return A.Name.Compare(B.Name, ESearchCase::CaseSensitive) < 0; };
	OutHere.StableSort(ByName);
	OutElsewhere.StableSort(ByName);
	if (bHaveSelf)
	{
		OutHere.Insert(Self, 0);
	}
}

void ZztEditor::DrawSidebar(FZztTextScreen& S, const FZztEditorInspect& Inspect, const FZztEditorBrush& Brush,
	bool bDrawing, bool bTextMode, const FSidebarOverlays& Overlays)
{
	for (int32 Y = 0; Y < 25; ++Y)
	{
		S.SidebarClearLine(Y);
	}
	if (Overlays.StatPrompt)
	{
		DrawStatPrompt(S, *Overlays.StatPrompt, Overlays.Properties);
		return;
	}
	// EditorDrawSidebar (EDITOR.PAS:89-186), with zztmmo's S World, T
	// Transfer and W Who's here rows.
	S.Write(61, 0, 0x1F, TEXT("     - - - -       "));
	S.Write(62, 1, 0x70, TEXT("  ZZT Editor   "));
	S.Write(61, 2, 0x1F, TEXT("     - - - -       "));
	S.Write(61, 4, 0x70, TEXT(" S "));
	S.Write(64, 4, 0x1F, TEXT(" World"));
	S.Write(70, 4, 0x70, TEXT(" H "));
	S.Write(73, 4, 0x1E, TEXT(" Help"));
	S.Write(61, 5, 0x30, TEXT(" T "));
	S.Write(64, 5, 0x1F, TEXT(" Transf"));
	S.Write(70, 5, 0x30, TEXT(" Q "));
	S.Write(73, 5, 0x1F, TEXT(" Quit"));
	S.Write(61, 7, 0x70, TEXT(" B "));
	S.Write(65, 7, 0x1F, TEXT(" Switch boards"));
	S.Write(61, 8, 0x30, TEXT(" I "));
	S.Write(65, 8, 0x1F, TEXT(" Board Info"));
	S.Write(61, 9, 0x70, TEXT(" W "));
	S.Write(65, 9, 0x1F, TEXT(" Who's here"));
	S.Write(61, 10, 0x70, TEXT("  f1   "));
	S.Write(68, 10, 0x1F, TEXT(" Item"));
	S.Write(61, 11, 0x30, TEXT("  f2   "));
	S.Write(68, 11, 0x1F, TEXT(" Creature"));
	S.Write(61, 12, 0x70, TEXT("  f3   "));
	S.Write(68, 12, 0x1F, TEXT(" Terrain"));
	S.Write(61, 13, 0x30, TEXT("  f4   "));
	S.Write(68, 13, 0x1F, TEXT(" Enter text"));
	S.Write(61, 15, 0x70, TEXT(" Space "));
	S.Write(68, 15, 0x1F, Inspect.bHasStat ? TEXT(" Edit stat") : TEXT(" Plot"));
	S.Write(61, 16, 0x30, TEXT("  Tab  "));
	S.Write(68, 16, 0x1F, TEXT(" Draw mode"));
	S.Write(61, 18, 0x70, TEXT(" P "));
	S.Write(64, 18, 0x1F, TEXT(" Pattern"));
	S.Write(61, 19, 0x30, TEXT(" C "));
	S.Write(64, 19, 0x1F, TEXT(" Color:"));
	S.Write(72, 19, 0x1E, Trim(DosColors[Brush.Color & 0x0F], 8));

	S.Write(61, 20, 0x1E, PadEnd(FString::Printf(TEXT(" Pos: %d,%d"), Inspect.X, Inspect.Y), 19));
	S.Write(61, 23, 0x1F, TEXT(" ") + Trim(Inspect.Element, 17));
	if (Inspect.bHasStat)
	{
		const FString Stat = FString::Printf(TEXT(" %d,%d Stat %d: %d/%d/%d"), Inspect.X, Inspect.Y, FMath::Max(0, Inspect.StatId), Inspect.P1, Inspect.P2, Inspect.P3);
		S.Write(61, 20, 0x1E, PadEnd(Stat.Left(19), 19));
	}

	// The colour swatches 9..15, the five patterns and the copied-tile slot,
	// with the two selector arrows on the row above (EDITOR.PAS:169-186).
	for (int32 Color = 9; Color <= 15; ++Color)
	{
		S.Set(61 + Color, 22, 0xDB, static_cast<uint8>(Color));
	}
	const uint8 PatternChars[5] = {0xDB, 0xB2, 0xB1, 0x20, 0xCE};
	const int32 Patterns[5] = {21, 22, 23, 0, 31};
	for (int32 I = 0; I < 5; ++I)
	{
		S.Set(62 + I, 22, PatternChars[I], 0x0F);
	}
	if (Brush.bCopied)
	{
		S.Set(67, 22, Brush.Character, Brush.Color);
		S.Set(67, 21, 0x1F, 0x1F);
	}
	else
	{
		for (int32 I = 0; I < 5; ++I)
		{
			if (Patterns[I] == Brush.Element)
			{
				S.Set(62 + I, 21, 0x1F, 0x1F);
				break;
			}
		}
	}
	S.Set(61 + (Brush.Color & 0x0F), 21, 0x1F, 0x1F);

	// EDITOR.PAS:174-181: text entry and drawing on both blink.
	const TCHAR* ModeText = bTextMode ? TEXT("Text entry ") : bDrawing ? TEXT("Drawing on ") : TEXT("Drawing off");
	S.Write(61, 24, 0x1F, TEXT(" Mode:"));
	S.Write(68, 24, (bTextMode || bDrawing) ? 0x9E : 0x1E, ModeText);

	// The F1/F2/F3 picker over rows 3-20 (EDITOR.PAS:808-842).
	if (Overlays.CategoryMenu)
	{
		for (int32 Y = 3; Y <= 20; ++Y)
		{
			S.SidebarClearLine(Y);
		}
		int32 I = 3;
		for (const FZztEditorElementItem& Item : Overlays.CategoryMenu->Items)
		{
			if (I > 24)
			{
				break;
			}
			if (!Item.CategoryName.IsEmpty())
			{
				++I;
				S.Write(65, I, 0x1E, Item.CategoryName);
				++I;
			}
			const uint8 Badge = static_cast<uint8>(((I % 2) << 6) + 0x30);
			S.Write(61, I, Badge, TEXT(" ") + Item.Shortcut + TEXT(" "));
			S.Write(65, I, 0x1F, Item.Name);
			S.Set(78, I, Item.Character, MenuGlyphColor(Item.Color));
			++I;
		}
	}

	if (Overlays.bPresence && !Overlays.CategoryMenu && Overlays.Presence)
	{
		TArray<FLegendEntry> Here;
		TArray<FLegendEntry> Elsewhere;
		PresenceLegend(*Overlays.Presence, Overlays.SelfId, Overlays.BoardId, Here, Elsewhere);
		const int32 Total = Here.Num() + Elsewhere.Num();
		int32 Rendered = PaintPresenceRows(S, Here, Elsewhere, PresenceRowLast);
		if (Rendered < Total)
		{
			// A full session must not read as a short one: the last row
			// counts the members that did not fit.
			Rendered = PaintPresenceRows(S, Here, Elsewhere, PresenceRowLast - 1);
			S.Write(62, PresenceRowLast, 0x1E, FString::Printf(TEXT("+%d more"), Total - Rendered).Left(17));
		}
	}

	if (Overlays.ActionMenu)
	{
		TArray<FString> Labels;
		for (const FZztSidebarMenuItem& Item : Overlays.ActionMenu->Items)
		{
			Labels.Add(Item.Label);
		}
		DrawChoice(S, 3, Overlays.ActionMenu->Title, Labels, Overlays.ActionMenu->Selected, true);
	}
}

void ZztEditor::DrawBoard(FZztTextScreen& S, const TArray<FZztCell>& Board, int32 Blink, int32 CursorX, int32 CursorY,
	const TArray<FZztEditorPresence>& Presence, const FString& SelfId, int32 BoardId)
{
	for (int32 Y = 0; Y < Rows; ++Y)
	{
		for (int32 X = 0; X < BoardCols; ++X)
		{
			const int32 Index = Y * BoardCols + X;
			if (Board.IsValidIndex(Index))
			{
				S.Set(X, Y, Board[Index].Ch, Board[Index].Color);
			}
			else
			{
				S.Set(X, Y, ' ', 0x1F);
			}
		}
	}
	// editor_cursor.ts editorCursorOverlay: on the tile phase nothing is
	// drawn, so whatever is under a cursor shows through.
	if (!CursorShown(Blink))
	{
		return;
	}
	S.Set(CursorX - 1, CursorY - 1, CursorChar, CursorColor);
	for (const FZztEditorPresence& Member : Presence)
	{
		if (Member.Id == SelfId)
		{
			continue;
		}
		if (BoardId >= 0 && Member.BoardId >= 0 && Member.BoardId != BoardId)
		{
			continue;
		}
		const int32 X = Member.X - 1;
		const int32 Y = Member.Y - 1;
		if (X < 0 || X >= BoardCols || Y < 0 || Y >= Rows)
		{
			continue;
		}
		S.Set(X, Y, CursorChar, Member.Color);
	}
}

FZztProgramEditor::EResult FZztProgramEditor::Key(const FKey& Pressed, bool bCtrl)
{
	if (Lines.Num() == 0)
	{
		Lines.Add(FString());
	}
	auto Line = [this]() -> FString& { return Lines[LinePos - 1]; };
	CharPos = FMath::Min(FMath::Max(1, CharPos), Line().Len() + 1);
	int32 NewLinePos = LinePos;

	auto DeleteCurrLine = [&]()
	{
		if (Lines.Num() > 1)
		{
			Lines.RemoveAt(LinePos - 1);
			if (LinePos > Lines.Num())
			{
				NewLinePos = Lines.Num();
			}
		}
		else
		{
			Lines[0].Reset();
		}
	};

	if (Pressed == EKeys::Escape)
	{
		return EResult::Close;
	}
	if (Pressed == EKeys::Up)
	{
		NewLinePos = LinePos - 1;
	}
	else if (Pressed == EKeys::Down)
	{
		NewLinePos = LinePos + 1;
	}
	else if (Pressed == EKeys::PageUp)
	{
		NewLinePos = LinePos - Page;
	}
	else if (Pressed == EKeys::PageDown)
	{
		NewLinePos = LinePos + Page;
	}
	else if (Pressed == EKeys::Right)
	{
		++CharPos;
		if (CharPos > Line().Len() + 1)
		{
			CharPos = 1;
			NewLinePos = LinePos + 1;
		}
	}
	else if (Pressed == EKeys::Left)
	{
		--CharPos;
		if (CharPos < 1)
		{
			CharPos = WindowWidth;
			NewLinePos = LinePos - 1;
		}
	}
	else if (Pressed == EKeys::Enter)
	{
		if (Lines.Num() < MaxLines)
		{
			const FString Rest = PascalCopy(Line(), CharPos, Line().Len() - CharPos + 1);
			Line() = PascalCopy(Line(), 1, CharPos - 1);
			Lines.Insert(Rest, LinePos);
			NewLinePos = LinePos + 1;
			CharPos = 1;
		}
	}
	else if (Pressed == EKeys::BackSpace)
	{
		if (CharPos > 1)
		{
			Line() = PascalCopy(Line(), 1, CharPos - 2) + PascalCopy(Line(), CharPos, Line().Len() - CharPos + 1);
			--CharPos;
		}
		else if (Line().Len() == 0)
		{
			DeleteCurrLine();
			NewLinePos = LinePos - 1;
			CharPos = WindowWidth;
		}
	}
	else if (Pressed == EKeys::Insert)
	{
		bInsertMode = !bInsertMode;
	}
	else if (Pressed == EKeys::Delete)
	{
		Line() = PascalCopy(Line(), 1, CharPos - 1) + PascalCopy(Line(), CharPos + 1, Line().Len() - CharPos);
	}
	else if (bCtrl && Pressed == EKeys::Y)
	{
		DeleteCurrLine();
	}
	else
	{
		return EResult::Ignore;
	}
	LinePos = FMath::Clamp(NewLinePos, 1, Lines.Num());
	return EResult::Redraw;
}

FZztProgramEditor::EResult FZztProgramEditor::Char(TCHAR Ch)
{
	if (Ch < TEXT(' ') || Ch >= 0x80)
	{
		return EResult::Ignore;
	}
	if (Lines.Num() == 0)
	{
		Lines.Add(FString());
	}
	FString& Line = Lines[LinePos - 1];
	CharPos = FMath::Min(FMath::Max(1, CharPos), Line.Len() + 1);
	if (CharPos >= CharMax)
	{
		return EResult::Ignore;
	}
	const FString Typed = FString::Chr(Ch);
	if (!bInsertMode)
	{
		Line = PascalCopy(Line, 1, CharPos - 1) + Typed + PascalCopy(Line, CharPos + 1, Line.Len() - CharPos);
		++CharPos;
	}
	else if (Line.Len() < LineMax)
	{
		Line = PascalCopy(Line, 1, CharPos - 1) + Typed + PascalCopy(Line, CharPos, Line.Len() - CharPos + 1);
		++CharPos;
	}
	return EResult::Redraw;
}

void FZztProgramEditor::Draw(FZztTextScreen& S) const
{
	constexpr int32 WindowX = 5;
	constexpr int32 WindowY = 3;
	S.DrawTextWindow(Title, Lines, LinePos, false, true);
	const FString Line = Lines.IsValidIndex(LinePos - 1) ? Lines[LinePos - 1] : FString();
	const int32 Pos = FMath::Min(FMath::Max(1, CharPos), Line.Len() + 1);
	const int32 CursorY = WindowY + WindowHeight / 2 + 1;
	S.Set(Pos + WindowX + 3, CursorY, Pos <= Line.Len() ? static_cast<uint8>(Line[Pos - 1] & 0xFF) : ' ', 0x70);

	// modal.ts renderProgramAidsPanel: the labels over the warnings, in the
	// free columns right of the window.
	constexpr int32 PanelX = WindowX + WindowWidth + 1;
	constexpr int32 PanelW = 80 - PanelX;
	auto Fit = [](const FString& Text) { return Text.Len() > PanelW ? Text.Left(PanelW) : PadEnd(Text, PanelW); };
	const int32 Bottom = WindowY + WindowHeight;
	for (int32 Y = WindowY; Y < Bottom; ++Y)
	{
		S.Write(PanelX, Y, 0x10, FString::ChrN(PanelW, TEXT(' ')));
	}
	int32 Y = WindowY;
	S.Write(PanelX, Y++, 0x1F, Fit(TEXT(" Labels")));
	if (Labels.Num() == 0)
	{
		S.Write(PanelX, Y++, 0x18, Fit(TEXT("  (none)")));
	}
	for (const FZztOopLabel& Label : Labels)
	{
		if (Y >= Bottom - 3)
		{
			break;
		}
		S.Write(PanelX, Y++, 0x1E, Fit(FString::Printf(TEXT("  %d: %s"), Label.Line + 1, *Label.Name)));
	}
	++Y;
	if (Y < Bottom)
	{
		S.Write(PanelX, Y++, Warnings.Num() > 0 ? 0x1C : 0x1F, Fit(TEXT(" Warnings")));
	}
	if (Warnings.Num() == 0 && Y < Bottom)
	{
		S.Write(PanelX, Y++, 0x18, Fit(TEXT("  (none)")));
	}
	for (const FZztOopWarning& Warning : Warnings)
	{
		if (Y >= Bottom)
		{
			break;
		}
		S.Write(PanelX, Y++, 0x1C, Fit(FString::Printf(TEXT("  L%d %s"), Warning.Line + 1, *Warning.Message)));
	}
}
