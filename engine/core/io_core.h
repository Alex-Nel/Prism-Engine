#ifndef CORE_IO_H
#define CORE_IO_H

#include <stdbool.h>
#include "log_core.h"


// Reads an entire file into a null-terminated string.
// The caller is responsible for calling free() on the returned pointer
char* IO_ReadTextFile(const char* filepath);

// Reads an entire file as binary. out_size received the byte count (not including a terminator)
// The caller is responsible for calling free() on the returned pointer
unsigned char* IO_ReadBinaryFile(const char* filepath, int* out_size);

// Determines whether a file in the given path exists or not
bool IO_FileExists(const char* filepath);

// Returns whether a given path is an absolute path or not
bool IO_IsAbsolutePath(const char* path);

// Gets the files extension
const char* IO_GetFileExtension(const char* filepath);

// Returns the base file name of a given path
const char* IO_GetBaseFilename(const char* filepath);

// Returns the file name step (the file withou the extension) in out_stem
void IO_GetFilenameStem(const char* filepath, char* out_stem, size_t out_size);

// Returns the directory path in out_dir
void IO_GetDirectoryPath(const char* filepath, char* out_dir, size_t out_size);

// Normalizes a path into a common format
void IO_NormalizePath(const char* input, char* output, size_t out_size);

// Compares two strings while ignoring the case
bool IO_StrEqualsIgnoreCase(const char* a, const char* b);

// Sets the directory that engine-internal assets (like shaders) are loaded from. NULL or "" uses the working directory
void IO_SetEngineAssetRoot(const char* root);

// Prefixes a relative engine asset path with the engine asset root into out_path. Absolute paths are copied as is
void IO_ResolveEnginePath(const char* relative_path, char* out_path, size_t out_size);



#endif