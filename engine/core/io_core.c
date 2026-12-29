#include "io_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>



static char engine_asset_root[1024] = {0};



// Reads all the text in a file into one string buffer
char* IO_ReadTextFile(const char* filepath)
{
    if (!filepath || filepath[0] == '\0')
        return NULL;

    // Open the file in binary read mode
    FILE* file = fopen(filepath, "rb");
    if (!file)
    {
        Log_Error("ERROR: Failed to open file: %s", filepath);
        return NULL;
    }

    // Go to the end to get the length of the file
    fseek(file, 0, SEEK_END);
    long length = ftell(file);
    fseek(file, 0, SEEK_SET); // Rewind back to the start

    if (length < 0)
    {
        fclose(file);
        return NULL;
    }

    // Allocate memory (+1 for the null terminator)
    char* buffer = (char*)malloc((size_t)length + 1);
    if (!buffer)
    {
        fclose(file);
        return NULL;
    }

    // Read the data into the buffer
    size_t read_length = fread(buffer, 1, (size_t)length, file);
    buffer[read_length] = '\0'; // Add the null terminator

    fclose(file);
    
    return buffer;
}





// Reads an entire binary file into one string
unsigned char* IO_ReadBinaryFile(const char* filepath, int* out_size)
{
    if (out_size)
        *out_size = 0;

    if (!filepath || filepath[0] == '\0')
        return NULL;

    FILE* file = fopen(filepath, "rb");
    if (!file)
    {
        Log_Error("ERROR: Failed to open file: %s", filepath);
        return NULL;
    }

    fseek(file, 0, SEEK_END);
    long length = ftell(file);
    fseek(file, 0, SEEK_SET);

    if (length < 0)
    {
        fclose(file);
        return NULL;
    }

    unsigned char* buffer = (unsigned char*)malloc((size_t)length + 1);
    if (!buffer)
    {
        fclose(file);
        return NULL;
    }

    size_t read_length = fread(buffer, 1, (size_t)length, file);
    buffer[read_length] = '\0';
    fclose(file);

    if (out_size)
        *out_size = (int)read_length;

    return buffer;
}





// Determines whether a file in the given path exists or not
bool IO_FileExists(const char* filepath)
{
    if (!filepath || filepath[0] == '\0')
        return false;

    FILE* f = fopen(filepath, "rb");
    if (f)
    {
        fclose(f);
        return true;
    }
    
    return false;
}





// Returns whether a given path is an absolute path or not
bool IO_IsAbsolutePath(const char* path)
{
    if (!path || path[0] == '\0')
        return false;

    if (path[0] == '/' || path[0] == '\\')
        return true;

    if (isalpha((unsigned char)path[0]) && path[1] == ':')
        return true;

    return false;
}





// Gets the files extension
const char* IO_GetFileExtension(const char* filepath)
{
    if (!filepath)
        return "";
    
    const char* base = IO_GetBaseFilename(filepath);
    const char* dot = strrchr(base, '.');
    return dot ? dot : "";
}





// Returns the base file name of a given path
const char* IO_GetBaseFilename(const char* filepath)
{
    if (!filepath)
        return "";

    const char* last_slash = strrchr(filepath, '/');
    const char* last_backslash = strrchr(filepath, '\\');
    const char* split = (last_slash > last_backslash) ? last_slash : last_backslash;
    
    return split ? split + 1 : filepath;
}





// Extracts the filename step (the file without the extension) into out_stem
void IO_GetFilenameStem(const char* filepath, char* out_stem, size_t out_size)
{
    if (!filepath || !out_stem || out_size == 0)
        return;

    const char* base = IO_GetBaseFilename(filepath);
    snprintf(out_stem, out_size, "%s", base);
    char* dot = strrchr(out_stem, '.');
    
    if (dot)
        *dot = '\0';
}





// Extracts the directory path into out_dir
void IO_GetDirectoryPath(const char* filepath, char* out_dir, size_t out_size)
{
    if (!filepath || !out_dir || out_size == 0)
        return;

    snprintf(out_dir, out_size, "%s", filepath);
    char* last_slash = strrchr(out_dir, '/');
    char* last_backslash = strrchr(out_dir, '\\');
    char* split = (last_slash > last_backslash) ? last_slash : last_backslash;
    
    if (split)
        *(split + 1) = '\0';
    else
        out_dir[0] = '\0';
}





// Normalizes a path into a common format
void IO_NormalizePath(const char* input, char* output, size_t out_size)
{
    if (!input || !output || out_size == 0)
        return;

    char temp[1024];
    size_t in_len = strlen(input);

    if (in_len >= sizeof(temp))
        in_len = sizeof(temp) - 1;


    // 1. Copy and convert all backslashes to forward slashes
    for (size_t i = 0; i < in_len; i++)
    {
        temp[i] = (input[i] == '\\') ? '/' : input[i];
    }
    temp[in_len] = '\0';


    // 2. Identify prefix (drive letter "C:/" or root "/")
    char prefix[8] = {0};
    size_t prefix_len = 0;
    const char* start = temp;

    if (isalpha((unsigned char)start[0]) && start[1] == ':')
    {
        prefix[0] = start[0];
        prefix[1] = ':';
        prefix_len = 2;
        start += 2;

        if (*start == '/')
        {
            prefix[prefix_len++] = '/';
            start++;
        }

        prefix[prefix_len] = '\0';
    }
    else if (*start == '/')
    {
        prefix[0] = '/';
        prefix[1] = '\0';
        prefix_len = 1;

        while (*start == '/')
            start++;
    }


    // 3. Tokenize by '/' and process segments
    char* segments[64];
    int seg_count = 0;

    char buf[1024];
    snprintf(buf, sizeof(buf), "%s", start);

    char* token = strtok(buf, "/");
    while (token && seg_count < 64)
    {
        if (strcmp(token, ".") == 0 || token[0] == '\0')
        {
            // Skip '.' and empty tokens
        }
        else if (strcmp(token, "..") == 0)
        {
            if (seg_count > 0 && strcmp(segments[seg_count - 1], "..") != 0)
                seg_count--; // Pop parent segment
            else if (prefix_len == 0)
                segments[seg_count++] = token; // Keep leading '..' for relative paths
        }
        else
        {
            segments[seg_count++] = token;
        }
        token = strtok(NULL, "/");
    }


    // 4. Reconstruct normalized path
    output[0] = '\0';
    if (prefix_len > 0)
        snprintf(output, out_size, "%s", prefix);

    size_t cur_len = strlen(output);
    for (int i = 0; i < seg_count; i++)
    {
        if (i > 0 || (prefix_len > 0 && output[cur_len - 1] != '/' && output[cur_len - 1] != ':'))
        {
            if (cur_len + 1 < out_size)
            {
                output[cur_len++] = '/';
                output[cur_len] = '\0';
            }
        }

        size_t seg_l = strlen(segments[i]);

        if (cur_len + seg_l < out_size)
        {
            memcpy(output + cur_len, segments[i], seg_l);
            cur_len += seg_l;
            output[cur_len] = '\0';
        }
    }

    if (cur_len == 0 && out_size > 1)
    {
        output[0] = '.';
        output[1] = '\0';
    }
}





// Compares two strings while ignoring the case
bool IO_StrEqualsIgnoreCase(const char* a, const char* b)
{
    if (!a || !b)
        return false;

    while (*a && *b)
    {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return false;
        a++;
        b++;
    }

    return (*a == '\0' && *b == '\0');
}





// Sets the directory engine-internal assets are loaded from
void IO_SetEngineAssetRoot(const char* root)
{
    snprintf(engine_asset_root, sizeof(engine_asset_root), "%s", root ? root : "");
}





// Prefixes a relative engine asset path with the engine asset root
void IO_ResolveEnginePath(const char* relative_path, char* out_path, size_t out_size)
{
    if (!out_path || out_size == 0)
        return;

    if (!relative_path)
    {
        out_path[0] = '\0';
        return;
    }
    
    size_t root_len = strlen(engine_asset_root);
    
    if (root_len == 0 || IO_IsAbsolutePath(relative_path))
    {
        snprintf(out_path, out_size, "%s", relative_path);
        return;
    }
    
    char last = engine_asset_root[root_len - 1];
    const char* separator = (last == '/' || last == '\\') ? "" : "/";
    snprintf(out_path, out_size, "%s%s%s", engine_asset_root, separator, relative_path);
}