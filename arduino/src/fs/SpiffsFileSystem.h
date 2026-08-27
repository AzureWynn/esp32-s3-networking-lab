#pragma once
#include <mutex>
#include "../core/IFileSystem.h"

class SpiffsFileSystem : public IFileSystem {
public:
    SpiffsFileSystem();
    ~SpiffsFileSystem();
    bool begin() override;
    bool list(const char* path, FileEntryCallback cb, void* user) override;
    bool readFile(const char* path, FileContentCallback cb, void* user) override;
    bool writeFile(const char* path, const char* text) override;
    bool removeFile(const char* path) override;
    size_t usedBytes() override;
    size_t totalBytes() override;
private:
    struct Impl;
    Impl* p_;
    std::recursive_mutex mux_;
};
