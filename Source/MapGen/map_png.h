// A picture as PNG, uncompressed (the game only reads it once, then has its own cache)
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace mapgen {
bool write_png(const std::string& path, int w, int h, int channels, int bits, const std::vector<uint8_t>& rows);  // 16 bits: high byte first
bool write_file(const std::string& path, const std::string& data);
// What has been written since the last call, as one number: the same files, the same number (a map made on two PCs is compared so)
uint64_t written();
}
