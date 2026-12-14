#pragma once
#include <Arduino.h>
#include <FS.h>

#include <vector>

// Screensaver photo storage: the SD card if one is inserted at boot, otherwise
// the internal LittleFS partition. Photos are 320x240 baseline JPEGs made by the
// web page. Safe to use from both tasks (the file systems lock internally).
bool photos_begin();
fs::FS* photos_fs();               // nullptr if no storage could be mounted
const char* photos_storage_name(); // "SD card" / "internal flash"
uint64_t photos_free_bytes();
uint64_t photos_total_bytes();

// File names (without directory), sorted.
std::vector<String> photos_list();
bool photos_valid_name(const String& name);
String photos_path(const String& name);
String photos_new_name();
bool photos_remove(const String& name);

// Held while a photo file is open for drawing, and while one is deleted, so a
// delete never races the decoder (LittleFS refuses to delete an open file).
struct PhotoLock {
  PhotoLock();
  ~PhotoLock();
  PhotoLock(const PhotoLock&) = delete;
  PhotoLock& operator=(const PhotoLock&) = delete;
};

// Checks a stored photo is a baseline 320x240 JPEG. Returns nullptr if fine, else why not.
const char* photos_check_jpeg(const String& name);

// Bumped whenever photos are added or removed.
uint32_t photos_version();
void photos_changed();
