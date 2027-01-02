#ifndef FONT_H
#define FONT_H


#include "external/stb_truetype.h"
#include "resource_core.h"
#include "mesh_core.h"
#include "image_core.h"
#include <stdbool.h>



// Atlas value of a glyph edge in SDF fonts. Shaders sampling SDF atlases must use the same threshold (128 / 255).
#define FONT_SDF_ONEDGE 128


/// Holds baked glyph metrics and metadata for an ASCII font atlas.
typedef struct Font
{
	char name[256];
	uint32_t id;
	bool active;

	// The texture atlas (NULL until it's uploaded)
	Texture* texture_atlas;

	// Baked character data for ASCII 32 -> 126
	stbtt_bakedchar cdata[96];

	float size;
	int atlas_width;
	int atlas_height;
	float ascent;
	float line_height;

	bool is_sdf;
} Font;





#define MAX_TEXT_LENGTH 256



/// Horizontal placement of each text line relative to the origin.
typedef enum TextHorizontalAlign
{
	TEXT_ALIGN_H_LEFT = 0,
	TEXT_ALIGN_H_CENTER = 1,
	TEXT_ALIGN_H_RIGHT = 2
} TextHorizontalAlign;



/// Vertical placement of the whole text block relative to the origin.
typedef enum TextVerticalAlign
{
	TEXT_ALIGN_V_TOP = 0,
	TEXT_ALIGN_V_CENTER = 1,
	TEXT_ALIGN_V_BOTTOM = 2
} TextVerticalAlign;



/// Describes a piece of text and its visual styling. Field order is mirrored by `Prism::TextScope`.
typedef struct TextScope
{
	char text[MAX_TEXT_LENGTH];
	Color color;
	Font* font;
	float font_size;
} TextScope;





/// Bakes 96 ASCII glyphs (32–127) from TTF memory into an RGBA atlas (white RGB, glyph alpha).
/// @param ttf_size Must be `> 0`; not used to bounds-check `ttf_data`.
/// @param[out] out_atlas Receives the allocated atlas (512–2048 px square); caller must call `Image_Free`.
/// @param name Optional font name; truncated to `MAX_NAME_LENGTH - 1`.
/// @return false on invalid arguments, allocation failure, or if glyphs do not fit in a 2048x2048 atlas.
bool Font_Bake(Font* font, const unsigned char* ttf_data, int ttf_size, float pixel_height, const char* name, ImageData* out_atlas);

/// Loads a TTF file from disk and bakes it as a bitmap RGBA atlas.
/// Sets `font->name` from the base filename; caller must call `Image_Free` on `out_atlas`.
bool Font_BakeBitmapFromFile(Font* font, const char* filepath, float pixel_height, ImageData* out_atlas);

/// Bakes 96 ASCII glyphs (32–127) from TTF memory into an SDF RGBA atlas (white RGB, distance alpha).
/// @param ttf_size Must be `> 0`; not used to bounds-check `ttf_data`.
/// @param[out] out_atlas Receives the allocated atlas (512–4096 px square); caller must call `Image_Free`.
/// @param name Optional font name; truncated to `MAX_NAME_LENGTH - 1`.
/// @return false on invalid arguments, invalid font data, allocation failure, or packing failure.
bool Font_BakeSDF(Font* font, const unsigned char* ttf_data, int ttf_size, float pixel_height, const char* name, ImageData* out_atlas);

/// Loads a TTF file from disk and bakes it as an SDF RGBA atlas.
/// Sets `font->name` from the base filename; caller must call `Image_Free` on `out_atlas`.
bool Font_BakeSDFFromFile(Font* font, const char* filepath, float pixel_height, ImageData* out_atlas);

/// Advances `xpos`/`ypos` along the baseline and computes a Y-down glyph quad and atlas UVs.
/// @param codepoint Supported range is ASCII 32–126; returns false outside this range or if any pointer is NULL.
/// @param scale Relative to baked `font->size` (values `<= 0` default to 1.0).
/// @note Bitmap fonts snap quads to integer pixels; SDF fonts keep sub-pixel positions.
bool Font_GetGlyphQuad(const Font* font, int codepoint, float* xpos, float* ypos, float scale, float* x0, float* y0, float* x1, float* y1, float* u0, float* v0, float* u1, float* v1);

/// Measures text width and height in pixels at `font_size`, optionally wrapping on spaces when `wrap_width > 0`.
/// Output pointers may be NULL (zeroed if `font` or `text` is NULL). Empty strings report one line height.
void Font_MeasureText(const Font* font, const char* text, float font_size, float wrap_width, float* out_width, float* out_height);

/// Resets a text scope to empty white text, NULL font, and a 32 px font size (no-op if NULL).
void TextScope_Init(TextScope* scope);

/// Copies text into `scope`, truncating past `MAX_TEXT_LENGTH - 1` bytes (NULL clears text; safe for self-substrings).
void TextScope_SetText(TextScope* scope, const char* text);

/// Builds one CCW quad per visible glyph in the XY plane facing +Z (Y-up world space, tangent +X).
/// @param[out] out_vertices Buffer with space for at least `max_glyphs * 4` vertices.
/// @param[out] out_indices Buffer with space for at least `max_glyphs * 6` indices.
/// @param max_glyphs Maximum number of visible (non-whitespace) quads to emit.
/// @return Number of visible glyphs written (0 on invalid input or missing font).
uint32_t Font_BuildTextMesh(const TextScope* scope, TextHorizontalAlign horizontal_align, TextVerticalAlign vertical_align, float units_per_pixel, Vertex3D* out_vertices, uint32_t* out_indices, uint32_t max_glyphs);





#endif // FONT_H