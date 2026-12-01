#include "core/IO.hpp"


extern "C"
{
    #include "core/io_core.h"
    #include <stdlib.h> 
}


namespace Prism
{
    std::string IO::ReadTextFile(const std::string& filepath) {
        char* raw_buffer = ::IO_ReadTextFile(filepath.c_str());
        
        if (!raw_buffer)
            return std::string(""); 

        std::string result(raw_buffer);
        free(raw_buffer);

        return result;
    }

    bool FileExists(const std::string& filepath) {
        return ::IO_FileExists(filepath.c_str());
    }

    bool IsAbsolutePath(const std::string& path) {
        return ::IO_IsAbsolutePath(path.c_str());
    }

    std::string GetFileExtension(const std::string& filepath) {
        const char* buffer = ::IO_GetFileExtension(filepath.c_str());

        if (!buffer)
            return std::string("");

        std::string result(buffer);
        free((void*)buffer);

        return result;
    }

    std::string GetBaseFilename(const std::string& filepath) {
        const char* buffer = ::IO_GetBaseFilename(filepath.c_str());

        if (!buffer)
            return std::string("");

        std::string result(buffer);
        free((void*)buffer);

        return result;
    }
}