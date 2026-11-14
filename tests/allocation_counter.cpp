#include "allocation_counter.hpp"

#include <atomic>
#include <cstddef>
#include <cstring>
#include <mutex>
#include <vector>

#include <windows.h>
#include <psapi.h>

namespace behind_you::test {

namespace {

std::atomic<std::uint64_t> gAllocations{0};

// The allocating functions that are hooked. The _dbg ones exist only in the debug CRT, which
// Debug modules call directly (the STL and the CRT start-up code do) as well as the plain ones.
enum Function {
    kMalloc,
    kCalloc,
    kRealloc,
    kAlignedMalloc,
    kMallocDbg,
    kCallocDbg,
    kReallocDbg,
    kAlignedMallocDbg,
    kFunctionCount,
};

const char* const kNames[kFunctionCount] = {
    "malloc",      "calloc",      "realloc",      "_aligned_malloc",
    "_malloc_dbg", "_calloc_dbg", "_realloc_dbg", "_aligned_malloc_dbg",
};

// One UCRT and its real functions (null where it has none, or when it is not loaded). A process
// can hold both: Release modules and Windows' own DLLs use ucrtbase.dll, Debug modules use
// ucrtbased.dll. Written once, before any hook is installed.
struct Crt {
    HMODULE module = nullptr;
    void* original[kFunctionCount] = {};
};

Crt gReleaseCrt;  // ucrtbase.dll
Crt gDebugCrt;    // ucrtbased.dll

// The replacement for function `F` of CRT `C`. It must call back into the same CRT: a block is
// freed by the CRT that allocated it, and the debug CRT puts its own header before every block.
template <Crt& C, Function F, typename... Args>
void* __cdecl counting(Args... args) {
    gAllocations.fetch_add(1, std::memory_order_relaxed);
    return reinterpret_cast<void*(__cdecl*)(Args...)>(C.original[F])(args...);
}

template <typename Fn>
ULONGLONG address(Fn* function) {
    return reinterpret_cast<ULONGLONG>(function);
}

// Indexed by Function; the arguments are those of the function replaced.
template <Crt& C>
const ULONGLONG kReplacements[kFunctionCount] = {
    address(&counting<C, kMalloc, std::size_t>),
    address(&counting<C, kCalloc, std::size_t, std::size_t>),
    address(&counting<C, kRealloc, void*, std::size_t>),
    address(&counting<C, kAlignedMalloc, std::size_t, std::size_t>),
    address(&counting<C, kMallocDbg, std::size_t, int, const char*, int>),
    address(&counting<C, kCallocDbg, std::size_t, std::size_t, int, const char*, int>),
    address(&counting<C, kReallocDbg, void*, std::size_t, int, const char*, int>),
    address(&counting<C, kAlignedMallocDbg, std::size_t, std::size_t, const char*, int>),
};

struct ImportedCrt {
    const Crt* crt = nullptr;
    const ULONGLONG* replacements = nullptr;
};

// Which CRT an import table entry names. Release modules import the heap functions through an
// API set DLL (a few import ucrtbase.dll directly); the debug CRT has no API set.
ImportedCrt importedCrt(const char* dll) {
    if (_strnicmp(dll, "api-ms-win-crt-heap-", 20) == 0 || _stricmp(dll, "ucrtbase.dll") == 0) {
        return {&gReleaseCrt, kReplacements<gReleaseCrt>};
    }
    if (_stricmp(dll, "ucrtbased.dll") == 0) {
        return {&gDebugCrt, kReplacements<gDebugCrt>};
    }
    return {};
}

void writeSlot(ULONGLONG& slot, ULONGLONG value) {
    DWORD oldProtection = 0;
    if (VirtualProtect(&slot, sizeof(slot), PAGE_READWRITE, &oldProtection)) {
        slot = value;
        VirtualProtect(&slot, sizeof(slot), oldProtection, &oldProtection);
    }
}

void hookModule(HMODULE module) {
    auto* const base = reinterpret_cast<std::byte*>(module);
    const auto* const dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* const nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const IMAGE_DATA_DIRECTORY& imports =
        nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (imports.VirtualAddress == 0) {
        return;
    }
    using Descriptor = IMAGE_IMPORT_DESCRIPTOR;
    for (auto* desc = reinterpret_cast<const Descriptor*>(base + imports.VirtualAddress);
         desc->Name != 0; ++desc) {
        const ImportedCrt imported = importedCrt(reinterpret_cast<const char*>(base + desc->Name));
        if (imported.crt == nullptr || desc->OriginalFirstThunk == 0) {
            continue;
        }
        const auto* names =
            reinterpret_cast<const IMAGE_THUNK_DATA*>(base + desc->OriginalFirstThunk);
        auto* slots = reinterpret_cast<IMAGE_THUNK_DATA*>(base + desc->FirstThunk);
        for (; names->u1.AddressOfData != 0; ++names, ++slots) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) {
                continue;
            }
            const auto* byName =
                reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            for (int f = 0; f < kFunctionCount; ++f) {
                // Only a slot that holds the function the replacement will call: anything else
                // would hand the caller a block from a heap it does not free into.
                if (std::strcmp(byName->Name, kNames[f]) == 0 &&
                    imported.crt->original[f] != nullptr &&
                    slots->u1.Function == reinterpret_cast<ULONGLONG>(imported.crt->original[f])) {
                    writeSlot(slots->u1.Function, imported.replacements[f]);
                }
            }
        }
    }
}

void findCrt(Crt& crt, const wchar_t* dll) {
    crt.module = GetModuleHandleW(dll);
    if (crt.module == nullptr) {
        return;
    }
    for (int f = 0; f < kFunctionCount; ++f) {
        crt.original[f] = reinterpret_cast<void*>(GetProcAddress(crt.module, kNames[f]));
    }
}

void installHooks() {
    findCrt(gReleaseCrt, L"ucrtbase.dll");
    findCrt(gDebugCrt, L"ucrtbased.dll");

    std::vector<HMODULE> modules(1024);
    DWORD bytes = 0;
    if (!EnumProcessModules(GetCurrentProcess(), modules.data(),
                            static_cast<DWORD>(modules.size() * sizeof(HMODULE)), &bytes)) {
        return;
    }
    modules.resize(bytes / sizeof(HMODULE));
    for (const HMODULE module : modules) {
        // The CRTs' own internal calls are not allocations by the code under test.
        if (module != gReleaseCrt.module && module != gDebugCrt.module) {
            hookModule(module);
        }
    }
}

}  // namespace

AllocationCounter::AllocationCounter() {
    static std::once_flag installed;
    std::call_once(installed, installHooks);
    start_ = gAllocations.load();
}

std::uint64_t AllocationCounter::count() const {
    return gAllocations.load() - start_;
}

}  // namespace behind_you::test
