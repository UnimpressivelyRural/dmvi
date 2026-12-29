// The Rust part (letter-sheet/): finds textures in the game's texture pools and unpacks them.
#pragma once
#include <cstddef>
#include <cstdint>

struct CPicture {
    uint32_t width, height, dxgi, is_signed;
    const uint8_t* rgba; // letter_sheet_free, or kept for good; null when the texture wasn't read
};
extern "C" {
// `starts`: folders to look for the game from, one per line (UTF-8).
void letter_sheet_load(const char* starts, size_t starts_len, const uint64_t* keys, const uint32_t* max_width, CPicture* out,
                       size_t count, char* note, size_t note_cap);
void letter_sheet_free(const uint8_t* rgba, size_t len);
bool letter_sheet_save(const char* path, size_t path_len, const uint8_t* rgba, uint32_t width, uint32_t height);
}
