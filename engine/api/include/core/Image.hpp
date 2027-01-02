#pragma once

#include <string>
#include "PrismAPI.hpp"

namespace Prism
{
    /// Owned CPU image buffer loaded from disk.
    struct PRISM_API Image
    {    
        void* pixels;
        int width;
        int height;
        int channels;

        /// Constructs an empty image with null pixels and zero dimensions.
        Image();



        // --- Memory Management Methods ---

        /// Frees `pixels` and sets it to null.
        void Free();

        /// Rotates the image 90 degrees clockwise in place (no-op if empty or invalid dimensions).
        void Rotate90CW();

        /// Rotates the image 90 degrees counter-clockwise in place (no-op if empty or invalid dimensions).
        void Rotate90CCW();

        /// Loads an image file into CPU memory (release with `Free()`).
        /// @param inverted When true (default), flips vertically on load for bottom-up UV coordinates.
        static Image Load(const std::string& filepath, bool inverted = true);
    };
}