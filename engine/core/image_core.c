#include "image_core.h"
#include "io_core.h"
#include "log_core.h"
#include <stdlib.h>

#define STB_IMAGE_IMPLEMENTATION
#include "external/stb_image.h"



// Loads image from file path
ImageData Image_Load(const char* filepath, bool inverted)
{
    ImageData data = {0};

    int size = 0;
    unsigned char* bytes = IO_ReadBinaryFile(filepath, &size);

    if (!bytes)
        return data;

    data = Image_LoadFromMemory(bytes, size, inverted);
    free(bytes);

    if (!data.pixels)
        Log_Error("ERROR: Failed to decode image: %s", filepath);

    return data;
}





// Loads image from within memory
ImageData Image_LoadFromMemory(const unsigned char* buffer, int length, bool inverted)
{
    ImageData img = {0};

    if (!buffer || length <= 0)
        return img;
    
    // Keep the image right-side up
    stbi_set_flip_vertically_on_load(inverted); 
    
    // Read directly from the RAM buffer instead of the hard drive
    img.pixels = stbi_load_from_memory(buffer, length, &img.width, &img.height, &img.channels, 4);
    
    if (img.pixels)
        img.channels = 4; // Force 4 channels (RGBA)
    else
        Log_Error("ERROR: Failed to load embedded image from memory");
    
    return img;
}





// Rotates an image's raw pixel array 90 degrees clockwise
void Image_Rotate90CW(ImageData* img)
{
    if (!img || !img->pixels)
        return;

    int w = img->width;
    int h = img->height;
    int c = img->channels;

    if (w <= 0 || h <= 0 || c <= 0)
        return;

    // Allocate a new buffer for the rotated pixels
    unsigned char* rotated_pixels = (unsigned char*)malloc((size_t)w * (size_t)h * (size_t)c);
    
    if (!rotated_pixels)
        return;

    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            // Calculate the new X and Y for a 90-degree clockwise rotation
            int new_x = h - 1 - y;
            int new_y = x;

            // Calculate 1D array indices
            int old_index = (y * w + x) * c;
            int new_index = (new_y * h + new_x) * c;

            // Copy the pixel data (handles 3 or 4 channels automatically)
            for (int i = 0; i < c; i++)
            {
                rotated_pixels[new_index + i] = img->pixels[old_index + i];
            }
        }
    }

    // Free the old array and assign the new one!
    free(img->pixels);
    img->pixels = rotated_pixels;
    
    // Swap the width and height
    img->width = h;
    img->height = w;
}





// Rotates an image's raw pixel array 90 degrees counter-clockwise
void Image_Rotate90CCW(ImageData* img)
{
    if (!img || !img->pixels)
        return;

    int w = img->width;
    int h = img->height;
    int c = img->channels;

    if (w <= 0 || h <= 0 || c <= 0)
        return;

    // Allocate a new buffer for the rotated pixels
    unsigned char* rotated_pixels = (unsigned char*)malloc((size_t)w * (size_t)h * (size_t)c);

    if (!rotated_pixels)
        return;

    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            // Calculate the new X and Y for a 90-degree counter-clockwise rotation
            int new_x = y;
            int new_y = w - 1 - x;

            // Calculate 1D array indices
            int old_index = (y * w + x) * c;
            int new_index = (new_y * h + new_x) * c;

            // Copy the pixel data (handles 3 or 4 channels automatically)
            for (int i = 0; i < c; i++)
            {
                rotated_pixels[new_index + i] = img->pixels[old_index + i];
            }
        }
    }

    // Free the old array and assign the new one!
    free(img->pixels);
    img->pixels = rotated_pixels;

    // Swap the width and height
    img->width = h;
    img->height = w;
}





// Free's the image data from memory
void Image_Free(ImageData* data)
{
    if (data && data->pixels)
    {
        stbi_image_free(data->pixels);
        data->pixels = NULL;
    }
}










// Loads float image from file path
ImageDataFloat Image_LoadFloat(const char* filepath, bool inverted)
{
    ImageDataFloat data = {0};

    int size = 0;
    unsigned char* bytes = IO_ReadBinaryFile(filepath, &size);
    
    if (!bytes)
        return data;

    data = Image_LoadFloatFromMemory(bytes, size, inverted);
    free(bytes);

    if (!data.pixels)
        Log_Error("ERROR: Failed to load HDR image: %s", filepath);

    return data;
}





// Loads float image from within memory
ImageDataFloat Image_LoadFloatFromMemory(const unsigned char* buffer, int length, bool inverted)
{
    ImageDataFloat data = {0};
    
    if (!buffer || length <= 0)
        return data;

    stbi_set_flip_vertically_on_load(inverted);
    
    // Force 3 channels (RGB) for HDR environments
    data.pixels = stbi_loadf_from_memory(buffer, length, &data.width, &data.height, &data.channels, 3);
    if (data.pixels)
    {
        data.channels = 3;

        int total = data.width * data.height * data.channels;
        for (int i = 0; i < total; i++)
        {
            if (isnan(data.pixels[i]) || isinf(data.pixels[i]))
                data.pixels[i] = 0.0f;
            else if (data.pixels[i] > 10000.0f)
                data.pixels[i] = 10000.0f;
        }
    }
    else
    {
        Log_Error("ERROR: Failed to decode HDR image from memory");
    }

    return data;
}



// Free's the float image data from memory
void Image_FreeFloat(ImageDataFloat* data)
{
    if (data && data->pixels)
    {
        stbi_image_free(data->pixels);
        data->pixels = NULL;
    }
}