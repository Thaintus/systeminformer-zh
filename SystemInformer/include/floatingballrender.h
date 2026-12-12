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
    const LONG halfSpan = PH_FBP_RENDER_SCALE - 1;
    LONGLONG radiusSquared;

    if (!Source || !Destination || Diameter <= 0 || Diameter > MAXLONG / PH_FBP_RENDER_SCALE)
        return FALSE;
    sourceDiameter = Diameter * PH_FBP_RENDER_SCALE;
    if ((SIZE_T)sourceDiameter > (SIZE_T)-1 / sizeof(ULONG) / (SIZE_T)sourceDiameter)
        return FALSE;
    radiusSquared = (LONGLONG)sourceDiameter * sourceDiameter;

    for (LONG y = 0; y < Diameter; y++)
    {
        LONGLONG centerY = (2LL * y + 1) * PH_FBP_RENDER_SCALE - sourceDiameter;
        LONGLONG distanceY = centerY < 0 ? -centerY : centerY;
        LONGLONG farY = distanceY + halfSpan;
        LONGLONG nearY = distanceY > halfSpan ? distanceY - halfSpan : 0;
        LONGLONG insideLimit = radiusSquared - farY * farY;
        LONGLONG outsideLimit = radiusSquared - nearY * nearY;
        ULONG *output = Destination + (SIZE_T)y * Diameter;

        for (LONG x = 0; x < Diameter; x++)
        {
            LONGLONG centerX = (2LL * x + 1) * PH_FBP_RENDER_SCALE - sourceDiameter;
            LONGLONG distanceX = centerX < 0 ? -centerX : centerX;
            LONGLONG farX = distanceX + halfSpan;
            ULONG redBlue = 0, green = 0, covered = 0;

            // In doubled source coordinates, the four sample centres on each
            // axis span [-3, 3] around the block centre. Only boundary blocks
            // need the individual circle tests.
            if (farX * farX <= insideLimit)
            {
                covered = samples;
                for (LONG sy = 0; sy < PH_FBP_RENDER_SCALE; sy++)
                {
                    const ULONG *row = Source + (SIZE_T)(y * PH_FBP_RENDER_SCALE + sy) * sourceDiameter +
                        x * PH_FBP_RENDER_SCALE;

                    for (LONG sx = 0; sx < PH_FBP_RENDER_SCALE; sx++)
                    {
                        ULONG pixel = row[sx];

                        redBlue += pixel & 0x00ff00ff;
                        green += (pixel >> 8) & 0xff;
                    }
                }
            }
            else
            {
                LONGLONG nearX = distanceX > halfSpan ? distanceX - halfSpan : 0;

                if (nearX * nearX > outsideLimit)
                {
                    output[x] = 0;
                    continue;
                }

                for (LONG sy = 0; sy < PH_FBP_RENDER_SCALE; sy++)
                {
                    LONG sourceY = y * PH_FBP_RENDER_SCALE + sy;
                    LONGLONG dy = centerY - halfSpan + 2 * sy;
                    const ULONG *row = Source + (SIZE_T)sourceY * sourceDiameter + x * PH_FBP_RENDER_SCALE;

                    for (LONG sx = 0; sx < PH_FBP_RENDER_SCALE; sx++)
                    {
                        LONGLONG dx = centerX - halfSpan + 2 * sx;

                        if (dx * dx + dy * dy <= radiusSquared)
                        {
                            ULONG pixel = row[sx];

                            redBlue += pixel & 0x00ff00ff;
                            green += (pixel >> 8) & 0xff;
                            covered++;
                        }
                    }
                }
            }

            // Each 16-bit lane holds at most 16 * 255 + 8, so the red and blue
            // sums can share one addition. Divide by all samples to premultiply.
            output[x] =
                (((redBlue + 0x00010001 * (samples / 2)) / samples) & 0x00ff00ff) |
                (((green + samples / 2) / samples) << 8) |
                (((covered * 255 + samples / 2) / samples) << 24);
        }
    }

    return TRUE;
}

#endif
