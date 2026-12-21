# stb

Single-file libraries by Sean Barrett, from https://github.com/nothings/stb. Public domain or MIT,
at your choice; see [LICENSE](LICENSE).

| File | Version | Used for |
|---|---|---|
| `stb_truetype.h` | 1.28 | Reading TrueType fonts and rasterizing glyphs |
| `stb_rect_pack.h` | 1.02 | Packing glyphs into font atlases |
| `stb_image.h` | 2.34 | Reading the mod's PNG pictures (built with PNG support only) |

The files are unmodified. Their implementation is compiled once, in `src/core/render/StbImplementation.cpp`.
