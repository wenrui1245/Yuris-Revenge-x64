# x64 diagnostic clock and CPU identification

The x64 build links `modern/cpu_clock.cpp` for the active clock entry points.
`Get_CPU_Clock` returns the Windows performance counter and
`Get_CPU_Rate` returns its ticks per second. Both expose the full 64-bit
value through the existing high and low halves. This keeps the units
consistent for the millisecond timer, which converts ticks using that rate.

`Get_RDTSC_CPU_Speed` estimates the timestamp counter rate in MHz from
three short QPC samples, caches the result, and returns zero if a usable
sample is unavailable. On machines with a fixed-rate timestamp counter,
the result describes that reference rate.

`yr_cpu_clock_check.exe` runs only in the x64 configuration. It checks
the low-half wrap, tick rate and counter values against Windows, large
sample arithmetic, invalid samples and caching.

```powershell
cmake --preset v145-x64
cmake --build --preset v145-x64
ctest --preset v145-x64 -R yr_cpu_clock_check
```

`modern/cpu_probe.cpp` caches the CPUID vendor, base family, base model and
MMX/CMOV capabilities. `Get_CPU_Type` and the statistics field retain the
base family used by the engine. `FUN_004E6190` retains the original numeric
performance profile categories. `Get_CPU_Type_Name` uses the CPUID brand
string, with the vendor ID as a fallback. `Get_CPU_Type` terminates the
optional vendor string within the supplied capacity.

`yr_cpu_probe_check.exe` runs only in the x64 configuration. It checks the
legacy profile categories using synthetic CPUID values, feature flags
against the host CPU, and the optional vendor buffer boundaries.

```powershell
ctest --preset v145-x64 -R yr_cpu_probe_check
```

The original x86 source and assembly provide the behavioral reference.
