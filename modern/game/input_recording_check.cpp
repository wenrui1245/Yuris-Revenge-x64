// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "_xmouse.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

static_assert(sizeof(void *) == 8);

HWND MainWindow;
Mouse * MouseCursor;
int Frame;
int MessageLoopCount;

int __fastcall Audio_File_Init(int count, int size);
void __fastcall Audio_File_Shutdown();
int __fastcall Audio_File_Record(char const * name);
int __fastcall Audio_File_Open_Stream(char const * name);
void __fastcall Audio_File_Close_Stream();
void __fastcall Audio_File_Get_Cursor(int * x, int * y);
void __fastcall FUN_0053E3C0(HWND window);
void __fastcall FUN_0053E420(HWND window);
int __fastcall FUN_0053E720();
int __fastcall Peek_Windows_Message(MSG * msg, HWND window, UINT minimum, UINT maximum, UINT remove);
int __fastcall Get_Windows_Message(MSG * msg, HWND window, UINT minimum, UINT maximum);

namespace {

#define CHECK(condition) do { if (!(condition)) { \
	std::fprintf(stderr, "Line %d: %s (Win32 error %lu)\n", __LINE__, #condition, GetLastError()); \
	std::exit(EXIT_FAILURE); \
} } while (false)

struct TestMouse final : Mouse {
	Point2D point{0, 0};
	Point2D sample{-17, 28};

	void Set_Cursor(Point2D const &, ShapeSet const *, int) override {}
	bool Is_Hidden() const override { return true; }
	void Hide_Mouse() override {}
	void Show_Mouse() override {}
	void Release_Mouse() override {}
	void Capture_Mouse() override {}
	bool Is_Captured() const override { return false; }
	void Conditional_Hide_Mouse(Rect) override {}
	void Conditional_Show_Mouse() override {}
	int Get_Mouse_State() const override { return 0; }
	int Get_Mouse_X() const override { return point.X; }
	int Get_Mouse_Y() const override { return point.Y; }
	Point2D Get_Mouse_Point() const override { return point; }
	void Set_Mouse_Point(int x, int y) override { point = Point2D{x, y}; }
	void Draw_Mouse(Surface *, bool) override {}
	void Erase_Mouse(Surface *, bool) override {}
	void Convert_Coordinate(int & x, int & y) const override
	{
		x = sample.X;
		y = sample.Y;
	}
};

HWND Create_Message_Window(HINSTANCE instance)
{
	HWND window = CreateWindowExA(0, "yr_input_recording_check", "", 0, 0, 0, 0, 0,
		HWND_MESSAGE, nullptr, instance, nullptr);
	CHECK(window);
	return window;
}

void Check_Message(MSG const & actual, MSG const & original, HWND playback_window)
{
	CHECK(actual.hwnd == playback_window);
	CHECK(actual.message == original.message);
	CHECK(actual.wParam == original.wParam);
	CHECK(actual.lParam == original.lParam);
	CHECK(actual.time == original.time);
	CHECK(actual.pt.x == original.pt.x);
	CHECK(actual.pt.y == original.pt.y);
}

void Check_Native_Messages(HWND target, HWND control, int mode)
{
	int local_payload = 17;
	const MSG messages[] = {
		{target, WM_COMMAND, MAKEWPARAM(0x620, BN_CLICKED), reinterpret_cast<LPARAM>(control)},
		{target, WM_APP + 17, 7, reinterpret_cast<LPARAM>(&local_payload)},
		{target, WM_TIMER, 0x1234567890abcdefULL, 0},
		{target, WM_PAINT, 0, 0},
	};
	for (auto const & expected : messages) {
		CHECK(PostMessageA(target, expected.message, expected.wParam, expected.lParam));
		MSG peeked{};
		CHECK(Peek_Windows_Message(&peeked, target, 0, 0, PM_NOREMOVE));
		CHECK(peeked.hwnd == target && peeked.message == expected.message);
		CHECK(peeked.wParam == expected.wParam && peeked.lParam == expected.lParam);
		MSG removed{};
		CHECK(Get_Windows_Message(&removed, target, 0, 0));
		Check_Message(removed, peeked, target);
		CHECK(FUN_0053E720() == mode);
	}
}

void Check_Cursor(TestMouse const & mouse, int x, int y)
{
	CHECK(mouse.point.X == x && mouse.point.Y == y);
	int actual_x = 0;
	int actual_y = 0;
	Audio_File_Get_Cursor(&actual_x, &actual_y);
	CHECK(actual_x == x && actual_y == y);
}

std::uint32_t Read_Field(std::vector<unsigned char> const & bytes, std::size_t offset)
{
	std::uint32_t result = 0;
	for (unsigned int i = 0; i < 4; ++i) {
		result |= std::uint32_t{bytes.at(offset + i)} << (8 * i);
	}
	return result;
}

void Write_Fixture(char const * name, unsigned char const * bytes, std::size_t count)
{
	std::ofstream file(name, std::ios::binary);
	file.write(reinterpret_cast<char const *>(bytes), count);
	file.close();
	CHECK(file.good());
}

} // namespace

int main()
{
	const HINSTANCE instance = GetModuleHandleA(nullptr);
	WNDCLASSA window_class{};
	window_class.lpfnWndProc = DefWindowProcA;
	window_class.hInstance = instance;
	window_class.lpszClassName = "yr_input_recording_check";
	CHECK(RegisterClassA(&window_class));

	const HWND record_main = Create_Message_Window(instance);
	const HWND removed_window = Create_Message_Window(instance);
	const HWND record_other = Create_Message_Window(instance);
	const HWND record_reused = Create_Message_Window(instance);
	const HWND playback_main = Create_Message_Window(instance);
	const HWND playback_reused = Create_Message_Window(instance);
	const HWND playback_other = Create_Message_Window(instance);

	TestMouse mouse;
	MouseCursor = &mouse;
	MainWindow = record_main;
	CHECK(Audio_File_Init(8, 102400));
	CHECK(FUN_0053E720() == 0);

	// Idle mode preserves the live queue's window, range and remove filter.
	MSG msg{};
	CHECK(PostMessageA(record_main, WM_KEYUP, 'I', 1));
	CHECK(!Peek_Windows_Message(&msg, record_other, WM_KEYUP, WM_KEYUP, PM_NOREMOVE));
	CHECK(!Peek_Windows_Message(&msg, record_main, WM_MOUSEFIRST, WM_MOUSELAST, PM_NOREMOVE));
	CHECK(Peek_Windows_Message(&msg, record_main, WM_KEYUP, WM_KEYUP, PM_NOREMOVE));
	CHECK(Get_Windows_Message(&msg, record_main, WM_KEYUP, WM_KEYUP));
	CHECK(msg.hwnd == record_main && msg.message == WM_KEYUP && msg.wParam == 'I');
	CHECK(!Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));

	FUN_0053E3C0(removed_window);
	FUN_0053E3C0(removed_window);
	FUN_0053E3C0(record_other);
	FUN_0053E420(removed_window);
	FUN_0053E3C0(record_reused);

	CHECK(Audio_File_Record("session.ipb"));
	CHECK(FUN_0053E720() == 1);
	Frame = 53;
	MessageLoopCount = 11;
	Check_Native_Messages(record_main, record_reused, 1);
	CHECK(PostMessageA(removed_window, WM_KEYDOWN, 'J', 1));
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_NOREMOVE));
	CHECK(msg.hwnd == removed_window && msg.message == WM_KEYDOWN && msg.wParam == 'J');
	CHECK(Get_Windows_Message(&msg, nullptr, 0, 0));
	CHECK(msg.hwnd == removed_window && msg.message == WM_KEYDOWN && msg.wParam == 'J');

	CHECK(PostMessageA(record_main, WM_KEYDOWN, 'K', MAKELPARAM(1, 0x0025)));
	MSG keyboard{};
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_NOREMOVE));
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_NOREMOVE));
	CHECK(Get_Windows_Message(&keyboard, nullptr, 0, 0));
	CHECK(keyboard.message == WM_KEYDOWN && keyboard.wParam == 'K');
	Check_Cursor(mouse, -17, 28);

	++MessageLoopCount;
	mouse.sample = Point2D{29, -61};
	constexpr WPARAM buttons = MK_LBUTTON;
	constexpr LPARAM coordinates = MAKELPARAM(-7, -11);
	CHECK(PostMessageA(record_reused, WM_MOUSEMOVE, buttons, coordinates));
	MSG movement{};
	CHECK(Peek_Windows_Message(&movement, nullptr, 0, 0, PM_REMOVE));
	CHECK(movement.message == WM_MOUSEMOVE && movement.wParam == buttons && movement.lParam == coordinates);
	Check_Cursor(mouse, 29, -61);

	++MessageLoopCount;
	CHECK(PostMessageA(record_other, WM_KEYUP, 'L', MAKELPARAM(1, 0xc026)));
	MSG other{};
	CHECK(Peek_Windows_Message(&other, nullptr, 0, 0, PM_REMOVE));
	CHECK(other.message == WM_KEYUP && other.wParam == 'L');
	Audio_File_Close_Stream();
	CHECK(FUN_0053E720() == 0);
	Audio_File_Shutdown();

	std::ifstream recorded("session.ipb", std::ios::binary);
	const std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(recorded)), {});
	recorded.close();
	constexpr unsigned char header[] = {'Y', 'R', 'I', 'P', 'B', '6', '4', 2};
	constexpr std::size_t record_size = 40;
	CHECK(bytes.size() == sizeof(header) + 5 * record_size);
	CHECK(std::equal(std::begin(header), std::end(header), bytes.begin()));
	constexpr std::uint32_t types[] = {1, 0, 1, 0, 0};
	constexpr std::uint32_t windows[] = {0, 1, 0, 2, 3};
	constexpr std::uint32_t counters[] = {11, 11, 12, 12, 13};
	const MSG * const recorded_messages[] = {nullptr, &keyboard, nullptr, &movement, &other};
	const Point2D cursor_points[] = {{-17, 28}, {0, 0}, {29, -61}, {0, 0}, {0, 0}};
	for (std::size_t i = 0; i < std::size(types); ++i) {
		const std::size_t base = sizeof(header) + i * record_size;
		CHECK(Read_Field(bytes, base) == 53);
		CHECK(Read_Field(bytes, base + 4) == counters[i]);
		CHECK(Read_Field(bytes, base + 8) == types[i]);
		CHECK(Read_Field(bytes, base + 12) == windows[i]);
		if (auto const * recorded_message = recorded_messages[i]) {
			CHECK(Read_Field(bytes, base + 16) == recorded_message->wParam);
			CHECK(Read_Field(bytes, base + 20) == static_cast<std::uint32_t>(recorded_message->lParam));
			CHECK(Read_Field(bytes, base + 24) == recorded_message->message);
			CHECK(Read_Field(bytes, base + 28) == recorded_message->time);
			CHECK(Read_Field(bytes, base + 32) == static_cast<std::uint32_t>(recorded_message->pt.x));
			CHECK(Read_Field(bytes, base + 36) == static_cast<std::uint32_t>(recorded_message->pt.y));
		} else {
			CHECK(Read_Field(bytes, base + 16) == 0);
			CHECK(Read_Field(bytes, base + 20) == 0);
			CHECK(Read_Field(bytes, base + 24) == 0);
			CHECK(Read_Field(bytes, base + 28) == 0);
			CHECK(Read_Field(bytes, base + 32) == static_cast<std::uint32_t>(cursor_points[i].X));
			CHECK(Read_Field(bytes, base + 36) == static_cast<std::uint32_t>(cursor_points[i].Y));
		}
	}

	MainWindow = playback_main;
	CHECK(Audio_File_Init(8, 102400));
	FUN_0053E3C0(playback_reused);
	FUN_0053E3C0(playback_other);
	CHECK(Audio_File_Open_Stream("session.ipb"));
	CHECK(FUN_0053E720() == 2);
	MessageLoopCount = 10;
	Check_Native_Messages(playback_main, playback_reused, 2);
	CHECK(!Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	CHECK(FUN_0053E720() == 2);
	++MessageLoopCount;
	// A live control notification precedes ready replay input, while paint
	// remains queued until that input has been consumed.
	CHECK(PostMessageA(playback_main, WM_COMMAND, 0x620, reinterpret_cast<LPARAM>(playback_reused)));
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_NOREMOVE));
	CHECK(msg.message == WM_COMMAND && msg.lParam == reinterpret_cast<LPARAM>(playback_reused));
	CHECK(Get_Windows_Message(&msg, nullptr, 0, 0));
	CHECK(msg.message == WM_COMMAND && msg.lParam == reinterpret_cast<LPARAM>(playback_reused));
	CHECK(PostMessageA(playback_main, WM_PAINT, 0, 0));
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_NOREMOVE));
	Check_Message(msg, keyboard, playback_main);
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_NOREMOVE));
	Check_Message(msg, keyboard, playback_main);
	CHECK(Get_Windows_Message(&msg, nullptr, 0, 0));
	Check_Message(msg, keyboard, playback_main);
	Check_Cursor(mouse, -17, 28);
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	CHECK(msg.message == WM_PAINT);
	CHECK(!Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	++MessageLoopCount;
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	Check_Message(msg, movement, playback_reused);
	Check_Cursor(mouse, 29, -61);
	++MessageLoopCount;
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	Check_Message(msg, other, playback_other);
	CHECK(PostMessageA(playback_main, WM_KEYUP, 'N', 1));
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_NOREMOVE));
	CHECK(FUN_0053E720() == 0);
	CHECK(Get_Windows_Message(&msg, nullptr, 0, 0));
	CHECK(msg.hwnd == playback_main && msg.message == WM_KEYUP && msg.wParam == 'N');

	// The third registered window is missing when the capture is played again.
	FUN_0053E420(playback_other);
	CHECK(Audio_File_Open_Stream("session.ipb"));
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	Check_Message(msg, keyboard, playback_main);
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	Check_Message(msg, movement, playback_reused);
	CHECK(!Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	CHECK(FUN_0053E720() == 0);

	// Keep two registrations with the same low 32 bits. Never pass the
	// synthetic handle to User32.
	const HWND wide_handle = reinterpret_cast<HWND>(
		reinterpret_cast<std::uintptr_t>(playback_main) ^ 0x1234567800000000ULL);
	FUN_0053E420(playback_reused);
	FUN_0053E3C0(wide_handle);
	CHECK(Audio_File_Open_Stream("session.ipb"));
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	Check_Message(msg, keyboard, playback_main);
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	Check_Message(msg, movement, wide_handle);
	Audio_File_Close_Stream();
	FUN_0053E420(wide_handle);
	FUN_0053E3C0(playback_reused);

	// Escape can arrive between the game pump's non-removing peek and get.
	MessageLoopCount = 10;
	CHECK(Audio_File_Open_Stream("session.ipb"));
	CHECK(!Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	++MessageLoopCount;
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_NOREMOVE));
	Check_Message(msg, keyboard, playback_main);
	CHECK(PostMessageA(playback_main, WM_KEYDOWN, VK_ESCAPE, 1));
	CHECK(!Get_Windows_Message(&msg, nullptr, 0, 0));
	CHECK(FUN_0053E720() == 0);
	CHECK(Audio_File_Open_Stream("session.ipb"));
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	Check_Message(msg, keyboard, playback_main);
	Audio_File_Close_Stream();

	CHECK(Audio_File_Open_Stream("session.ipb"));
	PostQuitMessage(42);
	CHECK(!Get_Windows_Message(&msg, nullptr, 0, 0));
	CHECK(msg.hwnd == nullptr && msg.message == WM_QUIT && msg.wParam == 42);
	CHECK(FUN_0053E720() == 0);

	const unsigned char legacy[40] = {};
	Write_Fixture("legacy.ipb", legacy, sizeof(legacy));
	CHECK(!Audio_File_Open_Stream("legacy.ipb"));
	CHECK(FUN_0053E720() == 0);
	const unsigned char legacy_x64[8 + 48] = {'Y', 'R', 'I', 'P', 'B', '6', '4', 1};
	Write_Fixture("legacy-x64.ipb", legacy_x64, sizeof(legacy_x64));
	CHECK(!Audio_File_Open_Stream("legacy-x64.ipb"));
	CHECK(FUN_0053E720() == 0);

	std::vector<unsigned char> forged = bytes;
	const std::size_t message_field = sizeof(header) + record_size + 24;
	forged[message_field] = static_cast<unsigned char>(WM_COMMAND);
	forged[message_field + 1] = static_cast<unsigned char>(WM_COMMAND >> 8);
	Write_Fixture("forged.ipb", forged.data(), forged.size());
	CHECK(Audio_File_Open_Stream("forged.ipb"));
	MessageLoopCount = 13;
	CHECK(!Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	CHECK(FUN_0053E720() == 0);

	FUN_0053E3C0(playback_other);
	Write_Fixture("truncated.ipb", bytes.data(), bytes.size() - 1);
	CHECK(Audio_File_Open_Stream("truncated.ipb"));
	MessageLoopCount = 13;
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	Check_Message(msg, keyboard, playback_main);
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	Check_Message(msg, movement, playback_reused);
	CHECK(!Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	CHECK(FUN_0053E720() == 0);

	// A live character generated while translating a replayed key must not
	// duplicate the character already in the recording.
	CHECK(Audio_File_Record("character.ipb"));
	CHECK(PostMessageA(playback_main, WM_CHAR, 'U', MAKELPARAM(1, 0x16)));
	MSG character{};
	CHECK(Peek_Windows_Message(&character, nullptr, 0, 0, PM_REMOVE));
	CHECK(character.message == WM_CHAR && character.wParam == 'U');
	Audio_File_Close_Stream();
	CHECK(Audio_File_Open_Stream("character.ipb"));
	CHECK(PostMessageA(playback_main, WM_CHAR, 'X', MAKELPARAM(1, 0x2d)));
	CHECK(Peek_Windows_Message(&msg, nullptr, 0, 0, PM_NOREMOVE));
	Check_Message(msg, character, playback_main);
	CHECK(Get_Windows_Message(&msg, nullptr, 0, 0));
	Check_Message(msg, character, playback_main);
	CHECK(!Peek_Windows_Message(&msg, nullptr, 0, 0, PM_REMOVE));
	CHECK(FUN_0053E720() == 0);

	Audio_File_Shutdown();
	for (HWND window : {record_main, removed_window, record_other, record_reused,
			playback_main, playback_reused, playback_other}) {
		CHECK(DestroyWindow(window));
	}
	CHECK(UnregisterClassA(window_class.lpszClassName, instance));
	std::puts("x64 session.ipb input, native message, file validation, EOF, and Escape checks passed.");
}
