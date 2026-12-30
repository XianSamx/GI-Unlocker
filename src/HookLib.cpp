// Reconstructed hook library and inline-patch helpers.
// Original functions:
//   0x180019880 InitHookLib     0x180019910 ShutdownHookLib
//   0x180019610 CreateHook      0x1800191B0 SetHooks (enable/disable)
//   0x180019050 SetAllHooks     0x1800192A0 ApplyHookPatch
//   0x180019400 SnapshotThreads 0x1800199D0 RelocateThreadRip
//   0x180019FB0 Prologue relocation (reimplemented below in a simplified, documented form)
//   0x18001C7A4 memcpy helper, 0x18001BC90 allocate, 0x18001BB40 free
#include "Common.h"
#include <mutex>
#include <algorithm>

// ---------------------------------------------------------------------------
// Inline patch records (used by DisablePlayerDiveMosaic, TouchMode, GamepadHotSwitch, FastSkipTalk)
// Original record layout (0x28 bytes): [0]=address [8]=len [0x10]=patchBytes [0x18]=originalBytes [0x20]=applied
// ---------------------------------------------------------------------------
PatchRecord* CreateInlinePatch(void* address, size_t length, const void* patchBytes)
{
    if (address == nullptr || length == 0)
        return nullptr;
    PatchRecord* rec = new PatchRecord();
    rec->address = address;
    rec->length = length;
    rec->patchBytes = patchBytes;
    rec->originalBytes = ::operator new(length);
    memcpy(rec->originalBytes, address, length);
    rec->applied = false;
    return rec;
}

void SetPatchApplied(PatchRecord* patch, bool apply)
{
    if (patch == nullptr || patch->applied == apply)
        return;
    DWORD oldProtect = 0;
    if (!VirtualProtect(patch->address, patch->length, PAGE_EXECUTE_READWRITE, &oldProtect))
        return;
    memcpy(patch->address, apply ? patch->patchBytes : patch->originalBytes, patch->length);
    DWORD ignored = 0;
    VirtualProtect(patch->address, patch->length, oldProtect, &ignored);
    FlushInstructionCache(GetCurrentProcess(), patch->address, patch->length);
    patch->applied = apply;
}

void DestroyInlinePatch(PatchRecord* patch)
{
    if (patch == nullptr)
        return;
    if (patch->originalBytes != nullptr)
        ::operator delete(patch->originalBytes);
    delete patch;
}

// ---------------------------------------------------------------------------
// Near memory allocation (original: VirtualQuery/VirtualAlloc loop around target)
// ---------------------------------------------------------------------------
void* AllocateNearMemory(void* nearAddress, size_t size)
{
    SYSTEM_INFO si = {};
    GetSystemInfo(&si);
    const uintptr_t granularity = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000;
    const uintptr_t base = reinterpret_cast<uintptr_t>(nearAddress) & ~static_cast<uintptr_t>(granularity - 1);
    const uintptr_t maxDistance = 0x7FFF0000ull; // stay inside rel32 range (+/- 2GB)

    // First try downward, then upward, in allocation granularity steps.
    for (int pass = 0; pass < 2; ++pass)
    {
        for (uintptr_t delta = granularity; delta < maxDistance; delta += granularity)
        {
            uintptr_t candidate = (pass == 0)
                ? (base > delta ? base - delta : 0)
                : (base + delta);
            if (candidate == 0)
                continue;
            MEMORY_BASIC_INFORMATION mbi = {};
            if (VirtualQuery(reinterpret_cast<LPCVOID>(candidate), &mbi, sizeof(mbi)) == 0)
                continue;
            if (mbi.State != MEM_FREE)
                continue;
            void* memory = VirtualAlloc(reinterpret_cast<LPVOID>(candidate), size,
                                        MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (memory == nullptr)
                continue;
            intptr_t diff = reinterpret_cast<intptr_t>(memory) - reinterpret_cast<intptr_t>(nearAddress);
            if (diff > INT32_MIN && diff < INT32_MAX)
                return memory;
            VirtualFree(memory, 0, MEM_RELEASE);
        }
    }
    return nullptr;
}

// ---------------------------------------------------------------------------
// Minimal x86-64 instruction length decoder (enough to relocate typical function prologues)
// ---------------------------------------------------------------------------
namespace
{
struct InsnInfo
{
    size_t length = 0;
    bool ripRelative = false; // memory operand relative to RIP (relocated when building the trampoline)
    int ripDispOffset = 0;    // offset of the disp32 field for RIP-relative operands
    uint8_t rel32Kind = 0;    // 0 none, 1 E8 call, 2 E9 jmp, 3 0F 8x jcc
    int rel32Offset = 0;      // offset of the rel32 field inside the instruction
    uint8_t jccCondition = 0;
};

bool DecodeModRm(const uint8_t* p, size_t maxLen, size_t& pos, bool addressSize32, bool& ripRelative,
                 int& ripDispOffset)
{
    if (pos >= maxLen)
        return false;
    uint8_t modrm = p[pos++];
    uint8_t mod = (modrm >> 6) & 3;
    uint8_t rm = modrm & 7;
    if (mod == 3)
        return true;
    if (rm == 4)
    {
        if (pos >= maxLen)
            return false;
        uint8_t sib = p[pos++];
        uint8_t base = sib & 7;
        if (mod == 0 && base == 5)
        {
            if (pos + 4 > maxLen)
                return false;
            pos += 4;
        }
        else if (mod == 1)
        {
            if (pos + 1 > maxLen)
                return false;
            pos += 1;
        }
        else if (mod == 2)
        {
            if (pos + 4 > maxLen)
                return false;
            pos += 4;
        }
    }
    else if (mod == 0 && rm == 5)
    {
        if (pos + 4 > maxLen)
            return false;
        if (!addressSize32)
        {
            ripRelative = true;
            ripDispOffset = static_cast<int>(pos);
        }
        pos += 4;
    }
    else if (mod == 1)
    {
        if (pos + 1 > maxLen)
            return false;
        pos += 1;
    }
    else if (mod == 2)
    {
        if (pos + 4 > maxLen)
            return false;
        pos += 4;
    }
    return true;
}

InsnInfo DecodeInstruction(const uint8_t* p, size_t maxLen)
{
    InsnInfo info;
    size_t pos = 0;
    bool operandSize16 = false;
    bool addressSize32 = false;
    bool rexW = false;

    // Prefixes
    while (pos < maxLen)
    {
        uint8_t b = p[pos];
        if (b == 0xF0 || b == 0xF2 || b == 0xF3 || b == 0x2E || b == 0x36 || b == 0x3E || b == 0x26 || b == 0x64 || b == 0x65)
        {
            ++pos;
            continue;
        }
        if (b == 0x66) { operandSize16 = true; ++pos; continue; }
        if (b == 0x67) { addressSize32 = true; ++pos; continue; }
        if (b >= 0x40 && b <= 0x4F) { rexW = (b & 8) != 0; ++pos; continue; }
        break;
    }
    if (pos >= maxLen)
        return info;

    uint8_t op = p[pos++];
    bool needModRm = false;
    int immSize = 0;

    if (op == 0x0F)
    {
        if (pos >= maxLen)
            return info;
        uint8_t op2 = p[pos++];
        if (op2 == 0x38 || op2 == 0x3A)
        {
            if (pos >= maxLen)
                return info;
            ++pos; // third opcode byte
            needModRm = true;
            immSize = (op2 == 0x3A) ? 1 : 0;
        }
        else if (op2 >= 0x80 && op2 <= 0x8F)
        {
            info.rel32Kind = 3;
            info.rel32Offset = static_cast<int>(pos);
            info.jccCondition = op2 & 0x0F;
            pos += 4;
        }
        else if (op2 == 0x05 || op2 == 0x07 || op2 == 0x0B || op2 == 0x31 || op2 == 0xA2 || (op2 >= 0xC8 && op2 <= 0xCF))
        {
            // no operands
        }
        else if (op2 == 0xA4 || op2 == 0xAC)
        {
            needModRm = true;
            immSize = 1;
        }
        else if (op2 == 0xBA)
        {
            needModRm = true;
            immSize = 1;
        }
        else
        {
            // Most remaining two-byte opcodes with ModRM: 0x10-0x17, 0x18-0x1F, 0x28-0x2F,
            // 0x40-0x4F, 0x90-0x9F, 0xA3, 0xA5, 0xAB, 0xAD, 0xAE, 0xAF, 0xB0-0xB7, 0xBB, 0xBC,
            // 0xBD, 0xBE, 0xBF, 0xC0, 0xC1, 0x6F, 0x7F, 0x0D etc.
            needModRm = true;
        }
    }
    else
    {
        if (op <= 0x3F)
        {
            uint8_t low = op & 0x07;
            if (low == 4) immSize = 1;
            else if (low == 5) immSize = operandSize16 ? 2 : 4;
            if (low < 4) needModRm = true;
        }
        else if (op >= 0x50 && op <= 0x5F) { /* push/pop reg */ }
        else if (op == 0x63) needModRm = true;
        else if (op == 0x68) immSize = operandSize16 ? 2 : 4;
        else if (op == 0x69) { needModRm = true; immSize = operandSize16 ? 2 : 4; }
        else if (op == 0x6A) immSize = 1;
        else if (op == 0x6B) { needModRm = true; immSize = 1; }
        else if (op >= 0x70 && op <= 0x7F) { pos += 1; }
        else if (op == 0x80) { needModRm = true; immSize = 1; }
        else if (op == 0x81) { needModRm = true; immSize = operandSize16 ? 2 : 4; }
        else if (op == 0x83) { needModRm = true; immSize = 1; }
        else if (op >= 0x84 && op <= 0x8F) needModRm = true;
        else if (op >= 0x90 && op <= 0x9F) { /* nop / xchg / cbw etc */ }
        else if (op >= 0xA0 && op <= 0xA3) { pos += addressSize32 ? 4 : 8; }
        else if (op >= 0xA4 && op <= 0xA7) { /* string ops */ }
        else if (op == 0xA8) immSize = 1;
        else if (op == 0xA9) immSize = operandSize16 ? 2 : 4;
        else if (op >= 0xAA && op <= 0xAF) { /* string ops */ }
        else if (op >= 0xB0 && op <= 0xB7) immSize = 1;
        else if (op >= 0xB8 && op <= 0xBF) immSize = rexW ? 8 : (operandSize16 ? 2 : 4);
        else if (op == 0xC0 || op == 0xC1) { needModRm = true; immSize = 1; }
        else if (op == 0xC2) immSize = 2;
        else if (op == 0xC3) { /* ret */ }
        else if (op == 0xC6) { needModRm = true; immSize = 1; }
        else if (op == 0xC7) { needModRm = true; immSize = operandSize16 ? 2 : 4; }
        else if (op == 0xC8) immSize = 3;
        else if (op == 0xC9) { /* leave */ }
        else if (op == 0xCA) immSize = 2;
        else if (op == 0xCB || op == 0xCC || op == 0xCF) { /* retf/int3/iret */ }
        else if (op == 0xCD) immSize = 1;
        else if (op >= 0xD0 && op <= 0xD3) needModRm = true;
        else if (op >= 0xD8 && op <= 0xDF) needModRm = true;
        else if (op >= 0xE0 && op <= 0xE3) { pos += 1; }
        else if (op >= 0xE4 && op <= 0xE7) immSize = 1;
        else if (op == 0xE8)
        {
            info.rel32Kind = 1;
            info.rel32Offset = static_cast<int>(pos);
            pos += 4;
        }
        else if (op == 0xE9)
        {
            info.rel32Kind = 2;
            info.rel32Offset = static_cast<int>(pos);
            pos += 4;
        }
        else if (op == 0xEB) { pos += 1; }
        else if (op >= 0xEC && op <= 0xEF) { /* in/out */ }
        else if (op == 0xF1 || op == 0xF4 || op == 0xF5) { /* int1/hlt/cmc */ }
        else if (op == 0xF6 || op == 0xF7)
        {
            if (pos >= maxLen)
                return info;
            uint8_t modrm = p[pos];
            uint8_t reg = (modrm >> 3) & 7;
            immSize = (reg == 0 || reg == 1) ? (op == 0xF6 ? 1 : (operandSize16 ? 2 : 4)) : 0;
            needModRm = true;
        }
        else if (op == 0xF8 || op == 0xF9 || op == 0xFA || op == 0xFB || op == 0xFC || op == 0xFD) { /* flags */ }
        else if (op == 0xFE || op == 0xFF) needModRm = true;
        else
        {
            return info; // unknown opcode -> fail safely
        }
    }

    if (needModRm)
    {
        if (!DecodeModRm(p, maxLen, pos, addressSize32, info.ripRelative, info.ripDispOffset))
            return info;
    }
    if (pos + static_cast<size_t>(immSize) > maxLen)
        return info;
    pos += static_cast<size_t>(immSize);
    if (pos == 0 || pos > 15)
        return info;
    info.length = pos;
    return info;
}
} // namespace

// ---------------------------------------------------------------------------
// Hook entries
// ---------------------------------------------------------------------------
struct HookEntry
{
    void* target = nullptr;
    void* detour = nullptr;
    void* trampoline = nullptr;   // entry point for calling the original function
    void* relay = nullptr;        // near block containing an absolute jump to detour
    std::vector<uint8_t> originalBytes;
    bool enabled = false;
};

std::vector<HookEntry*> g_hooks;
CRITICAL_SECTION g_hookLock;
bool g_hookLockInit = false;
bool g_hookLibReady = false;

void LockHooks() { if (g_hookLockInit) EnterCriticalSection(&g_hookLock); }
void UnlockHooks() { if (g_hookLockInit) LeaveCriticalSection(&g_hookLock); }

struct SuspendedThread
{
    HANDLE handle = nullptr;
    DWORD id = 0;
};

std::vector<SuspendedThread> SuspendOtherThreads()
{
    std::vector<SuspendedThread> result;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return result;
    THREADENTRY32 te = {};
    te.dwSize = sizeof(te);
    DWORD pid = GetCurrentProcessId();
    DWORD self = GetCurrentThreadId();
    if (Thread32First(snapshot, &te))
    {
        do
        {
            if (te.th32OwnerProcessID != pid || te.th32ThreadID == self)
                continue;
            HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_QUERY_INFORMATION,
                                       FALSE, te.th32ThreadID);
            if (thread == nullptr)
                continue;
            if (SuspendThread(thread) == static_cast<DWORD>(-1))
            {
                CloseHandle(thread);
                continue;
            }
            result.push_back({ thread, te.th32ThreadID });
        } while (Thread32Next(snapshot, &te));
    }
    CloseHandle(snapshot);
    return result;
}

void ResumeThreads(std::vector<SuspendedThread>& threads)
{
    for (auto& t : threads)
    {
        if (t.handle != nullptr)
        {
            ResumeThread(t.handle);
            CloseHandle(t.handle);
        }
    }
    threads.clear();
}

void RelocateSuspendedThreadRips(std::vector<SuspendedThread>& threads, void* target, size_t stolen, void* trampoline)
{
    for (auto& t : threads)
    {
        CONTEXT ctx = {};
        ctx.ContextFlags = CONTEXT_CONTROL;
        if (!GetThreadContext(t.handle, &ctx))
            continue;
        uintptr_t rip = static_cast<uintptr_t>(ctx.Rip);
        uintptr_t targetAddr = reinterpret_cast<uintptr_t>(target);
        if (rip >= targetAddr && rip < targetAddr + stolen)
        {
            ctx.Rip = static_cast<DWORD64>(reinterpret_cast<uintptr_t>(trampoline) + (rip - targetAddr));
            SetThreadContext(t.handle, &ctx);
        }
    }
}

void ApplyHookState(HookEntry* entry, bool enable)
{
    if (entry == nullptr || entry->target == nullptr)
        return;
    if (entry->enabled == enable)
        return;

    const size_t patchLen = 5;
    const size_t stolen = entry->originalBytes.size();
    auto suspendAndPatch = [&]()
    {
        std::vector<SuspendedThread> threads = SuspendOtherThreads();
        if (enable)
            RelocateSuspendedThreadRips(threads, entry->target, stolen, entry->trampoline);

        DWORD oldProtect = 0;
        if (VirtualProtect(entry->target, stolen, PAGE_EXECUTE_READWRITE, &oldProtect))
        {
            uint8_t* target = reinterpret_cast<uint8_t*>(entry->target);
            if (enable)
            {
                // E9 rel32 -> near relay (relay: FF 25 00 00 00 00 <detour64>)
                intptr_t rel = reinterpret_cast<intptr_t>(entry->relay) - (reinterpret_cast<intptr_t>(entry->target) + 5);
                target[0] = 0xE9;
                int32_t rel32 = static_cast<int32_t>(rel);
                memcpy(target + 1, &rel32, 4);
                for (size_t i = patchLen; i < stolen; ++i)
                    target[i] = 0x90;
            }
            else
            {
                memcpy(target, entry->originalBytes.data(), stolen);
            }
            DWORD ignored = 0;
            VirtualProtect(entry->target, stolen, oldProtect, &ignored);
            FlushInstructionCache(GetCurrentProcess(), entry->target, stolen);
        }
        ResumeThreads(threads);
    };

    suspendAndPatch();
    entry->enabled = enable;
}

void* CreateHook(void* target, void* detour)
{
    if (!g_hookLibReady || target == nullptr || detour == nullptr)
        return nullptr;

    LockHooks();
    for (HookEntry* existing : g_hooks)
    {
        if (existing->target == target)
        {
            UnlockHooks();
            return existing->trampoline;
        }
    }

    // Decode instructions until at least 5 bytes are covered.
    const uint8_t* code = reinterpret_cast<const uint8_t*>(target);
    std::vector<InsnInfo> insns;
    size_t stolen = 0;
    while (stolen < 5)
    {
        if (stolen > 64)
        {
            UnlockHooks();
            return nullptr;
        }
        InsnInfo info = DecodeInstruction(code + stolen, 15);
        if (info.length == 0 || (info.ripRelative && info.ripDispOffset + 4 > static_cast<int>(info.length)))
        {
            // Unsupported prologue: fail safely.
            UnlockHooks();
            return nullptr;
        }
        insns.push_back(info);
        stolen += info.length;
    }

    void* trampoline = AllocateNearMemory(target, 256);
    void* relay = AllocateNearMemory(target, 32);
    if (trampoline == nullptr || relay == nullptr)
    {
        if (trampoline) VirtualFree(trampoline, 0, MEM_RELEASE);
        if (relay) VirtualFree(relay, 0, MEM_RELEASE);
        UnlockHooks();
        return nullptr;
    }

    // Build trampoline: relocated stolen instructions + absolute jump back.
    std::vector<uint8_t> tramp;
    tramp.reserve(128);
    size_t offset = 0;
    for (const InsnInfo& info : insns)
    {
        const uint8_t* src = code + offset;
        if (info.rel32Kind == 1 || info.rel32Kind == 2 || info.rel32Kind == 3)
        {
            int32_t rel = 0;
            memcpy(&rel, src + info.rel32Offset, 4);
            uintptr_t originalNext = reinterpret_cast<uintptr_t>(src) + info.length;
            uintptr_t destination = originalNext + static_cast<intptr_t>(rel);
            if (info.rel32Kind == 1)
            {
                // call destination  =>  call qword ptr [rip+2]; jmp +8; dq destination
                const uint8_t callAbs[] = { 0xFF, 0x15, 0x02, 0x00, 0x00, 0x00, 0xEB, 0x08 };
                tramp.insert(tramp.end(), std::begin(callAbs), std::end(callAbs));
                uint64_t dst = destination;
                tramp.insert(tramp.end(), reinterpret_cast<uint8_t*>(&dst), reinterpret_cast<uint8_t*>(&dst) + 8);
            }
            else if (info.rel32Kind == 2)
            {
                const uint8_t jmpAbs[] = { 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00 };
                tramp.insert(tramp.end(), std::begin(jmpAbs), std::end(jmpAbs));
                uint64_t dst = destination;
                tramp.insert(tramp.end(), reinterpret_cast<uint8_t*>(&dst), reinterpret_cast<uint8_t*>(&dst) + 8);
            }
            else
            {
                // Invert the long Jcc into a short Jcc over an absolute jump.
                uint8_t shortJcc = static_cast<uint8_t>(0x70 | (info.jccCondition ^ 1));
                tramp.push_back(shortJcc);
                tramp.push_back(0x0E); // skip 14-byte absolute jmp
                const uint8_t jmpAbs[] = { 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00 };
                tramp.insert(tramp.end(), std::begin(jmpAbs), std::end(jmpAbs));
                uint64_t dst = destination;
                tramp.insert(tramp.end(), reinterpret_cast<uint8_t*>(&dst), reinterpret_cast<uint8_t*>(&dst) + 8);
            }
        }
        else if (info.ripRelative)
        {
            // Recompute the disp32 so the RIP-relative operand still points at the same
            // address from the trampoline (which is allocated within +/-2GB of the target).
            const size_t outStart = tramp.size();
            tramp.insert(tramp.end(), src, src + info.length);
            int32_t oldDisp = 0;
            memcpy(&oldDisp, src + info.ripDispOffset, 4);
            const uintptr_t originalNext = reinterpret_cast<uintptr_t>(src) + info.length;
            const intptr_t destination = static_cast<intptr_t>(originalNext) + static_cast<intptr_t>(oldDisp);
            const intptr_t trampNext = reinterpret_cast<intptr_t>(trampoline) + static_cast<intptr_t>(outStart + info.length);
            const intptr_t newDisp = destination - trampNext;
            if (newDisp < INT32_MIN || newDisp > INT32_MAX)
            {
                VirtualFree(trampoline, 0, MEM_RELEASE);
                VirtualFree(relay, 0, MEM_RELEASE);
                UnlockHooks();
                return nullptr;
            }
            const int32_t newDisp32 = static_cast<int32_t>(newDisp);
            memcpy(tramp.data() + outStart + info.ripDispOffset, &newDisp32, 4);
        }
        else
        {
            tramp.insert(tramp.end(), src, src + info.length);
        }
        offset += info.length;
    }
    // Jump back to target + stolen.
    {
        const uint8_t jmpAbs[] = { 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00 };
        tramp.insert(tramp.end(), std::begin(jmpAbs), std::end(jmpAbs));
        uint64_t back = reinterpret_cast<uintptr_t>(target) + stolen;
        tramp.insert(tramp.end(), reinterpret_cast<uint8_t*>(&back), reinterpret_cast<uint8_t*>(&back) + 8);
    }
    memcpy(trampoline, tramp.data(), tramp.size());
    FlushInstructionCache(GetCurrentProcess(), trampoline, tramp.size());

    // Relay: FF 25 00 00 00 00 <detour64>
    {
        uint8_t* r = reinterpret_cast<uint8_t*>(relay);
        r[0] = 0xFF; r[1] = 0x25; r[2] = 0; r[3] = 0; r[4] = 0; r[5] = 0;
        uint64_t dst = reinterpret_cast<uintptr_t>(detour);
        memcpy(r + 6, &dst, 8);
        FlushInstructionCache(GetCurrentProcess(), relay, 14);
    }

    HookEntry* entry = new HookEntry();
    entry->target = target;
    entry->detour = detour;
    entry->trampoline = trampoline;
    entry->relay = relay;
    entry->originalBytes.assign(code, code + stolen);
    entry->enabled = false;
    g_hooks.push_back(entry);
    UnlockHooks();
    return trampoline;
}

bool InitHookLib()
{
    if (g_hookLibReady)
        return true;
    if (!g_hookLockInit)
    {
        InitializeCriticalSection(&g_hookLock);
        g_hookLockInit = true;
    }
    g_hookLibReady = true;
    return true;
}

void ShutdownHookLib()
{
    if (!g_hookLibReady)
        return;
    LockHooks();
    for (HookEntry* entry : g_hooks)
    {
        if (entry->enabled)
            ApplyHookState(entry, false);
        if (entry->trampoline) VirtualFree(entry->trampoline, 0, MEM_RELEASE);
        if (entry->relay) VirtualFree(entry->relay, 0, MEM_RELEASE);
        delete entry;
    }
    g_hooks.clear();
    UnlockHooks();
    g_hookLibReady = false;
}

void EnableAllHooks()
{
    LockHooks();
    for (HookEntry* entry : g_hooks)
    {
        if (!entry->enabled)
            ApplyHookState(entry, true);
    }
    UnlockHooks();
}

void DisableAllHooks()
{
    LockHooks();
    for (HookEntry* entry : g_hooks)
    {
        if (entry->enabled)
            ApplyHookState(entry, false);
    }
    UnlockHooks();
}
