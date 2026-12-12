/* Exercises the production pixel filter without creating a window. */
#include <windows.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../../SystemInformer/include/floatingballrender.h"

_Static_assert(PH_FBP_RENDER_SCALE == 4, "Update the independent 4x sampling contract if the production scale changes.");

static unsigned long long Checks;
#define CHECK(Expression) do { \
    Checks++; \
    if (!(Expression)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #Expression); \
        exit(1); \
    } \
} while (0)

/* Independent oracle: floating-point destination coordinates, rather than the
 * filter's integer source-space geometry. All coordinates are binary-exact. */
static BOOLEAN ReferenceInside(LONG diameter, LONG x, LONG y)
{
    double dx = ((double)x + 0.5) / 4.0 - (double)diameter / 2.0;
    double dy = ((double)y + 0.5) / 4.0 - (double)diameter / 2.0;
    double radius = (double)diameter / 2.0;
    return dx * dx + dy * dy <= radius * radius;
}

static ULONG ReferencePixel(const ULONG *source, LONG diameter, LONG x, LONG y)
{
    unsigned sums[4] = { 0, 0, 0, 0 };
    LONG sx, sy;
    for (sy = y * 4; sy < y * 4 + 4; sy++)
    {
        for (sx = x * 4; sx < x * 4 + 4; sx++)
        {
            if (ReferenceInside(diameter, sx, sy))
            {
                ULONG pixel = source[(size_t)sy * (size_t)diameter * 4 + sx];
                sums[0] += pixel & 255;
                sums[1] += (pixel >> 8) & 255;
                sums[2] += (pixel >> 16) & 255;
                sums[3] += 255;
            }
        }
    }
    return (ULONG)((double)sums[0] / 16.0 + 0.5) |
        ((ULONG)((double)sums[1] / 16.0 + 0.5) << 8) |
        ((ULONG)((double)sums[2] / 16.0 + 0.5) << 16) |
        ((ULONG)((double)sums[3] / 16.0 + 0.5) << 24);
}

static void CheckPremultiplied(ULONG pixel)
{
    ULONG alpha = pixel >> 24;
    CHECK((pixel & 255) <= alpha);
    CHECK(((pixel >> 8) & 255) <= alpha);
    CHECK(((pixel >> 16) & 255) <= alpha);
    if (alpha == 0) CHECK(pixel == 0);
}

static void TestDiameter(LONG diameter, BOOLEAN requireOpaqueCenter)
{
    size_t count = (size_t)diameter * diameter;
    size_t sourceCount = count * 16;
    ULONG *sourceAllocation = (ULONG *)malloc((sourceCount + 2) * sizeof(ULONG));
    ULONG *outputAllocation = (ULONG *)malloc((count + 2) * sizeof(ULONG));
    ULONG *source, *output;
    unsigned partial = 0, transparent = 0, opaque = 0;
    LONG x, y;
    size_t index;
    CHECK(sourceAllocation && outputAllocation);
    source = sourceAllocation + 1;
    output = outputAllocation + 1;
    sourceAllocation[0] = source[sourceCount] = 0x12345678;
    outputAllocation[0] = output[count] = 0x98765432;
    /* Variable source alpha must be ignored: GDI does not preserve it. */
    for (index = 0; index < sourceCount; index++)
        source[index] = 0x00d08030 | ((ULONG)(index & 255) << 24);
    memset(output, 0xcd, count * sizeof(ULONG));
    CHECK(PhFbpDownsampleCircular(source, output, diameter));
    for (y = 0; y < diameter; y++)
    {
        for (x = 0; x < diameter; x++)
        {
            ULONG pixel = output[(size_t)y * diameter + x];
            ULONG alpha = pixel >> 24;
            CHECK(pixel == ReferencePixel(source, diameter, x, y));
            CheckPremultiplied(pixel);
            CHECK(pixel == output[(size_t)y * diameter + (diameter - 1 - x)]);
            CHECK(pixel == output[(size_t)(diameter - 1 - y) * diameter + x]);
            CHECK(pixel == output[(size_t)x * diameter + y]);
            if (alpha == 0) transparent++;
            else if (alpha == 255) opaque++;
            else partial++;
        }
    }
    CHECK(partial > 0);
    if (requireOpaqueCenter)
    {
        CHECK(transparent > 0 && opaque > 0);
        CHECK(output[0] == 0 && output[count - 1] == 0);
        CHECK(output[diameter - 1] == 0 && output[count - diameter] == 0);
        CHECK(output[(size_t)(diameter / 2) * diameter + diameter / 2] == 0xffd08030);
    }
    for (index = 0; index < sourceCount; index++)
        CHECK(source[index] == (0x00d08030 | ((ULONG)(index & 255) << 24)));
    CHECK(sourceAllocation[0] == 0x12345678 && source[sourceCount] == 0x12345678);
    CHECK(outputAllocation[0] == 0x98765432 && output[count] == 0x98765432);
    free(outputAllocation);
    free(sourceAllocation);
}

static void TestSizeDpiMatrix(void)
{
    const LONG sizes[] = { 56, 64, 72, 84 };
    const LONG dpis[] = { 96, 120, 144, 192, 288 };
    size_t i, j;
    for (i = 0; i < ARRAYSIZE(sizes); i++)
    {
        for (j = 0; j < ARRAYSIZE(dpis); j++)
        {
            LONG diameter = MulDiv(sizes[i], dpis[j], 96);
            TestDiameter(diameter, TRUE);
            printf("PASS logical=%ld DPI=%ld pixels=%ld\n", sizes[i], dpis[j], diameter);
        }
    }
}

static void TestKnownAveragesAndClipping(void)
{
    ULONG source[32 * 32] = { 0 };
    ULONG output[8 * 8];
    ULONG poisoned[32 * 32];
    ULONG clean[8 * 8];
    LONG x, y;
    unsigned sample = 0;
    for (y = 12; y < 16; y++)
        for (x = 12; x < 16; x++, sample++)
            source[y * 32 + x] = ((sample & 1) ? 0xff000000 : 0) |
                (sample << 16) | ((255 - sample * 8) << 8) | (sample * 16);
    CHECK(PhFbpDownsampleCircular(source, output, 8));
    /* B=mean(0..240 step16)=120, G=195, R=round(mean(0..15))=8. */
    CHECK(output[3 * 8 + 3] == 0xff08c378);
    CHECK(output[4 * 8 + 4] == 0xff000000);

    for (y = 0; y < 32; y++)
        for (x = 0; x < 32; x++)
        {
            source[y * 32 + x] = 0x00c08040;
            poisoned[y * 32 + x] = ReferenceInside(8, x, y) ? 0xffc08040 : 0xffff00ff;
        }
    CHECK(PhFbpDownsampleCircular(source, clean, 8));
    CHECK(PhFbpDownsampleCircular(poisoned, output, 8));
    /* Exterior magenta must not bleed into the partially transparent edge. */
    CHECK(memcmp(clean, output, sizeof(output)) == 0);
    for (x = 0; x < 64; x++) CHECK(output[x] == ReferencePixel(poisoned, 8, x % 8, x / 8));
}

static void TestRandomPixels(LONG diameter)
{
    const LONG width = diameter * 4;
    size_t count = (size_t)diameter * diameter;
    ULONG *source = (ULONG *)malloc(count * 16 * sizeof(ULONG));
    ULONG *output = (ULONG *)malloc(count * sizeof(ULONG));
    ULONG seed = 0xa1b2c3d4;
    size_t i;
    LONG x, y;
    CHECK(source && output);
    for (i = 0; i < (size_t)width * width; i++)
    {
        seed = seed * 1664525u + 1013904223u;
        source[i] = seed;
    }
    CHECK(PhFbpDownsampleCircular(source, output, diameter));
    for (y = 0; y < diameter; y++)
        for (x = 0; x < diameter; x++)
        {
            ULONG pixel = output[(size_t)y * diameter + x];
            CHECK(pixel == ReferencePixel(source, diameter, x, y));
            CheckPremultiplied(pixel);
        }
    free(output);
    free(source);
}

static void TestInvalidAndGuardedBuffers(void)
{
    ULONG source = 0, output = 0x12345678;
    SYSTEM_INFO info;
    LONG diameter;
    CHECK(!PhFbpDownsampleCircular(NULL, &output, 1));
    CHECK(!PhFbpDownsampleCircular(&source, NULL, 1));
    CHECK(!PhFbpDownsampleCircular(&source, &output, 0));
    CHECK(!PhFbpDownsampleCircular(&source, &output, -1));
    CHECK(!PhFbpDownsampleCircular(&source, &output, LONG_MIN));
    CHECK(!PhFbpDownsampleCircular(&source, &output, LONG_MAX / 4 + 1));
#if defined(_M_IX86)
    CHECK(!PhFbpDownsampleCircular(&source, &output, 8192));
#endif
    CHECK(output == 0x12345678 && source == 0);
    GetSystemInfo(&info);
    for (diameter = 1; diameter <= 5; diameter++)
    {
        size_t count = (size_t)diameter * diameter;
        BYTE *sourcePages = (BYTE *)VirtualAlloc(NULL, info.dwPageSize * 2,
            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        BYTE *outputPages = (BYTE *)VirtualAlloc(NULL, info.dwPageSize * 2,
            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        ULONG *guardedSource, *guardedOutput;
        DWORD oldProtect;
        size_t i;
        CHECK(sourcePages && outputPages);
        CHECK(VirtualProtect(sourcePages + info.dwPageSize, info.dwPageSize, PAGE_NOACCESS, &oldProtect));
        CHECK(VirtualProtect(outputPages + info.dwPageSize, info.dwPageSize, PAGE_NOACCESS, &oldProtect));
        guardedSource = (ULONG *)(sourcePages + info.dwPageSize) - count * 16;
        guardedOutput = (ULONG *)(outputPages + info.dwPageSize) - count;
        for (i = 0; i < count * 16; i++) guardedSource[i] = 0x00ffffff;
        CHECK(PhFbpDownsampleCircular(guardedSource, guardedOutput, diameter));
        for (i = 0; i < count; i++)
            CHECK(guardedOutput[i] == ReferencePixel(guardedSource, diameter, (LONG)(i % diameter), (LONG)(i / diameter)));
        CHECK(VirtualFree(sourcePages, 0, MEM_RELEASE));
        CHECK(VirtualFree(outputPages, 0, MEM_RELEASE));
    }
}

static void TestOffscreenGdi(void)
{
    const LONG diameter = 84, sourceWidth = diameter * 4;
    BITMAPINFO info = { 0 };
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bitmap, oldBitmap;
    HPEN pen, oldPen;
    HFONT font, oldFont;
    ULONG *pixels = NULL;
    ULONG output[84 * 84];
    LONG x, y;
    unsigned brightPixels = 0;
    CHECK(dc != NULL);
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = sourceWidth;
    info.bmiHeader.biHeight = -sourceWidth;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void **)&pixels, NULL, 0);
    CHECK(bitmap && pixels);
    oldBitmap = (HBITMAP)SelectObject(dc, bitmap);
    CHECK(oldBitmap != NULL);
    for (y = 0; y < sourceWidth; y++)
        for (x = 0; x < sourceWidth; x++) pixels[y * sourceWidth + x] = 0x00130d07;
    pen = CreatePen(PS_SOLID, 4, RGB(220, 180, 100));
    CHECK(pen != NULL);
    oldPen = (HPEN)SelectObject(dc, pen);
    CHECK(MoveToEx(dc, 20, 40, NULL));
    CHECK(LineTo(dc, 300, 260));
    font = CreateFontW(-52, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    CHECK(font != NULL);
    oldFont = (HFONT)SelectObject(dc, font);
    CHECK(SetBkMode(dc, TRANSPARENT) != 0);
    CHECK(SetTextColor(dc, RGB(255, 255, 255)) != CLR_INVALID);
    CHECK(TextOutW(dc, 80, 130, L"42%", 3));
    CHECK(GdiFlush());
    CHECK(PhFbpDownsampleCircular(pixels, output, diameter));
    for (y = 0; y < diameter; y++)
        for (x = 0; x < diameter; x++)
        {
            ULONG pixel = output[y * diameter + x];
            CHECK(pixel == ReferencePixel(pixels, diameter, x, y));
            CheckPremultiplied(pixel);
            if ((pixel & 255) > 100) brightPixels++;
        }
    CHECK(brightPixels > 20);
    CHECK(SelectObject(dc, oldFont) == font);
    CHECK(SelectObject(dc, oldPen) == pen);
    CHECK(SelectObject(dc, oldBitmap) == bitmap);
    CHECK(DeleteObject(font));
    CHECK(DeleteObject(pen));
    CHECK(DeleteObject(bitmap));
    CHECK(DeleteDC(dc));
    puts("PASS offscreen 32bpp top-down GDI DIB, line and text (no windows)");
}

int main(void)
{
    const LONG oddSizes[] = { 1, 2, 3, 4, 5, 55, 57, 63, 65, 83, 85 };
    size_t i;
    TestInvalidAndGuardedBuffers();
    TestKnownAveragesAndClipping();
    // Compare every channel with the original per-sample coverage rule for
    // tiny blocks, odd/even centres, and the largest 300% DPI preset.
    for (LONG diameter = 1; diameter <= 8; diameter++) TestRandomPixels(diameter);
    TestRandomPixels(57);
    TestRandomPixels(84);
    TestRandomPixels(252);
    for (i = 0; i < ARRAYSIZE(oddSizes); i++) TestDiameter(oddSizes[i], oddSizes[i] >= 8);
    TestSizeDpiMatrix();
    TestOffscreenGdi();
    printf("Floating ball pixel rendering: %llu checks passed.\n", Checks);
    puts("Scope: production shared pixel filter and offscreen GDI only; no window/compositor/GUI acceptance.");
    return 0;
}
