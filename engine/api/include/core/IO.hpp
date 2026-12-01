#pragma once

#include <string>
#include "PrismAPI.hpp"


namespace Prism
{
    class PRISM_API IO
    {
    public:
        // Prevent instantiation
        IO() = delete;

        // Reads all the text from a file (assuming format is text based)
        static std::string ReadTextFile(const std::string& filepath);

        // Determines whether a file in the given path exists or not
        static bool FileExists(const std::string& filepath);

        // Returns whether a given path is an absolute path or not
        static bool IsAbsolutePath(const std::string& path);

        // Gets the files extension
        static std::string GetFileExtension(const std::string& filepath);

        // Returns the base file name of a given path
        static std::string GetBaseFilename(const std::string& filepath);
    };
}