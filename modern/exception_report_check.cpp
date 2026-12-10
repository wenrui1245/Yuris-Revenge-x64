// SPDX-License-Identifier: GPL-3.0-or-later
#include "exception_report.h"

#include <cstdio>
#include <cstring>

extern "C" __declspec(dllexport) __declspec(noinline) unsigned char Crash_On_Read(const volatile unsigned char* address)
{
    return *address;
}

namespace {

char exceptionText[4096];
ULONG_PTR exceptionAddress = 0;
DWORD64 instructionPointer = 0;

int Capture_Exception(EXCEPTION_POINTERS* exception)
{
    exceptionAddress = reinterpret_cast<ULONG_PTR>(exception->ExceptionRecord->ExceptionAddress);
    instructionPointer = exception->ContextRecord->Rip;
    ExceptionReport::Format(exceptionText, sizeof(exceptionText), exception);
    return EXCEPTION_EXECUTE_HANDLER;
}

bool Catch_Access_Violation(void* page)
{
    __try {
        Crash_On_Read(static_cast<const volatile unsigned char*>(page));
    } __except (Capture_Exception(GetExceptionInformation())) {
        return true;
    }
    return false;
}

bool Check_Live_Exception()
{
    void* page = VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT | MEM_TOP_DOWN, PAGE_NOACCESS);
    if (!page) return false;
    const auto accessAddress = reinterpret_cast<ULONG_PTR>(page);
    const bool caught = Catch_Access_Violation(page);
    VirtualFree(page, 0, MEM_RELEASE);
    if (!caught || accessAddress <= 0xFFFFFFFFull || exceptionAddress <= 0xFFFFFFFFull) return false;

    char expectedException[64];
    char expectedAccess[64];
    char expectedRip[64];
    std::snprintf(expectedException, sizeof(expectedException), "Exception address: %016llX", exceptionAddress);
    std::snprintf(expectedAccess, sizeof(expectedAccess), "Access address: %016llX (read)", accessAddress);
    std::snprintf(expectedRip, sizeof(expectedRip), "RIP=%016llX", instructionPointer);
    return std::strstr(exceptionText, "C0000005 (EXCEPTION_ACCESS_VIOLATION)")
        && std::strstr(exceptionText, expectedException)
        && std::strstr(exceptionText, expectedAccess)
        && std::strstr(exceptionText, expectedRip)
        && std::strstr(exceptionText, "Instruction bytes:")
        && std::strstr(exceptionText, "yr_exception_report_check.exe+0x")
        && std::strstr(exceptionText, "Crash_On_Read+0x")
        && std::strstr(exceptionText, "#01 ");
}

bool Check_Fallback()
{
    EXCEPTION_RECORD record{};
    record.ExceptionCode = EXCEPTION_IN_PAGE_ERROR;
    record.ExceptionAddress = reinterpret_cast<void*>(0x0000123456789ABCull);
    record.NumberParameters = 3;
    record.ExceptionInformation[0] = 8;
    record.ExceptionInformation[1] = 0x0000112233445566ull;
    record.ExceptionInformation[2] = 0xC0000185;
    CONTEXT context{};
    context.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
    context.Rip = reinterpret_cast<ULONG_PTR>(record.ExceptionAddress);
    context.R15 = 0xFACE00FF12345678ull;
    const EXCEPTION_POINTERS exception{&record, &context};
    char report[2048];
    ExceptionReport::Format(report, sizeof(report), &exception);
    if (!std::strstr(report, "Exception address: 0000123456789ABC")
        || !std::strstr(report, "Access address: 0000112233445566 (execute)")
        || !std::strstr(report, "In-page status: C0000185")
        || !std::strstr(report, "R15=FACE00FF12345678")
        || !std::strstr(report, "Instruction bytes unavailable.")
        || !std::strstr(report, "#00 0000123456789ABC\r\n")) return false;

    record.ExceptionCode = EXCEPTION_STACK_OVERFLOW;
    ExceptionReport::Format(report, sizeof(report), &exception);
    if (!std::strstr(report, "EXCEPTION_STACK_OVERFLOW")
        || !std::strstr(report, "RIP=0000123456789ABC")
        || std::strstr(report, "Stack trace:")) return false;

    ExceptionReport::Format(report, sizeof(report), nullptr);
    if (!std::strstr(report, "Exception record unavailable")
        || !std::strstr(report, "register context unavailable")) return false;

    char tiny[] = {'!', '!', '!', '!'};
    ExceptionReport::Format(tiny, 3, &exception);
    return tiny[0] == 'E' && tiny[1] == 'r' && tiny[2] == '\0' && tiny[3] == '!';
}

} // namespace

int main()
{
    if (!Check_Live_Exception()) {
        std::fprintf(stderr, "Live exception report failed validation.\n%s", exceptionText);
        return 1;
    }
    if (!Check_Fallback()) {
        std::fputs("Exception report fallback failed validation.\n", stderr);
        return 1;
    }
    std::puts(exceptionText);
    return 0;
}
