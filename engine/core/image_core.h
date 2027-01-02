#ifndef CORE_IMAGE_H
#define CORE_IMAGE_H

#include <stdbool.h>
#include <math.h>





/// CPU container for 8-bit raw pixel data.
typedef struct ImageData
{
    unsigned char* pixels;
    int width;
    int height;
    int channels; ///< Number of channels per pixel (load functions always output 4 = RGBA).
} ImageData;



/// Loads an image file into CPU RAM, forced to 4-channel RGBA.
/// @param inverted If true, flips the image vertically on load.
/// @return Decoded image (`pixels` is NULL on failure); caller must release with `Image_Free`.
/// @note Mutates global `stb_image` vertical-flip state (not thread-safe).
ImageData Image_Load(const char* filepath, bool inverted);

/// Decodes an image from a memory buffer into CPU RAM, forced to 4-channel RGBA.
/// @param inverted If true, flips the image vertically on load.
/// @return Decoded image (`pixels` is NULL on failure); caller must release with `Image_Free`.
/// @note Mutates global `stb_image` vertical-flip state (not thread-safe).
ImageData Image_LoadFromMemory(const unsigned char* buffer, int length, bool inverted);

/// Rotates an image's pixel buffer 90 degrees clockwise in place, swapping `width` and `height`.
/// No-op if `img` or `img->pixels` is NULL, dimensions/channels are non-positive, or allocation fails.
void Image_Rotate90CW(ImageData* img);

/// Rotates an image's pixel buffer 90 degrees counter-clockwise in place, swapping `width` and `height`.
/// No-op if `img` or `img->pixels` is NULL, dimensions/channels are non-positive, or allocation fails.
void Image_Rotate90CCW(ImageData* img);

/// Frees the pixel buffer and sets `data->pixels` to NULL (leaves dimensions unchanged).
void Image_Free(ImageData* data);





/// CPU container for floating-point (HDR) raw pixel data.
typedef struct ImageDataFloat
{
    float* pixels;
    int width;
    int height;
    int channels; ///< Number of channels per pixel (load functions always output 3 = RGB).
} ImageDataFloat;



/// Loads an HDR image file into CPU RAM, forced to 3-channel RGB.
/// @param inverted If true, flips the image vertically on load.
/// @return Decoded image (`pixels` is NULL on failure); caller must release with `Image_FreeFloat`.
/// @note Replaces NaN/Inf with 0 and clamps values above 10000.0; not thread-safe.
ImageDataFloat Image_LoadFloat(const char* filepath, bool inverted);

/// Decodes an HDR image from a memory buffer into CPU RAM, forced to 3-channel RGB.
/// @param inverted If true, flips the image vertically on load.
/// @return Decoded image (`pixels` is NULL on failure); caller must release with `Image_FreeFloat`.
/// @note Replaces NaN/Inf with 0 and clamps values above 10000.0; not thread-safe.
ImageDataFloat Image_LoadFloatFromMemory(const unsigned char* buffer, int length, bool inverted);

/// Frees the HDR pixel buffer and sets `data->pixels` to NULL (leaves dimensions unchanged).
void Image_FreeFloat(ImageDataFloat* data);





#endif // CORE_IMAGE_H