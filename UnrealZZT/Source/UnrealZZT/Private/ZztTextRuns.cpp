#include "ZztTextRuns.h"

#include "ZztBoardModel.h"

namespace
{
	constexpr int32 MessageRow = 24;

	bool Printable(uint8 Ch)
	{
		return Ch >= 0x20 && Ch <= 0x7E;
	}

	bool HasLetter(const FString& Text)
	{
		for (TCHAR C : Text)
		{
			if (FChar::IsAlnum(C) && C < 0x80)
			{
				return true;
			}
		}
		return false;
	}

	bool IsSignCell(const FZztCell& Cell)
	{
		const uint8 Fg = Cell.Color & 0x0F;
		const uint8 Bg = (Cell.Color >> 4) & 0x0F;
		return Fg == 0x0F && Bg != 0 && Printable(Cell.Ch);
	}

	bool IsMessageCell(const FZztCell& Cell)
	{
		const uint8 Fg = Cell.Color & 0x0F;
		const uint8 Bg = (Cell.Color >> 4) & 0x0F;
		return Fg >= 0x09 && Bg == 0 && Printable(Cell.Ch);
	}

	// Maximal horizontal runs of cells that pass Keep and share one attribute.
	TArray<FZztTextRun> Runs(const FZztBoardModel& Model, int32 Y, bool (*Keep)(const FZztCell&))
	{
		TArray<FZztTextRun> Out;
		int32 X = 0;
		while (X < ZztTextRuns::Cols)
		{
			const FZztCell& Start = Model.CellAt(X, Y);
			if (!Keep(Start))
			{
				++X;
				continue;
			}
			int32 End = X;
			while (End < ZztTextRuns::Cols && Keep(Model.CellAt(End, Y)) && Model.CellAt(End, Y).Color == Start.Color)
			{
				++End;
			}
			FZztTextRun& Run = Out.AddDefaulted_GetRef();
			Run.X = X;
			Run.Y = Y;
			Run.Color = Start.Color;
			for (int32 I = X; I < End; ++I)
			{
				Run.Cells.Add(Y * ZztTextRuns::Cols + I);
				Run.Text.AppendChar(static_cast<TCHAR>(Model.CellAt(I, Y).Ch));
			}
			X = End;
		}
		return Out;
	}

	// Single-letter runs stacked down one column in one colour, joined into
	// words (" B ", " A ", " N ", " K ").
	TArray<FZztTextRun> VerticalWords(const TArray<FZztTextRun>& Singles)
	{
		struct FSingle
		{
			const FZztTextRun* Run;
			int32 Col;
			FString Letter;
		};
		TMap<FString, TArray<FSingle>> ByColumn;
		TArray<FString> Order;
		for (const FZztTextRun& Run : Singles)
		{
			const FString Letter = Run.Text.TrimStartAndEnd();
			const int32 Col = Run.X + Run.Text.Find(Letter);
			const FString Key = FString::Printf(TEXT("%d:%d"), Col, Run.Color);
			if (!ByColumn.Contains(Key))
			{
				Order.Add(Key);
			}
			ByColumn.FindOrAdd(Key).Add({&Run, Col, Letter});
		}
		TArray<FZztTextRun> Out;
		for (const FString& Key : Order)
		{
			TArray<FSingle>& List = ByColumn[Key];
			List.StableSort([](const FSingle& A, const FSingle& B) { return A.Run->Y < B.Run->Y; });
			int32 I = 0;
			while (I < List.Num())
			{
				int32 J = I;
				while (J + 1 < List.Num() && List[J + 1].Run->Y == List[J].Run->Y + 1)
				{
					++J;
				}
				if (J == I)
				{
					Out.Add(*List[I].Run);
				}
				else
				{
					FZztTextRun& Chain = Out.AddDefaulted_GetRef();
					Chain.X = List[I].Col;
					Chain.Y = List[I].Run->Y;
					Chain.Color = List[I].Run->Color;
					for (int32 K = I; K <= J; ++K)
					{
						Chain.Text += List[K].Letter;
						Chain.Cells.Append(List[K].Run->Cells);
					}
				}
				I = J + 1;
			}
		}
		return Out;
	}

	void Bounds(const FZztTextRun& Run, int32& X0, int32& Y0, int32& X1, int32& Y1)
	{
		X0 = Y0 = MAX_int32;
		X1 = Y1 = MIN_int32;
		for (int32 I : Run.Cells)
		{
			const int32 X = I % ZztTextRuns::Cols;
			const int32 Y = I / ZztTextRuns::Cols;
			X0 = FMath::Min(X0, X);
			X1 = FMath::Max(X1, X);
			Y0 = FMath::Min(Y0, Y);
			Y1 = FMath::Max(Y1, Y);
		}
	}
}

FZztBoardText ZztTextRuns::BoardText(const FZztBoardModel& Model)
{
	FZztBoardText Out;
	TArray<FZztTextRun> Singles;
	for (int32 Y = 0; Y < 25; ++Y)
	{
		for (FZztTextRun& Run : Runs(Model, Y, IsSignCell))
		{
			const FString Trimmed = Run.Text.TrimStartAndEnd();
			if (Trimmed.IsEmpty())
			{
				continue;
			}
			// A lone punctuation mark may end a word written downwards
			// ("ZZT!"), so it is kept for chaining; alone it is not a sign.
			if (Trimmed.Len() == 1)
			{
				Singles.Add(Run);
			}
			else if (HasLetter(Trimmed))
			{
				Out.Signs.Add(Run);
			}
		}
	}
	for (FZztTextRun& Run : VerticalWords(Singles))
	{
		if (HasLetter(Run.Text))
		{
			Out.Signs.Add(Run);
		}
	}
	Out.Signs.StableSort([](const FZztTextRun& A, const FZztTextRun& B) { return A.Y != B.Y ? A.Y < B.Y : A.X < B.X; });
	for (FZztTextRun& Run : Runs(Model, MessageRow, IsMessageCell))
	{
		if (!HasLetter(Run.Text))
		{
			continue;
		}
		if (!Out.bHasMessage || Run.Text.Len() > Out.Message.Text.Len())
		{
			Out.Message = Run;
			Out.bHasMessage = true;
		}
	}
	return Out;
}

TArray<FZztSignGroup> ZztTextRuns::GroupSigns(const TArray<FZztTextRun>& Signs)
{
	const int32 N = Signs.Num();
	TArray<int32> Parent;
	TArray<int32> BX0, BY0, BX1, BY1;
	Parent.SetNum(N);
	BX0.SetNum(N);
	BY0.SetNum(N);
	BX1.SetNum(N);
	BY1.SetNum(N);
	for (int32 I = 0; I < N; ++I)
	{
		Parent[I] = I;
		Bounds(Signs[I], BX0[I], BY0[I], BX1[I], BY1[I]);
	}
	TFunction<int32(int32)> Find = [&](int32 I) -> int32 { return Parent[I] == I ? I : (Parent[I] = Find(Parent[I])); };
	for (int32 A = 0; A < N; ++A)
	{
		for (int32 B = A + 1; B < N; ++B)
		{
			if (Signs[A].Color != Signs[B].Color)
			{
				continue;
			}
			// Words on a sign are a space apart: two columns between vertical
			// words, one row between lines.
			const bool bTouch = BX0[A] <= BX1[B] + 2 && BX0[B] <= BX1[A] + 2 && BY0[A] <= BY1[B] + 1 && BY0[B] <= BY1[A] + 1;
			if (bTouch)
			{
				Parent[Find(A)] = Find(B);
			}
		}
	}
	TMap<int32, TArray<const FZztTextRun*>> Members;
	TArray<int32> Roots;
	for (int32 I = 0; I < N; ++I)
	{
		const int32 Root = Find(I);
		if (!Members.Contains(Root))
		{
			Roots.Add(Root);
		}
		Members.FindOrAdd(Root).Add(&Signs[I]);
	}
	TArray<FZztSignGroup> Out;
	for (int32 Root : Roots)
	{
		TArray<const FZztTextRun*>& List = Members[Root];
		List.StableSort([](const FZztTextRun& P, const FZztTextRun& Q) { return P.Y != Q.Y ? P.Y < Q.Y : P.X < Q.X; });
		FZztSignGroup& Group = Out.AddDefaulted_GetRef();
		Group.Color = List[0]->Color;
		int32 Row = -1;
		for (const FZztTextRun* Run : List)
		{
			const FString Text = Run->Text.TrimStartAndEnd();
			if (Run->Y == Row && Group.Lines.Num() > 0)
			{
				Group.Lines.Last() += TEXT(" ") + Text;
			}
			else
			{
				Group.Lines.Add(Text);
				Row = Run->Y;
			}
			Group.Cells.Append(Run->Cells);
		}
	}
	return Out;
}

const FZztSignGroup* ZztTextRuns::SignInRange(const TArray<FZztSignGroup>& Groups, int32 X, int32 Y, int32 Range)
{
	const FZztSignGroup* Best = nullptr;
	int32 BestDistance = MAX_int32;
	for (const FZztSignGroup& Group : Groups)
	{
		// signDistance: to the sign's nearest square, rows counting double.
		int32 D = MAX_int32;
		for (int32 I : Group.Cells)
		{
			D = FMath::Min(D, FMath::Abs(I % Cols - X) + FMath::Abs(I / Cols - Y) * 2);
		}
		if (D <= Range && D < BestDistance)
		{
			Best = &Group;
			BestDistance = D;
		}
	}
	return Best;
}
