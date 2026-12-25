#!/usr/bin/env python3
"""Sunlight geometry stays visible when a fighter rotates."""
import os
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = r'''
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <math.h>
#include <assert.h>
#include <stdio.h>
static float gfx_shake_dx, gfx_shake_dy;
#include "src/engine/graphics/geometry.inc"
int main(void) {
    for (int a = 0; a < 360; a += 5) {
        float ang = (float)(a * M_PI / 180.0);
        float ca = cosf(ang), sa = sinf(ang);
        float min_alpha = 255, max_alpha = 0, bright_score = -100, dark_score = 100;
        int bright_alpha = -1, dark_alpha = 256;
        geo_reset();
        assert(geo_tex_sunlight(75, 75, ang, 1, 50, 50, 0.70f));
        assert(geo_vn == 4 && geo_in == 6);
        for (int i=0; i<4; i++) {
            GeoVert v = geo_verts[i];
            int alpha = v.c >> 24;
            float score = v.x - v.y;
            assert(alpha >= 14 && alpha <= 54);
            assert((v.c & 0xffffffu) == 0xffffffu);
            if (alpha < min_alpha) min_alpha = alpha;
            if (alpha > max_alpha) max_alpha = alpha;
            if (score > bright_score) { bright_score = score; bright_alpha = alpha; }
            if (score < dark_score) { dark_score = score; dark_alpha = alpha; }
            /* All corners and UVs follow the original rotated texture. */
            float lx = (v.u - 0.5f) * 50, ly = (v.v - 0.5f) * 50;
            assert(fabsf(v.x - (100 + ca*lx - sa*ly)) < 0.001f);
            assert(fabsf(v.y - (100 + sa*lx + ca*ly)) < 0.001f);
        }
        assert(max_alpha - min_alpha >= 27);
        assert(bright_alpha > dark_alpha);
    }
    geo_reset();
    assert(geo_tex_sunlight(0,0,0,1,50,50,0));
    assert(geo_vn == 0);
    puts("sunlight is visible, directional and follows rotated cube texture OK");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix="cb4-sun-") as d:
    src, exe = Path(d) / "test.c", Path(d) / "test"
    src.write_text(SOURCE)
    subprocess.run([os.environ.get("CC", "cc"), "-std=c99", "-ffunction-sections", "-fdata-sections",
                    "-I", str(ROOT), str(src), "-Wl,--gc-sections", "-lm", "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
