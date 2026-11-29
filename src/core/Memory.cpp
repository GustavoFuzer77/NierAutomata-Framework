#include <cstring>

#include <Windows.h>

#include "Memory.hpp"

namespace nierfw::mem {
// No C++ objects with destructors in here: required for __try/__except.
bool safe_copy(void* dst, const void* src, size_t size) noexcept {
    __try {
        std::memcpy(dst, src, size);
        return true;
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION || GetExceptionCode() == EXCEPTION_GUARD_PAGE ? EXCEPTION_EXECUTE_HANDLER
                                                                                                               : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

std::optional<SectionInfo> section_of(uintptr_t module_base, uintptr_t address) {
    const auto dos = safe_read<IMAGE_DOS_HEADER>(module_base);
    if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return std::nullopt;
    }

    const auto nt_addr = module_base + dos->e_lfanew;
    const auto nt = safe_read<IMAGE_NT_HEADERS64>(nt_addr);
    if (!nt || nt->Signature != IMAGE_NT_SIGNATURE) {
        return std::nullopt;
    }

    const auto first_section = nt_addr + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt->FileHeader.SizeOfOptionalHeader;

    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        const auto sec = safe_read<IMAGE_SECTION_HEADER>(first_section + i * sizeof(IMAGE_SECTION_HEADER));
        if (!sec) {
            return std::nullopt;
        }

        const auto start = module_base + sec->VirtualAddress;
        const auto size = sec->Misc.VirtualSize != 0 ? sec->Misc.VirtualSize : sec->SizeOfRawData;

        if (address >= start && address < start + size) {
            char name[IMAGE_SIZEOF_SHORT_NAME + 1]{};
            std::memcpy(name, sec->Name, IMAGE_SIZEOF_SHORT_NAME);

            return SectionInfo{
                .name = name,
                .executable = (sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0,
                .writable = (sec->Characteristics & IMAGE_SCN_MEM_WRITE) != 0,
            };
        }
    }

    return std::nullopt;
}
} // namespace nierfw::mem
