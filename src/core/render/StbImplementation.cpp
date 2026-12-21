// The stb libraries are header-only: every file that includes them sees declarations only, and the
// code itself is compiled here, once, by defining the *_IMPLEMENTATION macros before including them.

// Third-party code: its warnings are not ours to fix.
#pragma warning(push, 0)

#define STB_RECT_PACK_IMPLEMENTATION
#include <stb/stb_rect_pack.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include <stb/stb_truetype.h>

// PNG only: the mod's pictures are PNG files, and fewer formats means less code to trust.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include <stb/stb_image.h>

#pragma warning(pop)
