#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace PatternScan
{
    // Scan the executable .text section of a loaded module for an IDA-style byte pattern
    // (e.g. "48 8B 1D ?? ?? ?? ?? 48 85 DB 74 3B"). Returns absolute address or 0 if not found.
    uintptr_t FindPattern(const char* moduleName, const char* idaPattern);

    // Resolve a 32-bit RIP-relative displacement at (instructionAddr + dispOffset)
    // with total instruction length instrLen.
    uintptr_t ResolveRipRelative(uintptr_t instructionAddr, int dispOffset, int instrLen);
}
