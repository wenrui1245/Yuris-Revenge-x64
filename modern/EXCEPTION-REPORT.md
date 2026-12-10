# x64 exception reports

The x64 exception handler writes the report to `except.txt` before terminating.
It records the exception code and full instruction and access
addresses, the general-purpose registers, and the instruction bytes when readable.
It distinguishes read, write, and execute faults. Version, build, and CPU
information are appended by the game.

When system DbgHelp is available, the report walks up to 32 frames from a copy of
the captured x64 context. The stack trace lists each address with its module and
relative offset when known, and the function name when the symbol covers that
address. The exception and register details are written into the report before
symbol lookup. Stack-overflow records skip instruction reads and stack walking.
[StackWalk64](https://learn.microsoft.com/windows/win32/api/dbghelp/nf-dbghelp-stackwalk64)
[SymFromAddr](https://learn.microsoft.com/windows/win32/api/dbghelp/nf-dbghelp-symfromaddr)

`yr_exception_report_check` triggers a controlled access violation above 4 GiB.
It checks the fault address, instruction pointer, symbol, and caller frame.
Its synthetic records also cover an unresolved address, execute faults, missing
context, stack-overflow formatting, and output buffer bounds.

```powershell
cmake --preset v145-x64
cmake --build --preset v145-x64
ctest --preset v145-x64 -R yr_exception_report_check
```

See [game exit handling](GAME-EXIT.md) for the exit status and cleanup behavior.
