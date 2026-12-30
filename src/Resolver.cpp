// Reconstructed pattern scanner and offset resolvers.
// Original functions:
//   0x1800142A0  ScanPattern (hex byte pattern with ?/?? wildcards)
//   0x180014590  ResolveClientPattern (CN vs OS pattern selection)
//   0x180014720  ResolveRel32Target
//   0x180013F40  GetAddressFromRva
//   0x180013FA0  GetRvaFromAddress
//   0x180010C50  ResolveOffsetsBySignature
//   0x180011E20  ResolveOffsetsFallback
//   0x180010B80  FindFastSkipTalkCallsite
//   0x180010AD0  FindResinListFieldOffset
//   0x1800109C0  FindPlayerDiveMosaicCallsite
//   0x180012180 / 0x180012340  UIEntryConfig offset extraction
#include "Common.h"
#include "Patterns.inc"
#include <cstdlib>

uintptr_t GetGameModuleBase()
{
    static uintptr_t cached = 0;
    if (cached != 0)
        return cached;
    HMODULE mod = GetModuleHandleW(L"YuanShen.exe");
    if (mod == nullptr)
        mod = GetModuleHandleW(L"GenshinImpact.exe");
    cached = reinterpret_cast<uintptr_t>(mod);
    return cached;
}

uintptr_t GetAddressFromRva(uint32_t rva)
{
    if (rva == 0)
        return 0;
    uintptr_t base = GetGameModuleBase();
    return base ? base + rva : 0;
}

uint32_t GetRvaFromAddress(uintptr_t address)
{
    uintptr_t base = GetGameModuleBase();
    if (base == 0 || address == 0)
        return 0;
    return static_cast<uint32_t>(address - base);
}

uintptr_t ResolveRel32Target(uintptr_t ptr, int relOffset, int nextOffset)
{
    if (ptr == 0)
        return 0;
    int32_t rel = *reinterpret_cast<const int32_t*>(ptr + relOffset);
    return ptr + nextOffset + static_cast<intptr_t>(rel);
}

namespace
{
struct ParsedPattern
{
    std::vector<int> bytes; // 0..255 value, -1 wildcard
    bool valid = false;
};

ParsedPattern ParsePattern(const char* text)
{
    ParsedPattern result;
    if (text == nullptr || *text == '\0')
        return result;
    const char* p = text;
    while (*p != '\0')
    {
        while (*p == ' ')
            ++p;
        if (*p == '\0')
            break;
        const char* start = p;
        while (*p != '\0' && *p != ' ')
            ++p;
        size_t len = static_cast<size_t>(p - start);
        if (len == 1 && start[0] == '?' )
        {
            result.bytes.push_back(-1);
        }
        else if (len == 2 && start[0] == '?' && start[1] == '?')
        {
            result.bytes.push_back(-1);
        }
        else
        {
            char token[8] = {};
            if (len >= sizeof(token))
                return result;
            memcpy(token, start, len);
            char* endPtr = nullptr;
            unsigned long value = strtoul(token, &endPtr, 16);
            if (endPtr == token || *endPtr != '\0' || value > 0xFF)
                return result;
            result.bytes.push_back(static_cast<int>(value));
        }
    }
    result.valid = !result.bytes.empty();
    return result;
}

bool MatchPatternAt(const uint8_t* region, const ParsedPattern& pat, size_t pos)
{
    for (size_t i = 0; i < pat.bytes.size(); ++i)
    {
        int expected = pat.bytes[i];
        if (expected >= 0 && region[pos + i] != static_cast<uint8_t>(expected))
            return false;
    }
    return true;
}
} // namespace

uintptr_t ScanPattern(const char* pattern)
{
    ParsedPattern pat = ParsePattern(pattern);
    if (!pat.valid)
        return 0;

    uintptr_t base = GetGameModuleBase();
    if (base == 0)
        return 0;

    MODULEINFO info = {};
    if (!K32GetModuleInformation(GetCurrentProcess(), reinterpret_cast<HMODULE>(base), &info, sizeof(info)))
        return 0;

    uintptr_t imageEnd = base + info.SizeOfImage;
    uintptr_t address = base;
    const size_t patLen = pat.bytes.size();

    while (address < imageEnd)
    {
        MEMORY_BASIC_INFORMATION mbi = {};
        if (VirtualQuery(reinterpret_cast<LPCVOID>(address), &mbi, sizeof(mbi)) == 0)
            break;

        uintptr_t regionBase = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        uintptr_t regionEnd = regionBase + mbi.RegionSize;
        if (regionEnd > imageEnd)
            regionEnd = imageEnd;

        const DWORD protect = mbi.Protect;
        bool usable = (mbi.State == MEM_COMMIT)
            && ((protect & PAGE_GUARD) == 0)
            && ((protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE)) != 0);
        if (usable && regionEnd >= regionBase + patLen)
        {
            const uint8_t* bytes = reinterpret_cast<const uint8_t*>(regionBase);
            const size_t lastOffset = static_cast<size_t>(regionEnd - regionBase - patLen);
            size_t pos = 0;
            while (pos <= lastOffset)
            {
                if (pat.bytes[0] < 0)
                {
                    // Wildcard first byte: brute-force like the original scanner.
                    if (MatchPatternAt(bytes, pat, pos))
                        return regionBase + pos;
                    ++pos;
                }
                else
                {
                    const uint8_t* hit = static_cast<const uint8_t*>(
                        memchr(bytes + pos, pat.bytes[0], lastOffset - pos + 1));
                    if (hit == nullptr)
                        break;
                    pos = static_cast<size_t>(hit - bytes);
                    if (MatchPatternAt(bytes, pat, pos))
                        return regionBase + pos;
                    ++pos;
                }
            }
        }

        if (regionEnd <= address)
            break;
        address = regionBase + mbi.RegionSize;
    }
    return 0;
}

uintptr_t ResolveClientPattern(const char* cnPattern, const char* osPattern)
{
    uintptr_t base = GetGameModuleBase();
    if (base == 0)
        return 0;
    wchar_t path[MAX_PATH * 2] = {};
    DWORD len = GetModuleFileNameW(reinterpret_cast<HMODULE>(base), path, static_cast<DWORD>(sizeof(path) / sizeof(path[0])));
    if (len == 0)
        return ScanPattern(cnPattern);
    const char* pattern = (wcsstr(path, L"GenshinImpact.exe") != nullptr) ? osPattern : cnPattern;
    return ScanPattern(pattern);
}

uintptr_t FindFastSkipTalkCallsite(uintptr_t function)
{
    if (function == 0)
        return 0;
    const uint8_t* code = reinterpret_cast<const uint8_t*>(function);
    uintptr_t lastTarget = 0;
    // Original: for (ebx = 0; ebx + 0xb <= 0x200; ++ebx)
    for (size_t offset = 0; offset + 0xB <= 0x200; ++offset)
    {
        uintptr_t site = function + offset;
        const uint8_t* p = code + offset;
        if (p[0] != 0xE8)
            continue;
        if (p[5] != 0x84 || p[6] != 0xC0)
            continue;
        if (!(p[7] == 0x74 || (p[7] == 0x0F && p[8] == 0x84)))
            continue;
        uintptr_t target = ResolveRel32Target(site, 1, 5);
        if (target == 0)
            continue;
        if (target == lastTarget)
            return site; // second call to the same target -> this is the cooldown check call site
        lastTarget = target;
    }
    return 0;
}

uint32_t FindResinListFieldOffset(uintptr_t function)
{
    if (function == 0)
        return 0;
    const uint8_t* code = reinterpret_cast<const uint8_t*>(function);
    for (size_t offset = 0; offset + 0xC <= 0x60; ++offset)
    {
        const uint8_t* p = code + offset;
        if (p[0] != 0x48 || p[1] != 0x8B || p[2] != 0x8E)
            continue;
        if (p[7] != 0x48 || p[8] != 0x85 || p[9] != 0xC9)
            continue;
        uint8_t op = p[0xA];
        if (op == 0x74 || (op == 0x0F && p[0xB] == 0x84))
            return *reinterpret_cast<const uint32_t*>(p + 3);
    }
    return 0;
}

uintptr_t FindPlayerDiveMosaicCallsite()
{
    uintptr_t function = ResolveClientPattern(kPat_PlayerDiveMosaic_CN, kPat_PlayerDiveMosaic_OS);
    uintptr_t callee = ScanPattern(kPat_PlayerDiveMosaicCallee);
    if (function == 0 || callee == 0)
        return 0;

    const uint8_t* code = reinterpret_cast<const uint8_t*>(function);
    for (size_t offset = 0; offset + 0xC <= 0xC00; ++offset)
    {
        if (code[offset] != 0xB9) // mov ecx, imm32
            continue;
        if (code[offset + 1] != 0x2A || code[offset + 2] != 0 || code[offset + 3] != 0 || code[offset + 4] != 0)
            continue; // immediate 0x2A
        size_t end = offset + 0x300;
        if (end > 0xBFC)
            end = 0xBFC;
        for (size_t pos = offset + 5; pos < end; ++pos)
        {
            if (code[pos] != 0xE8)
                continue;
            uintptr_t site = function + pos;
            if (ResolveRel32Target(site, 1, 5) == callee)
                return GetRvaFromAddress(site);
        }
    }
    return 0;
}

// Instruction-shape matcher used to find the UIEntryConfig static access sequence
// inside SetupPaimonConfig (original 0x180012180).
bool MatchUIEntryConfigSequence(const uint8_t* p, uint8_t& outDisp8)
{
    if (p[0] != 0x48 || p[1] != 0x8B || p[2] != 0x05)
        return false; // mov rax, [rip+disp32]
    if (p[7] != 0x48 || p[8] != 0x8B || p[9] != 0x80)
        return false; // mov rax, [rax+disp32]
    if (p[0xE] != 0x48)
        return false;

    int edx;
    int r11 = 0x10;
    if (p[0xF] == 0x83)
    {
        if (p[0x10] != 0x78 || p[0x11] != 0x10 || p[0x12] != 0x00)
            return false;
        edx = 0x10;
    }
    else if (p[0xF] == 0x85)
    {
        if (p[0x10] != 0xC0)
            return false;
        edx = 0x0E;
    }
    else
    {
        return false;
    }

    uint8_t cl = p[edx + 3];
    int edi, esi, r10, r14, r15, r12, rbx, r9;
    if (cl == 0x74)
    {
        edi = 9; esi = 0xA; r10 = 5; r14 = 6; r15 = 7; r12 = 8; rbx = 0xB; r9 = 0xC;
    }
    else if (cl == 0x0F && p[edx + 4] == 0x84)
    {
        r9 = 0x10; edi = 0xD; r11 = 0x14; esi = 0xE; r10 = 9; r14 = 0xA; r15 = 0xB; r12 = 0xC; rbx = 0xF;
    }
    else
    {
        return false;
    }

    bool secondMatches = p[edx + r10] == 0x48 && p[edx + r14] == 0x83 && p[edx + r15] == 0x78
        && p[edx + r12] == 0x10 && p[edx + edi] == 0x00;
    if (secondMatches)
    {
        uint8_t tail = p[edx + esi];
        if (tail == 0x74)
        {
            // keep r9
        }
        else if (tail == 0x0F && p[edx + rbx] == 0x84)
        {
            r9 = r11;
        }
        else
        {
            return false;
        }
    }
    else
    {
        r9 = r10;
    }

    int pos = r9 + edx;
    uint8_t modrm = p[pos];
    uint8_t test = static_cast<uint8_t>(modrm + 0xB8);
    if ((test & 0xFB) != 0)
        return false; // REX.W (0x48/0x4C)
    if (p[pos + 1] != 0x8B)
        return false;
    uint8_t modrm2 = p[pos + 2];
    if ((modrm2 & 0xC7) != 0x40)
        return false; // mod=01 (disp8)
    outDisp8 = p[pos + 3];
    return true;
}

bool ExtractUIEntryConfigOffsets(uint32_t setupPaimonRva, uint32_t& blockRva,
                                 uint32_t& fieldOffset, uint32_t& entryOffset)
{
    if (setupPaimonRva == 0 || GetGameModuleBase() == 0)
        return false;
    uintptr_t function = GetAddressFromRva(setupPaimonRva);
    if (function == 0)
        return false;

    const uint8_t* code = reinterpret_cast<const uint8_t*>(function);
    for (size_t offset = 0; offset + 0x26 <= 0x600; ++offset)
    {
        uint8_t disp8 = 0;
        const uint8_t* candidate = code + offset;
        if (!MatchUIEntryConfigSequence(candidate, disp8))
            continue;
        // The first instruction is `mov rax, [rip+disp32]`; resolve the global it reads.
        uintptr_t globalAddress = ResolveRel32Target(reinterpret_cast<uintptr_t>(candidate), 3, 7);
        if (globalAddress == 0)
            continue;
        uint32_t rva = GetRvaFromAddress(globalAddress);
        if (rva == 0 || rva - 1 > 0x3FFFFFFF)
            continue;
        uint32_t field = *reinterpret_cast<const uint32_t*>(candidate + 0xA);
        if (field == 0)
            continue;
        blockRva = rva;
        fieldOffset = field;
        entryOffset = disp8;
        return true;
    }
    return false;
}

void ResolveOffsetsBySignature(HookFunctionOffsets& offsets)
{
    offsets = HookFunctionOffsets{};

    auto rva = [](const char* pattern) -> uint32_t
    {
        return GetRvaFromAddress(ScanPattern(pattern));
    };

    offsets.SetFov = rva(kPat_SetFov);
    offsets.TouchInput = rva(kPat_TouchInput);
    offsets.KeyboardMouseInput = rva(kPat_KeyboardMouseInput);
    offsets.JoypadInput = rva(kPat_JoypadInput);
    offsets.QuestBanner = rva(kPat_QuestBanner);
    offsets.FindObject = rva(kPat_FindObject);
    offsets.ObjectActive = rva(kPat_ObjectActive);
    offsets.IsObjectActive = rva(kPat_IsObjectActive);
    offsets.SetUid = rva(kPat_SetUid);
    offsets.SetWaterMaskUID = rva(kPat_SetWaterMaskUID);
    offsets.SetupPlayerProfilePage = rva(kPat_SetupPlayerProfilePage);
    offsets.CameraMove = rva(kPat_CameraMove);
    offsets.DamageText = rva(kPat_DamageText);
    offsets.FindString = rva(kPat_FindString);
    offsets.CombineEntryPartner = rva(kPat_CombineEntryPartner);
    offsets.CombineEntry = rva(kPat_CombineEntry);
    offsets.CheckEnter = rva(kPat_CheckEnter);
    offsets.OpenTeamAdvanced = rva(kPat_OpenTeamAdvanced);
    offsets.OpenTeam = rva(kPat_OpenTeam);
    offsets.GetName = rva(kPat_GetName);
    offsets.GameUpdate = rva(kPat_GameUpdate);
    offsets.InLevelClockPageOkButtonClicked = rva(kPat_InLevelClockPageOkButtonClicked);
    offsets.InLevelClockPageCloseButtonClicked = rva(kPat_InLevelClockPageCloseButtonClicked);
    offsets.GetComponent = rva(kPat_GetComponent);
    offsets.AvatarPaimonAppear = rva(kPat_AvatarPaimonAppear);
    offsets.AvatarPaimonDisappear = rva(kPat_AvatarPaimonDisappear);
    offsets.PlayerPerspective = rva(kPat_PlayerPerspective);
    offsets.SetText = rva(kPat_SetText);

    // GetFps/SetFps patterns match a `call` instruction whose target is the real function.
    if (uintptr_t p = ScanPattern(kPat_GetFps))
        offsets.GetFps = GetRvaFromAddress(ResolveRel32Target(p, 1, 5));
    if (uintptr_t p = ScanPattern(kPat_SetFps))
        offsets.SetFps = GetRvaFromAddress(ResolveRel32Target(p, 1, 5));

    offsets.SetFog = rva(kPat_SetFog);
    offsets.SetupResinList = rva(kPat_SetupResinList);
    offsets.CheckCanOpenMap = rva(kPat_CheckCanOpenMap);

    // ClosePage: read the 32-bit field referenced by the matched function.
    if (uintptr_t p = ScanPattern(kPat_ClosePage))
        offsets.ClosePage = *reinterpret_cast<const uint32_t*>(p + 0x23);

    // FastSkipTalk: find the cooldown-check call site inside the matched function.
    if (uintptr_t p = ScanPattern(kPat_FastSkipTalk))
    {
        if (uintptr_t site = FindFastSkipTalkCallsite(p))
        {
            offsets.FastSkipTalk = GetRvaFromAddress(site);
        }
        else if (IsDebugMode())
        {
            LogLine("FastSkipTalk: cooldown check call not found in function - feature disabled");
        }
    }

    // PlayerDiveMosaic: call site after `mov ecx, 0x2A` calling a specific callee.
    offsets.PlayerDiveMosaic = static_cast<uint32_t>(FindPlayerDiveMosaicCallsite());

    // ResinList: field offset inside SetupResinList.
    if (offsets.SetupResinList != 0)
    {
        uintptr_t function = GetAddressFromRva(offsets.SetupResinList);
        uint32_t field = FindResinListFieldOffset(function);
        offsets.ResinList = field;
        if (field == 0 && IsDebugMode())
            LogLine("ResinList: field offset not found in SetupResinList - resin filtering disabled");
    }
}

void ResolveOffsetsFallback(HookFunctionOffsets& offsets)
{
    auto fill = [&offsets](uint32_t& field, const char* pattern)
    {
        if (field == 0 && pattern != nullptr && pattern[0] != '\0')
            field = GetRvaFromAddress(ScanPattern(pattern));
    };

    fill(offsets.CatherineEntry, kPat_CatherineEntry);
    fill(offsets.CatherineEntry, kPat_CatherineEntryFallback);
    fill(offsets.CatherineOpenDialog, kPat_CatherineOpenDialog);
    fill(offsets.CatherineOpenDialog, kPat_CatherineOpenDialogFallback);
    fill(offsets.CatherineDialogCtor, kPat_CatherineDialogCtor);
    fill(offsets.CatherineDialogCtor, kPat_CatherineDialogCtorFallback);
    fill(offsets.ExplorationEntry, kPat_ExplorationEntry);
    fill(offsets.ExplorationEntry, kPat_ExplorationEntryFallback);
}
