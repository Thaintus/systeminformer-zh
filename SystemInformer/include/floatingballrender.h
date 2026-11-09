/*
 * This file is part of System Informer.
 *
 * Shared, allocation-free pixel conversion for the floating monitor and its
 * headless regression tests. Both buffers are top-down, tightly packed BGRA.
 */

#ifndef PH_FLOATINGBALLRENDER_H
#define PH_FLOATINGBALLRENDER_H

#define PH_FBP_RENDER_SCALE 4

FORCEINLINE BOOLEAN PhFbpDownsampleCircular(
    _In_ const ULONG *Source,
    _Out_ ULONG *Destination,
    _In_ LONG Diameter
    )
{
    LONG sourceDiameter;
    const ULONG samples = PH_FBP_RENDER_SCALE * PH_FBP_RENDER_SCALE;
    LONGLONG radiusSquared;

    if (!Source || !Destination || Diameter <= 0 || Diameter > MAXLONG / PH_FBP_RENDER_SCALE)
        return FALSE;
    sourceDiameter = Diameter * PH_FBP_RENDER_SCALE;
    if ((SIZE_T)sourceDiameter > (SIZE_T)-1 / sizeof(ULONG) / (SIZE_T)sourceDiameter)
        return FALSE;
    radiusSquared = (LONGLONG)sourceDiameter * sourceDiameter;

    for (LONG y = 0; y < Diameter; y++)
    {
        for (LONG x = 0; x < Diameter; x++)
        {
            ULONG blue = 0, green = 0, red = 0, covered = 0;

            for (LONG sy = 0; sy < PH_FBP_RENDER_SCALE; sy++)
            {
                LONG sourceY = y * PH_FBP_RENDER_SCALE + sy;
                LONGLONG dy = (LONGLONG)sourceY * 2 + 1 - sourceDiameter;
                const ULONG *row = Source + (SIZE_T)sourceY * sourceDiameter;

                for (LONG sx = 0; sx < PH_FBP_RENDER_SCALE; sx++)
                {
                    LONG sourceX = x * PH_FBP_RENDER_SCALE + sx;
                    LONGLONG dx = (LONGLONG)sourceX * 2 + 1 - sourceDiameter;

                    // Sample centres give a symmetric circle, independent of
                    // GDI's ellipse-region rasterization or its unused alpha.
                    if (dx * dx + dy * dy <= radiusSquared)
                    {
                        ULONG pixel = row[sourceX];

                        blue += pixel & 0xff;
                        green += (pixel >> 8) & 0xff;
                        red += (pixel >> 16) & 0xff;
                        covered++;
                    }
                }
            }

            // Divide colours by ALL samples, not only the covered ones. This
            // premultiplies coverage without a second rounding step or fringe.
            Destination[(SIZE_T)y * Diameter + x] =
                ((blue + samples / 2) / samples) |
                (((green + samples / 2) / samples) << 8) |
                (((red + samples / 2) / samples) << 16) |
                (((covered * 255 + samples / 2) / samples) << 24);
        }
    }

    return TRUE;
}

#endif
