#include "core/Image.hpp"


extern "C"
{
    #include "core/image_core.h"
}


namespace Prism
{
    Image::Image() : pixels(nullptr), width(0), height(0), channels(0) {}

    void Image::Free() 
    {
        // Reconstruct the C struct to pass it to the backend
        ::ImageData raw = { static_cast<unsigned char*>(pixels), width, height, channels };
        ::Image_Free(&raw);
        pixels = nullptr; // Safety null
    }

    void Image::Rotate90CW()
    {
        if (!pixels || width <= 0 || height <= 0 || channels <= 0)
            return;

        ::ImageData raw = { static_cast<unsigned char*>(pixels), width, height, channels };
        ::Image_Rotate90CW(&raw);
        pixels = raw.pixels;
        width = raw.width;
        height = raw.height;
        channels = raw.channels;
    }

    void Image::Rotate90CCW()
    {
        if (!pixels || width <= 0 || height <= 0 || channels <= 0)
            return;

        ::ImageData raw = { static_cast<unsigned char*>(pixels), width, height, channels };
        ::Image_Rotate90CCW(&raw);
        pixels = raw.pixels;
        width = raw.width;
        height = raw.height;
        channels = raw.channels;
    }

    Image Image::Load(const std::string& filepath, bool inverted) 
    {
        ::ImageData raw = ::Image_Load(filepath.c_str(), inverted);
        
        // Map the C struct back to a C++ struct
        Image img;
        img.pixels = raw.pixels;
        img.width = raw.width;
        img.height = raw.height;
        img.channels = raw.channels;
        
        return img;
    }
}