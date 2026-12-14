#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace mt_align {

struct AlignConfig {
    bool enabled = true;
    bool align_trade_tables = true;
    bool align_pop_panels = true;
    bool align_space_tables = true;
    bool log_only = false;
    bool debug_log = false;
};

// Abstract font metrics callback so the engine works identically both:
//  - at runtime inside EU4 (reading live CBitmapFont* memory directly), and
//  - in standalone unit tests (reading real .fnt files).
struct IFontMetrics {
    virtual ~IFontMetrics() = default;
    // Returns pixel xadvance (already scaled if needed) for Unicode/CP1252 codepoint (0..65535)
    virtual int GetCharAdvance(uint16_t cp) const = 0;
};

// EU4 double-byte helpers (CP1252 + 0x10..0x13 escape decoding, matching EU4dll c_bitmap_font_asm.asm)
int MeasureEncodedRange(const std::string& s, size_t begin, size_t end, const IFontMetrics& fm);
int GetSpriteWidth(const std::string& name);
std::string MakeSpacer(int px);
std::string MakeHBar(int px);

// Rewrites an EU4-encoded tooltip string in-place into `out`.
// Returns true if any table/panel alignment modification was performed.
bool RewriteTooltipText(const std::string& in, const IFontMetrics& fm, const AlignConfig& cfg, std::string& out);

} // namespace mt_align
