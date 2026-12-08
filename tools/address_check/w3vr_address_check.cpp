// Checks the engine address tables against a witcher3.exe file, without
// starting the game: identifies the build from the PE header, then verifies
// every code check the mod makes on that build (engine_addresses::code_checks).
//
// Usage: w3vr_address_check <path to witcher3.exe> [...]
// Exit code 0 when every given exe is a known Remaster build and all checks
// pass; 1 otherwise. 4.04 has no signature-checked entries and is reported only.

#include "engine_addresses.h"
#include "game_build.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

namespace {

struct Section {
    uint32_t virtual_address;
    uint32_t virtual_size;
    uint32_t raw_offset;
    uint32_t raw_size;
};

struct Image {
    std::vector<uint8_t> file;
    std::vector<Section> sections;
    uint32_t time_date_stamp{};
    uint32_t size_of_image{};
};

template <typename T>
bool read_at(const std::vector<uint8_t>& file, size_t offset, T* out) {
    if (offset + sizeof(T) > file.size()) {
        return false;
    }
    std::memcpy(out, file.data() + offset, sizeof(T));
    return true;
}

bool load(const char* path, Image* image) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    image->file.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    uint32_t pe{};
    uint16_t section_count{};
    uint16_t optional_size{};
    if (!read_at(image->file, 0x3C, &pe) ||
        !read_at(image->file, pe + 6, &section_count) ||
        !read_at(image->file, pe + 8, &image->time_date_stamp) ||
        !read_at(image->file, pe + 20, &optional_size) ||
        !read_at(image->file, pe + 24 + 56, &image->size_of_image)) {
        return false;
    }
    for (uint16_t i = 0; i < section_count; ++i) {
        const size_t header = pe + 24 + optional_size + 40u * i;
        Section section{};
        if (!read_at(image->file, header + 8, &section.virtual_size) ||
            !read_at(image->file, header + 12, &section.virtual_address) ||
            !read_at(image->file, header + 16, &section.raw_size) ||
            !read_at(image->file, header + 20, &section.raw_offset)) {
            return false;
        }
        image->sections.push_back(section);
    }
    return true;
}

// File bytes at |rva|, or nullptr when |size| bytes are not all in one section.
const uint8_t* at_rva(const Image& image, uintptr_t rva, size_t size) {
    for (const Section& section : image.sections) {
        if (rva >= section.virtual_address &&
            rva + size <= section.virtual_address + section.raw_size) {
            const size_t offset = section.raw_offset + (rva - section.virtual_address);
            return offset + size <= image.file.size() ? image.file.data() + offset : nullptr;
        }
    }
    return nullptr;
}

}  // namespace

int main(int argc, char** argv) {
    namespace addresses = w3vr::engine_addresses;
    namespace game_build = w3vr::game_build;
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <witcher3.exe> [...]\n", argv[0]);
        return 1;
    }
    bool ok = true;
    for (int arg = 1; arg < argc; ++arg) {
        Image image;
        if (!load(argv[arg], &image)) {
            std::printf("%s: cannot read PE image\n", argv[arg]);
            ok = false;
            continue;
        }
        const auto build = game_build::identify(image.time_date_stamp, image.size_of_image);
        std::printf("%s: build %s (TimeDateStamp 0x%08X, SizeOfImage 0x%08X)\n", argv[arg],
            game_build::name(build), image.time_date_stamp, image.size_of_image);
        if (!game_build::is_remaster(build)) {
            if (build == game_build::Build::Unknown) {
                ok = false;
            }
            continue;
        }
        const auto list = addresses::code_checks(build);
        size_t failed = 0;
        for (size_t i = 0; i < list.count; ++i) {
            const auto& check = list.checks[i];
            const uint8_t* code = check.rva != 0 && check.bytes.size != 0
                ? at_rva(image, check.rva, check.bytes.size)
                : nullptr;
            const bool match = code != nullptr && addresses::signature_matches(code, check.bytes);
            if (!match) {
                ++failed;
                std::printf("  FAIL %-36s rva=0x%08llX bytes=%zu\n", check.name,
                    static_cast<unsigned long long>(check.rva), check.bytes.size);
            }
        }
        std::printf("  %zu checks, %zu failed\n", list.count, failed);
        ok = ok && failed == 0;
    }
    return ok ? 0 : 1;
}
