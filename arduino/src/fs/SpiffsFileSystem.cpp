#include "SpiffsFileSystem.h"
#include <SPIFFS.h>

struct SpiffsFileSystem::Impl {
    bool begin() { return SPIFFS.begin(true); }
    bool list(const char* path, FileEntryCallback cb, void* user)
    {
        File root = SPIFFS.open(path);
        if (!root) return false;
        File f = root.openNextFile();
        while (f) {
            if (cb) cb(f.name(), f.size(), user);
            f = root.openNextFile();
        }
        f.close();
        root.close();
        return true;
    }
    bool readFile(const char* path, FileContentCallback cb, void* user)
    {
        File f = SPIFFS.open(path, FILE_READ);
        if (!f) return false;
        while (f.available()) {
            if (cb) cb((char)f.read(), user);
        }
        f.close();
        return true;
    }
    bool writeFile(const char* path, const char* text)
    {
        File f = SPIFFS.open(path, FILE_WRITE);
        if (!f) return false;
        f.print(text);
        f.close();
        return true;
    }
    bool removeFile(const char* path) { return SPIFFS.remove(path); }
    size_t usedBytes() { return SPIFFS.usedBytes(); }
    size_t totalBytes() { return SPIFFS.totalBytes(); }
};

SpiffsFileSystem::SpiffsFileSystem() : p_(new Impl()) {}
SpiffsFileSystem::~SpiffsFileSystem() { delete p_; }

bool SpiffsFileSystem::begin() { std::lock_guard<std::recursive_mutex> lk(mux_); return p_->begin(); }
bool SpiffsFileSystem::list(const char* path, FileEntryCallback cb, void* user) { std::lock_guard<std::recursive_mutex> lk(mux_); return p_->list(path, cb, user); }
bool SpiffsFileSystem::readFile(const char* path, FileContentCallback cb, void* user) { std::lock_guard<std::recursive_mutex> lk(mux_); return p_->readFile(path, cb, user); }
bool SpiffsFileSystem::writeFile(const char* path, const char* text) { std::lock_guard<std::recursive_mutex> lk(mux_); return p_->writeFile(path, text); }
bool SpiffsFileSystem::removeFile(const char* path) { std::lock_guard<std::recursive_mutex> lk(mux_); return p_->removeFile(path); }
size_t SpiffsFileSystem::usedBytes() { std::lock_guard<std::recursive_mutex> lk(mux_); return p_->usedBytes(); }
size_t SpiffsFileSystem::totalBytes() { std::lock_guard<std::recursive_mutex> lk(mux_); return p_->totalBytes(); }
