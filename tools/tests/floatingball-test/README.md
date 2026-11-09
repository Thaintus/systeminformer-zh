# Floating monitor logic regression

This native C executable includes `SystemInformer/include/floatingballlogic.h`,
the same calculations called by `floatingball.c`. It creates no windows, starts
no System Informer process and changes no application settings. Compiler and
test outputs go to a unique temporary directory by default.

Run in a Visual Studio developer PowerShell:

```powershell
./tools/tests/floatingball-test/run.ps1
```

Or supply the installed toolchain's environment script:

```powershell
./tools/tests/floatingball-test/run.ps1 -VcVarsPath 'C:/path/to/VC/Auxiliary/Build/vcvarsall.bat'
```

Use `-Architecture x86` with `-VcVarsPath` to exercise the 32-bit build. The x64
test additionally checks 100,000 rate cases against an independent 128-bit
multiply/divide oracle. Both builds check known rate and saturation values,
work-area clipping, negative monitor coordinates, taskbar offsets, tiny work
areas, representative DPI sizes, all four edges, odd/even half hiding, threshold
boundaries and interrupted animation interpolation.

These calculations do not verify OS event delivery, mouse capture, actual monitor
selection, rendering, popup focus or DPI messages. Those require a separate GUI
regression run.
