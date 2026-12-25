// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "ftimer.h"
#include "ipxaddr.h"
#include "wsproto.h"
#include "_xmouse.h"
#include "audstrm.h"
#include "audsvc.h"
#include <cstdio>
#include <cstring>

#include <windows.h>
#include <stdio.h>
#include "win.h"

#if defined(YR_MODERN_BUILD) && defined(_WIN64)
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <new>
#include <optional>
#endif

#if defined(YR_MODERN_BUILD) && defined(_WIN64)

int IPXProtocol = 1;
extern int MessageLoopCount;

namespace {

enum class InputMode { Idle, Record, Play };
enum class InputKind : uint32_t { Message, Cursor };

// Local session.ipb version 2. Windows x64 is little-endian. All fields are
// 32 bits, and WindowIndex refers to a registration in the current run.
constexpr char InputFileHeader[] = { 'Y', 'R', 'I', 'P', 'B', '6', '4', 2 };

struct InputRecord {
	uint32_t Frame;
	uint32_t Counter;
	InputKind Kind;
	uint32_t WindowIndex; // 0 is reserved for cursor records.
	uint32_t WParamValue;
	uint32_t LParamBits;
	uint32_t Message;
	uint32_t Time;
	int32_t X;
	int32_t Y;
};

static_assert(sizeof(InputRecord) == 40);

// The mouse worker checks the mode. The game thread owns the file and window table.
std::atomic<InputMode> Mode = InputMode::Idle;
FILE * InputFile;
std::unique_ptr<HWND[]> InputWindows;
unsigned InputWindowCount;
std::optional<InputRecord> PendingInput;
std::optional<POINT> InputCursor;
short InputKeys[256];
FILE * PlaybackTrace;

}

void __fastcall FUN_0053E3C0(HWND window)
{
	if (!InputWindows || !window) return;

	HWND * first = InputWindows.get() + 1;
	HWND * end = InputWindows.get() + InputWindowCount;
	if (std::find(first, end, window) != end) return;

	HWND * slot = std::find(first, end, nullptr);
	if (slot != end) {
		*slot = window;
		if (PlaybackTrace) fprintf(PlaybackTrace, "window %d %d %d %d\n",
			MessageLoopCount, ::Frame, int(slot - InputWindows.get()), GetDlgCtrlID(window));
	}
}

void __fastcall FUN_0053E420(HWND window)
{
	if (!InputWindows || !window) return;

	HWND * end = InputWindows.get() + InputWindowCount;
	HWND * slot = std::find(InputWindows.get() + 1, end, window);
	if (slot != end) *slot = nullptr;
}

int __fastcall Audio_File_Init(int count, int /*size*/)
{
	if (count <= 0 || InputWindows) return 0;

	InputWindows.reset(new (std::nothrow) HWND[count]());
	if (!InputWindows) return 0;

	InputWindowCount = count;
	FUN_0053E3C0(MainWindow);
	return 1;
}

void __fastcall Audio_File_Close_Stream(void)
{
	Mode.store(InputMode::Idle, std::memory_order_relaxed);
	if (PlaybackTrace) {
		fclose(PlaybackTrace);
		PlaybackTrace = nullptr;
	}
	PendingInput.reset();
	InputCursor.reset();
	memset(InputKeys, 0, sizeof(InputKeys));
	if (InputFile) {
		fclose(InputFile);
		InputFile = nullptr;
	}
}

void __fastcall Audio_File_Shutdown(void)
{
	Audio_File_Close_Stream();
	InputWindows.reset();
	InputWindowCount = 0;
}

int __fastcall Audio_File_Record(char const * name)
{
	if (!InputWindows || InputFile) return 0;

	InputFile = fopen(name, "wb");
	if (!InputFile) return 0;
	if (fwrite(InputFileHeader, sizeof(InputFileHeader), 1, InputFile) != 1) {
		Audio_File_Close_Stream();
		return 0;
	}
	Mode.store(InputMode::Record, std::memory_order_relaxed);
	return 1;
}

int __fastcall Audio_File_Open_Stream(char const * name)
{
	if (!InputWindows || InputFile) return 0;

	InputFile = fopen(name, "rb");
	if (!InputFile) return 0;
	char header[sizeof(InputFileHeader)];
	if (fread(header, sizeof(header), 1, InputFile) != 1 ||
		memcmp(header, InputFileHeader, sizeof(header)) != 0) {
		Audio_File_Close_Stream();
		return 0;
	}
	// Opt-in diagnostics for local file playback. Never log live input,
	// message payloads or window text.
	if (const char * path = std::getenv("YR_X64_INPUT_TRACE"); path && *path)
		PlaybackTrace = fopen(path, "w");
	Mode.store(InputMode::Play, std::memory_order_relaxed);
	return 1;
}

void __fastcall StreamerThreadFlush(void)
{
	if (Mode.load(std::memory_order_relaxed) == InputMode::Record && fflush(InputFile) != 0) {
		Audio_File_Close_Stream();
	}
}

int __fastcall FUN_0053E720(void)
{
	return static_cast<int>(Mode.load(std::memory_order_relaxed));
}

namespace {

bool Replayable_Message(UINT message)
{
	// TranslateMessage can regenerate character messages during playback.
	// Capture them alongside key messages so the native copies can be ignored.
	switch (message) {
		case WM_KEYDOWN:
		case WM_KEYUP:
		case WM_SYSKEYDOWN:
		case WM_SYSKEYUP:
		case WM_CHAR:
		case WM_SYSCHAR:
		case WM_DEADCHAR:
		case WM_SYSDEADCHAR:
		case WM_MOUSEMOVE:
		case WM_LBUTTONDOWN:
		case WM_LBUTTONUP:
		case WM_LBUTTONDBLCLK:
		case WM_RBUTTONDOWN:
		case WM_RBUTTONUP:
		case WM_RBUTTONDBLCLK:
		case WM_MBUTTONDOWN:
		case WM_MBUTTONUP:
		case WM_MBUTTONDBLCLK:
		case WM_XBUTTONDOWN:
		case WM_XBUTTONUP:
		case WM_XBUTTONDBLCLK:
		case WM_MOUSEWHEEL:
		case WM_MOUSEHWHEEL:
			return true;
		default:
			return false;
	}
}

uint32_t Recordable_Window_Index(const MSG & msg)
{
	const auto detail = static_cast<uint32_t>(msg.lParam);
	if (!msg.hwnd || !Replayable_Message(msg.message) || msg.wParam > UINT32_MAX ||
		(msg.lParam != static_cast<LPARAM>(detail) && msg.lParam != static_cast<int32_t>(detail))) {
		return 0;
	}

	HWND * first = InputWindows.get();
	HWND * end = first + InputWindowCount;
	HWND * slot = std::find(first + 1, end, msg.hwnd);
	return slot == end ? 0 : static_cast<uint32_t>(slot - first);
}

void Write_Input(const InputRecord & record)
{
	if (fwrite(&record, sizeof(record), 1, InputFile) != 1) {
		Audio_File_Close_Stream();
	}
}

bool Valid_Input(const InputRecord & record)
{
	if (record.Kind == InputKind::Cursor) return record.WindowIndex == 0;
	return record.Kind == InputKind::Message && record.WindowIndex != 0 &&
		record.WindowIndex < InputWindowCount && Replayable_Message(record.Message);
}

bool Read_Input()
{
	if (PendingInput) return true;

	InputRecord record;
	if (fread(&record, sizeof(record), 1, InputFile) != 1 || !Valid_Input(record)) {
		Audio_File_Close_Stream();
		return false;
	}
	PendingInput = record;
	return true;
}

void Set_Input_Cursor(int x, int y)
{
	InputCursor = POINT{ x, y };
	if (MouseCursor) MouseCursor->Set_Mouse_Point(x, y);
}

void Record_Cursor()
{
	POINT point;
	if (!MouseCursor || !GetCursorPos(&point)) return;

	int x = point.x;
	int y = point.y;
	MouseCursor->Convert_Coordinate(x, y);
	if (InputCursor && InputCursor->x == x && InputCursor->y == y) return;

	Set_Input_Cursor(x, y);
	Write_Input({ static_cast<uint32_t>(::Frame), static_cast<uint32_t>(MessageLoopCount),
		InputKind::Cursor, 0, 0, 0, 0, 0, x, y });
}

bool Peek_Due_Input(MSG * msg, HWND window, UINT filter_min, UINT filter_max, UINT remove)
{
	while (Read_Input()) {
		const InputRecord & record = *PendingInput;
		if (record.Counter > static_cast<uint32_t>(MessageLoopCount)) return false;

		if (record.Kind == InputKind::Cursor) {
			Set_Input_Cursor(record.X, record.Y);
		} else if (HWND target = InputWindows[record.WindowIndex]) {
			if (window && target != window && !IsChild(window, target)) return false;
			if ((filter_min || filter_max) && (record.Message < filter_min || record.Message > filter_max)) return false;

			*msg = MSG{ target, record.Message, record.WParamValue, record.LParamBits,
				record.Time, { record.X, record.Y } };
			if (remove & PM_REMOVE) {
				if (PlaybackTrace) fprintf(PlaybackTrace, "event %d %d %u %u %u %d %d\n",
					MessageLoopCount, ::Frame, record.Counter, record.WindowIndex, record.Message,
					GetActiveWindow() == MainWindow, GetFocus() == MainWindow);
				PendingInput.reset();
			}
			return true;
		}
		PendingInput.reset();
	}
	return false;
}

int Peek_Playback_Message(MSG * msg, HWND window, UINT filter_min, UINT filter_max, UINT remove)
{
	// Check for EOF before touching the live queue.
	if (!Read_Input()) return 0;

	// Give the recorded input a turn even when live input keeps arriving.
	for (unsigned remaining = 32; remaining != 0 &&
		PeekMessageA(msg, window, filter_min, filter_max, remove & ~PM_REMOVE); --remaining) {
		if (Mode.load(std::memory_order_relaxed) != InputMode::Play) return 0;

		// Leave WM_QUIT in the native queue for the caller's original peek.
		if (msg->message == WM_QUIT) {
			Audio_File_Close_Stream();
			return 0;
		}

		if (msg->message == WM_KEYDOWN && msg->wParam == VK_ESCAPE) {
			PeekMessageA(msg, window, filter_min, filter_max, remove | PM_REMOVE);
			Audio_File_Close_Stream();
			return 0;
		}

		if (!Recordable_Window_Index(*msg)) {
			// The caller must dispatch live control messages. Paint and timer
			// messages yield to due input, as they can keep refilling the queue.
			if ((msg->message == WM_PAINT || msg->message == WM_TIMER) &&
				Peek_Due_Input(msg, window, filter_min, filter_max, remove)) return 1;
			return !(remove & PM_REMOVE) || PeekMessageA(msg, window, filter_min, filter_max, remove);
		}

		if (!PeekMessageA(msg, window, filter_min, filter_max, remove | PM_REMOVE)) break;
	}
	return Mode.load(std::memory_order_relaxed) == InputMode::Play &&
		Peek_Due_Input(msg, window, filter_min, filter_max, remove);
}

}

int __fastcall Peek_Windows_Message(MSG * msg, HWND window, unsigned int filter_min, unsigned int filter_max, unsigned int remove)
{
	if (Mode.load(std::memory_order_relaxed) == InputMode::Play) {
		int result = Peek_Playback_Message(msg, window, filter_min, filter_max, remove);
		if (result || Mode.load(std::memory_order_relaxed) == InputMode::Play) return result;
	}

	if (Mode.load(std::memory_order_relaxed) == InputMode::Record) Record_Cursor();

	int result = PeekMessageA(msg, window, filter_min, filter_max, remove);
	if (result && (remove & PM_REMOVE) && Mode.load(std::memory_order_relaxed) == InputMode::Record) {
		if (uint32_t index = Recordable_Window_Index(*msg)) {
			Write_Input({ static_cast<uint32_t>(::Frame), static_cast<uint32_t>(MessageLoopCount),
				InputKind::Message, index, static_cast<uint32_t>(msg->wParam),
				static_cast<uint32_t>(msg->lParam), msg->message, msg->time, msg->pt.x, msg->pt.y });
		}
	}
	return result;
}

int __fastcall Get_Windows_Message(MSG * msg, HWND window, unsigned int filter_min, unsigned int filter_max)
{
	// Escape can cancel playback between the caller's preview and removal.
	const bool playback = Mode.load(std::memory_order_relaxed) == InputMode::Play;
	int result;
	do {
		result = Peek_Windows_Message(msg, window, filter_min, filter_max, PM_REMOVE);
	} while (!result && !playback);
	return result && msg->message != WM_QUIT;
}

void __fastcall Audio_File_Get_Cursor(int * x, int * y)
{
	if (InputCursor) {
		*x = InputCursor->x;
		*y = InputCursor->y;
	}
}

void __fastcall Set_Key_State(int key, bool up)
{
	if (FUN_0053E720()) InputKeys[key & 0xff] = up ? 0 : -0x8000;
}

short __fastcall FUN_0053EC70(int key)
{
	if (!FUN_0053E720()) return GetKeyState(key);
	return InputKeys[key & 0xff];
}

short __fastcall FUN_0053EC90(int key)
{
	if (!FUN_0053E720()) return GetAsyncKeyState(key);
	return InputKeys[key & 0xff];
}

#else

// SYNTHETIC: GAMEMD 0x0053DDE0 SYMBOL
// _$E2

struct StreamerThreadData {
	volatile int Stop;
	volatile int Ticks;
	volatile int Done;
	int : 32;
	volatile __int64 Period;
	volatile int Flag;
	int : 32;
	AudioServiceInfo Timer;
};

void __fastcall Audio_File_Close_Stream(void);
void __fastcall StreamerThreadFlush(void);

int DAT_00AA0374;
CRITICAL_SECTION DAT_00AA0418;
int DAT_00AA0444;
int DAT_00AA0448;
int * DAT_00AA044C;
int DAT_00AA0450;
STM_STREAM * DAT_00AA045C;
STM_ACCESS * DAT_00AA0460;
STM_ACCESS * DAT_00AA0464;
FILE * DAT_00AA0468;
int DAT_00AA046C;
int DAT_00AA0470;
int DAT_00AA0474;
CRITICAL_SECTION DAT_00AA0400;
int DAT_00AA0434;
int DAT_00AA0438;
short DAT_00AA0168[256];
int IPXProtocol = 1;
extern int MessageLoopCount;
int DAT_00AA043C;
int DAT_00AA0440;
int DAT_00AA0478;
int DAT_00AA0368;
unsigned int DAT_00AA036C;
int DAT_00AA0370;

struct MouseRecord {
	int Frame;
	int Counter;
	int Type;
	int X;
	int Y;
};

struct MessageRecord {
	int Frame;
	int Counter;
	int Type;
	MSG Message;
};

extern void __cdecl FUN_004068E0(char const * fmt, ...);

DWORD WINAPI Audio_File_Thread(StreamerThreadData * data);
void __fastcall Audio_File_Shutdown(void);
void __fastcall FUN_0053E3C0(HWND window);
StreamerThreadData DAT_00AA0378;
HANDLE DAT_00AA03F8;
DWORD DAT_00AA03FC;
int DAT_00AA0454;
int DAT_00AA0458;

// FUNCTION: GAMEMD 0x0053DE00
int __fastcall Audio_File_Init(int count, int size)
{
	char message[0x400];

	InitializeCriticalSection(&DAT_00AA0418);
	InitializeCriticalSection(&DAT_00AA0400);
	DAT_00AA0454 = 1;
	if (count > 0) {
		if (size < 0x2800) size = 0x2800;
		DAT_00AA044C = new int[count];
		if (DAT_00AA044C) {
			memset(DAT_00AA044C, 0, count * 4);
			DAT_00AA0450 = 0;
			DAT_00AA0374 = count;
			DAT_00AA0378.Stop = 0;
			DAT_00AA0378.Done = 0;
			DAT_00AA0378.Flag = 0;
			DAT_00AA0378.Period = 100;
			DAT_00AA0378.Ticks = 0;
			AudioServiceInfoInit(&DAT_00AA0378.Timer);
			AudioServiceSetInterval(&DAT_00AA0378.Timer, DAT_00AA0378.Period);
			AudioServiceSetMustServiceInterval(&DAT_00AA0378.Timer, DAT_00AA0378.Period * 4);
			AudioServiceSetResetInterval(&DAT_00AA0378.Timer, DAT_00AA0378.Period * 4);
			DAT_00AA03F8 = CreateThread(0, 0x1000, (LPTHREAD_START_ROUTINE)Audio_File_Thread, &DAT_00AA0378, 0, &DAT_00AA03FC);
			if (DAT_00AA03F8) {
				DAT_00AA0458 = 1;
				if (!SetThreadPriority(DAT_00AA03F8, 2)) {
					FormatMessage(FORMAT_MESSAGE_FROM_SYSTEM, 0, GetLastError(), 0, message, 0x400, 0);
					FUN_004068E0("Unable to change the priority of the Streamer Thread - %s\n", message);
				} else {
					DAT_00AA045C = STM_StreamCreate();
					if (DAT_00AA045C) {
						if (STM_StreamCreateSBuffers(DAT_00AA045C, 1, size, 0)) {
							STM_StreamReset(DAT_00AA045C);
							DAT_00AA0460 = STM_StreamAcquireAccess(DAT_00AA045C, 0);
							DAT_00AA0464 = STM_StreamAcquireAccess(DAT_00AA045C, 1);
							if (DAT_00AA0460 && DAT_00AA0464) {
								HWND window = MainWindow;
								DAT_00AA0448 = 1;
								memset(DAT_00AA0168, 0, sizeof(DAT_00AA0168));
								if (window) FUN_0053E3C0(window);
								return 1;
							}
						}
					}
				}
			}
		}
	}
	Audio_File_Shutdown();
	return 0;
}

// FUNCTION: GAMEMD 0x0053E070
DWORD WINAPI Audio_File_Thread(StreamerThreadData * data)
{
	data->Flag = 1;
	data->Done = 0;
	while (!data->Stop) {
		AudioServicePerform(&data->Timer, AudioGetTime());
		STM_STREAM * stream = DAT_00AA045C;
		if (DAT_00AA045C && DAT_00AA0444 && DAT_00AA0468) {
			EnterCriticalSection(&DAT_00AA0418);
			if (DAT_00AA0444 == 2 && STM_StreamTotalBytesIn(stream) < (unsigned int)STM_StreamTotalBytes(stream) / 2) {
				if (DAT_00AA0460) {
					int transferred;
					if (STM_AccessCRTFileTransfer(DAT_00AA0460, DAT_00AA0468, STM_StreamTotalBytesTillFull(stream), &transferred) != 1) {
						DAT_00AA046C = 1;
					}
				}
			} else if (DAT_00AA0444 == 1 && STM_StreamTotalBytesTillFull(stream) < (unsigned int)STM_StreamTotalBytes(stream) / 2) {
				if (DAT_00AA0464) {
					STM_AccessCRTFileTransfer(DAT_00AA0464, DAT_00AA0468, (unsigned int)STM_StreamTotalBytes(stream) / 2, 0);
					fflush(DAT_00AA0468);
				}
			}
			LeaveCriticalSection(&DAT_00AA0418);
		}
		Sleep((DWORD)data->Period);
		++data->Ticks;
	}
	data->Done = 1;
	return 0;
}

// FUNCTION: GAMEMD 0x0053E1D0
void __fastcall Audio_File_Shutdown(void)
{
	if (DAT_00AA0448) {
		StreamerThreadFlush();
		Audio_File_Close_Stream();
	}
	if (DAT_00AA044C) {
		delete DAT_00AA044C;
		DAT_00AA044C = 0;
	}
	DAT_00AA0450 = 0;
	if (DAT_00AA0458) {
		DAT_00AA0378.Stop = 1;
		while (!DAT_00AA0378.Done) Sleep(0);
		WaitForSingleObject(DAT_00AA03F8, 5000);
		CloseHandle(DAT_00AA03F8);
		DAT_00AA0458 = 0;
	}
	if (DAT_00AA0460) {
		STM_AccessRelease(DAT_00AA0460);
		DAT_00AA0460 = 0;
	}
	if (DAT_00AA0464) {
		STM_AccessRelease(DAT_00AA0464);
		DAT_00AA0464 = 0;
	}
	if (DAT_00AA045C) {
		STM_StreamDestroy(DAT_00AA045C);
		DAT_00AA045C = 0;
	}
	if (DAT_00AA0454) {
		DeleteCriticalSection(&DAT_00AA0418);
		DeleteCriticalSection(&DAT_00AA0400);
		DAT_00AA0454 = 0;
	}
	DAT_00AA0448 = 0;
}

// FUNCTION: GAMEMD 0x0053E3C0
void __fastcall FUN_0053E3C0(HWND window)
{
	if (DAT_00AA0448 && window) {
		int * slot = DAT_00AA044C;
		int * empty = 0;
		for (int i = 1; i < DAT_00AA0374; i++, slot++) {
			if (!*slot) {
				if (!empty) empty = slot;
			} else if (*slot == (int)window) {
				return;
			}
		}
		if (empty) {
			*empty = (int)window;
			DAT_00AA0450++;
		}
	}
}

// FUNCTION: GAMEMD 0x0053E420
void __fastcall FUN_0053E420(HWND window)
{
	if (DAT_00AA0448 && window) {
		int count = DAT_00AA0374;
		int * slot = DAT_00AA044C;
		for (int i = 1; i < count; i++, slot++) {
			if (*slot == (int)window) {
				*slot = 0;
				DAT_00AA0450--;
				return;
			}
		}
	}
}

// FUNCTION: GAMEMD 0x0053E470
int __fastcall Audio_File_Find(int value)
{
	if (DAT_00AA0448) {
		int cached = DAT_00AA0470;
		int * table = DAT_00AA044C;
		if (value == cached) return DAT_00AA0474;
		int count = DAT_00AA0374;
		for (int i = 0; i < count; i++) {
			if (table[i] == value) {
				DAT_00AA0470 = value;
				DAT_00AA0474 = i;
				return i;
			}
		}
	}
	return -1;
}

// FUNCTION: GAMEMD 0x0053E4C0
int __fastcall Audio_File_Window(int index)
{
	if (DAT_00AA0448 && index >= 0 && index < DAT_00AA0374) return DAT_00AA044C[index];
	return 0;
}

// FUNCTION: GAMEMD 0x0053E4F0
int __fastcall Audio_File_Record(char const * name)
{
	if (DAT_00AA0448 && !DAT_00AA0468) {
		EnterCriticalSection(&DAT_00AA0418);
		DAT_00AA0468 = fopen(name, "wb");
		if (DAT_00AA0468) DAT_00AA0444 = 1;
		LeaveCriticalSection(&DAT_00AA0418);
		return DAT_00AA0468 != 0;
	}
	return 0;
}

// FUNCTION: GAMEMD 0x0053E550
int __fastcall Audio_File_Open_Stream(char const * name)
{
	if (DAT_00AA0448 && !DAT_00AA0468) {
		EnterCriticalSection(&DAT_00AA0418);
		DAT_00AA0468 = fopen(name, "rb");
		DAT_00AA046C = 0;
		if (DAT_00AA0468) {
			DAT_00AA0444 = 2;
			if (STM_AccessCRTFileTransfer(DAT_00AA0460, DAT_00AA0468, STM_AccessTotalBytes(DAT_00AA0460), 0) != 1) {
				DAT_00AA046C = 1;
			}
		}
		LeaveCriticalSection(&DAT_00AA0418);
		return DAT_00AA0468 != 0;
	}
	return 0;
}

// FUNCTION: GAMEMD 0x0053E5F0
void __fastcall Audio_File_Close_Stream(void)
{
	if (DAT_00AA0448) {
		EnterCriticalSection(&DAT_00AA0418);
		StreamerThreadFlush();
		DAT_00AA0444 = 0;
		if (DAT_00AA0468) {
			fclose(DAT_00AA0468);
			DAT_00AA0468 = 0;
		}
		LeaveCriticalSection(&DAT_00AA0418);
	}
}

// FUNCTION: GAMEMD 0x0053E6B0
void __fastcall StreamerThreadFlush(void)
{
	if (DAT_00AA0448) {
		EnterCriticalSection(&DAT_00AA0418);
		if (DAT_00AA0468 && DAT_00AA045C && DAT_00AA0444 == 1 && DAT_00AA0464) {
			STM_AccessCRTFileTransfer(DAT_00AA0464, DAT_00AA0468, STM_AccessTotalBytes(DAT_00AA0464), 0);
			fflush(DAT_00AA0468);
		}
		LeaveCriticalSection(&DAT_00AA0418);
	}
}

// FUNCTION: GAMEMD 0x0053E720
int __fastcall FUN_0053E720(void)
{
	return DAT_00AA0444;
}

int __fastcall Peek_Windows_Message(MSG * msg, HWND window, unsigned int filter_min, unsigned int filter_max, unsigned int remove);

// FUNCTION: GAMEMD 0x0053E730
int __fastcall Get_Windows_Message(MSG * msg, HWND window, unsigned int filter_min, unsigned int filter_max)
{
	int result;
	do {
		result = Peek_Windows_Message(msg, window, filter_min, filter_max, 1);
	} while (!result);
	if (msg->message == WM_QUIT) result = 0;
	return result;
}

// FUNCTION: GAMEMD 0x0053E770
int __fastcall Peek_Windows_Message(MSG * msg, HWND window, unsigned int filter_min, unsigned int filter_max, unsigned int remove)
{
	int result = 0;
	union {
		MouseRecord mouse;
		MessageRecord message;
	} rec;
	POINT pt;

	if (DAT_00AA0444 == 1 && MouseCursor) {
		GetCursorPos(&pt);
		DAT_00AA0434 = pt.x;
		DAT_00AA0438 = pt.y;
		MouseCursor->Convert_Coordinate(DAT_00AA0434, DAT_00AA0438);
		if (DAT_00AA0434 != DAT_00AA043C || DAT_00AA0438 != DAT_00AA0440) {
			rec.mouse.Type = 1;
			rec.mouse.Counter = MessageLoopCount;
			rec.mouse.Frame = ::Frame;
			EnterCriticalSection(&DAT_00AA0400);
			MouseCursor->Set_Mouse_Point(DAT_00AA0434, DAT_00AA0438);
			rec.mouse.X = DAT_00AA0434;
			rec.mouse.Y = DAT_00AA0438;
			DAT_00AA043C = DAT_00AA0434;
			DAT_00AA0440 = DAT_00AA0438;
			LeaveCriticalSection(&DAT_00AA0400);
			STM_AccessTransfer(DAT_00AA0460, &rec, 0x14);
		}
	}

top:
	if (DAT_00AA0444 == 2) {
		while (PeekMessageA(msg, 0, 0, 0, 1)) {
			if (msg->message == WM_KEYDOWN && msg->wParam == VK_ESCAPE) {
				Audio_File_Close_Stream();
				goto top;
			}
			if (msg->message == WM_PAINT) DispatchMessageA(msg);
		}
		for (;;) {
			if (!DAT_00AA0478) {
				unsigned int avail = STM_AccessTotalBytes(DAT_00AA0464);
				if (avail == 0) {
					if (DAT_00AA046C) {
						Audio_File_Close_Stream();
						goto top;
					}
					continue;
				}
				if (avail < 0xc) continue;
				STM_AccessTransfer(DAT_00AA0464, &DAT_00AA0368, 0xc);
				DAT_00AA0478 = 1;
			}
			if (DAT_00AA036C > (unsigned int)MessageLoopCount) return 0;
			DAT_00AA0478 = 0;
			if (DAT_00AA0370 == 1) {
				STM_AccessTransfer(DAT_00AA0464, &pt, 8);
				EnterCriticalSection(&DAT_00AA0400);
				DAT_00AA0434 = pt.x;
				DAT_00AA0438 = pt.y;
				if (MouseCursor) MouseCursor->Set_Mouse_Point(pt.x, pt.y);
				LeaveCriticalSection(&DAT_00AA0400);
			} else {
				STM_AccessTransfer(DAT_00AA0464, msg, 0x1c);
				msg->hwnd = (HWND)Audio_File_Window((int)msg->hwnd);
				if (msg->hwnd) {
					result = 1;
					break;
				}
			}
		}
	} else {
		result = PeekMessageA(msg, window, filter_min, filter_max, remove);
	}

	if (DAT_00AA0444 == 1 && result) {
		int index = Audio_File_Find((int)msg->hwnd);
		if (index < 0) {
			if (!remove) PeekMessageA(msg, window, filter_min, filter_max, 1);
			goto top;
		}
		rec.message.Type = 0;
		rec.message.Counter = MessageLoopCount;
		rec.message.Frame = ::Frame;
		rec.message.Message = *msg;
		rec.message.Message.hwnd = (HWND)index;
		STM_AccessTransfer(DAT_00AA0460, &rec, 0x28);
	}
	return result;
}

// FUNCTION: GAMEMD 0x0053EC00
void __fastcall Audio_File_Get_Cursor(int * x, int * y)
{
	if (DAT_00AA0448 && DAT_00AA0444) {
		EnterCriticalSection(&DAT_00AA0400);
		*x = DAT_00AA0434;
		*y = DAT_00AA0438;
		LeaveCriticalSection(&DAT_00AA0400);
	}
}

// FUNCTION: GAMEMD 0x0053EC40
void __fastcall Set_Key_State(int key, bool up)
{
	if (DAT_00AA0444) {
		DAT_00AA0168[key & 0xff] = up ? 0 : -0x8000;
	}
}

// FUNCTION: GAMEMD 0x0053EC70
short __fastcall FUN_0053EC70(int key)
{
	if (!DAT_00AA0444) return GetKeyState(key);
	return DAT_00AA0168[key & 0xff];
}

// FUNCTION: GAMEMD 0x0053EC90
short __fastcall FUN_0053EC90(int key)
{
	if (!DAT_00AA0444) return GetAsyncKeyState(key);
	return DAT_00AA0168[key & 0xff];
}

#endif

// FUNCTION: GAMEMD 0x0053ECB0
IPXAddressClass::IPXAddressClass(void)
{
	NetworkNumber[0] = 0xff;
	NetworkNumber[1] = 0xff;
	NetworkNumber[2] = 0xff;
	NetworkNumber[3] = 0xff;
	NodeAddress[0] = 0xff;
	NodeAddress[1] = 0xff;
	NodeAddress[2] = 0xff;
	NodeAddress[3] = 0xff;
	NodeAddress[4] = 0xff;
	NodeAddress[5] = 0xff;
}

// FUNCTION: GAMEMD 0x0053ECE0
IPXAddressClass::IPXAddressClass(NetNumType net, NetNodeType node, unsigned short port)
{
	memcpy(NodeAddress, node, 6);
	if (IPXProtocol == 1) {
		memcpy(NetworkNumber, net, 4);
	} else {
		*(unsigned long *)NetworkNumber = 0;
		*(unsigned short *)NetworkNumber = port;
	}
}

// FUNCTION: GAMEMD 0x0053ED20
void IPXAddressClass::Set_Address(NetNumType net, NetNodeType node, unsigned short port)
{
	memcpy(NodeAddress, node, 6);
	if (IPXProtocol == 1) {
		memcpy(NetworkNumber, net, 4);
	} else {
		*(unsigned long *)NetworkNumber = 0;
		*(unsigned short *)NetworkNumber = port;
	}
}

// FUNCTION: GAMEMD 0x0053ED60
void IPXAddressClass::Get_Address(NetNumType net, NetNodeType node, unsigned short * port)
{
	memcpy(node, NodeAddress, 6);
	if (IPXProtocol == 1) {
		memcpy(net, NetworkNumber, 4);
	} else {
		*port = *(unsigned short *)NetworkNumber;
	}
}

// FUNCTION: GAMEMD 0x0053EDA0
void IPXAddressClass::Get_Address(NetNumType net, NetNodeType node)
{
	memcpy(node, NodeAddress, 6);
	memcpy(net, NetworkNumber, 4);
}

// FUNCTION: GAMEMD 0x0053EDC0
void IPXAddressClass::Get_Node(NetNodeType node)
{
	memcpy(node, NodeAddress, 6);
}

// FUNCTION: GAMEMD 0x0053EDE0
void IPXAddressClass::Set_Node(NetNodeType node)
{
	memcpy(NodeAddress, node, 6);
}

// FUNCTION: GAMEMD 0x0053EE00
int IPXAddressClass::Is_Broadcast(void)
{
	if (IPXProtocol == 1) {
		if (NetworkNumber[0] == 0xff && NetworkNumber[1] == 0xff && NetworkNumber[2] == 0xff && NetworkNumber[3] == 0xff &&
			NodeAddress[0] == 0xff && NodeAddress[1] == 0xff && NodeAddress[2] == 0xff && NodeAddress[3] == 0xff &&
			NodeAddress[4] == 0xff && NodeAddress[5] == 0xff) {
			return 1;
		}
		return 0;
	}
	if (NodeAddress[0] == 0xff && NodeAddress[1] == 0xff && NodeAddress[2] == 0xff && NodeAddress[3] == 0xff &&
		NodeAddress[4] == 0xff && NodeAddress[5] == 0xff) {
		return 1;
	}
	return 0;
}

// FUNCTION: GAMEMD 0x0053EE70
bool IPXAddressClass::operator == (IPXAddressClass & addr)
{
	if (IPXProtocol == 2) {
		if (memcmp(NodeAddress, addr.NodeAddress, 4) == 0 && memcmp(NetworkNumber, addr.NetworkNumber, 2) == 0) {
			return 1;
		}
		return 0;
	}
	if ((NetworkNumber[0] == 0 && NetworkNumber[1] == 0 && NetworkNumber[2] == 0 && NetworkNumber[3] == 0) ||
		(addr.NetworkNumber[0] == 0 && addr.NetworkNumber[1] == 0 && addr.NetworkNumber[2] == 0 && addr.NetworkNumber[3] == 0)) {
		if (memcmp(NodeAddress, addr.NodeAddress, 6) == 0) {
			return 1;
		} else {
			return 0;
		}
	}
	if (memcmp(NodeAddress, addr.NodeAddress, 6) == 0 && memcmp(NetworkNumber, addr.NetworkNumber, 4) == 0) {
		return 1;
	}
	return 0;
}

// FUNCTION: GAMEMD 0x0053EF30
bool IPXAddressClass::Is_Same_Node(IPXAddressClass & addr)
{
	return memcmp(NodeAddress, addr.NodeAddress, (IPXProtocol == 2) ? 4 : 6) == 0;
}

// FUNCTION: GAMEMD 0x0053EF60
bool IPXAddressClass::operator != (IPXAddressClass & addr)
{
	if (IPXProtocol == 2) {
		if (memcmp(NodeAddress, addr.NodeAddress, 4) == 0 && memcmp(NetworkNumber, addr.NetworkNumber, 2) == 0) {
			return 0;
		}
		return 1;
	}
	if ((NetworkNumber[0] == 0 && NetworkNumber[1] == 0 && NetworkNumber[2] == 0 && NetworkNumber[3] == 0) ||
		(addr.NetworkNumber[0] == 0 && addr.NetworkNumber[1] == 0 && addr.NetworkNumber[2] == 0 && addr.NetworkNumber[3] == 0)) {
		if (memcmp(NodeAddress, addr.NodeAddress, 6) == 0) {
			return 0;
		} else {
			return 1;
		}
	}
	if (memcmp(NodeAddress, addr.NodeAddress, 6) == 0 && memcmp(NetworkNumber, addr.NetworkNumber, 4) == 0) {
		return 0;
	}
	return 1;
}

// FUNCTION: GAMEMD 0x0053F020
bool IPXAddressClass::operator > (IPXAddressClass & addr)
{
	return(memcmp(this, &addr, 10) > 0);
}

// FUNCTION: GAMEMD 0x0053F050
bool IPXAddressClass::operator < (IPXAddressClass & addr)
{
	return(memcmp(this, &addr, 10) < 0);
}

// FUNCTION: GAMEMD 0x0053F080
bool IPXAddressClass::operator >= (IPXAddressClass & addr)
{
	return(memcmp(this, &addr, 10) >= 0);
}

// FUNCTION: GAMEMD 0x0053F0B0
bool IPXAddressClass::operator <= (IPXAddressClass & addr)
{
	return(memcmp(this, &addr, 10) <= 0);
}

// FUNCTION: GAMEMD 0x0053F0E0
const char * IPXAddressClass::As_String(IPXAddressClass * address)
{
	static char _addr_str[128];
	NetNumType num;
	NetNodeType node;

	if (!address) address = this;
	memcpy(node, address->NodeAddress, 6);
	if (IPXProtocol == 1) {
		memcpy(num, address->NetworkNumber, 4);
		sprintf(_addr_str, "%02X %02X %02X %02X : %02X %02X %02X %02X %02X %02X",
			num[0], num[1], num[2], num[3], node[0], node[1], node[2], node[3], node[4], node[5]);
	} else {
		sprintf(_addr_str, "%d.%d.%d.%d ; %d", node[0], node[1], node[2], node[3], *(unsigned short *)NetworkNumber);
	}
	return _addr_str;
}

// FUNCTION: GAMEMD 0x0053F1F0
void __fastcall FUN_0053F1F0(int value)
{
	IPXProtocol = value;
}

// FUNCTION: GAMEMD 0x0053F200
void IPXAddressClass::Set_Port(unsigned short port)
{
	if (IPXProtocol == 2) {
		*(unsigned short *)NetworkNumber = port;
	}
}
