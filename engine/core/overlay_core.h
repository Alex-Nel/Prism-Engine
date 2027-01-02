#ifndef OVERLAY_CORE_H
#define OVERLAY_CORE_H


#include <stdint.h>
#include <stdbool.h>
#include "resource_core.h"



// Compact vertex format used by the generic 2D overlay renderer.
typedef struct OverlayVertex
{
    float position[2];
    float uv[2];
    uint8_t color[4];
} OverlayVertex;



// Flags for an overlay draw command
enum
{
    OVERLAY_CMD_SDF = 1u << 0   // Texture alpha is a signed distance field (SDF font atlas)
};



// A command to draw an overlay
typedef struct OverlayDrawCmd
{
    uint32_t index_offset;
    uint32_t index_count;
    TextureHandle texture;
    float clip_x;
    float clip_y;
    float clip_w;
    float clip_h;
    uint32_t flags;
} OverlayDrawCmd;



// A list of overlay draw commands
typedef struct OverlayDrawList
{
    OverlayVertex* vertices;
    uint32_t vertex_count;
    uint32_t vertex_capacity;

    uint16_t* indices;
    uint32_t index_count;
    uint32_t index_capacity;

    OverlayDrawCmd* commands;
    uint32_t command_count;
    uint32_t command_capacity;
} OverlayDrawList;





/// Initializes an overlay draw list to empty (no-op if NULL).
void OverlayDrawList_Init(OverlayDrawList* list);

/// Clears vertex, index, and command counts while retaining allocated capacity (no-op if NULL).
void OverlayDrawList_Reset(OverlayDrawList* list);

/// Frees all backing buffers and zeroes the draw list (no-op if NULL).
void OverlayDrawList_Free(OverlayDrawList* list);

/// Copies all geometry and commands from `source` into `destination`, reusing existing capacity.
/// @return false if either pointer is NULL, `source->vertex_count > 65535`, a non-empty source buffer is NULL, or allocation fails.
/// @note Self-copy (`destination == source`) returns true as a no-op; allocation failure leaves `destination` reset.
bool OverlayDrawList_Copy(OverlayDrawList* destination, const OverlayDrawList* source);

/// Copies raw vertex, index, and command arrays into `destination`, reusing existing capacity.
/// @return false if `destination` is NULL, `vertex_count > 65535`, or allocation fails.
/// @pre Source arrays must not alias `destination`'s own buffers; non-zero counts require non-NULL pointers.
bool OverlayDrawList_Assign(OverlayDrawList* destination,
    const OverlayVertex* vertices, uint32_t vertex_count,
    const uint16_t* indices, uint32_t index_count,
    const OverlayDrawCmd* commands, uint32_t command_count);





/// Appends a colored textured quad (2 triangles, 4 vertices), batching with the previous command when state matches.
/// @param flags Bitmask of `OVERLAY_CMD_*` flags.
/// @note No-op if `list` is NULL, the 65535-vertex 16-bit index cap is exceeded (logs warning), or allocation fails.
void OverlayDrawList_AddQuad(OverlayDrawList* list,
    float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3,
    float u0, float v0, float u1, float v1, float u2, float v2, float u3, float v3,
    uint8_t r, uint8_t g, uint8_t b, uint8_t a,
    TextureHandle texture,
    float clip_x, float clip_y, float clip_w, float clip_h,
    uint32_t flags);

/// Appends an axis-aligned colored textured rectangle with `flags = 0` and top-left `(x, y)`.
/// @note Silently dropped if `list` is NULL, vertex capacity (65535) is exceeded, or allocation fails.
void OverlayDrawList_AddRect(OverlayDrawList* list,
    float x, float y, float w, float h,
    float u0, float v0, float u1, float v1,
    uint8_t r, uint8_t g, uint8_t b, uint8_t a,
    TextureHandle texture,
    float clip_x, float clip_y, float clip_w, float clip_h);





#endif // OVERLAY_CORE_H