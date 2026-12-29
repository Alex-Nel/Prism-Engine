#ifndef CORE_IO_H
#define CORE_IO_H

#include <stdbool.h>
#include "log_core.h"



/// Reads an entire file into a null-terminated heap buffer.
/// @return Allocated buffer that the caller must `free()`, or NULL on empty path or I/O error.
char* IO_ReadTextFile(const char* filepath);

/// Reads an entire file into a heap buffer with a trailing null byte appended.
/// @param[out] out_size Optional byte count excluding the trailing null byte (set to 0 on failure).
/// @return Allocated buffer that the caller must `free()`, or NULL on empty path or I/O error.
unsigned char* IO_ReadBinaryFile(const char* filepath, int* out_size);

/// Returns whether a file at the given path can be opened for reading.
bool IO_FileExists(const char* filepath);

/// Returns whether a path starts with a slash, backslash, or Windows drive prefix (e.g. `C:`).
bool IO_IsAbsolutePath(const char* path);

/// Returns a pointer into `filepath` starting at the last `.` in the basename, or `""` if none or NULL.
const char* IO_GetFileExtension(const char* filepath);

/// Returns a pointer into `filepath` starting after the last `/` or `\`, or `""` if NULL.
const char* IO_GetBaseFilename(const char* filepath);

/// Writes the base filename without its final extension into `out_stem`.
/// No-op if any pointer is NULL or `out_size == 0`.
void IO_GetFilenameStem(const char* filepath, char* out_stem, size_t out_size);

/// Writes the directory prefix (retaining its trailing separator) into `out_dir`, or `""` if none.
/// No-op if any pointer is NULL or `out_size == 0`.
void IO_GetDirectoryPath(const char* filepath, char* out_dir, size_t out_size);

/// Normalizes separators to `/` and resolves `.` and `..` segments into `output`.
/// Outputs `"."` if the result would be empty; no-op if any pointer is NULL or `out_size == 0`.
/// @note Truncates inputs over 1023 bytes and drops segments past 64; uses `strtok` (not thread-safe).
void IO_NormalizePath(const char* input, char* output, size_t out_size);

/// Compares two strings ASCII case-insensitively; returns false if either is NULL.
bool IO_StrEqualsIgnoreCase(const char* a, const char* b);

/// Sets the base directory used to resolve relative engine asset paths.
/// @param root Directory path; NULL or `""` resets to the working directory. Silently truncated past 1023 bytes.
/// @note Modifies global state (not thread-safe).
void IO_SetEngineAssetRoot(const char* root);

/// Prefixes a relative asset path with the configured engine asset root into `out_path`.
/// Absolute paths and empty roots copy `relative_path` unchanged; NULL `relative_path` writes `""`.
/// No-op if `out_path` is NULL or `out_size == 0`.
void IO_ResolveEnginePath(const char* relative_path, char* out_path, size_t out_size);



#endif // CORE_IO_H