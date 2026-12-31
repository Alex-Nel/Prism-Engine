#pragma once

#include <string>
#include "PrismAPI.hpp"


namespace Prism
{
    /// Static file and path utility wrappers.
    class PRISM_API IO
    {
    public:
        // Prevent instantiation
        IO() = delete;

        /// Reads an entire text file into a string (returns `""` on failure).
        static std::string ReadTextFile(const std::string& filepath);

        /// Returns whether a file at `filepath` can be opened for reading.
        static bool FileExists(const std::string& filepath);

        /// Returns whether `path` is absolute (leading slash/backslash or Windows drive prefix).
        static bool IsAbsolutePath(const std::string& path);

        /// Returns the file extension starting at the last `.` in the basename, or `""` if none.
        static std::string GetFileExtension(const std::string& filepath);

        /// Returns the base filename after the last `/` or `\`, or `""` if unavailable.
        static std::string GetBaseFilename(const std::string& filepath);
    };
}