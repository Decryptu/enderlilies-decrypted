#include "pch.h"
#include "PatternScan.h"

#include <Windows.h>
#include <vector>

namespace PatternScan
{
    namespace
    {
        struct BytePattern
        {
            std::vector<uint8_t> bytes;
            std::vector<bool> mask;
        };

        BytePattern ParseIdaPattern(const char* pattern)
        {
            BytePattern out;
            const char* p = pattern;
            while (*p)
            {
                while (*p == ' ')
                    ++p;
                if (!*p)
                    break;
                if (*p == '?')
                {
                    out.bytes.push_back(0);
                    out.mask.push_back(false);
                    while (*p == '?')
                        ++p;
                }
                else
                {
                    char hex[3] = { p[0], p[1] ? p[1] : '\0', '\0' };
                    out.bytes.push_back(static_cast<uint8_t>(strtoul(hex, nullptr, 16)));
                    out.mask.push_back(true);
                    p += (p[1] ? 2 : 1);
                }
            }
            return out;
        }
    }

    uintptr_t FindPattern(const char* moduleName, const char* idaPattern)
    {
        HMODULE mod = GetModuleHandleA(moduleName);
        if (!mod)
            return 0;

        auto base = reinterpret_cast<const uint8_t*>(mod);
        auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE)
            return 0;

        auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE)
            return 0;

        const BytePattern pat = ParseIdaPattern(idaPattern);
        if (pat.bytes.empty())
            return 0;

        const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
        for (WORD s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++sec)
        {
            if ((sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0)
                continue;

            const uint8_t* start = base + sec->VirtualAddress;
            const size_t size = sec->Misc.VirtualSize;
            if (size < pat.bytes.size())
                continue;

            const size_t limit = size - pat.bytes.size();
            for (size_t i = 0; i <= limit; ++i)
            {
                bool matched = true;
                for (size_t j = 0; j < pat.bytes.size(); ++j)
                {
                    if (pat.mask[j] && start[i + j] != pat.bytes[j])
                    {
                        matched = false;
                        break;
                    }
                }
                if (matched)
                    return reinterpret_cast<uintptr_t>(start + i);
            }
        }
        return 0;
    }

    uintptr_t ResolveRipRelative(uintptr_t instructionAddr, int dispOffset, int instrLen)
    {
        if (!instructionAddr)
            return 0;
        int32_t disp = *reinterpret_cast<const int32_t*>(instructionAddr + dispOffset);
        return instructionAddr + instrLen + disp;
    }
}
