// SPDX-License-Identifier: GPL-3.0-or-later
#include "exception_report.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <dbghelp.h>

namespace {

struct Report {
    char* next;
    std::size_t remaining;

    void Append(const char* format, ...)
    {
        if (remaining <= 1) return;

        va_list args;
        va_start(args, format);
        const int count = std::vsnprintf(next, remaining, format, args);
        va_end(args);
        if (count < 0) {
            *next = '\0';
            return;
        }

        const auto length = static_cast<std::size_t>(count);
        const auto used = length < remaining ? length : remaining - 1;
        next += used;
        remaining -= used;
    }
};

const char* Exception_Name(DWORD code)
{
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION: return "EXCEPTION_ACCESS_VIOLATION";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "EXCEPTION_ARRAY_BOUNDS_EXCEEDED";
    case EXCEPTION_BREAKPOINT: return "EXCEPTION_BREAKPOINT";
    case EXCEPTION_DATATYPE_MISALIGNMENT: return "EXCEPTION_DATATYPE_MISALIGNMENT";
    case EXCEPTION_FLT_DENORMAL_OPERAND: return "EXCEPTION_FLT_DENORMAL_OPERAND";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO: return "EXCEPTION_FLT_DIVIDE_BY_ZERO";
    case EXCEPTION_FLT_INEXACT_RESULT: return "EXCEPTION_FLT_INEXACT_RESULT";
    case EXCEPTION_FLT_INVALID_OPERATION: return "EXCEPTION_FLT_INVALID_OPERATION";
    case EXCEPTION_FLT_OVERFLOW: return "EXCEPTION_FLT_OVERFLOW";
    case EXCEPTION_FLT_STACK_CHECK: return "EXCEPTION_FLT_STACK_CHECK";
    case EXCEPTION_FLT_UNDERFLOW: return "EXCEPTION_FLT_UNDERFLOW";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "EXCEPTION_ILLEGAL_INSTRUCTION";
    case EXCEPTION_IN_PAGE_ERROR: return "EXCEPTION_IN_PAGE_ERROR";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "EXCEPTION_INT_DIVIDE_BY_ZERO";
    case EXCEPTION_INT_OVERFLOW: return "EXCEPTION_INT_OVERFLOW";
    case EXCEPTION_INVALID_DISPOSITION: return "EXCEPTION_INVALID_DISPOSITION";
    case EXCEPTION_NONCONTINUABLE_EXCEPTION: return "EXCEPTION_NONCONTINUABLE_EXCEPTION";
    case EXCEPTION_PRIV_INSTRUCTION: return "EXCEPTION_PRIV_INSTRUCTION";
    case EXCEPTION_SINGLE_STEP: return "EXCEPTION_SINGLE_STEP";
    case EXCEPTION_STACK_OVERFLOW: return "EXCEPTION_STACK_OVERFLOW";
    default: return "Unknown exception";
    }
}

void Append_Exception(Report& report, const EXCEPTION_RECORD& record)
{
    report.Append("Error code: %08lX (%s)\r\nException address: %016llX\r\n",
        record.ExceptionCode, Exception_Name(record.ExceptionCode),
        reinterpret_cast<ULONG_PTR>(record.ExceptionAddress));

    const bool inPageError = record.ExceptionCode == EXCEPTION_IN_PAGE_ERROR;
    if ((record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION || inPageError)
        && record.NumberParameters >= 2) {
        const auto operation = record.ExceptionInformation[0];
        const char* access = "unknown";
        switch (operation) {
        case 0: access = "read"; break;
        case 1: access = "write"; break;
        case 8: access = "execute"; break;
        }
        report.Append("Access address: %016llX (%s)\r\n", record.ExceptionInformation[1], access);
    }
    if (inPageError && record.NumberParameters >= 3) {
        report.Append("In-page status: %08lX\r\n", static_cast<DWORD>(record.ExceptionInformation[2]));
    }
}

template<typename Function>
Function Find_Procedure(HMODULE library, const char* name)
{
    return reinterpret_cast<Function>(GetProcAddress(library, name));
}

// DbgHelp keeps process-wide state. A second report can still print raw context.
std::atomic_flag symbolFunctionsBusy{};

class Symbols {
public:
    Symbols()
    {
        acquired = !symbolFunctionsBusy.test_and_set(std::memory_order_acquire);
        if (!acquired) return;

        library = LoadLibraryExW(L"dbghelp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!library) return;

        const auto initialize = Find_Procedure<decltype(&SymInitialize)>(library, "SymInitialize");
        cleanup = Find_Procedure<decltype(&SymCleanup)>(library, "SymCleanup");
        const auto getOptions = Find_Procedure<decltype(&SymGetOptions)>(library, "SymGetOptions");
        setOptions = Find_Procedure<decltype(&SymSetOptions)>(library, "SymSetOptions");
        fromAddress = Find_Procedure<decltype(&SymFromAddr)>(library, "SymFromAddr");
        walk = Find_Procedure<decltype(&StackWalk64)>(library, "StackWalk64");
        functionTable = Find_Procedure<decltype(&SymFunctionTableAccess64)>(library, "SymFunctionTableAccess64");
        moduleBase = Find_Procedure<decltype(&SymGetModuleBase64)>(library, "SymGetModuleBase64");
        if (!initialize || !cleanup || !getOptions || !setOptions) return;

        const auto currentProcess = GetCurrentProcess();
        if (!DuplicateHandle(currentProcess, currentProcess, currentProcess, &process,
                             0, FALSE, DUPLICATE_SAME_ACCESS)) return;

        char executable[MAX_PATH];
        const auto length = GetModuleFileNameA(nullptr, executable, MAX_PATH);
        auto* slash = length > 0 && length < MAX_PATH ? std::strrchr(executable, '\\') : nullptr;
        if (slash) slash[1] = '\0';
        previousOptions = getOptions();
        setOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME | SYMOPT_FAIL_CRITICAL_ERRORS |
                   SYMOPT_NO_PROMPTS | SYMOPT_IGNORE_NT_SYMPATH);
        optionsChanged = true;
        ready = initialize(process, slash ? executable : ".", TRUE) != FALSE;
    }

    ~Symbols()
    {
        if (ready) cleanup(process);
        if (optionsChanged) setOptions(previousOptions);
        if (process) CloseHandle(process);
        if (library) FreeLibrary(library);
        if (acquired) symbolFunctionsBusy.clear(std::memory_order_release);
    }

    Symbols(const Symbols&) = delete;
    Symbols& operator=(const Symbols&) = delete;

    bool Find(DWORD64 address, PSYMBOL_INFO symbol, DWORD64& displacement) const
    {
        return ready && fromAddress && fromAddress(process, address, &displacement, symbol);
    }

    bool Walk(STACKFRAME64& frame, CONTEXT& context) const
    {
        return ready && walk && functionTable && moduleBase
            && walk(IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame, &context,
                    nullptr, functionTable, moduleBase, nullptr);
    }

private:
    HMODULE library = nullptr;
    HANDLE process = nullptr;
    decltype(&SymCleanup) cleanup = nullptr;
    decltype(&SymSetOptions) setOptions = nullptr;
    decltype(&SymFromAddr) fromAddress = nullptr;
    decltype(&StackWalk64) walk = nullptr;
    decltype(&SymFunctionTableAccess64) functionTable = nullptr;
    decltype(&SymGetModuleBase64) moduleBase = nullptr;
    DWORD previousOptions = 0;
    bool acquired = false;
    bool optionsChanged = false;
    bool ready = false;
};

void Append_Frame(Report& report, const Symbols& symbols, unsigned index, DWORD64 address)
{
    report.Append("  #%02u %016llX", index, address);

    HMODULE module = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(address), &module)) {
        char modulePath[MAX_PATH];
        const auto length = GetModuleFileNameA(module, modulePath, MAX_PATH);
        const auto offset = address - reinterpret_cast<ULONG_PTR>(module);
        if (length > 0 && length < MAX_PATH) {
            const auto* slash = std::strrchr(modulePath, '\\');
            report.Append(" %s+0x%llX", slash ? slash + 1 : modulePath, offset);
        } else {
            report.Append(" module %016llX+0x%llX", reinterpret_cast<ULONG_PTR>(module), offset);
        }
    }

    constexpr ULONG symbolCapacity = 256;
    alignas(SYMBOL_INFO) unsigned char storage[sizeof(SYMBOL_INFO) + symbolCapacity] = {};
    auto* symbol = reinterpret_cast<PSYMBOL_INFO>(storage);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = symbolCapacity;
    DWORD64 displacement = 0;
    // With export-only symbols, DbgHelp may return the nearest preceding export.
    if (symbols.Find(address, symbol, displacement)
        && (displacement == 0 || displacement < symbol->Size)) {
        report.Append(" %.*s+0x%llX", static_cast<int>(symbolCapacity - 1), symbol->Name, displacement);
    }
    report.Append("\r\n");
}

// Keeping the unwind state in a separate frame avoids reserving it for stack overflows.
__declspec(noinline) void Append_Stack(Report& report, const CONTEXT& captured)
{
    const Symbols symbols;
    CONTEXT context = captured;
    STACKFRAME64 frame{};
    frame.AddrPC = {context.Rip, 0, AddrModeFlat};
    frame.AddrStack = {context.Rsp, 0, AddrModeFlat};
    frame.AddrFrame = {context.Rsp, 0, AddrModeFlat};

    report.Append("Stack trace:\r\n");
    Append_Frame(report, symbols, 0, captured.Rip);
    unsigned index = 1;
    auto previousPC = captured.Rip;
    auto previousSP = captured.Rsp;
    for (unsigned step = 0; index < 32 && step < 32 && report.remaining > 1; ++step) {
        if (!symbols.Walk(frame, context) || !frame.AddrPC.Offset) break;
        const auto pc = frame.AddrPC.Offset;
        const auto sp = frame.AddrStack.Offset;
        if (pc == previousPC && sp == previousSP) {
            // The first step can return the captured frame, which is already printed.
            if (step == 0) continue;
            break;
        }
        Append_Frame(report, symbols, index++, pc);
        previousPC = pc;
        previousSP = sp;
    }
}

void Append_Instruction_Bytes(Report& report, DWORD64 address)
{
    unsigned char bytes[32];
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), bytes, sizeof(bytes), nullptr)) {
        report.Append("Instruction bytes unavailable.\r\n");
        return;
    }

    report.Append("Instruction bytes:");
    for (const auto byte : bytes) report.Append(" %02X", static_cast<unsigned int>(byte));
    report.Append("\r\n");
}

} // namespace

void ExceptionReport::Format(char* destination, std::size_t capacity, const EXCEPTION_POINTERS* exception)
{
    if (!destination || capacity == 0) return;
    destination[0] = '\0';
    Report report{destination, capacity};
    const auto* record = exception ? exception->ExceptionRecord : nullptr;
    const auto* context = exception ? exception->ContextRecord : nullptr;

    if (record) Append_Exception(report, *record);
    else report.Append("Exception record unavailable.\r\n");

    if (!context) {
        report.Append("x64 register context unavailable.\r\n");
        return;
    }

    const bool hasControl = (context->ContextFlags & CONTEXT_CONTROL) == CONTEXT_CONTROL;
    const bool hasInteger = (context->ContextFlags & CONTEXT_INTEGER) == CONTEXT_INTEGER;
    report.Append("\r\nx64 register context (flags %08lX):\r\n", context->ContextFlags);
    if (hasControl) {
        report.Append("RIP=%016llX RSP=%016llX EFLAGS=%08lX\r\n",
            context->Rip, context->Rsp, context->EFlags);
    }
    if (hasInteger) {
        report.Append("RAX=%016llX RBX=%016llX RCX=%016llX RDX=%016llX\r\n",
            context->Rax, context->Rbx, context->Rcx, context->Rdx);
        report.Append("RSI=%016llX RDI=%016llX RBP=%016llX\r\n",
            context->Rsi, context->Rdi, context->Rbp);
        report.Append("R8 =%016llX R9 =%016llX R10=%016llX R11=%016llX\r\n",
            context->R8, context->R9, context->R10, context->R11);
        report.Append("R12=%016llX R13=%016llX R14=%016llX R15=%016llX\r\n",
            context->R12, context->R13, context->R14, context->R15);
    }

    if (hasControl && context->Rip && report.remaining > 1
        && (!record || record->ExceptionCode != EXCEPTION_STACK_OVERFLOW)) {
        Append_Instruction_Bytes(report, context->Rip);
        Append_Stack(report, *context);
    }
}
