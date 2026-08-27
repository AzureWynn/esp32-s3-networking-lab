#pragma once
#include <stddef.h>

typedef void (*FileEntryCallback)(const char* name, size_t size, void* user);
typedef void (*FileContentCallback)(char c, void* user);

class IFileSystem {
public:
    virtual ~IFileSystem() {}
    virtual bool begin() = 0;
    virtual bool list(const char* path, FileEntryCallback cb, void* user) = 0;
    virtual bool readFile(const char* path, FileContentCallback cb, void* user) = 0;
    virtual bool writeFile(const char* path, const char* text) = 0;
    virtual bool removeFile(const char* path) = 0;
    virtual size_t usedBytes() = 0;
    virtual size_t totalBytes() = 0;
};
