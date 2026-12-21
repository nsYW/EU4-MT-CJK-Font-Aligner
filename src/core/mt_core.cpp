#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "mt_core.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace mt_core {

// ============================================================================
// UTF-8 / UTF-16 & File I/O Helpers
// ============================================================================
std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), len);
    return w;
}

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), len, nullptr, nullptr);
    return s;
}

bool ReadFileBytes(const std::wstring& path, std::string& out) {
    std::ifstream f(fs::path(path), std::ios::binary);
    if (!f.is_open()) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

bool WriteFileBytes(const std::wstring& path, const std::string& data) {
    fs::path p(path);
    std::error_code ec;
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f.is_open()) return false;
    f.write(data.data(), static_cast<std::streamsize>(data.size()));
    return f.good();
}

static std::string StripUtf8Bom(const std::string& s) {
    if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF &&
        static_cast<unsigned char>(s[1]) == 0xBB && static_cast<unsigned char>(s[2]) == 0xBF) {
        return s.substr(3);
    }
    return s;
}

static std::string AddUtf8Bom(const std::string& s) {
    return std::string("\xEF\xBB\xBF") + StripUtf8Bom(s);
}

static void AppendUtf8Cp(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

static uint32_t NextUtf8Cp(const std::string& s, size_t& i) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) { ++i; return c; }
    if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
        uint32_t cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3F);
        i += 2; return cp;
    }
    if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
        uint32_t cp = ((c & 0x0F) << 12) | ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 6) |
                      (static_cast<unsigned char>(s[i + 2]) & 0x3F);
        i += 3; return cp;
    }
    if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
        uint32_t cp = ((c & 0x07) << 18) | ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 12) |
                      ((static_cast<unsigned char>(s[i + 2]) & 0x3F) << 6) |
                      (static_cast<unsigned char>(s[i + 3]) & 0x3F);
        i += 4; return cp;
    }
    ++i;
    return c;
}

// ============================================================================
// EU4 Double-Byte Codec (CP1252 with C1 passthrough, matching EU4dll)
// ============================================================================
namespace {

struct Cp1252Tables {
    uint32_t byte_to_cp[256];
    std::unordered_map<uint32_t, uint8_t> cp_to_byte;

    Cp1252Tables() {
        // Windows-1252 mapping for 0x80..0x9F (with C1 passthrough for 81,8D,8F,90,9D)
        static const uint32_t kWin1252[32] = {
            0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
            0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
            0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
            0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
        };
        for (int b = 0; b < 256; ++b) {
            uint32_t cp = (b >= 0x80 && b <= 0x9F) ? kWin1252[b - 0x80] : static_cast<uint32_t>(b);
            byte_to_cp[b] = cp;
            cp_to_byte[cp] = static_cast<uint8_t>(b);
        }
    }
};

const Cp1252Tables& GetCp1252() {
    static Cp1252Tables t;
    return t;
}

bool IsForbiddenPayloadByte(uint8_t b) {
    static const bool kForbid[256] = {
        // Build at runtime via lambda below
    };
    (void)kForbid;
    static const std::set<uint8_t> kSet = {
        0x00, 0x09, 0x0A, 0x0D,
        0x10, 0x11, 0x12, 0x13,
        0x20, 0x22, 0x23, 0x24, 0x2F, 0x3B, 0x3D, 0x40,
        0x5B, 0x5C, 0x5D, 0x5F, 0x7B, 0x7D, 0x7E, 0x7F,
        0x80, 0x81, 0x8D, 0x8F, 0x90, 0x9D,
        0xA3, 0xA4, 0xA7, 0xBD,
    };
    return kSet.count(b) > 0;
}

const std::unordered_map<std::string, int>& DefaultSpriteWidths() {
    static const std::unordered_map<std::string, int> kMap = {
        {"tbl_V", 6}, {"tbl_CTL", 12}, {"tbl_CTR", 12}, {"tbl_TT", 6},
        {"tbl_TL", 6}, {"tbl_TR", 6}, {"tbl_M", 6}, {"tbl_CBL", 12}, {"tbl_CBR", 12}, {"tbl_TB", 6},
        {"tbl_H1", 1}, {"tbl_H2", 2}, {"tbl_H3", 3}, {"tbl_H4", 4}, {"tbl_H5", 5},
        {"tbl_H10", 10}, {"tbl_H20", 20}, {"tbl_H40", 40}, {"tbl_H80", 80},
        {"tbl_H160", 160}, {"tbl_H320", 320},
        {"trade_food_small", 16}, {"trade_salt_small", 16}, {"trade_fibre_small", 16},
        {"trade_fuel_small", 16}, {"trade_raw_small", 16}, {"trade_consumer_small", 14},
        {"trade_military_small", 16}, {"trade_naval_small", 16}, {"trade_industrial_small", 16},
        {"trade_knowledge_small", 16}, {"trade_luxury_small", 16}, {"trade_exotics_small", 16},
        {"trade_timber_small", 16},
        {"mod_classes", 61}, {"mod_pop_SF", 61}, {"mod_pop_RE", 61}, {"mod_pop_TR", 61},
        {"mod_pop_BG", 61}, {"mod_pop_NO", 61}, {"mod_pop_CL", 61},
        {"mod_pop_needs", 28}, {"mod_pop_thousands_small", 27}, {"mod_pop_thousands", 25},
        {"mod_pop_percentage2", 27}, {"mod_pop_percentage1", 25},
        {"mod_pop_income", 25}, {"mod_pop_spending", 25}, {"mod_pop_eliteBG", 195},
        {"mod_sub_total", 170}, {"mod_sub_rural", 170}, {"mod_sub_urban", 170}, {"mod_sub_elite", 170},
        {"mod_infra_rural", 88}, {"mod_infra_city", 88}, {"mod_infra_sea", 88},
        {"mod_sub_total", 88}, {"mod_sub_resources", 88}, {"mod_sub_districts", 88},
    };
    return kMap;
}

const char* CoreTr(UiLang lang, const char* zh, const char* ja, const char* ko) {
    switch (lang) {
    case UiLang::Ja: return ja;
    case UiLang::Ko: return ko;
    default: return zh;
    }
}

bool IsCjkLike(uint32_t cp) {
    // CJK Unified Ideographs, Ext-A, Compatibility Ideographs
    if ((cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0x3400 && cp <= 0x4DBF) ||
        (cp >= 0xF900 && cp <= 0xFAFF)) {
        return true;
    }
    // Japanese Hiragana, Katakana, Katakana Phonetic Extensions
    if ((cp >= 0x3040 && cp <= 0x309F) || (cp >= 0x30A0 && cp <= 0x30FF) ||
        (cp >= 0x31F0 && cp <= 0x31FF)) {
        return true;
    }
    // Korean Hangul Syllables, Hangul Jamo, Hangul Compatibility Jamo
    if ((cp >= 0xAC00 && cp <= 0xD7A3) || (cp >= 0x1100 && cp <= 0x11FF) ||
        (cp >= 0x3130 && cp <= 0x318F)) {
        return true;
    }
    // CJK Symbols & Punctuation (includes ideographic space, 、。、「」『』【】〜 etc.)
    if (cp >= 0x3000 && cp <= 0x303F) {
        return true;
    }
    // Fullwidth ASCII punctuation variants
    if ((cp >= 0xFF01 && cp <= 0xFF0F) || (cp >= 0xFF1A && cp <= 0xFF20) ||
        (cp >= 0xFF3B && cp <= 0xFF40) || (cp >= 0xFF5B && cp <= 0xFF60)) {
        return true;
    }
    return false;
}

int ParseIntAttr(const std::string& line, const char* key) {
    std::string k = std::string(key) + "=";
    size_t p = line.find(k);
    if (p == std::string::npos) return 0;
    return std::atoi(line.c_str() + p + k.size());
}

} // namespace

std::string EncodeEu4Utf8(const std::string& utf8_text) {
    const auto& cp1252 = GetCp1252();
    std::string out;
    out.reserve(utf8_text.size() * 2);
    size_t i = 0;
    while (i < utf8_text.size()) {
        uint32_t cp = NextUtf8Cp(utf8_text, i);
        if (cp <= 0xFF && cp1252.cp_to_byte.count(cp)) {
            AppendUtf8Cp(out, cp);
            continue;
        }
        uint16_t u16 = static_cast<uint16_t>(cp & 0xFFFF);
        const std::pair<uint8_t, uint16_t> cands[4] = {
            {static_cast<uint8_t>(0x10), u16},
            {static_cast<uint8_t>(0x11), static_cast<uint16_t>(u16 + 0x0E)},
            {static_cast<uint8_t>(0x12), static_cast<uint16_t>(u16 - 0x900)},
            {static_cast<uint8_t>(0x13), static_cast<uint16_t>(u16 - 0x8F2)},
        };
        bool encoded = false;
        for (const auto& [esc, raw] : cands) {
            uint8_t b1 = static_cast<uint8_t>(raw & 0xFF);
            uint8_t b2 = static_cast<uint8_t>((raw >> 8) & 0xFF);
            if (!IsForbiddenPayloadByte(b1) && !IsForbiddenPayloadByte(b2)) {
                out.push_back(static_cast<char>(esc));
                AppendUtf8Cp(out, cp1252.byte_to_cp[b1]);
                AppendUtf8Cp(out, cp1252.byte_to_cp[b2]);
                encoded = true;
                break;
            }
        }
        if (!encoded) {
            // Fallback: avoid hard parser breakers
            auto hard = [](uint8_t b) {
                return b == 0x00 || b == 0x0A || b == 0x0D || b == 0x22 || b == 0x5C || b == 0xA3 || b == 0xA7;
            };
            for (const auto& [esc, raw] : cands) {
                uint8_t b1 = static_cast<uint8_t>(raw & 0xFF);
                uint8_t b2 = static_cast<uint8_t>((raw >> 8) & 0xFF);
                if (!hard(b1) && !hard(b2)) {
                    out.push_back(static_cast<char>(esc));
                    AppendUtf8Cp(out, cp1252.byte_to_cp[b1]);
                    AppendUtf8Cp(out, cp1252.byte_to_cp[b2]);
                    encoded = true;
                    break;
                }
            }
        }
    }
    return out;
}

std::string DecodeEu4Utf8(const std::string& eu4_utf8_text) {
    const auto& cp1252 = GetCp1252();
    std::vector<uint32_t> cps;
    cps.reserve(eu4_utf8_text.size());
    size_t i = 0;
    while (i < eu4_utf8_text.size()) cps.push_back(NextUtf8Cp(eu4_utf8_text, i));

    std::string out;
    out.reserve(eu4_utf8_text.size());
    for (size_t k = 0; k < cps.size(); ) {
        uint32_t c = cps[k];
        if ((c == 0x10 || c == 0x11 || c == 0x12 || c == 0x13) && k + 2 < cps.size()) {
            auto it1 = cp1252.cp_to_byte.find(cps[k + 1]);
            auto it2 = cp1252.cp_to_byte.find(cps[k + 2]);
            if (it1 != cp1252.cp_to_byte.end() && it2 != cp1252.cp_to_byte.end()) {
                uint16_t w = static_cast<uint16_t>(it1->second | (static_cast<uint16_t>(it2->second) << 8));
                if (c == 0x11) w = static_cast<uint16_t>(w - 0x0E);
                else if (c == 0x12) w = static_cast<uint16_t>(w + 0x900);
                else if (c == 0x13) w = static_cast<uint16_t>(w + 0x8F2);
                AppendUtf8Cp(out, w);
                k += 3;
                continue;
            }
        }
        AppendUtf8Cp(out, c);
        ++k;
    }
    return out;
}

bool HasEu4EscapeBytes(const std::string& utf8_text) {
    const auto& cp1252 = GetCp1252();
    std::vector<uint32_t> cps;
    size_t i = 0;
    while (i < utf8_text.size() && cps.size() < 65536) cps.push_back(NextUtf8Cp(utf8_text, i));
    int hits = 0;
    for (size_t k = 0; k + 2 < cps.size(); ) {
        uint32_t c = cps[k];
        if (c == 0x10 || c == 0x11 || c == 0x12 || c == 0x13) {
            auto it1 = cp1252.cp_to_byte.find(cps[k + 1]);
            auto it2 = cp1252.cp_to_byte.find(cps[k + 2]);
            if (it1 != cp1252.cp_to_byte.end() && it2 != cp1252.cp_to_byte.end()) {
                uint16_t w = static_cast<uint16_t>(it1->second | (static_cast<uint16_t>(it2->second) << 8));
                if (c == 0x11) w = static_cast<uint16_t>(w - 0x0E);
                else if (c == 0x12) w = static_cast<uint16_t>(w + 0x900);
                else if (c == 0x13) w = static_cast<uint16_t>(w + 0x8F2);
                if (w >= 0x100) {
                    if (++hits >= 2) return true;
                }
                k += 3;
                continue;
            }
        }
        ++k;
    }
    return false;
}

std::string MakeSpacer(int px) {
    std::string out;
    while (px >= 80) { out += "\xC2\xA3""80px\xC2\xA3"; px -= 80; }
    while (px > 50)  { out += "\xC2\xA3""50px\xC2\xA3"; px -= 50; }
    if (px > 0)      { out += "\xC2\xA3" + std::to_string(px) + "px\xC2\xA3"; }
    return out;
}

std::string MakeHBar(int px) {
    if (px <= 0) return {};
    static const int kUnits[] = {320, 160, 80, 40, 20, 10, 5, 4, 3, 2, 1};
    std::string out;
    for (int u : kUnits) {
        while (px >= u) {
            out += "\xC2\xA3""tbl_H" + std::to_string(u) + "\xC2\xA3";
            px -= u;
        }
    }
    return out;
}

// ============================================================================
// FontMetrics
// ============================================================================
bool FontMetrics::LoadFromFile(const std::wstring& fnt_path, std::string& err, UiLang lang) {
    path = fnt_path;
    adv.clear();
    width.clear();
    kern.clear();
    sprite_w = DefaultSpriteWidths();
    has_hanzi = false;
    has_kana = false;
    has_hangul = false;

    std::string raw;
    if (!ReadFileBytes(fnt_path, raw)) {
        err = std::string(CoreTr(lang, "无法打开字体文件: ", "フォントファイルを開けません: ", "글꼴 파일을 열 수 없습니다: ")) + WideToUtf8(fnt_path);
        return false;
    }

    std::istringstream ss(raw);
    std::string line;
    std::unordered_map<int, int> cjk_hist;
    while (std::getline(ss, line)) {
        if (line.rfind("char id=", 0) == 0) {
            int cid = ParseIntAttr(line, "id");
            int w = ParseIntAttr(line, "width");
            int a = ParseIntAttr(line, "xadvance");
            if (cid >= 0) {
                adv[static_cast<uint32_t>(cid)] = a;
                width[static_cast<uint32_t>(cid)] = w;
                if (cid >= 0x4E00 && cid <= 0x9FFF) has_hanzi = true;
                else if (cid >= 0x3040 && cid <= 0x30FF) has_kana = true;
                else if (cid >= 0xAC00 && cid <= 0xD7A3) has_hangul = true;
                if ((cid >= 0x4E00 && cid <= 0x5200) ||
                    (cid >= 0x3042 && cid <= 0x30F3) ||
                    (cid >= 0xAC00 && cid <= 0xB000)) {
                    cjk_hist[a]++;
                }
            }
        } else if (line.rfind("kerning ", 0) == 0) {
            int f = ParseIntAttr(line, "first");
            int s = ParseIntAttr(line, "second");
            int amt = ParseIntAttr(line, "amount");
            if (f >= 0 && s >= 0) {
                kern[{static_cast<uint32_t>(f), static_cast<uint32_t>(s)}] = amt;
            }
        }
    }
    if (adv.empty()) {
        err = CoreTr(lang,
                     "不是有效的 BMFont .fnt 文件（未找到 char id= 记录）",
                     "有効な BMFont .fnt ファイルではありません（char id= が見つかりません）",
                     "유효한 BMFont .fnt 파일이 아닙니다 (char id= 항목 없음)");
        return false;
    }

    std::unordered_map<int, int> d_hist;
    std::set<int> d_set;
    for (int i = 0; i < 10; ++i) {
        auto it = adv.find(static_cast<uint32_t>('0' + i));
        digits[i] = (it != adv.end()) ? it->second : 7;
        d_hist[digits[i]]++;
        d_set.insert(digits[i]);
    }
    digits_tabular = (d_set.size() == 1);
    d = digits[0];
    int best_cnt = -1;
    for (const auto& [val, cnt] : d_hist) {
        if (cnt > best_cnt || (cnt == best_cnt && val > d)) { best_cnt = cnt; d = val; }
    }
    sp = adv.count(32) ? adv[32] : 4;
    dot = adv.count(46) ? adv[46] : 4;
    minus = adv.count(45) ? adv[45] : 5;
    colon = adv.count(58) ? adv[58] : 4;
    pct = adv.count(37) ? adv[37] : 12;

    cjk = 14;
    int best_cjk = -1;
    for (const auto& [val, cnt] : cjk_hist) {
        if (cnt > best_cjk) { best_cjk = cnt; cjk = val; }
    }
    return true;
}

int FontMetrics::GvWidth(int int_digits, int dec_digits, bool is_signed) const {
    int w = (is_signed ? minus : 0) + int_digits * d;
    if (dec_digits > 0) w += dot + dec_digits * d;
    return w;
}

int FontMetrics::MeasureUtf8(const std::string& s) const {
    int w = 0;
    size_t i = 0;
    uint32_t prev = 0;
    bool has_prev = false;
    const std::string kPound = "\xC2\xA3";   // £
    const std::string kSect  = "\xC2\xA7";   // §

    while (i < s.size()) {
        // Color code §X -> 0px
        if (i + 2 < s.size() && s[i] == kSect[0] && s[i + 1] == kSect[1]) {
            i += 2;
            NextUtf8Cp(s, i); // skip 1 char after §
            continue;
        }
        // Inline sprite £name£
        if (i + 1 < s.size() && s[i] == kPound[0] && s[i + 1] == kPound[1]) {
            size_t j = s.find(kPound, i + 2);
            if (j != std::string::npos) {
                std::string sp_name = s.substr(i + 2, j - (i + 2));
                auto it = sprite_w.find(sp_name);
                if (it != sprite_w.end()) {
                    w += it->second;
                } else if (sp_name.size() >= 3 && sp_name.compare(sp_name.size() - 2, 2, "px") == 0) {
                    int px = std::atoi(sp_name.c_str());
                    if ((px >= 1 && px <= 50) || px == 80) w += px;
                }
                has_prev = false;
                i = j + 2;
                continue;
            }
        }
        uint32_t cp = NextUtf8Cp(s, i);
        if (has_prev) {
            auto kit = kern.find({prev, cp});
            if (kit != kern.end()) w += kit->second;
        }
        auto ait = adv.find(cp);
        if (ait != adv.end()) w += ait->second;
        prev = cp;
        has_prev = true;
    }
    return w;
}

// ============================================================================
// .fnt Rewriters (Normalize / Fix Tabular Digits)
// ============================================================================
static bool RewriteFntImpl(const std::wstring& in_fnt, const std::wstring& out_fnt,
                           const std::unordered_map<uint32_t, int>& overrides,
                           bool clear_digit_kern, FntRewriteStats& stats, std::string& err,
                           UiLang lang) {
    std::string raw;
    if (!ReadFileBytes(in_fnt, raw)) {
        err = CoreTr(lang, "无法读取 .fnt 文件", ".fnt ファイルを読み込めません", ".fnt 파일을 읽을 수 없습니다");
        return false;
    }
    stats = {};
    auto is_digit_sym = [](int id) {
        return (id >= 48 && id <= 57) || id == 45 || id == 46 || id == 37 || id == 32 || id == 160;
    };

    std::istringstream ss(raw);
    std::ostringstream out;
    std::string line;
    while (std::getline(ss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("char id=", 0) == 0) {
            int cid = ParseIntAttr(line, "id");
            auto it = overrides.find(static_cast<uint32_t>(cid));
            if (it != overrides.end()) {
                int new_adv = it->second;
                int old_adv = ParseIntAttr(line, "xadvance");
                int w = ParseIntAttr(line, "width");
                if (old_adv != new_adv) {
                    if (w > new_adv + 2) stats.overlap_warnings++;
                    size_t p = line.find("xadvance=");
                    if (p != std::string::npos) {
                        size_t e = p + 9;
                        if (e < line.size() && line[e] == '-') ++e;
                        while (e < line.size() && std::isdigit(static_cast<unsigned char>(line[e]))) ++e;
                        line.replace(p, e - p, "xadvance=" + std::to_string(new_adv));
                        stats.changed_glyphs++;
                    }
                }
            }
        } else if (clear_digit_kern && line.rfind("kerning ", 0) == 0) {
            int f = ParseIntAttr(line, "first");
            int s = ParseIntAttr(line, "second");
            if (is_digit_sym(f) || is_digit_sym(s)) {
                stats.removed_kernings++;
                continue;
            }
        }
        out << line << "\n";
    }
    if (!WriteFileBytes(out_fnt, out.str())) {
        err = CoreTr(lang, "无法写入 .fnt 文件", ".fnt ファイルを書き込めません", ".fnt 파일을 쓸 수 없습니다");
        return false;
    }
    return true;
}

bool NormalizeFntToContract(const std::wstring& in_fnt, const std::wstring& out_fnt,
                            int cjk_advance, FntRewriteStats& stats, std::string& err,
                            UiLang lang) {
    FontMetrics fm;
    if (!fm.LoadFromFile(in_fnt, err, lang)) return false;
    std::unordered_map<uint32_t, int> ov = {
        {32, 4}, {160, 4}, {37, 12}, {45, 5}, {46, 4}, {58, 4},
    };
    for (uint32_t c = '0'; c <= '9'; ++c) ov[c] = 7;
    for (const auto& [cp, _] : fm.adv) {
        if (IsCjkLike(cp)) ov[cp] = cjk_advance;
    }
    bool ok = RewriteFntImpl(in_fnt, out_fnt, ov, true, stats, err, lang);
    stats.target_digit = 7;
    return ok;
}

bool FixFntTabularDigits(const std::wstring& in_fnt, const std::wstring& out_fnt,
                         FntRewriteStats& stats, std::string& err,
                         UiLang lang) {
    FontMetrics fm;
    if (!fm.LoadFromFile(in_fnt, err, lang)) return false;
    std::unordered_map<uint32_t, int> ov;
    for (uint32_t c = '0'; c <= '9'; ++c) ov[c] = fm.d;
    bool ok = RewriteFntImpl(in_fnt, out_fnt, ov, true, stats, err, lang);
    stats.target_digit = fm.d;
    stats.target_minus = fm.minus;
    stats.target_cjk = fm.cjk;
    return ok;
}

bool OptimizeFntSmart(const std::wstring& in_fnt, const std::wstring& out_fnt,
                      FntRewriteStats& stats, std::string& err,
                      UiLang lang) {
    FontMetrics fm;
    if (!fm.LoadFromFile(in_fnt, err, lang)) return false;

    // 1. Digit width: snap to M&T 7px contract if bitmap fits cleanly, else preserve natural tabular width (zero overlap!)
    std::vector<int> dig_ws;
    for (uint32_t c = '0'; c <= '9'; ++c) {
        auto it = fm.width.find(c);
        if (it != fm.width.end() && it->second > 0) dig_ws.push_back(it->second);
    }
    int med_dig_w = 7;
    if (!dig_ws.empty()) {
        std::sort(dig_ws.begin(), dig_ws.end());
        med_dig_w = dig_ws[dig_ws.size() / 2];
    }
    int target_digit = (med_dig_w <= 7 && fm.d <= 7) ? 7 : std::max(7, fm.d);

    // 2. ASCII table symbols: align to M&T standard contract unless bitmap is physically too wide
    auto safe_ascii = [&](uint32_t cp, int contract, int max_safe_w) -> int {
        auto it = fm.width.find(cp);
        if (it != fm.width.end() && it->second > max_safe_w) return it->second;
        return contract;
    };
    int target_sp    = 4;
    int target_dot   = safe_ascii(46, 4, 5);
    int target_colon = safe_ascii(58, 4, 5);
    int target_minus = safe_ascii(45, 5, 6);
    int target_pct   = safe_ascii(37, 12, 13);

    // 3. CJK / Kana / Hangul uniform advance: snap to 14px when bitmap fits cleanly, else natural uniform median (zero sticking!)
    std::vector<int> cjk_ws;
    cjk_ws.reserve(2048);
    for (const auto& [cp, w] : fm.width) {
        if (w <= 0) continue;
        if ((cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0x3040 && cp <= 0x30FF) || (cp >= 0xAC00 && cp <= 0xD7A3)) {
            cjk_ws.push_back(w);
        }
    }
    int med_cjk_w = fm.cjk;
    if (!cjk_ws.empty()) {
        std::sort(cjk_ws.begin(), cjk_ws.end());
        med_cjk_w = cjk_ws[cjk_ws.size() / 2];
    }
    int target_cjk = (med_cjk_w <= 14 && fm.cjk <= 15) ? 14 : std::max(fm.cjk, med_cjk_w);

    std::unordered_map<uint32_t, int> ov = {
        {32, target_sp}, {160, target_sp},
        {37, target_pct}, {45, target_minus},
        {46, target_dot}, {58, target_colon},
    };
    for (uint32_t c = '0'; c <= '9'; ++c) ov[c] = target_digit;
    for (const auto& [cp, _] : fm.adv) {
        if (IsCjkLike(cp)) ov[cp] = target_cjk;
    }

    bool ok = RewriteFntImpl(in_fnt, out_fnt, ov, true, stats, err, lang);
    stats.target_digit = target_digit;
    stats.target_minus = target_minus;
    stats.target_cjk = target_cjk;
    return ok;
}

// ============================================================================
// YAML Helper (UTF-8 decoded)
// ============================================================================
namespace {

struct YmlDoc {
    struct Entry {
        size_t line_idx;
        std::string indent, ver, sep, val, trail;
    };
    std::vector<std::string> lines;
    std::unordered_map<std::string, Entry> kv;

    void Parse(const std::string& raw_utf8) {
        lines.clear();
        kv.clear();
        std::string s = StripUtf8Bom(raw_utf8);
        std::istringstream ss(s);
        std::string ln;
        std::regex re(R"(^(\s*)([A-Za-z0-9_.\-]+):(\d*)(\s+)\"(.*)\"(\s*)$)");
        while (std::getline(ss, ln)) {
            if (!ln.empty() && ln.back() == '\r') ln.pop_back();
            std::smatch m;
            if (std::regex_match(ln, m, re)) {
                kv[m[2].str()] = {lines.size(), m[1].str(), m[3].str(), m[4].str(), m[5].str(), m[6].str()};
            }
            lines.push_back(std::move(ln));
        }
    }

    void Set(const std::string& key, const std::string& new_val) {
        auto it = kv.find(key);
        if (it == kv.end()) return;
        auto& e = it->second;
        e.val = new_val;
        lines[e.line_idx] = e.indent + key + ":" + e.ver + e.sep + "\"" + new_val + "\"" + e.trail;
    }

    std::string Render() const {
        std::ostringstream os;
        for (const auto& l : lines) os << l << "\n";
        return os.str();
    }
};

std::vector<std::string> SplitEscapedNewlines(const std::string& s) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (true) {
        size_t p = s.find("\\n", start);
        if (p == std::string::npos) { parts.push_back(s.substr(start)); break; }
        parts.push_back(s.substr(start, p - start));
        start = p + 2;
    }
    return parts;
}

std::string JoinEscapedNewlines(const std::vector<std::string>& parts) {
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) out += "\\n";
        out += parts[i];
    }
    return out;
}

std::string PadCenter(const FontMetrics& fm, const std::string& text, int target_w, int left_fixed = -1) {
    int tw = fm.MeasureUtf8(text);
    int rem = std::max(0, target_w - tw);
    int l = (left_fixed >= 0) ? std::min(left_fixed, rem) : (rem / 2);
    int r = rem - l;
    return MakeSpacer(l) + text + MakeSpacer(r);
}

// ============================================================================
// Universal Space / Spacer 2-Column Aligner (UTF-8 decoded values)
// ============================================================================
struct Utf8TwoCol {
    size_t idx;
    std::string left_norm;
    std::string right_raw;
    int lw;
    int orig_x;
    bool had_wide;
};

bool ParseUtf8PxAt(const std::string& s, size_t pos, size_t& end_pos, int& out_px) {
    // £ in UTF-8 is 0xC2 0xA3
    if (pos + 4 >= s.size() || static_cast<unsigned char>(s[pos]) != 0xC2 || static_cast<unsigned char>(s[pos + 1]) != 0xA3) {
        return false;
    }
    size_t j = s.find("\xC2\xA3", pos + 2);
    if (j == std::string::npos || j < pos + 5) return false;
    std::string name = s.substr(pos + 2, j - (pos + 2));
    if (name.size() < 3 || name.compare(name.size() - 2, 2, "px") != 0) return false;
    int v = 0;
    for (size_t k = 0; k + 2 < name.size(); ++k) {
        if (name[k] < '0' || name[k] > '9') return false;
        v = v * 10 + (name[k] - '0');
    }
    if ((v >= 1 && v <= 50) || v == 80) {
        out_px = v;
        end_pos = j + 2;
        return true;
    }
    return false;
}

bool LooksLikeRightColUtf8(const std::string& right, const FontMetrics& fm) {
    size_t i = 0;
    while (i < right.size()) {
        unsigned char c = static_cast<unsigned char>(right[i]);
        if (c == ' ') { ++i; continue; }
        if (c == 0xC2 && i + 1 < right.size() && static_cast<unsigned char>(right[i + 1]) == 0xA0) { i += 2; continue; }
        if (c == 0xC2 && i + 2 < right.size() && static_cast<unsigned char>(right[i + 1]) == 0xA7) { i += 3; continue; }
        size_t pe = 0; int pv = 0;
        if (ParseUtf8PxAt(right, i, pe, pv)) { i = pe; continue; }
        break;
    }
    if (i >= right.size()) return false;
    unsigned char c = static_cast<unsigned char>(right[i]);
    if ((c >= '0' && c <= '9') || c == '+' || c == '-' || c == '(' || c == '[') return true;
    if (c == 0xC2 && i + 1 < right.size() && static_cast<unsigned char>(right[i + 1]) == 0xA3) return true;
    int w = fm.MeasureUtf8(right);
    return w > 0 && w <= 72;
}

bool ParseTwoColSublineUtf8(const std::string& sl, size_t idx, const FontMetrics& fm, Utf8TwoCol& out) {
    if (sl.empty()) return false;
    if (sl.find("\xC2\xA3""tbl_") != std::string::npos || sl.find("\xC2\xA3""mod_pop_") != std::string::npos ||
        sl.find("mod_gap_frame") != std::string::npos) return false;

    size_t i = 0;
    int lead_sp = 0;
    while (i < sl.size()) {
        if (sl[i] == ' ') { ++lead_sp; ++i; continue; }
        if (static_cast<unsigned char>(sl[i]) == 0xC2 && i + 1 < sl.size() && static_cast<unsigned char>(sl[i + 1]) == 0xA0) {
            ++lead_sp; i += 2; continue;
        }
        break;
    }
    if (i >= sl.size()) return false;
    if (sl.compare(i, 4, "----") == 0) return false;
    if (sl[i] == '-' && i + 1 < sl.size() && sl[i + 1] == ' ') return false;

    std::string lead_norm = (lead_sp > 0) ? MakeSpacer(lead_sp * 4) : "";
    std::string rest = sl.substr(i);

    size_t gap_s = std::string::npos, gap_e = std::string::npos;
    int orig_gap_w = 0;
    bool had_wide = false, saw_content = false;
    size_t p = 0;
    while (p < rest.size()) {
        unsigned char c = static_cast<unsigned char>(rest[p]);
        if (c == 0xC2 && p + 2 < rest.size() && static_cast<unsigned char>(rest[p + 1]) == 0xA7) { p += 3; continue; }
        size_t pe = 0; int pv = 0;
        bool is_sp = (c == ' ') || (c == 0xC2 && p + 1 < rest.size() && static_cast<unsigned char>(rest[p + 1]) == 0xA0);
        bool is_px = ParseUtf8PxAt(rest, p, pe, pv);
        if (saw_content && (is_sp || is_px)) {
            size_t rs = p;
            int n_sp = 0, px_sum = 0;
            bool any_px = false;
            while (p < rest.size()) {
                unsigned char cc = static_cast<unsigned char>(rest[p]);
                if (cc == ' ') { ++n_sp; ++p; continue; }
                if (cc == 0xC2 && p + 1 < rest.size() && static_cast<unsigned char>(rest[p + 1]) == 0xA0) { ++n_sp; p += 2; continue; }
                size_t se = 0; int sv = 0;
                if (ParseUtf8PxAt(rest, p, se, sv)) { px_sum += sv; any_px = true; p = se; continue; }
                break;
            }
            if (p < rest.size() && (n_sp >= 3 || (any_px && (n_sp >= 1 || px_sum >= 10)))) {
                gap_s = rs;
                gap_e = p;
                orig_gap_w = n_sp * 4 + px_sum;
                had_wide = true;
                break;
            }
            continue;
        }
        if (c == 0xC2 && p + 1 < rest.size() && static_cast<unsigned char>(rest[p + 1]) == 0xA3) {
            size_t j = rest.find("\xC2\xA3", p + 2);
            if (j != std::string::npos) { saw_content = true; p = j + 2; continue; }
        }
        saw_content = true;
        ++p;
    }

    if (!had_wide) {
        // Fallback: ':' or UTF-8 '：' (EF BC 9A) immediately before (§.)* ([ | + | - | digit)
        for (size_t k = 0; k < rest.size(); ++k) {
            size_t after = std::string::npos;
            if (rest[k] == ':') after = k + 1;
            else if (k + 2 < rest.size() &&
                     static_cast<unsigned char>(rest[k]) == 0xEF &&
                     static_cast<unsigned char>(rest[k + 1]) == 0xBC &&
                     static_cast<unsigned char>(rest[k + 2]) == 0x9A) {
                after = k + 3;
            }
            if (after != std::string::npos && after < rest.size()) {
                size_t chk = after;
                while (chk + 2 < rest.size() && static_cast<unsigned char>(rest[chk]) == 0xC2 &&
                       static_cast<unsigned char>(rest[chk + 1]) == 0xA7) chk += 3;
                if (chk < rest.size()) {
                    unsigned char ch = static_cast<unsigned char>(rest[chk]);
                    if (ch == '[' || ch == '+' || ch == '-' || (ch >= '0' && ch <= '9')) {
                        gap_s = gap_e = after;
                        orig_gap_w = 0;
                        break;
                    }
                }
            }
        }
    }

    if (gap_s == std::string::npos || gap_e >= rest.size()) return false;
    std::string left_raw = rest.substr(0, gap_s);
    std::string right_raw = rest.substr(gap_e);
    if (left_raw.empty() || !LooksLikeRightColUtf8(right_raw, fm)) return false;

    std::string left_norm = lead_norm + left_raw;
    int lw = fm.MeasureUtf8(left_norm);
    if (lw <= 0 || lw > 260) return false;

    out = {idx, std::move(left_norm), std::move(right_raw), lw, lw + orig_gap_w, had_wide};
    return true;
}

std::string AlignSpaceColumnsInValue(const std::string& val, const FontMetrics& fm, int& rows_aligned, int& max_err) {
    auto subs = SplitEscapedNewlines(val);
    if (subs.size() < 2) return val;
    std::vector<Utf8TwoCol> grp;

    auto flush = [&]() {
        if (grp.size() >= 2) {
            int max_lw = 0, max_ox = 0, wide_cnt = 0;
            for (const auto& g : grp) {
                max_lw = std::max(max_lw, g.lw);
                if (g.had_wide) { ++wide_cnt; max_ox = std::max(max_ox, g.orig_x); }
            }
            if (wide_cnt >= 1) {
                int target_x = std::max(max_lw + 14, std::min(max_ox, max_lw + 120));
                for (const auto& g : grp) {
                    int pad = std::max(4, target_x - g.lw);
                    subs[g.idx] = g.left_norm + MakeSpacer(pad) + g.right_raw;
                    max_err = std::max(max_err, std::abs(g.lw + pad - target_x));
                    rows_aligned++;
                }
            }
        }
        grp.clear();
    };

    for (size_t idx = 0; idx < subs.size(); ++idx) {
        if (subs[idx].find("mod_gap_frame") != std::string::npos) continue;
        Utf8TwoCol r;
        if (ParseTwoColSublineUtf8(subs[idx], idx, fm, r)) grp.push_back(std::move(r));
        else flush();
    }
    flush();
    return JoinEscapedNewlines(subs);
}

// ============================================================================
// Language-Agnostic Label Extraction Helpers (works for CN / JP / KR / EN)
// ============================================================================
std::string TrimOuterSpacesAndSpacers(const std::string& s) {
    size_t i = 0;
    size_t n = s.size();
    while (i < n) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c == ' ' || c == '\t') { ++i; continue; }
        if (i + 1 < n && c == 0xC2 && static_cast<unsigned char>(s[i + 1]) == 0xA0) { i += 2; continue; }
        size_t ep = 0;
        int px = 0;
        if (ParseUtf8PxAt(s, i, ep, px)) { i = ep; continue; }
        break;
    }
    size_t j = n;
    while (j > i) {
        unsigned char c = static_cast<unsigned char>(s[j - 1]);
        if (c == ' ' || c == '\t') { --j; continue; }
        if (j >= i + 2 && static_cast<unsigned char>(s[j - 2]) == 0xC2 && c == 0xA0) { j -= 2; continue; }
        if (j >= i + 7 && static_cast<unsigned char>(s[j - 2]) == 0xC2 && c == 0xA3) {
            size_t p = s.rfind("\xC2\xA3", j - 3);
            if (p != std::string::npos && p >= i) {
                size_t ep = 0;
                int px = 0;
                if (ParseUtf8PxAt(s, p, ep, px) && ep == j) { j = p; continue; }
            }
        }
        break;
    }
    return s.substr(i, j - i);
}

std::string ExtractPopLineLabel(const std::string& subline, const std::string& fallback) {
    size_t br = subline.find('[');
    if (br == std::string::npos) return fallback;
    std::string pre = subline.substr(0, br);
    // Strip trailing §color code immediately preceding '['
    while (pre.size() >= 3) {
        size_t m = pre.size();
        if (static_cast<unsigned char>(pre[m - 3]) == 0xC2 &&
            static_cast<unsigned char>(pre[m - 2]) == 0xA7 &&
            pre[m - 1] != '!') {
            pre.resize(m - 3);
            continue;
        }
        break;
    }
    pre = TrimOuterSpacesAndSpacers(pre);
    const std::string kNeeds = "\xC2\xA3""mod_pop_needs\xC2\xA3";
    if (pre.rfind(kNeeds, 0) == 0) {
        pre = TrimOuterSpacesAndSpacers(pre.substr(kNeeds.size()));
    }
    return pre.empty() ? fallback : pre;
}

std::string ExtractKeyLabel(const YmlDoc& doc, const char* key, const std::string& fallback) {
    auto it = doc.kv.find(key);
    if (it == doc.kv.end()) return fallback;
    for (const auto& sub : SplitEscapedNewlines(it->second.val)) {
        if (sub.find('[') != std::string::npos) {
            return ExtractPopLineLabel(sub, fallback);
        }
    }
    return fallback;
}

std::string ExtractSublineLabelByVar(const YmlDoc& doc, const char* key, const char* var_substr, const std::string& fallback) {
    auto it = doc.kv.find(key);
    if (it == doc.kv.end()) return fallback;
    for (const auto& sub : SplitEscapedNewlines(it->second.val)) {
        if (sub.find(var_substr) != std::string::npos) {
            return ExtractPopLineLabel(sub, fallback);
        }
    }
    return fallback;
}

// ============================================================================
// Table Builders (Language-Agnostic: preserves user's CN / JP / KR / EN text!)
// ============================================================================
int AlignSysDispTrade(YmlDoc& doc, const FontMetrics& fm, UiLang lang, std::ostringstream& log) {
    struct TradeRow { const char* key; const char* icon; const char* fallback_label; const char* gid; };
    static const TradeRow kRows[] = {
        {"Disp_Food", "\xC2\xA3""trade_food_small\xC2\xA3", "Food", "1"},
        {"Disp_Salt", "\xC2\xA3""trade_salt_small\xC2\xA3", "Salt", "2"},
        {"Disp_Fibre", "\xC2\xA3""trade_fibre_small\xC2\xA3", "Fiber", "4"},
        {"Disp_Fuel", "\xC2\xA3""trade_fuel_small\xC2\xA3", "Fuel", "5"},
        {"Disp_Raw", "\xC2\xA3""trade_raw_small\xC2\xA3", "Raw", "6"},
        {"Disp_Consumer", "\xC2\xA3""trade_consumer_small\xC2\xA3", "Consumer", "21"},
        {"Disp_Military", "\xC2\xA3""trade_military_small\xC2\xA3", "Military", "22"},
        {"Disp_Naval", "\xC2\xA3""trade_naval_small\xC2\xA3", "Naval", "23"},
        {"Disp_Industrial", "\xC2\xA3""trade_industrial_small\xC2\xA3", "Industrial", "24"},
        {"Disp_Knowledge", "\xC2\xA3""trade_knowledge_small\xC2\xA3", "Knowledge", "41"},
        {"Disp_Luxury", "\xC2\xA3""trade_luxury_small\xC2\xA3", "Luxury", "25"},
        {"Disp_Exotics", "\xC2\xA3""trade_exotics_small\xC2\xA3", "Exotics", "9"},
        {"Disp_Timber", "\xC2\xA3""trade_timber_small\xC2\xA3", "Timber", "10"},
    };
    const std::string P = "\xC2\xA3";
    const std::string S = "\xC2\xA7";
    const std::string V = P + "tbl_V" + P;

    // Extract existing translated column headers from Disp_Trade0_Cent
    std::string hdrs[5] = {"Good:", "Subsist", "Sold", "Bought", "Net"};
    if (doc.kv.count("Disp_Trade0_Cent")) {
        for (const auto& sub : SplitEscapedNewlines(doc.kv["Disp_Trade0_Cent"].val)) {
            std::vector<size_t> vp;
            size_t pos = 0;
            while ((pos = sub.find(V, pos)) != std::string::npos) {
                vp.push_back(pos);
                pos += V.size();
            }
            if (vp.size() >= 6) {
                for (int c = 0; c < 5; ++c) {
                    std::string cell = TrimOuterSpacesAndSpacers(sub.substr(vp[c] + V.size(), vp[c + 1] - (vp[c] + V.size())));
                    if (!cell.empty()) hdrs[c] = cell;
                }
                break;
            }
        }
    }

    // Extract existing translated row labels from Disp_Food..Disp_Timber
    std::vector<std::string> row_labels;
    row_labels.reserve(13);
    for (const auto& r : kRows) {
        std::string lbl = r.fallback_label;
        auto it = doc.kv.find(r.key);
        if (it != doc.kv.end()) {
            const std::string& val = it->second.val;
            size_t ip = val.find(r.icon);
            if (ip != std::string::npos) {
                size_t start = ip + std::strlen(r.icon);
                size_t vp = val.find(V, start);
                if (vp != std::string::npos) {
                    std::string ex = TrimOuterSpacesAndSpacers(val.substr(start, vp - start));
                    if (!ex.empty()) lbl = ex;
                }
            }
        }
        row_labels.push_back(lbl);
    }

    int gv_w = fm.GvWidth(4, 3, true);
    int c0 = std::max(97, 12 + fm.MeasureUtf8(hdrs[0]) + 12);
    for (size_t i = 0; i < 13; ++i) {
        int need = 4 + fm.MeasureUtf8(kRows[i].icon) + 9 + fm.MeasureUtf8(row_labels[i]) + 8;
        c0 = std::max(c0, need);
    }
    int num_w = std::max(80, gv_w + 18);
    for (int c = 1; c < 5; ++c) {
        num_w = std::max(num_w, fm.MeasureUtf8(hdrs[c]) + 24);
    }
    int cols[5] = {c0, num_w, num_w, num_w, num_w + 4};

    std::string top_bar = P+"tbl_CTL"+P + MakeHBar(cols[0]-6) + P+"tbl_TT"+P + MakeHBar(cols[1]) +
                          P+"tbl_TT"+P + MakeHBar(cols[2]) + P+"tbl_TT"+P + MakeHBar(cols[3]) +
                          P+"tbl_TT"+P + MakeHBar(cols[4]-6) + P+"tbl_CTR"+P;
    std::string mid_bar = P+"tbl_TL"+P + MakeHBar(cols[0]) + P+"tbl_M"+P + MakeHBar(cols[1]) +
                          P+"tbl_M"+P + MakeHBar(cols[2]) + P+"tbl_M"+P + MakeHBar(cols[3]) +
                          P+"tbl_M"+P + MakeHBar(cols[4]) + P+"tbl_TR"+P;
    std::string bot_bar = P+"tbl_CBL"+P + MakeHBar(cols[0]-6) + P+"tbl_TB"+P + MakeHBar(cols[1]) +
                          P+"tbl_TB"+P + MakeHBar(cols[2]) + P+"tbl_TB"+P + MakeHBar(cols[3]) +
                          P+"tbl_TB"+P + MakeHBar(cols[4]-6) + P+"tbl_CBR"+P;

    std::string hdr_row = V + PadCenter(fm, hdrs[0], cols[0], 12) +
                          V + PadCenter(fm, hdrs[1], cols[1]) +
                          V + PadCenter(fm, hdrs[2], cols[2]) +
                          V + PadCenter(fm, hdrs[3], cols[3]) +
                          V + PadCenter(fm, hdrs[4], cols[4]) + V;

    if (doc.kv.count("Disp_Trade0_Cent")) {
        auto parts = SplitEscapedNewlines(doc.kv["Disp_Trade0_Cent"].val);
        std::string title = parts.empty() ? "" : parts.front();
        std::string footer = parts.empty() ? "" : parts.back();
        doc.Set("Disp_Trade0_Cent", JoinEscapedNewlines({title, top_bar, hdr_row, mid_bar, "[Sector_Disp]", footer}));
    }

    int rp[5] = {0, 10, 10, 10, 14};
    int lp[5] = {0, cols[1]-gv_w-rp[1], cols[2]-gv_w-rp[2], cols[3]-gv_w-rp[3], cols[4]-gv_w-rp[4]};
    std::string sample_gv = MakeSpacer(fm.minus + 3 * fm.d) + "0.000";

    int max_err = 0;
    int expected_total = cols[0]+cols[1]+cols[2]+cols[3]+cols[4] + 6*6;
    max_err = std::max(max_err, std::abs(fm.MeasureUtf8(top_bar) - expected_total));
    max_err = std::max(max_err, std::abs(fm.MeasureUtf8(hdr_row) - expected_total));
    max_err = std::max(max_err, std::abs(fm.MeasureUtf8(mid_bar) - expected_total));
    max_err = std::max(max_err, std::abs(fm.MeasureUtf8(bot_bar) - expected_total));

    for (size_t i = 0; i < 13; ++i) {
        const auto& r = kRows[i];
        if (!doc.kv.count(r.key)) continue;
        int icon_w = fm.MeasureUtf8(r.icon);
        int post_icon = 9 + (16 - icon_w);
        int c0_pad = cols[0] - (4 + icon_w + post_icon + fm.MeasureUtf8(row_labels[i]));
        std::string cell0 = MakeSpacer(4) + r.icon + MakeSpacer(post_icon) + row_labels[i] + MakeSpacer(c0_pad);
        std::string gid = r.gid;
        std::string c1 = MakeSpacer(lp[1]) + S+"Y[GV_TradeDisplay_SectorSubsistEarn"+gid+"]"+S+"!" + MakeSpacer(rp[1]);
        std::string c2 = MakeSpacer(lp[2]) + S+"G[GV_TradeDisplay_SectorEarn"+gid+"]"+S+"!" + MakeSpacer(rp[2]);
        std::string c3 = MakeSpacer(lp[3]) + S+"R[GV_TradeDisplay_SectorSpend"+gid+"]"+S+"!" + MakeSpacer(rp[3]);
        std::string c4 = MakeSpacer(lp[4]) + "[Balance_Good"+gid+"_Col]" + MakeSpacer(rp[4]);
        std::string row_core = V + cell0 + V + c1 + V + c2 + V + c3 + V + c4 + V;
        std::string sim = std::regex_replace(row_core, std::regex(R"(\[(?:GV_TradeDisplay_[^\]]+|Balance_Good[^\]]+)\])"), sample_gv);
        max_err = std::max(max_err, std::abs(fm.MeasureUtf8(sim) - expected_total));

        std::string full = row_core + MakeSpacer(9) + "\\n";
        if (std::strcmp(r.key, "Disp_Timber") == 0) full += bot_bar;
        doc.Set(r.key, full);
    }
    for (const char* sk : {"Disp_Trade1", "Disp_Trade2", "Disp_Trade3", "Disp_Trade2_Cent", "Disp_Trade3_Cent"}) {
        if (doc.kv.count(sk)) {
            int rc = 0;
            std::string av = AlignSpaceColumnsInValue(doc.kv[sk].val, fm, rc, max_err);
            if (rc > 0) doc.Set(sk, av);
        }
    }
    log << "  [" << CoreTr(lang, "贸易表  ", "交易表  ", "교역표  ") << "] cols=[" << cols[0] << "," << cols[1] << "," << cols[2] << "," << cols[3] << "," << cols[4]
        << "] " << CoreTr(lang, "最大误差=", "最大誤差=", "최대 오차=") << max_err << "px\n";
    return max_err;
}

int AlignDispTrade(YmlDoc& doc, const FontMetrics& fm, UiLang lang, std::ostringstream& log) {
    const std::string P = "\xC2\xA3";
    const std::string V = P + "tbl_V" + P;
    const std::string CBL = P + "tbl_CBL" + P;
    const std::string CBR = P + "tbl_CBR" + P;
    std::string sample_gv1 = MakeSpacer(fm.minus + 3 * fm.d) + "0.0";
    std::string lead = MakeSpacer(28);
    std::regex gv_re(R"(\[(?:GV_TN_[^\]]+|Wasted_\d+|Unmet_\d+)\])");
    std::regex trail_re(std::string("(?:") + P + R"(\d+px)" + P + R"(|\s)+$)");
    std::regex dspace_re(R"(  +)");

    int max_err = 0;
    int boxes = 0;
    for (const auto& [key, entry] : doc.kv) {
        if (entry.val.find(V) == std::string::npos) continue;
        auto sub = SplitEscapedNewlines(entry.val);
        std::vector<size_t> v_idxs, b_idxs;
        for (size_t i = 0; i < sub.size(); ++i) {
            if (sub[i].find(V) != std::string::npos) v_idxs.push_back(i);
            if (sub[i].find(CBL) != std::string::npos) b_idxs.push_back(i);
        }
        if (v_idxs.size() != 3 || b_idxs.size() != 1) continue;

        std::vector<std::pair<std::string, std::string>> inners;
        std::vector<int> rws;
        int max_rw = 0;
        for (size_t idx : v_idxs) {
            size_t p1 = sub[idx].find(V);
            size_t p2 = sub[idx].rfind(V);
            if (p1 == std::string::npos || p2 == p1) continue;
            std::string inner = sub[idx].substr(p1 + V.size(), p2 - (p1 + V.size()));
            std::string after = sub[idx].substr(p2 + V.size());
            inner = std::regex_replace(inner, trail_re, "");
            // Replace runs of 2+ spaces with exact px spacers
            std::string inner2;
            size_t pos = 0;
            for (std::sregex_iterator it(inner.begin(), inner.end(), dspace_re), end; it != end; ++it) {
                inner2.append(inner, pos, static_cast<size_t>(it->position()) - pos);
                inner2 += MakeSpacer(static_cast<int>(it->length()) * 4);
                pos = static_cast<size_t>(it->position() + it->length());
            }
            inner2.append(inner, pos, std::string::npos);

            std::string exp = std::regex_replace(inner2, gv_re, sample_gv1);
            int rw = fm.MeasureUtf8(exp);
            inners.push_back({inner2, after});
            rws.push_back(rw);
            max_rw = std::max(max_rw, rw);
        }
        if (inners.size() != 3) continue;

        int target_total = std::max(409, max_rw + 16);
        int target_inner = target_total - 12;
        for (size_t k = 0; k < 3; ++k) {
            int pad = target_inner - rws[k];
            std::string core = V + inners[k].first + MakeSpacer(pad) + V;
            sub[v_idxs[k]] = lead + core + inners[k].second;
            std::string exp = std::regex_replace(core, gv_re, sample_gv1);
            max_err = std::max(max_err, std::abs(fm.MeasureUtf8(exp) - target_total));
        }
        size_t bi = b_idxs[0];
        std::string tail_c = (sub[bi].find("\xC2\xA7!") != std::string::npos) ? "\xC2\xA7!" : "";
        std::string bot_core = CBL + MakeHBar(target_total - 24) + CBR;
        sub[bi] = lead + bot_core + tail_c;
        max_err = std::max(max_err, std::abs(fm.MeasureUtf8(bot_core) - target_total));

        doc.Set(key, JoinEscapedNewlines(sub));
        boxes++;
    }
    log << "  [" << CoreTr(lang, "商品框  ", "商品枠  ", "상품 박스") << "] "
        << CoreTr(lang, "框数=", "枠数=", "박스 수=") << boxes
        << " " << CoreTr(lang, "最大误差=", "最大誤差=", "최대 오차=") << max_err << "px\n";
    return max_err;
}

int AlignSysDispPop(YmlDoc& doc, const FontMetrics& fm, UiLang lang, std::ostringstream& log) {
    const std::string P = "\xC2\xA3";
    const std::string S = "\xC2\xA7";
    constexpr int kColRightOff = 57; // gold divider bar sits at x=59..60 inside 61px portrait; 57 leaves clean 2px margin
    int w_4_3 = fm.GvWidth(4, 3, true);
    int w_4_2 = fm.GvWidth(4, 2, true);
    int w_3_1_pct = fm.GvWidth(3, 1, true) + fm.pct;
    int w_4_1_pct = fm.GvWidth(4, 1, true) + fm.pct;
    int w_5_1_pct = fm.GvWidth(5, 1, true) + fm.pct;
    int w_4_1 = fm.GvWidth(4, 1, true);
    int w_6_1 = fm.GvWidth(6, 1, true);

    auto key_has = [&](const char* key, const char* substr) -> bool {
        auto it = doc.kv.find(key);
        return it != doc.kv.end() && it->second.val.find(substr) != std::string::npos;
    };
    bool use_gv51 = key_has("Disp_Pop0_FoodExpec", "[GV51_") ||
                    key_has("Disp_Pop0_LifeExpec", "[GV51_") ||
                    key_has("Disp_Pop0_ComfortExpec", "[GV51_") ||
                    key_has("Disp_Pop0_LuxuryExpec", "[GV51_") ||
                    key_has("Disp_Pop0_Knowledge", "[GV51_");
    bool has_5col_ideal = key_has("Disp_Pop0_IdealSize", "GV_Ideal_NobleSize") ||
                          key_has("Disp_Pop0_IdealSize", "GV_Ideal_ClergySize");
    bool has_3col_elite_ideal = key_has("Disp_Pop0_Header_Elite", "GV_Ideal_NobleSize") ||
                                key_has("Disp_Pop0_Header_Elite", "GV_Ideal_ClergySize");

    int max_slot = use_gv51
        ? std::max({w_4_3, w_4_2, w_5_1_pct, w_4_1})
        : std::max({w_4_3, w_4_2, w_3_1_pct, w_4_1_pct, w_4_1});
    int pgap = std::max(5, max_slot + 2 - 61);
    int pitch = 61 + pgap;

    auto calc_lead = [&](int base_lead, const std::vector<std::pair<std::string, int>>& lbls) {
        int lead = base_lead;
        for (const auto& [lbl, pre] : lbls) {
            int need = pre + fm.MeasureUtf8(lbl) + 6 + max_slot - kColRightOff;
            lead = std::max(lead, need);
        }
        return lead;
    };

    // Strip embedded unit sprites like "/£mod_pop_thousands_small£" from labels so icons are placed cleanly on the right
    auto strip_unit_sprite = [&](std::string lbl, const std::string& sprite_name) -> std::string {
        std::string tok = P + sprite_name + P;
        size_t pos = lbl.find(tok);
        if (pos == std::string::npos) return lbl;
        size_t del_start = pos;
        if (del_start > 0 && lbl[del_start - 1] == '/') --del_start;
        lbl.erase(del_start, (pos + tok.size()) - del_start);
        return TrimOuterSpacesAndSpacers(lbl);
    };

    // Extract user's own translated labels from the input document (works for CN / JP / KR / EN!)
    std::string l_total   = strip_unit_sprite(ExtractKeyLabel(doc, "Disp_Pop0_PopTotal",   "Total:"), "mod_pop_thousands_small");
    std::string l_ratio   = strip_unit_sprite(ExtractKeyLabel(doc, "Disp_Pop0_PopRatio",   "Ratio:"), "mod_pop_percentage2");
    std::string l_birth   = ExtractKeyLabel(doc, "Disp_Pop0_PopBirth",   "Growth:");
    std::string l_in      = ExtractKeyLabel(doc, "Disp_Pop0_PopIn",      "In:");
    std::string l_out     = ExtractKeyLabel(doc, "Disp_Pop0_PopOut",     "Out:");
    std::string l_promo   = ExtractKeyLabel(doc, "Disp_Pop0_Promoted",   "Promoted:");
    std::string l_demo    = ExtractKeyLabel(doc, "Disp_Pop0_Demoted",    "Demoted:");
    std::string l_ideal   = ExtractKeyLabel(doc, "Disp_Pop0_IdealSize",  "Ideal:");
    std::string l_food    = ExtractKeyLabel(doc, "Disp_Pop0_FoodExpec",  "Food:");
    std::string l_life    = ExtractKeyLabel(doc, "Disp_Pop0_LifeExpec",  "Life:");
    std::string l_comfort = ExtractKeyLabel(doc, "Disp_Pop0_ComfortExpec","Comfort:");
    std::string l_luxury  = ExtractKeyLabel(doc, "Disp_Pop0_LuxuryExpec","Luxury:");
    std::string l_know    = ExtractKeyLabel(doc, "Disp_Pop0_Knowledge",  "Knowledge:");
    std::string l_freedom = ExtractKeyLabel(doc, "Disp_Pop0_Freedom",    "Freedom:");
    std::string l_dole    = ExtractKeyLabel(doc, "Disp_Pop0_GrainDole",  "Grain Dole:");

    // Preserve any trailing footer note on Disp_Pop0_Freedom (e.g. "\nNote: ...")
    std::string freedom_suffix = "\\n";
    if (auto it = doc.kv.find("Disp_Pop0_Freedom"); it != doc.kv.end()) {
        size_t pos = it->second.val.find("[GV_SF_Freedom]");
        if (pos != std::string::npos) {
            size_t tail = pos + 15;
            if (it->second.val.compare(tail, 3, S + "!") == 0) tail += 3;
            std::string extra = it->second.val.substr(tail);
            if (!extra.empty() && extra != "\\n") freedom_suffix = extra;
        }
    }

    int p1_lead = calc_lead(88, {
        {l_total,0},{l_ratio,0},{l_birth,0},{l_in,0},{l_out,0},{l_promo,0},{l_demo,0},
        {l_ideal,0},{l_food,28},{l_life,28},{l_comfort,28},{l_luxury,28},{l_know,0},{l_freedom,0},{l_dole,0}
    });
    std::vector<int> p1_r;
    for (int k = 0; k < 6; ++k) p1_r.push_back(p1_lead + kColRightOff + k * pitch);

    doc.Set("Disp_Pop0_Header",
            "\\n\\n\\n" + MakeSpacer(p1_lead) +
            P+"mod_pop_SF"+P + MakeSpacer(pgap) + P+"mod_pop_RE"+P + MakeSpacer(pgap) +
            P+"mod_pop_TR"+P + MakeSpacer(pgap) + P+"mod_pop_BG"+P + MakeSpacer(pgap) +
            P+"mod_pop_NO"+P + MakeSpacer(pgap) + P+"mod_pop_CL"+P + "\\n");
    if (doc.kv.count("Disp_Pop0_EliteBG")) {
        doc.Set("Disp_Pop0_EliteBG", MakeSpacer(p1_lead + 3 * pitch - 4) + P+"mod_pop_eliteBG"+P + "\\n");
    }

    struct Item { int col; std::string c_open, gv, pct_s, c_close; int sw; };
    int max_err = 0;
    int rows_ok = 0;

    auto build_row = [&](const std::string& prefix, const std::vector<Item>& items,
                         const std::vector<int>& targets, const std::string& suffix, const std::string& lead_nl = "") {
        int cur = fm.MeasureUtf8(prefix);
        std::string out = lead_nl + prefix;
        for (const auto& it : items) {
            int tr = targets[static_cast<size_t>(it.col)];
            int pad = tr - it.sw - cur;
            if (pad < 0) pad = 0;
            out += MakeSpacer(pad) + it.c_open + it.gv + it.pct_s + it.c_close;
            cur += pad + it.sw;
            max_err = std::max(max_err, std::abs(cur - tr));
        }
        out += suffix;
        rows_ok++;
        return out;
    };

    const char* cls[6] = {"SF", "RE", "NM", "BG", "NO", "CL"};
    auto make6 = [&](const std::string& pfx, const std::string& col_c, const std::string& pct_s, int sw, const std::string& gvp = "GV") {
        std::vector<Item> v;
        for (int i = 0; i < 6; ++i) {
            v.push_back({i, (i==0 && !col_c.empty()) ? col_c : "", "[" + gvp + "_" + std::string(cls[i]) + "_" + pfx + "]",
                         pct_s, (i==5 && !col_c.empty()) ? (S+"!") : "", sw});
        }
        return v;
    };

    doc.Set("Disp_Pop0_PopTotal", build_row(l_total, {
        {0,"","[MT_GV_SF_Total]","","",w_4_3},{1,"","[MT_GV_RE_Total]","","",w_4_3},{2,"","[MT_GV_NM_Total]","","",w_4_3},
        {3,"","[MT_GV_BG_Total]","","",w_4_3},{4,"","[MT_GV_NO_Total]","","",w_4_3},{5,"","[MT_GV_CL_Total]","","",w_4_3},
    }, p1_r, MakeSpacer(6)+P+"mod_pop_thousands_small"+P+"\\n"));
    doc.Set("Disp_Pop0_PopRatio", build_row(l_ratio, make6("Ratio", S+"T", "", w_4_2), p1_r, MakeSpacer(6)+P+"mod_pop_percentage2"+P+"\\n\\n"));
    doc.Set("Disp_Pop0_PopBirth", build_row(l_birth, make6("Birth", S+"Y", "", w_4_3), p1_r, "\\n"));
    doc.Set("Disp_Pop0_PopIn",    build_row(l_in,    make6("In", S+"G", "", w_4_3), p1_r, MakeSpacer(6)+P+"mod_pop_thousands"+P+"\\n"));
    doc.Set("Disp_Pop0_PopOut",   build_row(l_out,   make6("Out", S+"R", "", w_4_3), p1_r, "\\n"));
    doc.Set("Disp_Pop0_Promoted", build_row(l_promo, {
        {0,S+"R","[GV_SF_Promoted]","","",w_4_3},{1,"","[GV_RE_Promoted]","","",w_4_3},{2,"","[GV_NM_Promoted]","",S+"!",w_4_3},
        {3,S+"G","[GV_BG_Promoted]","","",w_4_3},{4,"","[GV_NO_Promoted]","","",w_4_3},{5,"","[GV_CL_Promoted]","",S+"!",w_4_3},
    }, p1_r, "\\n"));
    doc.Set("Disp_Pop0_Demoted", build_row(l_demo, {
        {0,S+"G","[GV_SF_Demoted]","","",w_4_3},{1,"","[GV_RE_Demoted]","","",w_4_3},{2,"","[GV_NM_Demoted]","",S+"!",w_4_3},
        {3,S+"R","[GV_BG_Demoted]","","",w_4_3},{4,"","[GV_NO_Demoted]","","",w_4_3},{5,"","[GV_CL_Demoted]","",S+"!",w_4_3},
    }, p1_r, "\\n"));
    if (has_5col_ideal) {
        doc.Set("Disp_Pop0_IdealSize", build_row(l_ideal, {
            {1,S+"Y","[GV_Ideal_ResidentSize]","","",w_4_3},{2,"","[GV_Ideal_NomadSize]","","",w_4_3},
            {3,"","[MT_GV_Ideal_BurgherSize]","","",w_4_3},{4,"","[GV_Ideal_NobleSize]","","",w_4_3},
            {5,"","[GV_Ideal_ClergySize]","",S+"!",w_4_3},
        }, p1_r, "\\n\\n"));
    } else {
        doc.Set("Disp_Pop0_IdealSize", build_row(l_ideal, {
            {1,S+"Y","[GV_Ideal_ResidentSize]","","",w_4_3},{2,"","[GV_Ideal_NomadSize]","","",w_4_3},{3,"","[MT_GV_Ideal_BurgherSize]","",S+"!",w_4_3},
        }, p1_r, "\\n\\n"));
    }

    std::string ni = MakeSpacer(28);
    const std::string gvp_need = use_gv51 ? "GV51" : "GV";
    const int w_food_need = use_gv51 ? w_5_1_pct : w_3_1_pct;
    const int w_other_need = use_gv51 ? w_5_1_pct : w_4_1_pct;
    doc.Set("Disp_Pop0_FoodExpec",    build_row(ni+l_food, make6("FillFoodD", S+"v", "%", w_food_need, gvp_need), p1_r, "\\n"));
    doc.Set("Disp_Pop0_LifeExpec",    build_row(P+"mod_pop_needs"+P+l_life, make6("FillLifeD", S+"v", "%", w_other_need, gvp_need), p1_r, MakeSpacer(6)+P+"mod_pop_percentage1"+P+"\\n"));
    doc.Set("Disp_Pop0_ComfortExpec", build_row(ni+l_comfort, make6("FillComfortD", S+"f", "%", w_other_need, gvp_need), p1_r, "\\n"));
    doc.Set("Disp_Pop0_LuxuryExpec",  build_row(ni+l_luxury, make6("FillLuxuryD", S+"Q", "%", w_other_need, gvp_need), p1_r, "\\n"));
    doc.Set("Disp_Pop0_Knowledge",    build_row(l_know, make6("FillKnowledgeD", S+"u", "%", w_other_need, gvp_need), p1_r, "", "\\n"));
    doc.Set("Disp_Pop0_Freedom",      build_row(l_freedom, {{0,S+"T","[GV_SF_Freedom]","",S+"!",w_4_2}}, p1_r, freedom_suffix, "\\n"));
    if (doc.kv.count("Disp_Pop0_GrainDole") && w_6_1 + 2 <= pitch) {
        doc.Set("Disp_Pop0_GrainDole", build_row(l_dole, make6("DoleD", "", "", w_6_1), p1_r, ""));
    }

    // Sub-headers
    int rgap = std::max(10, w_4_3 + 4 - 61);
    std::vector<int> rr = {p1_lead + kColRightOff, p1_lead + 61 + rgap + kColRightOff};
    doc.Set("Disp_Pop0_Header_Rural",
        "\\n\\n\\n" + MakeSpacer(p1_lead) + P+"mod_pop_SF"+P + MakeSpacer(rgap) + P+"mod_pop_TR"+P + MakeSpacer(5) + "\\n"
        + build_row(l_total,   {{0,"","[MT_GV_SF_Total]","","",w_4_3},{1,"","[MT_GV_NM_Total]","","",w_4_3}}, rr, MakeSpacer(6)+P+"mod_pop_thousands_small"+P+"\\n")
        + build_row(l_ratio,   {{0,S+"T","[GV_SF_Ratio]","","",w_4_2},{1,"","[GV_NM_Ratio]","",S+"!",w_4_2}}, rr, MakeSpacer(6)+P+"mod_pop_percentage2"+P+"\\n")
        + build_row(l_freedom, {{0,S+"T","[GV_SF_Freedom]","",S+"!",w_4_2}}, rr, "\\n\\n")
        + build_row(l_ideal,   {{1,S+"Y","[GV_Ideal_NomadSize]","",S+"!",w_4_3}}, rr, MakeSpacer(6)+P+"mod_pop_thousands_small"+P));

    std::vector<int> ur = {p1_lead + kColRightOff};
    doc.Set("Disp_Pop0_Header_Urban",
        "\\n\\n\\n" + MakeSpacer(p1_lead) + P+"mod_pop_RE"+P + MakeSpacer(5) + "\\n"
        + build_row(l_total, {{0,"","[MT_GV_RE_Total]","","",w_4_3}}, ur, MakeSpacer(6)+P+"mod_pop_thousands_small"+P+"\\n")
        + build_row(l_ratio, {{0,S+"T","[GV_RE_Ratio]","",S+"!",w_4_2}}, ur, MakeSpacer(6)+P+"mod_pop_percentage2"+P+"\\n\\n")
        + build_row(l_ideal, {{0,S+"Y","[GV_Ideal_ResidentSize]","",S+"!",w_4_3}}, ur, MakeSpacer(6)+P+"mod_pop_thousands_small"+P));

    std::vector<int> er = {p1_lead + kColRightOff, p1_lead + kColRightOff + pitch, p1_lead + kColRightOff + 2*pitch};
    std::string elite_ideal_row = has_3col_elite_ideal
        ? build_row(l_ideal, {{0,S+"Y","[MT_GV_Ideal_BurgherSize]","","",w_4_3},{1,"","[GV_Ideal_NobleSize]","","",w_4_3},{2,"","[GV_Ideal_ClergySize]","",S+"!",w_4_3}}, er, MakeSpacer(6)+P+"mod_pop_thousands_small"+P)
        : build_row(l_ideal, {{0,S+"Y","[MT_GV_Ideal_BurgherSize]","",S+"!",w_4_3}}, er, MakeSpacer(2*pitch + 6)+P+"mod_pop_thousands_small"+P);
    doc.Set("Disp_Pop0_Header_Elite",
        "\\n\\n\\n" + MakeSpacer(p1_lead) + P+"mod_pop_BG"+P + MakeSpacer(pgap) + P+"mod_pop_NO"+P + MakeSpacer(pgap) + P+"mod_pop_CL"+P + MakeSpacer(5) + "\\n\\n"
        + build_row(l_total, {{0,"","[MT_GV_BG_Total]","","",w_4_3},{1,"","[MT_GV_NO_Total]","","",w_4_3},{2,"","[MT_GV_CL_Total]","","",w_4_3}}, er, MakeSpacer(6)+P+"mod_pop_thousands_small"+P+"\\n")
        + build_row(l_ratio, {{0,S+"T","[GV_BG_Ratio]","","",w_4_2},{1,"","[GV_NO_Ratio]","","",w_4_2},{2,"","[GV_CL_Ratio]","",S+"!",w_4_2}}, er, MakeSpacer(6)+P+"mod_pop_percentage2"+P+"\\n\\n")
        + elite_ideal_row);

    // Page 2 (Disp_Pop1_*)
    std::string l_wealth = ExtractKeyLabel(doc, "Disp_Pop1_Wealth",           "Wealth:");
    std::string l_wage   = ExtractKeyLabel(doc, "Disp_Pop1_WageIncome",       "Wage Income:");
    std::string l_prp    = ExtractKeyLabel(doc, "Disp_Pop1_PropertyInc",      "Property Inc:");
    std::string l_trade  = ExtractKeyLabel(doc, "Disp_Pop1_TradeMoneyIncome", "Trade Income:");
    std::string l_crpt   = ExtractKeyLabel(doc, "Disp_Pop1_CorruptionInc",    "Corruption:");
    std::string l_cons   = ExtractKeyLabel(doc, "Disp_Pop1_Consumption",      "Consumption:");
    std::string l_inv    = ExtractKeyLabel(doc, "Disp_Pop1_Investment",       "Investment:");
    std::string l_tax    = ExtractKeyLabel(doc, "Disp_Pop1_Taxes",            "Taxes:");
    std::string l_taxr   = ExtractKeyLabel(doc, "Disp_Pop1_TaxRate",          "Tax Rate%:");

    int p2_lead = calc_lead(112, {
        {l_wealth,0},{l_wage,0},{l_prp,0},{l_trade,0},{l_crpt,0},{l_cons,0},{l_inv,0},{l_tax,0},{l_taxr,0}
    });
    std::vector<int> p2_r;
    for (int k = 0; k < 6; ++k) p2_r.push_back(p2_lead + kColRightOff + k * pitch);

    doc.Set("Disp_Pop1_Header",
            "\\n\\n\\n" + MakeSpacer(p2_lead) +
            P+"mod_pop_SF"+P + MakeSpacer(pgap) + P+"mod_pop_RE"+P + MakeSpacer(pgap) +
            P+"mod_pop_TR"+P + MakeSpacer(pgap) + P+"mod_pop_BG"+P + MakeSpacer(pgap) +
            P+"mod_pop_NO"+P + MakeSpacer(pgap) + P+"mod_pop_CL"+P + "\\n");
    if (doc.kv.count("Disp_Pop1_EliteBG")) {
        doc.Set("Disp_Pop1_EliteBG", MakeSpacer(p2_lead + 3 * pitch - 4) + P+"mod_pop_eliteBG"+P + "\\n");
    }

    auto make6_each = [&](const std::vector<std::string>& vars, const std::string& col_c, int sw) {
        std::vector<Item> v;
        for (int i = 0; i < 6; ++i) v.push_back({i, col_c, "[" + vars[static_cast<size_t>(i)] + "]", "", S+"!", sw});
        return v;
    };
    auto vars6 = [&](const std::string& sfx) {
        std::vector<std::string> v;
        for (int i = 0; i < 6; ++i) v.push_back("GV_" + std::string(cls[i]) + "_" + sfx);
        return v;
    };

    doc.Set("Disp_Pop1_Wealth",           build_row(l_wealth, make6_each(vars6("Wealth"), S+"v", w_4_3), p2_r, "\\n"));
    doc.Set("Disp_Pop1_WageIncome",       build_row(l_wage,   make6_each(vars6("IncomeProd"), S+"G", w_4_3), p2_r, MakeSpacer(6)+P+"mod_pop_income"+P+"\\n", "\\n"));
    doc.Set("Disp_Pop1_PropertyInc",      build_row(l_prp,    make6_each(vars6("IncomePrp"), S+"G", w_4_3), p2_r, "\\n"));
    doc.Set("Disp_Pop1_TradeMoneyIncome", build_row(l_trade,  make6_each(vars6("IncomeTradeValue"), S+"G", w_4_3), p2_r, MakeSpacer(6)+P+"mod_pop_income"+P+"\\n", "\\n"));
    doc.Set("Disp_Pop1_Consumption",      build_row(l_cons,   make6_each(vars6("SpendProd"), S+"R", w_4_3), p2_r, "\\n"));
    doc.Set("Disp_Pop1_Investment",       build_row(l_inv,    make6_each(vars6("SpendPrp"), S+"R", w_4_3), p2_r, MakeSpacer(6)+P+"mod_pop_spending"+P+"\\n"));
    doc.Set("Disp_Pop1_Taxes",            build_row(l_tax,    make6_each({"GV_SF_SpendTax","GV_RE_SpendTax","GV_NM_SpendTax","GV_TaxD_BGObligations","GV_TaxD_ObligationsNO","GV_TaxD_CLObligations"}, S+"R", w_4_3), p2_r, "\\n", "\\n"));
    doc.Set("Disp_Pop1_TaxRate",          build_row(l_taxr,   make6_each(vars6("SpendTaxR"), S+"T", w_4_1), p2_r, ""));
    doc.Set("Disp_Pop1_CorruptionInc",    build_row(l_crpt, {
        {3,S+"G","[GV_BG_IncomeCrpt]","",S+"!",w_4_3},{4,S+"G","[GV_NO_IncomeCrpt]","",S+"!",w_4_3},{5,S+"G","[GV_CL_IncomeCrpt]","",S+"!",w_4_3},
    }, p2_r, "\\n"));

    for (const char* sk : {"Disp_Pop2SF", "Disp_Pop2NM", "Disp_Pop2RE", "Disp_Pop2NO", "Disp_Pop2BG", "Disp_Pop2CL", "Disp_Pop3"}) {
        if (doc.kv.count(sk)) {
            int rc = 0;
            std::string av = AlignSpaceColumnsInValue(doc.kv[sk].val, fm, rc, max_err);
            if (rc > 0) {
                doc.Set(sk, av);
                rows_ok += rc;
            }
        }
    }

    log << "  [" << CoreTr(lang, "人口面板", "人口画面", "인구 패널") << "] pitch=" << pitch << "px(gap=" << pgap << ") "
        << CoreTr(lang, "校验行数=", "検証行数=", "검증 행 수=") << rows_ok
        << " " << CoreTr(lang, "最大误差=", "最大誤差=", "최대 오차=") << max_err << "px\n";
    return max_err;
}

int AlignSysDispPrp(YmlDoc& doc, const FontMetrics& fm, UiLang lang, std::ostringstream& log) {
    const std::string P = "\xC2\xA3";
    const std::string S = "\xC2\xA7";
    int label_x = 100;
    static const char* kKeys[] = {
        "Disp_Prp_0_Resources", "Disp_Prp_0_Agriculture", "Disp_Prp_0_Fishery",
        "Disp_Prp_0_Forestry", "Disp_Prp_0_Extraction", "Disp_Prp_0_Extraction_1",
        "Disp_Prp_0_Building", "Disp_Prp_0_Industrial", "Disp_Prp_0_Industrial_1",
        "Disp_Prp_0_Academic", "Disp_Prp_0_Academic_1", "Disp_Prp_0_Commercial",
        "Disp_Prp_0_Commercial_1",
    };

    // Measure max §color...§! label width dynamically (language-agnostic!)
    int max_lbl_w = 28;
    for (const char* k : kKeys) {
        if (!doc.kv.count(k)) continue;
        auto sub = SplitEscapedNewlines(doc.kv[k].val);
        const std::string& dl = sub.back();
        size_t sp = dl.find(S);
        if (sp != std::string::npos) {
            size_t ep = dl.find(S + "!", sp + 2);
            if (ep != std::string::npos) {
                max_lbl_w = std::max(max_lbl_w, fm.MeasureUtf8(dl.substr(sp, ep + 3 - sp)));
            }
        }
    }
    int val_x = std::max(210, label_x + max_lbl_w + 18);
    int max_err = 0, rows_ok = 0;

    if (doc.kv.count("desc_Infra_disp")) {
        auto parts = SplitEscapedNewlines(doc.kv["desc_Infra_disp"].val);
        std::string tok = P + "mod_sub_total" + P;
        std::regex re(tok + "(?:" + P + R"(\d+px)" + P + R"(|\s)*(.*)$)");
        for (auto& pl : parts) {
            std::smatch m;
            if (std::regex_search(pl, m, re)) {
                int iw = fm.MeasureUtf8(tok);
                int pad = std::max(4, val_x - iw);
                pl = tok + MakeSpacer(pad) + m[1].str();
                max_err = std::max(max_err, std::abs(iw + pad - val_x));
                rows_ok++;
            }
        }
        doc.Set("desc_Infra_disp", JoinEscapedNewlines(parts));
    }
    std::regex row_re("^(" + P + "mod_infra_[a-z]+" + P + ")?(?:" + P + R"(\d+px)" + P + R"(|\s)*()" +
                      S + ".[^" + S + "]+" + S + "!)(?:" + P + R"(\d+px)" + P + R"(|\s)+(.+)$)");
    // Use simpler non-UTF8-char-class regex for §color...§!
    std::regex row_re2("^(" + P + "mod_infra_[a-z]+" + P + ")?(?:" + P + R"(\d+px)" + P + R"(|\s)*()" +
                       S + R"([A-Za-z][^)" + "\xA7" + R"(]+)" + S + "!)(?:" + P + R"(\d+px)" + P + R"(|\s)+(.+)$)");
    (void)row_re;

    for (const char* k : kKeys) {
        if (!doc.kv.count(k)) continue;
        auto sub = SplitEscapedNewlines(doc.kv[k].val);
        std::string& dl = sub.back();
        // Parse manually (100% UTF-8 safe!)
        size_t pos = 0;
        std::string icon;
        if (dl.rfind(P + "mod_infra_", 0) == 0) {
            size_t e = dl.find(P, 2);
            if (e != std::string::npos) { icon = dl.substr(0, e + 2); pos = e + 2; }
        }
        // Skip spaces & £Npx£
        auto skip_pad = [&](size_t& idx) {
            while (idx < dl.size()) {
                if (dl[idx] == ' ' || dl[idx] == '\t') { ++idx; continue; }
                if (idx + 1 < dl.size() && dl[idx] == P[0] && dl[idx + 1] == P[1]) {
                    size_t e = dl.find(P, idx + 2);
                    if (e != std::string::npos) {
                        std::string nm = dl.substr(idx + 2, e - (idx + 2));
                        if (nm.size() >= 3 && nm.compare(nm.size() - 2, 2, "px") == 0) {
                            idx = e + 2;
                            continue;
                        }
                    }
                }
                break;
            }
        };
        skip_pad(pos);
        // Expect §X...§!
        if (pos + 2 >= dl.size() || dl[pos] != S[0] || dl[pos + 1] != S[1]) continue;
        size_t end_lbl = dl.find(S + "!", pos + 2);
        if (end_lbl == std::string::npos) continue;
        std::string lbl = dl.substr(pos, end_lbl + 3 - pos);
        pos = end_lbl + 3;
        skip_pad(pos);
        if (pos >= dl.size()) continue;
        std::string rest = dl.substr(pos);

        int pre_w = fm.MeasureUtf8(icon);
        int pad1 = std::max(4, label_x - pre_w);
        int lbl_w = fm.MeasureUtf8(lbl);
        int pad2 = std::max(8, val_x - (pre_w + pad1 + lbl_w));
        dl = icon + MakeSpacer(pad1) + lbl + MakeSpacer(pad2) + rest;
        max_err = std::max(max_err, std::abs(pre_w + pad1 + lbl_w + pad2 - val_x));
        rows_ok++;
        doc.Set(k, JoinEscapedNewlines(sub));
    }
    log << "  [" << CoreTr(lang, "基建面板", "インフラ", "인프라  ") << "] label_x=" << label_x << " val_x=" << val_x
        << " " << CoreTr(lang, "校验行数=", "検証行数=", "검증 행 수=") << rows_ok
        << " " << CoreTr(lang, "最大误差=", "最大誤差=", "최대 오차=") << max_err << "px\n";
    return max_err;
}

int AlignProvinceView(YmlDoc& doc, const FontMetrics& fm, UiLang lang, std::ostringstream& log) {
    const std::string P = "\xC2\xA3";
    const std::string S = "\xC2\xA7";
    constexpr int kColRightOff = 57;
    int w_4_3 = fm.GvWidth(4, 3, true);
    int w_3_1_pct = fm.GvWidth(3, 1, true) + fm.pct;
    int w_4_1_pct = fm.GvWidth(4, 1, true) + fm.pct;
    int w_5_1_pct = fm.GvWidth(5, 1, true) + fm.pct;
    auto key_has = [&](const char* key, const char* substr) -> bool {
        auto it = doc.kv.find(key);
        return it != doc.kv.end() && it->second.val.find(substr) != std::string::npos;
    };
    bool use_gv51 = key_has("province_tab1_pop1_d_tt", "[GV51_") ||
                    key_has("province_tab1_pop2_d_tt", "[GV51_");
    int max_slot = use_gv51
        ? std::max({w_4_3, w_5_1_pct})
        : std::max({w_4_3, w_3_1_pct, w_4_1_pct});
    int rgap = std::max(10, max_slot + 4 - 61);
    // Extract user's own translated labels from province_tab1_pop* keys (language-agnostic!)
    std::string l_birth = ExtractSublineLabelByVar(doc, "province_tab1_pop1_b_tt", "_Birth]",    "Growth:");
    std::string l_in    = ExtractSublineLabelByVar(doc, "province_tab1_pop1_b_tt", "_In]",       "In:");
    std::string l_out   = ExtractSublineLabelByVar(doc, "province_tab1_pop1_b_tt", "_Out]",      "Out:");
    std::string l_promo = ExtractSublineLabelByVar(doc, "province_tab1_pop1_b_tt", "_Promoted]", "Promoted:");
    std::string l_demo  = ExtractSublineLabelByVar(doc, "province_tab1_pop1_b_tt", "_Demoted]",  "Demoted:");
    std::string l_food  = ExtractSublineLabelByVar(doc, "province_tab1_pop1_d_tt", "FillFoodD]",    "Food:");
    std::string l_life  = ExtractSublineLabelByVar(doc, "province_tab1_pop1_d_tt", "FillLifeD]",    "Life:");
    std::string l_comf  = ExtractSublineLabelByVar(doc, "province_tab1_pop1_d_tt", "FillComfortD]", "Comfort:");
    std::string l_lux   = ExtractSublineLabelByVar(doc, "province_tab1_pop1_d_tt", "FillLuxuryD]",  "Luxury:");

    int min_lead = 88;
    for (const auto& [lb, pre] : std::vector<std::pair<std::string, int>>{
            {l_birth,0},{l_in,0},{l_out,0},{l_promo,0},{l_demo,0},
            {l_food,28},{l_life,28},{l_comf,28},{l_lux,28}}) {
        min_lead = std::max(min_lead, pre + fm.MeasureUtf8(lb) + 6 + max_slot - kColRightOff);
    }
    std::vector<int> rr = {min_lead + kColRightOff, min_lead + 61 + rgap + kColRightOff};
    std::vector<int> ur = {min_lead + kColRightOff};
    std::string ni = MakeSpacer(28);
    const std::string gvp_need = use_gv51 ? "GV51" : "GV";
    const int w_food_need = use_gv51 ? w_5_1_pct : w_3_1_pct;
    const int w_other_need = use_gv51 ? w_5_1_pct : w_4_1_pct;

    int max_err = 0, rows_ok = 0, keys_ok = 0;
    struct PItem { int col; std::string co, tok, pct_s, cc; int sw; };
    auto pop_row = [&](const std::string& pfx, const std::vector<PItem>& items, const std::vector<int>& targets, const std::string& sfx) {
        int cur = fm.MeasureUtf8(pfx);
        std::string out = pfx;
        for (const auto& it : items) {
            int tr = targets[static_cast<size_t>(it.col)];
            int pad = std::max(4, tr - it.sw - cur);
            out += MakeSpacer(pad) + it.co + it.tok + it.pct_s + it.cc;
            cur += pad + it.sw;
            max_err = std::max(max_err, std::abs(cur - tr));
        }
        out += sfx;
        rows_ok++;
        return out;
    };

    if (doc.kv.count("province_tab1_pop1_b_tt")) {
        doc.Set("province_tab1_pop1_b_tt",
            "\\n" + P+"mod_classes"+P + "\\n\\n\\n" + MakeSpacer(min_lead) + P+"mod_pop_SF"+P + MakeSpacer(rgap) + P+"mod_pop_TR"+P + MakeSpacer(5) + "\\n"
            + pop_row(l_birth, {{0,S+"Y","[GV_SF_Birth]","","",w_4_3},{1,"","[GV_NM_Birth]","",S+"!",w_4_3}}, rr, "\\n")
            + pop_row(l_in,    {{0,S+"G","[GV_SF_In]","","",w_4_3},{1,"","[GV_NM_In]","",S+"!",w_4_3}}, rr, MakeSpacer(6)+P+"mod_pop_thousands"+P+"\\n")
            + pop_row(l_out,   {{0,S+"R","[GV_SF_Out]","","",w_4_3},{1,"","[GV_NM_Out]","",S+"!",w_4_3}}, rr, "\\n")
            + pop_row(l_promo, {{0,S+"R","[GV_SF_Promoted]","","",w_4_3},{1,"","[GV_NM_Promoted]","",S+"!",w_4_3}}, rr, "\\n")
            + pop_row(l_demo,  {{0,S+"G","[GV_SF_Demoted]","","",w_4_3},{1,"","[GV_NM_Demoted]","",S+"!",w_4_3}}, rr, "\\n"));
        keys_ok++;
    }
    if (doc.kv.count("province_tab1_pop1_d_tt")) {
        doc.Set("province_tab1_pop1_d_tt",
            "\\n" + P+"mod_classes"+P + "\\n\\n\\n" + MakeSpacer(min_lead) + P+"mod_pop_SF"+P + MakeSpacer(rgap) + P+"mod_pop_TR"+P + MakeSpacer(5) + "\\n"
            + pop_row(ni+l_food,              {{0,S+"v","["+gvp_need+"_SF_FillFoodD]","%","",w_food_need},{1,"","["+gvp_need+"_NM_FillFoodD]","%",S+"!",w_food_need}}, rr, "\\n")
            + pop_row(P+"mod_pop_needs"+P+l_life, {{0,S+"v","["+gvp_need+"_SF_FillLifeD]","%","",w_other_need},{1,"","["+gvp_need+"_NM_FillLifeD]","%",S+"!",w_other_need}}, rr, MakeSpacer(6)+P+"mod_pop_percentage1"+P+"\\n")
            + pop_row(ni+l_comf,              {{0,S+"f","["+gvp_need+"_SF_FillComfortD]","%","",w_other_need},{1,"","["+gvp_need+"_NM_FillComfortD]","%",S+"!",w_other_need}}, rr, "\\n")
            + pop_row(ni+l_lux,               {{0,S+"Q","["+gvp_need+"_SF_FillLuxuryD]","%","",w_other_need},{1,"","["+gvp_need+"_NM_FillLuxuryD]","%",S+"!",w_other_need}}, rr, "\\n"));
        keys_ok++;
    }
    if (doc.kv.count("province_tab1_pop2_b_tt")) {
        doc.Set("province_tab1_pop2_b_tt",
            "\\n" + P+"mod_classes"+P + "\\n\\n\\n" + MakeSpacer(min_lead) + P+"mod_pop_RE"+P + MakeSpacer(5) + "\\n"
            + pop_row(l_birth, {{0,S+"Y","[GV_RE_Birth]","",S+"!",w_4_3}}, ur, "\\n")
            + pop_row(l_in,    {{0,S+"G","[GV_RE_In]","",S+"!",w_4_3}}, ur, MakeSpacer(6)+P+"mod_pop_thousands"+P+"\\n")
            + pop_row(l_out,   {{0,S+"R","[GV_RE_Out]","",S+"!",w_4_3}}, ur, "\\n")
            + pop_row(l_promo, {{0,S+"R","[GV_RE_Promoted]","",S+"!",w_4_3}}, ur, "\\n")
            + pop_row(l_demo,  {{0,S+"G","[GV_RE_Demoted]","",S+"!",w_4_3}}, ur, "\\n"));
        keys_ok++;
    }
    if (doc.kv.count("province_tab1_pop2_d_tt")) {
        doc.Set("province_tab1_pop2_d_tt",
            "\\n" + P+"mod_classes"+P + "\\n\\n\\n" + MakeSpacer(min_lead) + P+"mod_pop_RE"+P + MakeSpacer(5) + "\\n"
            + pop_row(ni+l_food,              {{0,S+"v","["+gvp_need+"_RE_FillFoodD]","%",S+"!",w_food_need}}, ur, "\\n")
            + pop_row(P+"mod_pop_needs"+P+l_life, {{0,S+"v","["+gvp_need+"_RE_FillLifeD]","%",S+"!",w_other_need}}, ur, MakeSpacer(6)+P+"mod_pop_percentage1"+P+"\\n")
            + pop_row(ni+l_comf,              {{0,S+"f","["+gvp_need+"_RE_FillComfortD]","%",S+"!",w_other_need}}, ur, "\\n")
            + pop_row(ni+l_lux,               {{0,S+"Q","["+gvp_need+"_RE_FillLuxuryD]","%",S+"!",w_other_need}}, ur, "\\n"));
        keys_ok++;
    }

    static const std::set<std::string> kSkip = {
        "province_tab1_pop1_b_tt", "province_tab1_pop1_d_tt",
        "province_tab1_pop2_b_tt", "province_tab1_pop2_d_tt"
    };
    auto replace_all = [](std::string& s, const std::string& from, const std::string& to) {
        size_t p = 0;
        while ((p = s.find(from, p)) != std::string::npos) {
            s.replace(p, from.size(), to);
            p += to.size();
        }
    };
    std::vector<std::string> keys;
    keys.reserve(doc.kv.size());
    for (const auto& [k, _] : doc.kv) keys.push_back(k);
    for (const auto& k : keys) {
        if (kSkip.count(k)) continue;
        std::string orig = doc.kv[k].val;
        std::string nv = orig;
        for (const char* c : {"SF", "NM", "RE", "NO", "BG", "CL"}) {
            replace_all(nv, std::string("[GV_") + c + "_Total]", std::string("[MT_GV_") + c + "_Total]");
        }
        replace_all(nv, "[GV_Ideal_BurgherSize]", "[MT_GV_Ideal_BurgherSize]");
        int rc = 0;
        std::string av = AlignSpaceColumnsInValue(nv, fm, rc, max_err);
        if (rc > 0 || av != orig) {
            doc.Set(k, av);
            if (rc > 0) { keys_ok++; rows_ok += rc; }
        }
    }
    log << "  [" << CoreTr(lang, "省份视图", "プロビ画面", "프로빈스") << "] "
        << CoreTr(lang, "面板数=", "パネル数=", "패널 수=") << keys_ok
        << " " << CoreTr(lang, "校验行数=", "検証行数=", "검증 행 수=") << rows_ok
        << " " << CoreTr(lang, "最大误差=", "最大誤差=", "최대 오차=") << max_err << "px\n";
    return max_err;
}

int AlignSpaceTableFile(YmlDoc& doc, const FontMetrics& fm, const char* tag, UiLang lang, std::ostringstream& log) {
    int max_err = 0, rows_ok = 0, keys_ok = 0;
    std::vector<std::string> keys;
    keys.reserve(doc.kv.size());
    for (const auto& [k, _] : doc.kv) keys.push_back(k);
    for (const auto& k : keys) {
        int rc = 0;
        std::string av = AlignSpaceColumnsInValue(doc.kv[k].val, fm, rc, max_err);
        if (rc > 0) {
            doc.Set(k, av);
            keys_ok++;
            rows_ok += rc;
        }
    }
    log << "  [" << tag << "] "
        << CoreTr(lang, "面板数=", "パネル数=", "패널 수=") << keys_ok
        << " " << CoreTr(lang, "校验行数=", "検証行数=", "검증 행 수=") << rows_ok
        << " " << CoreTr(lang, "最大误差=", "最大誤差=", "최대 오차=") << max_err << "px\n";
    return max_err;
}

std::string GeneratePop3DecFixTxt() {
    static const std::pair<const char*, const char*> kPopTotalVars[6] = {
        {"SF", "aaq"}, {"NM", "aar"}, {"RE", "aas"},
        {"NO", "aat"}, {"BG", "aau"}, {"CL", "aav"},
    };
    std::ostringstream os;
    os << "# Auto-generated by M&T One-Click Aligner\n"
       << "# Fixes M&T 3.0 native 2-decimal Total & 1-decimal Ideal_BurgherSize width jitter.\n\n";

    auto emit_gvr3 = [&](const std::string& name, const char* var) {
        auto branch = [&](const char* key, const char* mul_down, const char* mul_up) {
            os << "\ttext = { \n"
               << "\t\tlocalisation_key = " << key << "\n"
               << "\t\ttrigger = { \n"
               << "\t\t\tvariable_arithmetic_trigger = { \n"
               << "\t\t\t\texport_to_variable = { which = temp value = religion }\n"
               << "\t\t\t\tsubtract_variable = { which = temp which = temp }\n"
               << "\t\t\t\tchange_variable = { which = temp which = " << var << " }\n"
               << "\t\t\t\tmultiply_variable = { which = temp value = " << mul_down << " }\n"
               << "\t\t\t\tmultiply_variable = { which = temp value = " << mul_up << " }\n"
               << "\t\t\t\tsubtract_variable = { which = temp which = " << var << " }\n"
               << "\t\t\t\tis_variable_equal = { which = temp value = 0 }\n"
               << "\t\t\t}\n"
               << "\t\t}\n"
               << "\t}\n";
        };
        os << "defined_text = { \n\tname = " << name << "\n\trandom = no\n";
        branch("GVR_33", "0.001", "1000");
        branch("GVR_32", "0.01", "100");
        branch("GVR_31", "0.1", "10");
        os << "\ttext = { localisation_key = GVR_0 }\n}\n\n";
    };

    for (const auto& [cls, var] : kPopTotalVars) {
        os << "defined_text = { \n"
           << "\tname = MT_GV_" << cls << "_Total\n"
           << "\trandom = no\n"
           << "\ttext = { \n"
           << "\t\ttrigger = { NOT = { is_variable_equal = { which = " << var << " value = 0 } } }\n"
           << "\t\tlocalisation_key = MT_GV_" << cls << "_Total\n"
           << "\t}\n"
           << "\ttext = { localisation_key = GVN_33 }\n"
           << "}\n\n";
        emit_gvr3(std::string("MT_GVR_") + cls + "_Total", var);
    }

    os << "defined_text = { \n"
       << "\tname = MT_GV_Ideal_BurgherSize\n"
       << "\trandom = no\n"
       << "\ttext = { \n"
       << "\t\ttrigger = { NOT = { is_variable_equal = { which = piv value = 0 } } }\n"
       << "\t\tlocalisation_key = MT_GV_Ideal_BurgherSize\n"
       << "\t}\n"
       << "\ttext = { localisation_key = GVN_33 }\n"
       << "}\n\n"
       << "defined_text = { \n"
       << "\tname = MT_GVL_Ideal_BurgherSize\n"
       << "\trandom = no\n"
       << "\ttext = { localisation_key = GVL_0 trigger = { OR = { check_variable = { which = piv value = 1000 } NOT = { check_variable = { which = piv value = -1000 } } } } }\n"
       << "\ttext = { localisation_key = GVL_1 trigger = { OR = { check_variable = { which = piv value = 100 } NOT = { check_variable = { which = piv value = -100 } } } } }\n"
       << "\ttext = { localisation_key = GVL_2 trigger = { OR = { check_variable = { which = piv value = 10 } NOT = { check_variable = { which = piv value = -10 } } } } }\n"
       << "\ttext = { localisation_key = GVL_3 }\n"
       << "}\n\n";
    emit_gvr3("MT_GVR_Ideal_BurgherSize", "piv");
    return os.str();
}

std::string GeneratePop3DecLocYml() {
    static const std::pair<const char*, const char*> kPopTotalVars[6] = {
        {"SF", "aaq"}, {"NM", "aar"}, {"RE", "aas"},
        {"NO", "aat"}, {"BG", "aau"}, {"CL", "aav"},
    };
    std::ostringstream os;
    os << "# Auto-generated by M&T One-Click Aligner (3-decimal Pop Total & Ideal_BurgherSize)\n"
       << "l_english:\n";
    for (const auto& [cls, var] : kPopTotalVars) {
        os << " MT_GV_" << cls << "_Total: \"[GVN_" << cls << "_Total][GVL_" << cls
           << "_Total][This." << var << ".GetValue][MT_GVR_" << cls << "_Total]\"\n";
    }
    os << " MT_GV_Ideal_BurgherSize: \"[GVN_Ideal_BurgherSize][MT_GVL_Ideal_BurgherSize][This.piv.GetValue][MT_GVR_Ideal_BurgherSize]\"\n";
    return os.str();
}

std::string GenerateValuePadYml(const FontMetrics& fm) {
    if (fm.d == 7 && fm.minus == 5) return {};
    std::ostringstream os;
    os << "# Auto-generated by M&T One-Click Aligner — MUST live in localisation/replace/ to override M&T 00-locs_l_english.yml\n"
       << "l_english:\n"
       << " GV_N: \"" << MakeSpacer(fm.minus) << "\"\n";
    for (int k = 1; k <= 6; ++k) {
        os << " GVL_" << k << ": \"" << MakeSpacer(k * fm.d) << "\"\n";
    }
    const std::pair<int, const char*> decs[4] = {{0,"0"},{1,"0.0"},{2,"0.00"},{3,"0.000"}};
    for (int k = 0; k <= 6; ++k) {
        for (const auto& [dec, sfx] : decs) {
            os << " GV0_" << k << dec << ": \"" << MakeSpacer(k * fm.d) << sfx << "\"\n";
        }
    }
    for (int k = 0; k <= 6; ++k) {
        for (const auto& [dec, sfx] : decs) {
            os << " GVN_" << k << dec << ": \"" << MakeSpacer(fm.minus + k * fm.d) << sfx << "\"\n";
        }
    }
    return os.str();
}

} // namespace

// ============================================================================
// Brace-aware .gfx & .gui Font Sync
// ============================================================================
GfxSyncResult SyncGfxFromStrings(const std::string& core_gfx_in, const std::string& chat_gfx_in,
                                 const std::wstring& out_interface_dir,
                                 const std::string& tooltip_font_rel,
                                 const std::string& scope,
                                 const std::wstring& fnt_dir) {
    static const std::set<std::string> kTooltip = {"ToolTip_Font", "ToolTip_Font_Big"};
    static const std::set<std::string> kUiBody = {
        "ToolTip_Font", "ToolTip_Font_Big",
        "Main_16", "Main_16_white_bold", "Main_16_black", "Main_16_plain",
        "messagelog", "ledger_headline",
        "vic_18", "vic_18_black", "vic_18_grey", "vic_18s",
        "standard_18", "common_bold", "null_font",
        "standard_font", "chat_input_font",
    };
    static const std::set<std::string> kMapFonts = {"tahoma_60", "old_english"};

    // Detect family size tiers if fnt_dir has sibling .fnt files
    std::unordered_map<std::string, std::string> tiers = {
        {"small", tooltip_font_rel}, {"tooltip", tooltip_font_rel},
        {"body", tooltip_font_rel}, {"large", tooltip_font_rel},
        {"title29", tooltip_font_rel}, {"title36", tooltip_font_rel},
    };
    bool has_map_in_dir = false;
    if (scope == "full_family" && !fnt_dir.empty() && fs::is_directory(fs::path(fnt_dir))) {
        has_map_in_dir = fs::is_regular_file(fs::path(fnt_dir) / L"zh-hans-map.fnt");
        std::string stem = fs::path(Utf8ToWide(tooltip_font_rel)).filename().string();
        std::smatch m;
        std::regex re(R"(^([A-Za-z0-9_\-]+?)(\d+)([A-Za-z]*)$)");
        if (std::regex_match(stem, m, re)) {
            std::string pfx = m[1].str(), sfx = m[3].str();
            std::vector<std::pair<int, std::string>> sibs;
            for (const auto& de : fs::directory_iterator(fs::path(fnt_dir))) {
                if (de.path().extension() != L".fnt") continue;
                std::string s = de.path().stem().string();
                if (s.size() > pfx.size() + sfx.size() && s.rfind(pfx, 0) == 0 &&
                    s.compare(s.size() - sfx.size(), sfx.size(), sfx) == 0) {
                    std::string mid = s.substr(pfx.size(), s.size() - pfx.size() - sfx.size());
                    if (!mid.empty() && std::all_of(mid.begin(), mid.end(), [](unsigned char ch){ return std::isdigit(ch); })) {
                        int sz = std::atoi(mid.c_str());
                        if (sz <= 48) sibs.push_back({sz, "gfx/fonts/" + s}); // ignore 80/90 map giant fonts
                    }
                }
            }
            if (!sibs.empty()) {
                auto nearest = [&](int tsz) {
                    return std::min_element(sibs.begin(), sibs.end(), [&](const auto& a, const auto& b) {
                        int da = std::abs(a.first - tsz), db = std::abs(b.first - tsz);
                        return (da != db) ? (da < db) : (a.first < b.first);
                    })->second;
                };
                tiers["small"] = nearest(14);
                tiers["large"] = nearest(20);
                tiers["title29"] = nearest(24);
                tiers["title36"] = nearest(24);
            }
        }
        // If noblescarlet-29b / 36 exist in the same font pack (e.g. opposans pack), use them for 29/36 titles!
        if (fs::is_regular_file(fs::path(fnt_dir) / L"noblescarlet-29b.fnt")) tiers["title29"] = "gfx/fonts/noblescarlet-29b";
        if (fs::is_regular_file(fs::path(fnt_dir) / L"noblescarlet-36.fnt"))  tiers["title36"] = "gfx/fonts/noblescarlet-36";
    }

    auto resolve = [&](const std::string& name, const std::string& old_path) -> std::string {
        if (kMapFonts.count(name)) {
            if (scope == "full_family" && !has_map_in_dir) return tooltip_font_rel;
            return {};
        }
        if (scope == "tooltip_only") return kTooltip.count(name) ? tooltip_font_rel : "";
        if (scope == "tooltip_and_ui") return kUiBody.count(name) ? tooltip_font_rel : "";
        if (scope == "full_family") {
            if (kTooltip.count(name)) return tiers["tooltip"];
            std::string nl = name;
            std::transform(nl.begin(), nl.end(), nl.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
            if (nl.find("12") != std::string::npos || nl.find("14") != std::string::npos ||
                nl.find("c11") != std::string::npos || nl.find("c14") != std::string::npos ||
                nl.find("c18") != std::string::npos || nl.find("ledger") != std::string::npos ||
                nl.find("fps") != std::string::npos || nl.find("arial") != std::string::npos) return tiers["small"];
            if (nl.find("36") != std::string::npos) return tiers["title36"];
            if (nl.find("29") != std::string::npos) return tiers["title29"];
            if (nl.find("20") != std::string::npos || nl.find("22") != std::string::npos ||
                nl.find("24") != std::string::npos || nl.find("headline") != std::string::npos ||
                nl.find("mapfont_small") != std::string::npos) return tiers["large"];
            if (old_path.find("14b") != std::string::npos) return tiers["small"];
            return tiers["body"];
        }
        return {};
    };

    auto rewrite_gfx = [&](const std::string& txt, int& changed_out) -> std::string {
        changed_out = 0;
        std::regex start_re(R"(bitmapfont\s*=\s*\{)");
        std::regex name_re(R"(\bname\s*=\s*\"([^\"]+)\")");
        std::regex path_re(R"(\b(?:path|fontname)\s*=\s*\"([^\"]+)\")");
        std::regex path_line_re(R"(^(\s*(?:path|fontname)\s*=\s*\")([^\"]+)(\"))");

        std::string out;
        size_t pos = 0;
        for (std::sregex_iterator it(txt.begin(), txt.end(), start_re), end; it != end; ++it) {
            size_t m_start = static_cast<size_t>(it->position());
            size_t m_end = m_start + static_cast<size_t>(it->length());
            if (m_start < pos) continue;
            out.append(txt, pos, m_start - pos);

            size_t i = m_end;
            int depth = 1;
            bool in_comment = false;
            while (i < txt.size() && depth > 0) {
                char ch = txt[i];
                if (ch == '#') in_comment = true;
                else if (ch == '\n') in_comment = false;
                else if (!in_comment) {
                    if (ch == '{') ++depth;
                    else if (ch == '}') --depth;
                }
                ++i;
            }
            std::string blk = txt.substr(m_start, i - m_start);
            // Strip comments for matching name/path
            std::string blk_nc;
            {
                std::istringstream bss(blk);
                std::string bl;
                while (std::getline(bss, bl)) {
                    size_t hp = bl.find('#');
                    blk_nc += (hp == std::string::npos ? bl : bl.substr(0, hp)) + "\n";
                }
            }
            std::smatch nm, pm;
            if (std::regex_search(blk_nc, nm, name_re) && std::regex_search(blk_nc, pm, path_re)) {
                std::string new_p = resolve(nm[1].str(), pm[1].str());
                if (!new_p.empty() && new_p != pm[1].str()) {
                    std::ostringstream nb;
                    size_t ls = 0;
                    while (ls < blk.size()) {
                        size_t le = blk.find('\n', ls);
                        std::string line = (le == std::string::npos) ? blk.substr(ls) : blk.substr(ls, le - ls + 1);
                        size_t first_ns = line.find_first_not_of(" \t");
                        if (first_ns != std::string::npos && line[first_ns] != '#') {
                            line = std::regex_replace(line, path_line_re, "$1" + new_p + "$3");
                        }
                        nb << line;
                        if (le == std::string::npos) break;
                        ls = le + 1;
                    }
                    blk = nb.str();
                    changed_out++;
                }
            }
            out += blk;
            pos = i;
        }
        out.append(txt, pos, std::string::npos);
        return out;
    };

    GfxSyncResult res;
    std::error_code ec;
    fs::create_directories(fs::path(out_interface_dir), ec);

    const std::pair<const char*, const std::string*> files[2] = {
        {"core.gfx", &core_gfx_in},
        {"chatfonts.gfx", &chat_gfx_in},
    };
    std::set<std::string> stems_seen;
    std::regex active_path_re(R"(^\s*(?:path|fontname)\s*=\s*\"gfx/fonts/([^\"]+)\")");
    for (const auto& [fn, content] : files) {
        if (content->empty()) continue;
        int ch = 0;
        std::string updated = rewrite_gfx(*content, ch);
        WriteFileBytes((fs::path(out_interface_dir) / fn).wstring(), updated);
        res.per_file.push_back({fn, ch});
        res.total_changed += ch;

        // Collect all active gfx/fonts/<stem> references in the generated .gfx
        std::istringstream uss(updated);
        std::string uln;
        while (std::getline(uss, uln)) {
            size_t first_ns = uln.find_first_not_of(" \t");
            if (first_ns == std::string::npos || uln[first_ns] == '#') continue;
            std::smatch pm;
            if (std::regex_search(uln, pm, active_path_re)) {
                stems_seen.insert(pm[1].str());
            }
        }
    }
    res.referenced_font_stems.assign(stems_seen.begin(), stems_seen.end());
    return res;
}

std::vector<std::pair<std::string, int>> ScanGuiFonts(const std::wstring& gui_dir) {
    std::unordered_map<std::string, int> counts;
    if (!fs::is_directory(fs::path(gui_dir))) return {};
    std::regex re(R"(\bfont\s*=\s*\"([^\"]+)\")");
    for (const auto& de : fs::directory_iterator(fs::path(gui_dir))) {
        if (de.path().extension() != L".gui") continue;
        std::string raw;
        if (!ReadFileBytes(de.path().wstring(), raw)) continue;
        std::istringstream ss(raw);
        std::string ln;
        while (std::getline(ss, ln)) {
            size_t hp = ln.find('#');
            std::string code = (hp == std::string::npos) ? ln : ln.substr(0, hp);
            for (std::sregex_iterator it(code.begin(), code.end(), re), end; it != end; ++it) {
                counts[(*it)[1].str()]++;
            }
        }
    }
    std::vector<std::pair<std::string, int>> out(counts.begin(), counts.end());
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        return (a.second != b.second) ? (a.second > b.second) : (a.first < b.first);
    });
    return out;
}

GuiSyncResult SyncGuiFonts(const std::wstring& in_gui_dir, const std::wstring& out_gui_dir,
                           const std::string& from_font, const std::string& to_font,
                           bool backup_inplace) {
    GuiSyncResult res;
    if (from_font.empty() || to_font.empty() || from_font == to_font) return res;
    if (!fs::is_directory(fs::path(in_gui_dir))) return res;
    std::error_code ec;
    fs::create_directories(fs::path(out_gui_dir), ec);
    bool inplace = fs::equivalent(fs::path(in_gui_dir), fs::path(out_gui_dir), ec);
    std::regex re(R"((\bfont\s*=\s*\")([^\"]+)(\"))");

    for (const auto& de : fs::directory_iterator(fs::path(in_gui_dir))) {
        if (de.path().extension() != L".gui") continue;
        std::string raw;
        if (!ReadFileBytes(de.path().wstring(), raw)) continue;
        std::ostringstream out;
        int hits = 0;
        size_t ls = 0;
        while (ls < raw.size()) {
            size_t le = raw.find('\n', ls);
            std::string line = (le == std::string::npos) ? raw.substr(ls) : raw.substr(ls, le - ls + 1);
            size_t hp = line.find('#');
            std::string code = (hp == std::string::npos) ? line : line.substr(0, hp);
            std::string comm = (hp == std::string::npos) ? "" : line.substr(hp);

            std::string new_code;
            size_t pos = 0;
            for (std::sregex_iterator it(code.begin(), code.end(), re), end; it != end; ++it) {
                new_code.append(code, pos, static_cast<size_t>(it->position()) - pos);
                if ((*it)[2].str() == from_font) {
                    new_code += (*it)[1].str() + to_font + (*it)[3].str();
                    hits++;
                } else {
                    new_code += it->str();
                }
                pos = static_cast<size_t>(it->position() + it->length());
            }
            new_code.append(code, pos, std::string::npos);
            out << new_code << comm;
            if (le == std::string::npos) break;
            ls = le + 1;
        }
        if (hits > 0) {
            fs::path dst = fs::path(out_gui_dir) / de.path().filename();
            if (inplace && backup_inplace) {
                fs::path bak = dst;
                bak += L".bak-font-sync";
                if (!fs::exists(bak)) fs::copy_file(dst, bak, ec);
            }
            WriteFileBytes(dst.wstring(), out.str());
            res.files_modified++;
            res.total_replacements += hits;
        }
    }
    return res;
}

// ============================================================================
// Main End-to-End Mod Generator
// ============================================================================
GenerateReport GenerateAlignedMod(const GenerateOptions& opt) {
    GenerateReport rep;
    const UiLang L = opt.lang;
    std::ostringstream log;
    FontMetrics fm;
    std::wstring use_fnt = opt.fnt_path;
    if (!fm.LoadFromFile(use_fnt, rep.error, L)) return rep;

    std::string fnt_name = fs::path(use_fnt).filename().string();
    std::string fnt_stem = fs::path(use_fnt).stem().string();
    log << "=== " << CoreTr(L, "M&T 一键对齐生成", "M&T ワンクリック整列生成", "M&T 원클릭 정렬 생성") << " (" << fnt_name << ") ===\n";
    log << "  " << CoreTr(L, "度量: 数字=", "メトリクス: 数字=", "메트릭: 숫자=") << fm.d << "px("
        << (fm.digits_tabular ? CoreTr(L, "等宽", "等幅", "고정폭") : CoreTr(L, "非等宽", "非等幅", "가변폭"))
        << ") " << CoreTr(L, "空格=", "空白=", "공백=") << fm.sp << "px "
        << CoreTr(L, "负号=", "負号=", "음수=") << fm.minus << "px "
        << CoreTr(L, "全角CJK=", "全角CJK=", "전각 CJK=") << fm.cjk << "px\n";

    if (opt.smart_optimize_fnt) {
        fs::path fixed_p = fs::path(opt.out_dir) / L"gfx" / L"fonts" / fs::path(use_fnt).filename();
        FntRewriteStats st;
        if (!OptimizeFntSmart(use_fnt, fixed_p.wstring(), st, rep.error, L)) return rep;
        rep.fixed_digits_emitted = true;
        log << "  [" << CoreTr(L, "优化字库", "フォント最適化", "글꼴 최적화") << "] "
            << CoreTr(L, "已输出无粘连优化版 gfx/fonts/", "重なり防止最適化版を出力しました: gfx/fonts/", "겹침 방지 최적화 글꼴 출력 완료: gfx/fonts/")
            << fnt_name << " ("
            << CoreTr(L, "数字=", "数字=", "숫자=") << st.target_digit << "px, "
            << CoreTr(L, "负号=", "負号=", "음수=") << st.target_minus << "px, "
            << CoreTr(L, "全角CJK=", "全角CJK=", "전각 CJK=") << st.target_cjk << "px, "
            << CoreTr(L, "修改字形=", "変更グリフ=", "수정 글리프=") << st.changed_glyphs << ", "
            << CoreTr(L, "清除kerning=", "カーニング除去=", "커닝 제거=") << st.removed_kernings << ")\n";
        use_fnt = fixed_p.wstring();
        if (!fm.LoadFromFile(use_fnt, rep.error, L)) return rep;
    } else if (!fm.digits_tabular) {
        if (!opt.auto_fix_digits) {
            rep.error = CoreTr(L,
                               "字体数字 0-9 非等宽，无法静态对齐",
                               "数字 0-9 が等幅ではないため静的整列できません",
                               "숫자 0-9가 고정폭이 아니므로 정적 정렬할 수 없습니다");
            return rep;
        }
        fs::path fixed_p = fs::path(opt.out_dir) / L"gfx" / L"fonts" / fs::path(use_fnt).filename();
        FntRewriteStats st;
        if (!FixFntTabularDigits(use_fnt, fixed_p.wstring(), st, rep.error, L)) return rep;
        rep.fixed_digits_emitted = true;
        log << "  [" << CoreTr(L, "修数字", "数字修正", "숫자 수정") << "] "
            << CoreTr(L, "已生成等宽数字版 .fnt (统一 0-9 = ", "等幅数字版 .fnt を生成しました (0-9 統一 = ", "고정폭 숫자 .fnt 생성 완료 (0-9 통일 = ")
            << st.target_digit << "px)\n";
        use_fnt = fixed_p.wstring();
        if (!fm.LoadFromFile(use_fnt, rep.error, L)) return rep;
    }
    rep.out_digit_px = fm.d;
    rep.out_cjk_px = fm.cjk;

    fs::path loc_dir = fs::path(opt.out_dir) / L"localisation";
    fs::path dec_dir = fs::path(opt.out_dir) / L"decoded";
    std::error_code ec;
    fs::create_directories(loc_dir, ec);
    if (opt.emit_table_ymls) fs::create_directories(dec_dir, ec);

    auto write_both = [&](const wchar_t* filename, const std::string& decoded_utf8) -> bool {
        std::string enc = EncodeEu4Utf8(decoded_utf8);
        if (DecodeEu4Utf8(enc) != decoded_utf8) {
            rep.error = CoreTr(L, "双字节编码往返校验失败!", "2バイト文字エンコード往復検証に失敗しました！", "2바이트 인코딩 왕복 검증에 실패했습니다!");
            return false;
        }
        if (opt.emit_table_ymls) {
            if (!WriteFileBytes((dec_dir / filename).wstring(), AddUtf8Bom(decoded_utf8))) return false;
        }
        if (!WriteFileBytes((loc_dir / filename).wstring(), AddUtf8Bom(enc))) return false;
        return true;
    };

    // 1. Pop 3-dec fix + ValuePad (MUST live in localisation/replace/ to override M&T 00-locs_l_english.yml!)
    std::string pop3_loc = GeneratePop3DecLocYml();
    if (opt.emit_table_ymls) WriteFileBytes((dec_dir / L"zz_mt_pop_3dec_l_english.yml").wstring(), AddUtf8Bom(pop3_loc));
    WriteFileBytes((loc_dir / L"zz_mt_pop_3dec_l_english.yml").wstring(), AddUtf8Bom(pop3_loc));
    fs::remove(dec_dir / L"zz_mt_valuepad_l_english.yml", ec);
    fs::remove(loc_dir / L"zz_mt_valuepad_l_english.yml", ec);
    fs::path cl_dir = fs::path(opt.out_dir) / L"customizable_localization";
    fs::create_directories(cl_dir, ec);
    WriteFileBytes((cl_dir / L"zz_mt_pop_3dec_fix.txt").wstring(), GeneratePop3DecFixTxt());

    std::string vpad = GenerateValuePadYml(fm);
    if (!vpad.empty()) {
        if (opt.emit_table_ymls) {
            fs::create_directories(dec_dir / L"replace", ec);
            WriteFileBytes((dec_dir / L"replace" / L"zz_mt_valuepad_l_english.yml").wstring(), AddUtf8Bom(vpad));
        }
        fs::create_directories(loc_dir / L"replace", ec);
        WriteFileBytes((loc_dir / L"replace" / L"zz_mt_valuepad_l_english.yml").wstring(), AddUtf8Bom(vpad));
        rep.valuepad_emitted = true;
        log << "  [ValuePad] "
            << CoreTr(L, "已生成 localisation/replace/zz_mt_valuepad_l_english.yml + zz_mt_pop_3dec_fix.txt (GVL=",
                         "localisation/replace/zz_mt_valuepad_l_english.yml + zz_mt_pop_3dec_fix.txt を生成 (GVL=",
                         "localisation/replace/zz_mt_valuepad_l_english.yml + zz_mt_pop_3dec_fix.txt 생성 (GVL=")
            << fm.d << "px, GV_N=" << fm.minus << "px)\n";
    } else {
        fs::remove(loc_dir / L"replace" / L"zz_mt_valuepad_l_english.yml", ec);
        log << "  [ValuePad] "
            << CoreTr(L, "无需覆盖 00-locs（数字=7px/负号=5px），已生成 zz_mt_pop_3dec_fix.txt\n",
                         "00-locs 上書き不要（数字=7px/負号=5px）、zz_mt_pop_3dec_fix.txt を生成しました\n",
                         "00-locs 덮어쓰기 불필요(숫자=7px/음수=5px), zz_mt_pop_3dec_fix.txt 생성 완료\n");
    }

    // 2. Align all 6 core tables/views (optional: disabled when preserving JA/KO/custom .yml)
    if (opt.emit_table_ymls) {
        YmlDoc d_tr, d_dt, d_pop, d_prp;
        d_tr.Parse(opt.tpl_sys_trade);
        d_dt.Parse(opt.tpl_disp_trade);
        d_pop.Parse(opt.tpl_sys_pop);
        d_prp.Parse(opt.tpl_sys_prp);

        int e1 = AlignSysDispTrade(d_tr, fm, L, log);
        int e2 = AlignDispTrade(d_dt, fm, L, log);
        int e3 = AlignSysDispPop(d_pop, fm, L, log);
        int e4 = AlignSysDispPrp(d_prp, fm, L, log);
        int e5 = 0, e6 = 0;
        YmlDoc d_pv, d_prod;
        if (!opt.tpl_prov_view.empty()) {
            d_pv.Parse(opt.tpl_prov_view);
            e5 = AlignProvinceView(d_pv, fm, L, log);
        }
        if (!opt.tpl_sys_prod.empty()) {
            d_prod.Parse(opt.tpl_sys_prod);
            e6 = AlignSpaceTableFile(d_prod, fm, CoreTr(L, "产业面板", "産業画面", "산업 패널"), L, log);
        }
        rep.max_err_px = std::max({e1, e2, e3, e4, e5, e6});

        if (!write_both(L"SYS-Disp_Trade_l_english.yml", d_tr.Render()) ||
            !write_both(L"Disp-Trade_l_english.yml", d_dt.Render()) ||
            !write_both(L"SYS-Disp_Pop_l_english.yml", d_pop.Render()) ||
            !write_both(L"SYS-Disp_Prp_l_english.yml", d_prp.Render()) ||
            (!opt.tpl_prov_view.empty() && !write_both(L"000_Province_View_l_english.yml", d_pv.Render())) ||
            (!opt.tpl_sys_prod.empty() && !write_both(L"SYS-Disp_Prod_l_english.yml", d_prod.Render()))) {
            if (rep.error.empty()) rep.error = CoreTr(L, "写入 localisation 文件失败", "localisation ファイルの書き込みに失敗しました", "localisation 파일 쓰기에 실패했습니다");
            return rep;
        }
        rep.table_ymls_emitted = true;
    } else if (!opt.user_yml_src.empty()) {
        // 2b. Universal Language-Agnostic User .yml Alignment (preserves CN / JP / KR / EN text & original encoding!)
        fs::path src_p(opt.user_yml_src);
        std::vector<std::pair<fs::path, fs::path>> files; // (abs_path, rel_path_under_localisation)
        if (fs::is_regular_file(src_p, ec) && !ec) {
            files.push_back({src_p, src_p.filename()});
        } else if (fs::is_directory(src_p, ec) && !ec) {
            // If user picked a mod root containing localisation/, automatically descend into localisation/
            fs::path scan_root = (fs::is_directory(src_p / L"localisation", ec) && !ec) ? (src_p / L"localisation") : src_p;
            for (const auto& de : fs::recursive_directory_iterator(scan_root, ec)) {
                if (ec || !de.is_regular_file(ec)) continue;
                std::wstring ext = de.path().extension().wstring();
                std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
                if (ext != L".yml") continue;
                std::wstring fn = de.path().filename().wstring();
                std::wstring fnl = fn;
                std::transform(fnl.begin(), fnl.end(), fnl.begin(), ::towlower);
                if (fnl.rfind(L"zz_mt_valuepad_", 0) == 0 || fnl.rfind(L"zz_mt_pop_3dec_", 0) == 0) continue;
                fs::path rel = fs::relative(de.path(), scan_root, ec);
                if (ec) rel = de.path().filename();
                files.push_back({de.path(), rel});
            }
            std::sort(files.begin(), files.end());
        }

        const std::string P = "\xC2\xA3";
        const std::string V = P + "tbl_V" + P;
        const std::string CBL = P + "tbl_CBL" + P;

        for (const auto& [abs_p, rel_p] : files) {
            rep.user_ymls_scanned++;
            std::string raw;
            if (!ReadFileBytes(abs_p.wstring(), raw) || raw.empty()) continue;
            bool was_escaped = HasEu4EscapeBytes(raw);
            std::string utf8 = was_escaped ? DecodeEu4Utf8(raw) : StripUtf8Bom(raw);

            YmlDoc doc;
            doc.Parse(utf8);
            if (doc.kv.empty()) continue;

            std::string before = doc.Render();
            int err_px = 0;
            bool matched_structured = false;

            if (doc.kv.count("Disp_Trade0_Cent") && doc.kv.count("Disp_Food")) {
                err_px = std::max(err_px, AlignSysDispTrade(doc, fm, L, log));
                matched_structured = true;
            }
            if (doc.kv.count("Disp_Pop0_Header") && doc.kv.count("Disp_Pop0_PopTotal")) {
                err_px = std::max(err_px, AlignSysDispPop(doc, fm, L, log));
                matched_structured = true;
            }
            if (doc.kv.count("desc_Infra_disp") || doc.kv.count("Disp_Prp_0_Resources")) {
                err_px = std::max(err_px, AlignSysDispPrp(doc, fm, L, log));
                matched_structured = true;
            }
            if (doc.kv.count("province_tab1_pop1_b_tt") || doc.kv.count("province_tab1_pop2_b_tt")) {
                err_px = std::max(err_px, AlignProvinceView(doc, fm, L, log));
                matched_structured = true;
            }
            // Check for 3-row £tbl_V£ + £tbl_CBL£ detail boxes (e.g. Disp-Trade)
            bool has_boxes = false;
            for (const auto& [k, e] : doc.kv) {
                if (e.val.find(V) != std::string::npos && e.val.find(CBL) != std::string::npos) {
                    has_boxes = true;
                    break;
                }
            }
            if (has_boxes) {
                err_px = std::max(err_px, AlignDispTrade(doc, fm, L, log));
                matched_structured = true;
            }
            if (!matched_structured) {
                // Generic 2-column space/spacer table scan (only touches keys that actually have aligned columns!)
                int keys_ok = 0, rows_ok = 0;
                std::vector<std::string> ks;
                ks.reserve(doc.kv.size());
                for (const auto& [k, _] : doc.kv) ks.push_back(k);
                for (const auto& k : ks) {
                    int rc = 0;
                    std::string av = AlignSpaceColumnsInValue(doc.kv[k].val, fm, rc, err_px);
                    if (rc > 0) {
                        doc.Set(k, av);
                        keys_ok++;
                        rows_ok += rc;
                    }
                }
                if (keys_ok > 0) {
                    log << "  [" << rel_p.filename().string() << "] "
                        << CoreTr(L, "面板数=", "パネル数=", "패널 수=") << keys_ok
                        << " " << CoreTr(L, "校验行数=", "検証行数=", "검증 행 수=") << rows_ok
                        << " " << CoreTr(L, "最大误差=", "最大誤差=", "최대 오차=") << err_px << "px\n";
                }
            }

            std::string after = doc.Render();
            if (after != before) {
                std::string out_bytes;
                if (was_escaped) {
                    std::string enc = EncodeEu4Utf8(after);
                    if (DecodeEu4Utf8(enc) != after) {
                        rep.error = CoreTr(L, "双字节编码往返校验失败!", "2バイト文字エンコード往復検証に失敗しました！", "2바이트 인코딩 왕복 검증에 실패했습니다!");
                        return rep;
                    }
                    out_bytes = AddUtf8Bom(enc);
                } else {
                    out_bytes = AddUtf8Bom(after);
                }
                if (!WriteFileBytes((loc_dir / rel_p).wstring(), out_bytes)) {
                    rep.error = CoreTr(L, "写入对齐后的 .yml 文件失败", "整列済み .yml の書き込みに失敗しました", "정렬된 .yml 파일 쓰기에 실패했습니다");
                    return rep;
                }
                rep.user_ymls_aligned++;
                rep.max_err_px = std::max(rep.max_err_px, err_px);
            }
        }
        log << "  [" << CoreTr(L, "译文.yml", "翻訳.yml", "번역.yml") << "] "
            << CoreTr(L, "扫描=", "スキャン=", "스캔=") << rep.user_ymls_scanned
            << " " << CoreTr(L, "已对齐输出=", "整列出力=", "정렬 출력=") << rep.user_ymls_aligned
            << CoreTr(L, " 个文件（保留原语种译文与原编码）\n", " ファイル（元の翻訳・文字コードを保持）\n", "개 파일 (원본 번역 및 인코딩 보존)\n");
    } else {
        rep.max_err_px = 0;
        log << "  [.yml] "
            << CoreTr(L,
                      "未指定译文 .yml（仅输出优化版 .fnt / ValuePad / pop_3dec / .gfx）\n",
                      "翻訳 .yml 未指定（最適化 .fnt・ValuePad・pop_3dec・.gfx のみ出力）\n",
                      "번역 .yml 미지정 (최적화 .fnt / ValuePad / pop_3dec / .gfx만 출력)\n");
    }

    // 3. Sync .gfx
    std::vector<std::string> stems_to_bundle;
    stems_to_bundle.push_back(fnt_stem);
    if (opt.sync_gfx && !opt.tpl_core_gfx.empty()) {
        auto gr = SyncGfxFromStrings(
            opt.tpl_core_gfx, opt.tpl_chatfonts_gfx,
            (fs::path(opt.out_dir) / L"interface").wstring(),
            "gfx/fonts/" + fnt_stem, opt.gfx_scope, fs::path(opt.fnt_path).parent_path().wstring());
        rep.gfx_changes = gr.total_changed;
        stems_to_bundle = gr.referenced_font_stems;
        log << "  [.gfx] " << CoreTr(L, "范围=", "範囲=", "범위=") << opt.gfx_scope
            << " " << CoreTr(L, "目标=", "対象=", "대상=") << "gfx/fonts/" << fnt_stem
            << " " << CoreTr(L, "更新=", "更新=", "변경=") << gr.total_changed << "\n";
    }

    // 3.5 Bundle companion .fnt + .dds textures ONLY when opt.bundle_fonts is explicitly enabled
    //     (by default we only emit modified files for direct overwrite/replace!)
    if (opt.bundle_fonts) {
        fs::path out_fonts_dir = fs::path(opt.out_dir) / L"gfx" / L"fonts";
        fs::path src_fnt_dir = fs::path(opt.fnt_path).parent_path();
        std::set<std::string> targets;
        for (const auto& s : stems_to_bundle) targets.insert(s);
        targets.insert(fnt_stem);

        std::regex page_re(R"(page\s+id=\d+\s+file=\"([^\"]+)\")");
        std::set<std::wstring> copied_set;
        for (const auto& stem : targets) {
            std::wstring fnt_fn = Utf8ToWide(stem + ".fnt");
            fs::path src_fnt;
            if (fs::is_regular_file(src_fnt_dir / fnt_fn, ec)) {
                src_fnt = src_fnt_dir / fnt_fn;
            } else if (!opt.fallback_fonts_dir.empty() && fs::is_regular_file(fs::path(opt.fallback_fonts_dir) / fnt_fn, ec)) {
                src_fnt = fs::path(opt.fallback_fonts_dir) / fnt_fn;
            } else {
                continue;
            }
            fs::create_directories(out_fonts_dir, ec);
            fs::path dst_fnt = out_fonts_dir / fnt_fn;
            // Never overwrite the tabular-digit-fixed .fnt we just wrote!
            bool already_fixed = (rep.fixed_digits_emitted && stem == fnt_stem && fs::is_regular_file(dst_fnt, ec));
            if (!already_fixed && copied_set.insert(dst_fnt.wstring()).second) {
                fs::copy_file(src_fnt, dst_fnt, fs::copy_options::overwrite_existing, ec);
                if (!ec) rep.bundled_font_files++;
            }
            // Parse page id=N file="XXX.dds" inside the .fnt AND also check Paradox implicit <stem>.dds/.tga/.png!
            auto copy_tex = [&](const std::wstring& tex_fn) {
                fs::path src_tex = src_fnt.parent_path() / tex_fn;
                if (fs::is_regular_file(src_tex, ec)) {
                    fs::path dst_tex = out_fonts_dir / tex_fn;
                    if (copied_set.insert(dst_tex.wstring()).second) {
                        fs::copy_file(src_tex, dst_tex, fs::copy_options::overwrite_existing, ec);
                        if (!ec) rep.bundled_font_files++;
                    }
                }
            };
            std::string fnt_raw;
            if (ReadFileBytes(src_fnt.wstring(), fnt_raw)) {
                std::istringstream fss(fnt_raw);
                std::string fln;
                while (std::getline(fss, fln)) {
                    if (fln.rfind("char ", 0) == 0) break; // pages are always in header before chars!
                    std::smatch pm;
                    if (std::regex_search(fln, pm, page_re)) {
                        copy_tex(Utf8ToWide(pm[1].str()));
                    }
                }
            }
            for (const char* ext : {".dds", "_0.dds", ".tga", ".png"}) {
                copy_tex(Utf8ToWide(stem + ext));
            }
        }
        if (rep.bundled_font_files > 0) {
            log << "  [" << CoreTr(L, "字库打包", "フォント同梱", "글꼴 번들") << "] "
                << CoreTr(L, "已自动打包 ", "関連フォントファイル ", "관련 글꼴 파일 ") << rep.bundled_font_files
                << CoreTr(L, " 个配套字库文件 (.fnt + .dds) 到 gfx/fonts/\n",
                             " 個 (.fnt + .dds) を gfx/fonts/ へ同梱しました\n",
                             "개 (.fnt + .dds)를 gfx/fonts/에 번들했습니다\n");
        }
    }

    // 4. Sync .gui
    if (opt.sync_gui && !opt.in_gui_dir.empty() && !opt.gui_from.empty() && !opt.gui_to.empty()) {
        auto gu = SyncGuiFonts(opt.in_gui_dir, (fs::path(opt.out_dir) / L"interface").wstring(),
                               opt.gui_from, opt.gui_to, false);
        rep.gui_files_changed = gu.files_modified;
        rep.gui_replacements = gu.total_replacements;
        log << "  [.gui] " << opt.gui_from << "->" << opt.gui_to
            << " " << CoreTr(L, "修改=", "変更=", "수정=") << gu.files_modified
            << CoreTr(L, "文件 / ", "ファイル / ", "파일 / ") << gu.total_replacements
            << CoreTr(L, "处\n", "箇所\n", "곳\n");
    }

    // 5. Optional deploy to Mod folder
    if (!opt.deploy_dir.empty() && fs::is_directory(fs::path(opt.deploy_dir))) {
        for (const wchar_t* sub : {L"localisation", L"customizable_localization", L"interface", L"gfx"}) {
            fs::path ss = fs::path(opt.out_dir) / sub;
            if (!fs::is_directory(ss)) continue;
            for (const auto& de : fs::recursive_directory_iterator(ss)) {
                if (!de.is_regular_file()) continue;
                fs::path rel = fs::relative(de.path(), fs::path(opt.out_dir), ec);
                fs::path dst = fs::path(opt.deploy_dir) / rel;
                fs::create_directories(dst.parent_path(), ec);
                fs::copy_file(de.path(), dst, fs::copy_options::overwrite_existing, ec);
                if (!ec) rep.deployed_files++;
            }
        }
        log << "  [" << CoreTr(L, "自动覆盖", "自動上書き", "자동 덮어쓰기") << "] "
            << CoreTr(L, "已覆盖 ", "対象フォルダへ ", "대상 폴더로 ") << rep.deployed_files
            << CoreTr(L, " 个修改文件到目标目录\n", " ファイルを上書きしました\n", "개 수정 파일을 덮어썼습니다\n");
    }

    // 5.5 Scan source/deploy mod folders for redundant non-mod4 DXT5 .dds copies of .png-referenced modifier icons
    {
        auto to_lower_ascii = [](std::string s) {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
        };
        std::vector<fs::path> roots;
        auto add_root = [&](const fs::path& p) {
            if (p.empty()) return;
            std::error_code rec;
            if (!fs::is_directory(p / L"interface" / L"localisation" / L"modifiers", rec) || rec) return;
            for (const auto& ex : roots) {
                if (fs::equivalent(ex, p, rec) && !rec) return;
            }
            roots.push_back(p);
        };
        if (!opt.user_yml_src.empty()) {
            fs::path sp(opt.user_yml_src);
            add_root(sp);
            add_root(sp.parent_path());
            add_root(sp.parent_path().parent_path());
        }
        if (!opt.deploy_dir.empty()) add_root(fs::path(opt.deploy_dir));
        if (!opt.fnt_path.empty()) {
            fs::path fp = fs::path(opt.fnt_path).parent_path();
            add_root(fp.parent_path().parent_path());
        }

        std::vector<std::string> bad_dds;
        std::regex png_re(R"(interface/localisation/modifiers/([^"\r\n]+)\.png)", std::regex::icase);
        std::regex dds_re(R"(interface/localisation/modifiers/([^"\r\n]+)\.dds)", std::regex::icase);
        for (const auto& root : roots) {
            std::set<std::string> png_refs, dds_refs;
            std::error_code gec;
            for (const auto& de : fs::directory_iterator(root / L"interface", gec)) {
                if (gec || !de.is_regular_file(gec)) continue;
                std::wstring ext = de.path().extension().wstring();
                std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
                if (ext != L".gfx") continue;
                std::string gtxt;
                if (!ReadFileBytes(de.path().wstring(), gtxt)) continue;
                for (std::sregex_iterator it(gtxt.begin(), gtxt.end(), png_re), end; it != end; ++it)
                    png_refs.insert(to_lower_ascii((*it)[1].str()));
                for (std::sregex_iterator it(gtxt.begin(), gtxt.end(), dds_re), end; it != end; ++it)
                    dds_refs.insert(to_lower_ascii((*it)[1].str()));
            }
            fs::path mdir = root / L"interface" / L"localisation" / L"modifiers";
            for (const auto& de : fs::directory_iterator(mdir, gec)) {
                if (gec || !de.is_regular_file(gec)) continue;
                std::wstring ext = de.path().extension().wstring();
                std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
                if (ext != L".dds") continue;
                std::string stem_lo = to_lower_ascii(de.path().stem().string());
                if (!png_refs.count(stem_lo) || dds_refs.count(stem_lo)) continue;
                fs::path sib_png = de.path();
                sib_png.replace_extension(L".png");
                if (!fs::is_regular_file(sib_png, gec) || gec) continue;
                std::ifstream df(de.path(), std::ios::binary);
                unsigned char hdr[92] = {};
                df.read(reinterpret_cast<char*>(hdr), sizeof(hdr));
                if (df.gcount() < 88 || std::memcmp(hdr, "DDS ", 4) != 0) continue;
                bool is_dxt = (std::memcmp(hdr + 84, "DXT1", 4) == 0 ||
                               std::memcmp(hdr + 84, "DXT3", 4) == 0 ||
                               std::memcmp(hdr + 84, "DXT5", 4) == 0);
                uint32_t w = static_cast<uint32_t>(hdr[16]) |
                             (static_cast<uint32_t>(hdr[17]) << 8) |
                             (static_cast<uint32_t>(hdr[18]) << 16) |
                             (static_cast<uint32_t>(hdr[19]) << 24);
                if (is_dxt && (w % 4 != 0)) {
                    uint32_t rw = ((w + 3) / 4) * 4;
                    bad_dds.push_back(de.path().filename().string() + " (" + std::to_string(w) + "px->" + std::to_string(rw) + "px)");
                }
            }
        }
        if (!bad_dds.empty()) {
            rep.dxt5_dds_warnings = static_cast<int>(bad_dds.size());
            log << "  [" << CoreTr(L, "警告/DXT5贴图", "警告/DXT5画像", "경고/DXT5 텍스처") << "] "
                << CoreTr(L, "检测到 ", "検出: ", "감지됨: ") << bad_dds.size()
                << CoreTr(L, " 个非4倍数宽度的冗余 DXT5 .dds 副本（.gfx 实际指向同名 .png），DirectX 9 会将其宽向上取整导致列渐进偏移（例如 ",
                             " 個の4の倍数でない冗長な DXT5 .dds（.gfx は同名 .png を参照）。DX9 が幅を4px単位に切り上げ列ずれの原因になります（例: ",
                             "개의 4배수 폭이 아닌 중복 DXT5 .dds (.gfx는 동명 .png 참조). DX9가 폭을 4px 단위로 올려 열 밀림을 유발합니다 (예: ");
            for (size_t i = 0; i < bad_dds.size() && i < 3; ++i) {
                if (i > 0) log << ", ";
                log << bad_dds[i];
            }
            log << CoreTr(L, "）。建议删除 interface/localisation/modifiers/ 下这些冗余 .dds，让游戏加载无损 .png！\n",
                          "）。interface/localisation/modifiers/ の冗長な .dds を削除し、無劣化 .png を読み込ませることを推奨します！\n",
                          "). interface/localisation/modifiers/ 의 중복 .dds를 삭제해 무손실 .png를 로드하도록 권장합니다!\n");
        }
    }

    rep.ok = (rep.max_err_px == 0);
    if (!rep.ok) rep.error = CoreTr(L, "对齐校验未达到 0px 误差", "整列検証が 0px 誤差に達しませんでした", "정렬 검증이 0px 오차에 도달하지 못했습니다");
    log << "=== " << (rep.ok ? CoreTr(L, "[PASS] 最大像素误差 = 0px，双字节校验 100% 通过！",
                                         "[PASS] 最大ピクセル誤差 = 0px、2バイト検証 100% 合格！",
                                         "[PASS] 최대 픽셀 오차 = 0px, 2바이트 검증 100% 통과!")
                             : "[FAIL]")
        << " ===\n";
    rep.log = log.str();
    return rep;
}

// ============================================================================
// Pre-Install EU4 Binary Compatibility Scanner (matches mt_tooltip_align.dll)
// ============================================================================
Eu4CompatReport CheckEu4BinaryCompat(const std::wstring& eu4_exe_path) {
    Eu4CompatReport rep;
    std::ifstream f(fs::path(eu4_exe_path), std::ios::binary);
    if (!f.is_open()) return rep;

    IMAGE_DOS_HEADER dos{};
    f.read(reinterpret_cast<char*>(&dos), sizeof(dos));
    if (!f.good() || dos.e_magic != IMAGE_DOS_SIGNATURE) return rep;

    f.seekg(dos.e_lfanew, std::ios::beg);
    uint32_t sig = 0;
    IMAGE_FILE_HEADER fh{};
    f.read(reinterpret_cast<char*>(&sig), sizeof(sig));
    f.read(reinterpret_cast<char*>(&fh), sizeof(fh));
    if (!f.good() || sig != IMAGE_NT_SIGNATURE || fh.Machine != IMAGE_FILE_MACHINE_AMD64) return rep;

    f.seekg(static_cast<std::streamoff>(fh.SizeOfOptionalHeader), std::ios::cur);
    IMAGE_SECTION_HEADER text_sh{};
    bool found_text = false;
    for (WORD i = 0; i < fh.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER sh{};
        f.read(reinterpret_cast<char*>(&sh), sizeof(sh));
        if (!f.good()) return rep;
        if (std::memcmp(sh.Name, ".text", 5) == 0 && sh.Name[5] == '\0') {
            text_sh = sh;
            found_text = true;
            break;
        }
    }
    if (!found_text || text_sh.SizeOfRawData < 64) return rep;

    std::vector<unsigned char> buf(text_sh.SizeOfRawData);
    f.seekg(text_sh.PointerToRawData, std::ios::beg);
    f.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
    if (!f.good()) return rep;
    rep.file_ok = true;

    auto find_unique = [&](const unsigned char* pat, const unsigned char* mask, size_t plen, uint32_t& out_rva) -> bool {
        if (buf.size() < plen) return false;
        size_t limit = buf.size() - plen;
        int hits = 0;
        size_t hit_off = 0;
        unsigned char b0 = pat[0];
        for (size_t i = 0; i <= limit; ++i) {
            if (buf[i] != b0) continue;
            bool ok = true;
            for (size_t k = 1; k < plen; ++k) {
                if (mask[k] && buf[i + k] != pat[k]) { ok = false; break; }
            }
            if (ok) {
                ++hits;
                hit_off = i;
                if (hits > 1) return false;
            }
        }
        if (hits == 1) {
            out_rva = text_sh.VirtualAddress + static_cast<uint32_t>(hit_off);
            return true;
        }
        return false;
    };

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

    rep.get_req_ok = find_unique(kSigGetReq, kMaskGetReq, sizeof(kSigGetReq), rep.get_req_rva);
    rep.render_ok  = find_unique(kSigRender, kMaskRender, sizeof(kSigRender), rep.render_rva);
    return rep;
}

} // namespace mt_core
