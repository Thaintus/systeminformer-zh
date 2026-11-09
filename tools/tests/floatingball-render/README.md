# Floating ball pixel rendering regression

Compile and run the actual `SystemInformer/include/floatingballrender.h` pixel
filter without starting System Informer or creating any window:

```powershell
./tools/tests/floatingball-render/run.ps1 -VcVarsPath C:/BuildTools/ScrcpyGUI/VC/Auxiliary/Build/vcvarsall.bat -Architecture x64
./tools/tests/floatingball-render/run.ps1 -VcVarsPath C:/BuildTools/ScrcpyGUI/VC/Auxiliary/Build/vcvarsall.bat -Architecture x86
```

Coverage:

- Logical sizes 56, 64, 72 and 84 at 96/120/144/192/288 DPI, plus tiny and odd sizes.
- Independent floating-point circle oracle, transparent corners, partial-alpha
  perimeter, opaque center, horizontal/vertical/diagonal symmetry.
- Premultiplied BGRA bounds, exact known sample means, ignored source alpha,
  and exclusion of bright pixels outside the circle from edge averaging.
- Deterministic random colors, source immutability, write canaries, invalid
  arguments, 32-bit allocation-size overflow rejection and end guard pages.
- Actual offscreen GDI text/line drawing into a top-down 32bpp DIB, followed by
  the shared production filter and comparison with the independent oracle.

The test does **not** call `UpdateLayeredWindow`, create windows, exercise the
desktop compositor, inspect GUI output, or validate the application's complete
painting path. It verifies pixel math and the offscreen DIB contract only.
