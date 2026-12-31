#pragma once

#include "PrismAPI.hpp"


namespace Prism
{
    /// Printf-style logging utilities forwarding to the core logger; prefer the `Debug_*` macros.
    class PRISM_API Debug
    {
    public:
        /// Logs an informational message tagged with source `file` and `line`.
        static void Log(const char* file, int line, const char* format, ...);
        /// Logs a warning message tagged with source `file` and `line`.
        static void Warning(const char* file, int line, const char* format, ...);
        /// Logs an error message tagged with source `file` and `line`.
        static void Error(const char* file, int line, const char* format, ...);
    };
}

/// Logs an info message using the caller's file and line.
#define Debug_Log(...)     Prism::Debug::Log(__FILE__, __LINE__, __VA_ARGS__)
/// Logs a warning message using the caller's file and line.
#define Debug_Warning(...) Prism::Debug::Warning(__FILE__, __LINE__, __VA_ARGS__)
/// Logs an error message using the caller's file and line.
#define Debug_Error(...)   Prism::Debug::Error(__FILE__, __LINE__, __VA_ARGS__)