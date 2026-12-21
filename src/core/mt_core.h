#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mt_core {

enum class UiLang {
    Zh = 0,
    Ja = 1,
    Ko = 2,
};

struct FontMetrics {
    std::wstring path;
    std::unordered_map<uint32_t, int> adv;
    std::unordered_map<uint32_t, int> width;
    std::map<std::pair<uint32_t, uint32_t>, int> kern;
    std::unordered_map<std::string, int> sprite_w;

    int digits[10] = {};
    bool digits_tabular = false;
    int d = 7;
    int sp = 4;
    int dot = 4;
    int minus = 5;
    int colon = 4;
    int pct = 12;
    int cjk = 14;
    bool has_hanzi = false;
    bool has_kana = false;
    bool has_hangul = false;

    bool LoadFromFile(const std::wstring& fnt_path, std::string& err, UiLang lang = UiLang::Zh);
    int GvWidth(int int_digits, int dec_digits, bool is_signed = true) const;
    int MeasureUtf8(const std::string& utf8_str) const;
};

// EU4 double-byte codec (UTF-8 <-> EU4 CP1252-escaped UTF-8)
std::string EncodeEu4Utf8(const std::string& utf8_text);
std::string DecodeEu4Utf8(const std::string& eu4_utf8_text);
bool HasEu4EscapeBytes(const std::string& utf8_text);

// Valid M&T spacer/border builders
std::string MakeSpacer(int px);
std::string MakeHBar(int px);

// Font .fnt rewriting (zero .dds changes)
struct FntRewriteStats {
    int changed_glyphs = 0;
    int removed_kernings = 0;
    int overlap_warnings = 0;
    int target_digit = 7;
    int target_minus = 5;
    int target_cjk = 14;
};
bool NormalizeFntToContract(const std::wstring& in_fnt, const std::wstring& out_fnt,
                            int cjk_advance, FntRewriteStats& stats, std::string& err,
                            UiLang lang = UiLang::Zh);
bool FixFntTabularDigits(const std::wstring& in_fnt, const std::wstring& out_fnt,
                         FntRewriteStats& stats, std::string& err,
                         UiLang lang = UiLang::Zh);
bool OptimizeFntSmart(const std::wstring& in_fnt, const std::wstring& out_fnt,
                      FntRewriteStats& stats, std::string& err,
                      UiLang lang = UiLang::Zh);

// Full Mod Generation (all 4 tables + optional ValuePad + optional fixed .fnt + optional .gfx + optional .gui)
struct GenerateOptions {
    std::wstring fnt_path;
    std::wstring out_dir;
    // Source decoded UTF-8 templates (loaded from local disk or embedded RCDATA)
    std::string tpl_sys_trade;
    std::string tpl_disp_trade;
    std::string tpl_sys_pop;
    std::string tpl_sys_prp;
    std::string tpl_prov_view;
    std::string tpl_sys_prod;
    // Source .gfx templates
    std::string tpl_core_gfx;
    std::string tpl_chatfonts_gfx;

    bool auto_fix_digits = true;
    bool smart_optimize_fnt = true;        // always emit overlap-free optimized gfx/fonts/<name>.fnt
    bool emit_table_ymls = false;          // false = universal patch only (no built-in Chinese .yml / decoded/ output)
    std::wstring user_yml_src;             // optional: user's own .yml file or localisation/ folder (any language, auto-aligned!)
    bool sync_gfx = true;
    std::string gfx_scope = "full_family"; // "full_family" | "tooltip_and_ui" | "tooltip_only"
    bool bundle_fonts = false;             // optional: copy untouched .fnt + .dds atlas files into out_dir/gfx/fonts/
    std::wstring fallback_fonts_dir;       // optional fallback gfx/fonts dir (e.g. exe_dir/gfx/fonts)
    bool sync_gui = false;
    std::wstring in_gui_dir;
    std::string gui_from;
    std::string gui_to;
    std::wstring deploy_dir; // optional auto-copy destination
    UiLang lang = UiLang::Zh;
};

struct GenerateReport {
    bool ok = false;
    int max_err_px = 0;
    bool fixed_digits_emitted = false;
    bool valuepad_emitted = false;
    bool table_ymls_emitted = false;
    int user_ymls_scanned = 0;
    int user_ymls_aligned = 0;
    int out_digit_px = 7;
    int out_cjk_px = 14;
    int gfx_changes = 0;
    int bundled_font_files = 0;
    int gui_files_changed = 0;
    int gui_replacements = 0;
    int deployed_files = 0;
    int dxt5_dds_warnings = 0;
    std::string log;
    std::string error;
};

GenerateReport GenerateAlignedMod(const GenerateOptions& opt);

// Standalone .gfx / .gui helpers
struct GfxSyncResult {
    int total_changed = 0;
    std::vector<std::pair<std::string, int>> per_file;
    std::vector<std::string> referenced_font_stems; // unique stems (e.g. "zh-hans-14", "zh-hans-18") in output .gfx
};
GfxSyncResult SyncGfxFromStrings(const std::string& core_gfx_in, const std::string& chat_gfx_in,
                                 const std::wstring& out_interface_dir,
                                 const std::string& tooltip_font_rel,
                                 const std::string& scope,
                                 const std::wstring& fnt_dir);

std::vector<std::pair<std::string, int>> ScanGuiFonts(const std::wstring& gui_dir);
struct GuiSyncResult {
    int files_modified = 0;
    int total_replacements = 0;
};
GuiSyncResult SyncGuiFonts(const std::wstring& in_gui_dir, const std::wstring& out_gui_dir,
                           const std::string& from_font, const std::string& to_font,
                           bool backup_inplace);

// Pre-install binary compatibility check for mt_tooltip_align.dll (Steam / GOG / Epic 1.37 x64)
struct Eu4CompatReport {
    bool file_ok = false;
    bool get_req_ok = false;
    bool render_ok = false;
    uint32_t get_req_rva = 0;
    uint32_t render_rva = 0;
    bool Compatible() const { return file_ok && get_req_ok && render_ok; }
};
Eu4CompatReport CheckEu4BinaryCompat(const std::wstring& eu4_exe_path);

// UTF-8 / UTF-16 helpers
std::wstring Utf8ToWide(const std::string& s);
std::string WideToUtf8(const std::wstring& w);
bool ReadFileBytes(const std::wstring& path, std::string& out);
bool WriteFileBytes(const std::wstring& path, const std::string& data);

} // namespace mt_core
