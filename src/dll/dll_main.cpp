// M&T Universal Runtime Tooltip Auto-Align Plugin for EU4 1.37 x64
// Place mt_tooltip_align.dll + mt_tooltip_align.ini into <EU4>/plugins/
// Loaded automatically by EU4's Chinese patch version.dll.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include "align_engine.h"

namespace {

// MSVC x64 std::string ABI layout (matches EU4 1.37 x64 binary)
struct MsvcString {
    union {
        char buf[16];
        char* ptr;
    };
    size_t size;
    size_t cap;

    const char* c_str() const { return cap >= 16 ? ptr : buf; }
    std::string to_std() const {
        if (size == 0 || size > 1024 * 1024) return {};
        const char* p = c_str();
        if (!p) return {};
        return std::string(p, size);
    }
};

// Thread-local MSVC-ABI string storage returned to EU4 hooks without mutating caller buffers
struct ThreadBuffer {
    std::string storage;
    MsvcString msvc{};

    const void* Set(std::string&& s) {
        storage = std::move(s);
        // Always point through heap pointer mode (cap >= 16) for simplicity and zero SSO edge cases
        if (storage.capacity() < 16) storage.reserve(32);
        msvc.ptr = storage.data();
        msvc.size = storage.size();
        msvc.cap = storage.capacity();
        return &msvc;
    }
};

thread_local ThreadBuffer g_tls_measure;
thread_local ThreadBuffer g_tls_render;

mt_align::AlignConfig g_cfg;
char g_log_path[MAX_PATH] = {};

void LogMsg(const char* s) {
    if (!g_cfg.debug_log && !g_cfg.log_only) return;
    if (!g_log_path[0]) return;
    HANDLE h = CreateFileA(g_log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD w = 0;
    WriteFile(h, s, static_cast<DWORD>(strlen(s)), &w, nullptr);
    WriteFile(h, "\r\n", 2, &w, nullptr);
    CloseHandle(h);
}

// Live EU4 1.37 CBitmapFont reader (reads glyph table at font+0x120, xadvance at glyph+0x0C, scale at font+0x968)
int SafeReadGlyphAdvance(const void* font_ptr, uint16_t cp) {
    __try {
        auto base = reinterpret_cast<uintptr_t>(font_ptr);
        if (base < 0x10000) return 0;
        const auto* table = reinterpret_cast<const uintptr_t*>(base + 0x120);
        uintptr_t glyph = table[cp];
        if (glyph < 0x10000) return 0;
        int16_t raw_adv = *reinterpret_cast<const int16_t*>(glyph + 0x0C);
        float scale = *reinterpret_cast<const float*>(base + 0x968);
        if (scale <= 0.05f || scale > 8.0f) scale = 1.0f;
        return static_cast<int>(std::lround(static_cast<float>(raw_adv) * scale));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

class LiveEu4FontMetrics final : public mt_align::IFontMetrics {
public:
    explicit LiveEu4FontMetrics(const void* font) : font_(font) {}
    int GetCharAdvance(uint16_t cp) const override {
        return SafeReadGlyphAdvance(font_, cp);
    }
private:
    const void* font_;
};

bool SafeReadMsvcString(const void* text_ptr, std::string& out) {
    __try {
        if (!text_ptr) return false;
        const auto* ms = reinterpret_cast<const MsvcString*>(text_ptr);
        if (ms->size == 0 || ms->size > 262144) return false;
        const char* p = (ms->cap >= 16) ? ms->ptr : ms->buf;
        if (!p) return false;
        out.assign(p, ms->size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

const void* ProcessHook(const void* font_ptr, const void* text_ptr, ThreadBuffer& tls_buf, const char* tag) {
    if (!g_cfg.enabled || !font_ptr || !text_ptr) return text_ptr;
    std::string orig;
    if (!SafeReadMsvcString(text_ptr, orig)) return text_ptr;

    LiveEu4FontMetrics fm(font_ptr);
    std::string rewritten;
    if (!mt_align::RewriteTooltipText(orig, fm, g_cfg, rewritten)) {
        return text_ptr;
    }
    if (g_cfg.debug_log || g_cfg.log_only) {
        int cjk_adv = fm.GetCharAdvance(0x4E00);
        if (cjk_adv == 0) cjk_adv = fm.GetCharAdvance(0x3042);
        if (cjk_adv == 0) cjk_adv = fm.GetCharAdvance(0xAC00);
        char buf[256];
        sprintf_s(buf, "[%s] aligned tooltip (%zu -> %zu bytes, d0=%d, sp=%d, cjk=%d)",
                  tag, orig.size(), rewritten.size(),
                  fm.GetCharAdvance('0'), fm.GetCharAdvance(' '), cjk_adv);
        LogMsg(buf);
    }
    if (g_cfg.log_only) return text_ptr;
    return tls_buf.Set(std::move(rewritten));
}

bool GetTextSectionRange(uintptr_t module_base, const unsigned char*& out_ptr, size_t& out_size) {
    __try {
        auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module_base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
        auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(module_base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
        auto* sec = IMAGE_FIRST_SECTION(nt);
        for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
            if (memcmp(sec[i].Name, ".text", 5) == 0 && sec[i].Name[5] == '\0') {
                out_ptr = reinterpret_cast<const unsigned char*>(module_base + sec[i].VirtualAddress);
                out_size = sec[i].Misc.VirtualSize ? sec[i].Misc.VirtualSize : sec[i].SizeOfRawData;
                return out_size > 64;
            }
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Find unique pattern match in .text (returns nullptr if 0 or >1 hits, preventing wrong-target hooks)
// mask byte: 1 = match exact byte, 0 = wildcard
void* FindUniquePattern(const unsigned char* base, size_t len,
                        const unsigned char* pat, const unsigned char* mask, size_t pat_len) {
    if (!base || len < pat_len || pat_len == 0) return nullptr;
    void* found = nullptr;
    size_t limit = len - pat_len;
    unsigned char first = pat[0];
    for (size_t i = 0; i <= limit; ++i) {
        if (base[i] != first) continue;
        bool ok = true;
        for (size_t k = 1; k < pat_len; ++k) {
            if (mask[k] && base[i + k] != pat[k]) { ok = false; break; }
        }
        if (ok) {
            if (found != nullptr) return nullptr; // ambiguous (>1 match)
            found = const_cast<unsigned char*>(base + i);
        }
    }
    return found;
}

bool PatchJmp64(void* target, const unsigned char* expected, size_t expected_len, void* hook_fn, uint64_t& ret_addr) {
    if (!target) return false;
    if (memcmp(target, expected, expected_len) != 0) return false;
    ret_addr = reinterpret_cast<uint64_t>(target) + expected_len;
    DWORD old = 0;
    if (!VirtualProtect(target, expected_len, PAGE_EXECUTE_READWRITE, &old)) return false;
    auto* p = reinterpret_cast<unsigned char*>(target);
    p[0] = 0xFF;
    p[1] = 0x25;
    *reinterpret_cast<uint32_t*>(p + 2) = 0;
    *reinterpret_cast<uint64_t*>(p + 6) = reinterpret_cast<uint64_t>(hook_fn);
    for (size_t i = 14; i < expected_len; ++i) p[i] = 0x90;
    VirtualProtect(target, expected_len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), target, expected_len);
    return true;
}

void LoadConfig(HMODULE hMod) {
    char dir[MAX_PATH] = {};
    GetModuleFileNameA(hMod, dir, MAX_PATH);
    char* slash = strrchr(dir, '\\');
    if (slash) *(slash + 1) = '\0';

    char ini[MAX_PATH] = {};
    sprintf_s(ini, "%smt_tooltip_align.ini", dir);
    sprintf_s(g_log_path, "%smt_tooltip_align.log", dir);

    g_cfg.enabled = GetPrivateProfileIntA("general", "enabled", 1, ini) != 0;
    g_cfg.align_trade_tables = GetPrivateProfileIntA("general", "align_trade_tables", 1, ini) != 0;
    g_cfg.align_pop_panels = GetPrivateProfileIntA("general", "align_pop_panels", 1, ini) != 0;
    g_cfg.align_space_tables = GetPrivateProfileIntA("general", "align_space_tables", 1, ini) != 0;
    g_cfg.log_only = GetPrivateProfileIntA("general", "log_only", 0, ini) != 0;
    g_cfg.debug_log = GetPrivateProfileIntA("general", "debug_log", 0, ini) != 0;
}

} // namespace

extern "C" {
uint64_t g_ret_get_required_size = 0;
uint64_t g_ret_render_tooltip = 0;

void hook_get_required_size();
void hook_render_tooltip();

const void* OnGetRequiredSize(const void* font_ptr, const void* text_ptr) {
    return ProcessHook(font_ptr, text_ptr, g_tls_measure, "GetRequiredSize");
}

const void* OnRenderTooltip(const void* font_ptr, const void* text_ptr) {
    return ProcessHook(font_ptr, text_ptr, g_tls_render, "RenderTooltip");
}
}

static DWORD WINAPI InitWorker(LPVOID param) {
    auto hMod = reinterpret_cast<HMODULE>(param);
    LoadConfig(hMod);
    if (!g_cfg.enabled) return 0;

    uintptr_t base = 0;
    for (int i = 0; i < 600; ++i) {
        base = reinterpret_cast<uintptr_t>(GetModuleHandleA("eu4.exe"));
        if (base) break;
        Sleep(100);
    }
    if (!base) return 0;

    // Cross-platform (Steam + GOG + Epic 1.37 x64) unique .text signatures
    // 1. CBitmapFont::GetRequiredSize (40 bytes, 0 relocations; Steam 0x159EC30, GOG 0x1595750)
    static const unsigned char kSigGetReq[40] = {
        0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x55,
        0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56,
        0x41, 0x57, 0x48, 0x8D, 0x6C, 0x24, 0xB0, 0x48,
        0x81, 0xEC, 0x50, 0x01, 0x00, 0x00, 0x0F, 0x29,
        0x70, 0xB8, 0x0F, 0x29, 0x78, 0xA8, 0x44, 0x0F
    };
    static const unsigned char kMaskGetReq[40] = {
        1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,
        1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,
        1,1,1,1,1,1,1,1
    };

    // 2. CBitmapFont::RenderTooltipOrButton (52 bytes, wildcards at +2D..+30 for call __chkstk rel32; Steam 0x1596660, GOG 0x158D180)
    static const unsigned char kSigRender[52] = {
        0x48, 0x89, 0x5C, 0x24, 0x10, 0x4C, 0x89, 0x4C,
        0x24, 0x20, 0x4C, 0x89, 0x44, 0x24, 0x18, 0x48,
        0x89, 0x4C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x41,
        0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48,
        0x8D, 0xAC, 0x24, 0xA0, 0xDE, 0xFF, 0xFF, 0xB8,
        0x60, 0x22, 0x00, 0x00, 0xE8, 0x00, 0x00, 0x00,
        0x00, 0x48, 0x2B, 0xE0
    };
    static const unsigned char kMaskRender[52] = {
        1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,
        1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,
        1,1,1,1,1,1,1,1, 1,1,1,1,1,0,0,0,
        0,1,1,1
    };

    const unsigned char* text_ptr = nullptr;
    size_t text_size = 0;
    void* addr_get_req = nullptr;
    void* addr_render = nullptr;
    if (GetTextSectionRange(base, text_ptr, text_size)) {
        addr_get_req = FindUniquePattern(text_ptr, text_size, kSigGetReq, kMaskGetReq, sizeof(kSigGetReq));
        addr_render  = FindUniquePattern(text_ptr, text_size, kSigRender, kMaskRender, sizeof(kSigRender));
    }

    bool ok1 = PatchJmp64(addr_get_req, kSigGetReq, 14,
                          reinterpret_cast<void*>(&hook_get_required_size), g_ret_get_required_size);
    bool ok2 = PatchJmp64(addr_render, kSigRender, 15,
                          reinterpret_cast<void*>(&hook_render_tooltip), g_ret_render_tooltip);

    char msg[192];
    sprintf_s(msg, "mt_tooltip_align initialized (sigscan): GetRequiredSize=%s(RVA=0x%llX) RenderTooltip=%s(RVA=0x%llX)",
              ok1 ? "OK" : "SIG_MISMATCH",
              addr_get_req ? static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(addr_get_req) - base) : 0ULL,
              ok2 ? "OK" : "SIG_MISMATCH",
              addr_render ? static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(addr_render) - base) : 0ULL);
    LogMsg(msg);
    return 0;
}

BOOL WINAPI DllMain(HMODULE hMod, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hMod);
        CreateThread(nullptr, 0, InitWorker, hMod, 0, nullptr);
    }
    return TRUE;
}
