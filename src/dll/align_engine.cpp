#include "align_engine.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

namespace mt_align {

namespace {

const unsigned char ESCAPE_1 = 0x10;
const unsigned char ESCAPE_2 = 0x11;
const unsigned char ESCAPE_3 = 0x12;
const unsigned char ESCAPE_4 = 0x13;

// Paradox color code byte in CP1252 is 0xA7 ('§'), sprite delimiter is 0xA3 ('£').
const unsigned char BYTE_SECTION = 0xA7;
const unsigned char BYTE_POUND = 0xA3;

const std::unordered_map<std::string, int>& KnownSpriteWidths() {
    static const std::unordered_map<std::string, int> kMap = {
        {"tbl_V", 6}, {"tbl_CTL", 12}, {"tbl_CTR", 12}, {"tbl_TT", 6},
        {"tbl_TL", 6}, {"tbl_TR", 6}, {"tbl_M", 6}, {"tbl_CBL", 12},
        {"tbl_CBR", 12}, {"tbl_TB", 6},
        {"tbl_H1", 1}, {"tbl_H2", 2}, {"tbl_H3", 3}, {"tbl_H4", 4}, {"tbl_H5", 5},
        {"tbl_H10", 10}, {"tbl_H20", 20}, {"tbl_H40", 40}, {"tbl_H80", 80},
        {"tbl_H160", 160}, {"tbl_H320", 320},
        {"tbl_H1_S", 1}, {"tbl_H2_S", 2}, {"tbl_H3_S", 3}, {"tbl_H4_S", 4}, {"tbl_H5_S", 5},
        {"tbl_H10_S", 10}, {"tbl_H20_S", 20}, {"tbl_H40_S", 40}, {"tbl_H80_S", 80},
        {"tbl_H160_S", 160}, {"tbl_H320_S", 320},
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
        {"mod_infra_rural", 88}, {"mod_infra_city", 88}, {"mod_infra_sea", 88},
        {"mod_sub_total", 88}, {"mod_sub_resources", 88}, {"mod_sub_districts", 88},
    };
    return kMap;
}

bool ParseSpacerPx(const std::string& name, int& out_px) {
    if (name.size() < 3 || name.compare(name.size() - 2, 2, "px") != 0) return false;
    int v = 0;
    for (size_t i = 0; i + 2 < name.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(name[i]))) return false;
        v = v * 10 + (name[i] - '0');
    }
    if ((v >= 1 && v <= 50) || v == 80) {
        out_px = v;
        return true;
    }
    return false;
}

std::string MakeSprite(const std::string& name) {
    std::string r;
    r.reserve(name.size() + 2);
    r.push_back(static_cast<char>(BYTE_POUND));
    r.append(name);
    r.push_back(static_cast<char>(BYTE_POUND));
    return r;
}

bool IsSpacerAt(const std::string& s, size_t pos, size_t& end_pos) {
    if (pos >= s.size() || static_cast<unsigned char>(s[pos]) != BYTE_POUND) return false;
    size_t j = s.find(static_cast<char>(BYTE_POUND), pos + 1);
    if (j == std::string::npos) return false;
    int px = 0;
    if (ParseSpacerPx(s.substr(pos + 1, j - pos - 1), px)) {
        end_pos = j + 1;
        return true;
    }
    return false;
}

// Trim leading/trailing ASCII spaces and £Npx£ spacers while preserving §color codes at boundaries.
void StripOuterPaddingPreserveColors(const std::string& cell, std::string& lead_colors,
                                     std::string& core, std::string& trail_colors) {
    lead_colors.clear();
    trail_colors.clear();
    size_t i = 0;
    size_t n = cell.size();
    while (i < n) {
        unsigned char c = static_cast<unsigned char>(cell[i]);
        if (c == ' ' || c == '\t' || c == 0xA0) {
            ++i;
            continue;
        }
        size_t sp_end = 0;
        if (IsSpacerAt(cell, i, sp_end)) {
            i = sp_end;
            continue;
        }
        if (c == BYTE_SECTION && i + 1 < n) {
            lead_colors.append(cell, i, 2);
            i += 2;
            continue;
        }
        break;
    }
    size_t j = n;
    while (j > i) {
        unsigned char c = static_cast<unsigned char>(cell[j - 1]);
        if (c == ' ' || c == '\t' || c == 0xA0) {
            --j;
            continue;
        }
        if (c == BYTE_POUND && j >= i + 5) {
            size_t prev_p = cell.rfind(static_cast<char>(BYTE_POUND), j - 2);
            if (prev_p != std::string::npos && prev_p >= i) {
                int px = 0;
                if (ParseSpacerPx(cell.substr(prev_p + 1, j - 1 - (prev_p + 1)), px)) {
                    j = prev_p;
                    continue;
                }
            }
        }
        if (j >= i + 2 && static_cast<unsigned char>(cell[j - 2]) == BYTE_SECTION) {
            trail_colors.insert(0, cell, j - 2, 2);
            j -= 2;
            continue;
        }
        break;
    }
    core = cell.substr(i, j - i);
}

bool LooksLikeNumber(const std::string& core) {
    if (core.empty()) return false;
    size_t i = 0;
    bool has_digit = false;
    while (i < core.size()) {
        unsigned char c = static_cast<unsigned char>(core[i]);
        if (c == BYTE_SECTION && i + 1 < core.size()) {
            i += 2;
            continue;
        }
        if (std::isdigit(c)) {
            has_digit = true;
            ++i;
            continue;
        }
        if (c == '-' || c == '+' || c == '.' || c == '%' || c == ',') {
            ++i;
            continue;
        }
        return false;
    }
    return has_digit;
}

std::vector<std::string> SplitLines(const std::string& s) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (true) {
        size_t pos = s.find('\n', start);
        if (pos == std::string::npos) {
            lines.push_back(s.substr(start));
            break;
        }
        lines.push_back(s.substr(start, pos - start));
        start = pos + 1;
    }
    return lines;
}

std::string JoinLines(const std::vector<std::string>& lines) {
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) out.push_back('\n');
        out.append(lines[i]);
    }
    return out;
}

// ============================================================================
// Engine 1: Generic £tbl_V£ Table Aligner (works on Trade table, Detail boxes, etc.)
// ============================================================================
struct BorderSpec {
    size_t line_idx;
    std::string prefix;
    std::string suffix;
    std::string left_corner;
    std::string mid_junc;
    std::string right_corner;
    bool outer_12px; // true for CTL/CTR/CBL/CBR (12px vs 6px tbl_V)
    std::vector<int> col_widths;
};

bool ParseBorderLine(const std::string& line, BorderSpec& spec) {
    static const char* kCorners[][3] = {
        {"tbl_CTL", "tbl_TT", "tbl_CTR"},
        {"tbl_TL",  "tbl_M",  "tbl_TR"},
        {"tbl_CBL", "tbl_TB", "tbl_CBR"},
    };
    for (int t = 0; t < 3; ++t) {
        std::string lc = MakeSprite(kCorners[t][0]);
        std::string rc = MakeSprite(kCorners[t][2]);
        size_t p1 = line.find(lc);
        size_t p2 = (p1 != std::string::npos) ? line.find(rc, p1 + lc.size()) : std::string::npos;
        if (p1 == std::string::npos || p2 == std::string::npos) continue;

        spec.prefix = line.substr(0, p1);
        spec.suffix = line.substr(p2 + rc.size());
        spec.left_corner = kCorners[t][0];
        spec.mid_junc = kCorners[t][1];
        spec.right_corner = kCorners[t][2];
        spec.outer_12px = (t == 0 || t == 2);
        spec.col_widths.clear();

        std::string inner = line.substr(p1 + lc.size(), p2 - (p1 + lc.size()));
        std::string mj = MakeSprite(spec.mid_junc);
        size_t pos = 0;
        while (true) {
            size_t nxt = inner.find(mj, pos);
            std::string seg = (nxt == std::string::npos) ? inner.substr(pos) : inner.substr(pos, nxt - pos);
            int w = 0;
            // Sum £tbl_H*£ sprite widths
            size_t k = 0;
            while (k < seg.size()) {
                if (static_cast<unsigned char>(seg[k]) == BYTE_POUND) {
                    size_t e = seg.find(static_cast<char>(BYTE_POUND), k + 1);
                    if (e != std::string::npos) {
                        w += GetSpriteWidth(seg.substr(k + 1, e - k - 1));
                        k = e + 1;
                        continue;
                    }
                }
                ++k;
            }
            spec.col_widths.push_back(w);
            if (nxt == std::string::npos) break;
            pos = nxt + mj.size();
        }
        // Convert effective column widths to tbl_V-to-tbl_V inner widths
        if (spec.outer_12px && !spec.col_widths.empty()) {
            if (spec.col_widths.size() == 1) {
                spec.col_widths[0] += 12; // 12+12 vs 6+6
            } else {
                spec.col_widths.front() += 6;
                spec.col_widths.back() += 6;
            }
        }
        return true;
    }
    return false;
}

bool AlignTblVTables(std::vector<std::string>& lines, const IFontMetrics& fm, std::vector<bool>& handled) {
    const std::string tbl_v = MakeSprite("tbl_V");
    bool modified = false;

    // Group contiguous blocks of table lines (borders + £tbl_V£ rows)
    size_t i = 0;
    while (i < lines.size()) {
        BorderSpec bs;
        bool is_b = ParseBorderLine(lines[i], bs);
        bool is_r = (lines[i].find(tbl_v) != std::string::npos);
        if (!is_b && !is_r) {
            ++i;
            continue;
        }
        // Collect a contiguous table block
        size_t blk_start = i;
        std::vector<BorderSpec> borders;
        std::vector<size_t> row_idxs;
        while (i < lines.size()) {
            BorderSpec btmp;
            if (ParseBorderLine(lines[i], btmp)) {
                btmp.line_idx = i;
                borders.push_back(btmp);
                handled[i] = true;
                ++i;
            } else if (lines[i].find(tbl_v) != std::string::npos) {
                row_idxs.push_back(i);
                handled[i] = true;
                ++i;
            } else {
                break;
            }
        }
        (void)blk_start;
        if (row_idxs.empty()) continue;

        // Parse each £tbl_V£ row into cells
        struct RowCells {
            size_t line_idx;
            std::string prefix;
            std::string suffix;
            std::vector<std::string> lead_c, core, trail_c;
            std::vector<int> core_w;
            std::vector<bool> is_num;
        };
        std::vector<RowCells> parsed_rows;
        size_t expected_cols = 0;
        for (size_t ri : row_idxs) {
            const std::string& ln = lines[ri];
            std::vector<size_t> vpos;
            size_t p = 0;
            while ((p = ln.find(tbl_v, p)) != std::string::npos) {
                vpos.push_back(p);
                p += tbl_v.size();
            }
            if (vpos.size() < 2) continue;
            RowCells rc;
            rc.line_idx = ri;
            rc.prefix = ln.substr(0, vpos.front());
            rc.suffix = ln.substr(vpos.back() + tbl_v.size());
            size_t ncols = vpos.size() - 1;
            if (expected_cols == 0) expected_cols = ncols;
            if (ncols != expected_cols) continue;

            for (size_t c = 0; c < ncols; ++c) {
                std::string raw = ln.substr(vpos[c] + tbl_v.size(), vpos[c + 1] - (vpos[c] + tbl_v.size()));
                std::string lc, core, tc;
                StripOuterPaddingPreserveColors(raw, lc, core, tc);
                int w = MeasureEncodedRange(core, 0, core.size(), fm);
                rc.lead_c.push_back(lc);
                rc.core.push_back(core);
                rc.trail_c.push_back(tc);
                rc.core_w.push_back(w);
                rc.is_num.push_back(LooksLikeNumber(core));
            }
            parsed_rows.push_back(std::move(rc));
        }
        if (parsed_rows.empty() || expected_cols == 0) continue;

        // Determine target column widths: start from border widths (if matching col count), then ensure >= max content + padding
        std::vector<int> col_w(expected_cols, 0);
        for (const auto& b : borders) {
            if (b.col_widths.size() == expected_cols) {
                for (size_t c = 0; c < expected_cols; ++c) {
                    col_w[c] = std::max(col_w[c], b.col_widths[c]);
                }
            }
        }
        for (const auto& rc : parsed_rows) {
            for (size_t c = 0; c < expected_cols; ++c) {
                int min_need = rc.core_w[c] + (rc.is_num[c] ? 10 : 8);
                col_w[c] = std::max(col_w[c], min_need);
            }
        }

        // Normalize leading indent across borders and rows (use pixel spacer equal to first row's measured prefix)
        int indent_px = MeasureEncodedRange(parsed_rows[0].prefix, 0, parsed_rows[0].prefix.size(), fm);
        std::string norm_indent = MakeSpacer(indent_px);

        // Rewrite all £tbl_V£ rows with exact live font pixel widths
        for (size_t r_idx = 0; r_idx < parsed_rows.size(); ++r_idx) {
            const auto& rc = parsed_rows[r_idx];
            bool is_header_row = (expected_cols > 1 && r_idx == 0 && !borders.empty() && borders[0].line_idx < rc.line_idx);
            std::string rebuilt = norm_indent;
            for (size_t c = 0; c < expected_cols; ++c) {
                rebuilt += tbl_v;
                int slack = col_w[c] - rc.core_w[c];
                if (slack < 0) slack = 0;
                int lpad = 0, rpad = 0;
                if (expected_cols == 1) {
                    // Single-column framed box (e.g., Disp-Trade 3-line box): left-aligned
                    lpad = 0;
                    rpad = slack;
                } else if (rc.is_num[c]) {
                    // Right-align numeric cell with clean right margin
                    rpad = std::min(10, slack);
                    lpad = slack - rpad;
                } else if (is_header_row && c > 0) {
                    // Center column headers
                    lpad = slack / 2;
                    rpad = slack - lpad;
                } else {
                    // Left-align label column with 4px left margin
                    lpad = std::min(4, slack);
                    rpad = slack - lpad;
                }
                rebuilt += MakeSpacer(lpad);
                rebuilt += rc.lead_c[c];
                rebuilt += rc.core[c];
                rebuilt += rc.trail_c[c];
                rebuilt += MakeSpacer(rpad);
            }
            rebuilt += tbl_v;
            rebuilt += rc.suffix;
            if (lines[rc.line_idx] != rebuilt) {
                lines[rc.line_idx] = std::move(rebuilt);
                modified = true;
            }
        }

        // Rewrite matching borders so horizontal bars match col_w to 0px!
        for (const auto& b : borders) {
            if (b.col_widths.size() != expected_cols) continue;
            std::string rebuilt = norm_indent + MakeSprite(b.left_corner);
            for (size_t c = 0; c < expected_cols; ++c) {
                if (c > 0) rebuilt += MakeSprite(b.mid_junc);
                int hw = col_w[c];
                if (b.outer_12px) {
                    if (expected_cols == 1) hw -= 12;
                    else {
                        if (c == 0) hw -= 6;
                        if (c + 1 == expected_cols) hw -= 6;
                    }
                }
                if (hw < 0) hw = 0;
                rebuilt += MakeHBar(hw);
            }
            rebuilt += MakeSprite(b.right_corner) + b.suffix;
            if (lines[b.line_idx] != rebuilt) {
                lines[b.line_idx] = std::move(rebuilt);
                modified = true;
            }
        }
    }
    return modified;
}

// ============================================================================
// Engine 2: Generic Population Hover Panel Aligner (portrait-anchored columns)
// ============================================================================
struct NumToken {
    size_t start;
    size_t end;
    std::string lead_colors;
    std::string text;
    std::string trail_colors;
    int width;
};

bool AlignPopPanels(std::vector<std::string>& lines, const IFontMetrics& fm, std::vector<bool>& handled) {
    // Find portrait header line containing £mod_pop_SF£ / £mod_pop_RE£ / £mod_pop_BG£
    static const char* kPortraits[] = {
        "mod_pop_SF", "mod_pop_RE", "mod_pop_TR", "mod_pop_BG", "mod_pop_NO", "mod_pop_CL"
    };
    int hdr_idx = -1;
    std::vector<int> col_right_x; // right-aligned number target X for each portrait column
    constexpr int kPortraitRightInset = 4; // gold divider bar sits at x=59..60 in 61px portrait; 57 leaves clean 2px margin
    int bg_left_x = -1;
    int cl_right_x = -1;

    for (size_t li = 0; li < lines.size(); ++li) {
        if (lines[li].find("mod_pop_") == std::string::npos) continue;
        // Measure exact x of every portrait in this header line!
        const std::string& h = lines[li];
        int x = 0;
        size_t i = 0;
        std::vector<int> found_r;
        int cur_bg_l = -1, cur_cl_r = -1;
        while (i < h.size()) {
            unsigned char c = static_cast<unsigned char>(h[i]);
            if (c == BYTE_SECTION && i + 1 < h.size()) {
                i += 2;
                continue;
            }
            if (c == BYTE_POUND) {
                size_t j = h.find(static_cast<char>(BYTE_POUND), i + 1);
                if (j != std::string::npos) {
                    std::string sp = h.substr(i + 1, j - i - 1);
                    int sw = GetSpriteWidth(sp);
                    int sp_start = x;
                    x += sw;
                    for (const char* pn : kPortraits) {
                        if (sp == pn) {
                            found_r.push_back(x - kPortraitRightInset);
                            if (sp == "mod_pop_BG") cur_bg_l = sp_start;
                            if (sp == "mod_pop_CL") cur_cl_r = x;
                            break;
                        }
                    }
                    i = j + 1;
                    continue;
                }
            }
            x += MeasureEncodedRange(h, i, i + 1, fm);
            ++i;
        }
        if (!found_r.empty()) {
            hdr_idx = static_cast<int>(li);
            col_right_x = std::move(found_r);
            bg_left_x = cur_bg_l;
            cl_right_x = cur_cl_r;
            break;
        }
    }
    if (hdr_idx < 0 || col_right_x.empty()) return false;
    handled[static_cast<size_t>(hdr_idx)] = true;

    bool modified = false;
    const size_t ncols = col_right_x.size();

    // Pre-scan all data lines to check if any number is wider than current portrait pitch (e.g., huge font or 27001.0% overflow!).
    // If so, dynamically widen the portrait header spacing so every column still aligns with 0px error and zero overlap!
    int cur_pitch = (ncols >= 2) ? (col_right_x[1] - col_right_x[0]) : 66;
    int max_tok_w = 0;
    for (size_t li = static_cast<size_t>(hdr_idx) + 1; li < lines.size(); ++li) {
        const std::string& ln = lines[li];
        size_t i = 0;
        while (i < ln.size()) {
            unsigned char c = static_cast<unsigned char>(ln[i]);
            if (c == BYTE_SECTION && i + 1 < ln.size()) { i += 2; continue; }
            if ((c == ESCAPE_1 || c == ESCAPE_2 || c == ESCAPE_3 || c == ESCAPE_4) && i + 2 < ln.size()) { i += 3; continue; }
            if (c == BYTE_POUND) {
                size_t j = ln.find(static_cast<char>(BYTE_POUND), i + 1);
                if (j != std::string::npos) { i = j + 1; continue; }
            }
            bool start_num = std::isdigit(c) ||
                ((c == '-' || c == '+') && i + 1 < ln.size() && std::isdigit(static_cast<unsigned char>(ln[i + 1])));
            if (start_num) {
                size_t s0 = i;
                if (c == '-' || c == '+') ++i;
                while (i < ln.size() && std::isdigit(static_cast<unsigned char>(ln[i]))) ++i;
                if (i < ln.size() && ln[i] == '.' && i + 1 < ln.size() && std::isdigit(static_cast<unsigned char>(ln[i + 1]))) {
                    ++i;
                    while (i < ln.size() && std::isdigit(static_cast<unsigned char>(ln[i]))) ++i;
                    if (i < ln.size() && ln[i] == '%') ++i;
                    int tw = MeasureEncodedRange(ln, s0, i, fm);
                    if (tw > max_tok_w) max_tok_w = tw;
                    continue;
                }
            }
            ++i;
        }
    }
    if (ncols >= 2 && max_tok_w + 4 > cur_pitch) {
        int new_gap = (max_tok_w + 4) - 61;
        if (new_gap < 5) new_gap = 5;
        int new_pitch = 61 + new_gap;
        // Rebuild portrait header line with widened gap
        const std::string& h = lines[static_cast<size_t>(hdr_idx)];
        // Find first portrait sprite start
        size_t first_p = h.find("mod_pop_");
        if (first_p != std::string::npos && first_p > 0) {
            int lead_px = MeasureEncodedRange(h, 0, first_p - 1, fm);
            // Collect portrait sprite names in order
            std::vector<std::string> pnames;
            size_t pos = first_p - 1;
            while (pos < h.size()) {
                if (static_cast<unsigned char>(h[pos]) == BYTE_POUND) {
                    size_t j = h.find(static_cast<char>(BYTE_POUND), pos + 1);
                    if (j != std::string::npos) {
                        std::string sp = h.substr(pos + 1, j - pos - 1);
                        for (const char* pn : kPortraits) {
                            if (sp == pn) { pnames.push_back(sp); break; }
                        }
                        pos = j + 1;
                        continue;
                    }
                }
                ++pos;
            }
            if (pnames.size() == ncols) {
                std::string new_hdr = MakeSpacer(lead_px);
                col_right_x.clear();
                bg_left_x = -1;
                cl_right_x = -1;
                int x = lead_px;
                for (size_t c = 0; c < ncols; ++c) {
                    if (c > 0) {
                        new_hdr += MakeSpacer(new_gap);
                        x += new_gap;
                    }
                    int sp_start = x;
                    new_hdr += MakeSprite(pnames[c]);
                    x += 61;
                    col_right_x.push_back(x - kPortraitRightInset);
                    if (pnames[c] == "mod_pop_BG") bg_left_x = sp_start;
                    if (pnames[c] == "mod_pop_CL") cl_right_x = x;
                }
                lines[static_cast<size_t>(hdr_idx)] = std::move(new_hdr);
                modified = true;
            }
        }
        (void)new_pitch;
    }

    // Dynamically realign standalone £mod_pop_eliteBG£ backdrop lines to the actual Burghers..Clergy span
    // (fixes offset when font space != 4px shifts the 22-space header or when the header is widened!)
    if (bg_left_x >= 0 && cl_right_x > bg_left_x) {
        const std::string elite_tok = MakeSprite("mod_pop_eliteBG");
        int eff_pitch = (ncols >= 2) ? (col_right_x[1] - col_right_x[0]) : 66;
        int eff_gap = (eff_pitch > 61) ? (eff_pitch - 61) : 5;
        int span_left = (bg_left_x > eff_gap) ? (bg_left_x - eff_gap) : 0;
        int elite_w = GetSpriteWidth("mod_pop_eliteBG"); // 195px
        int elite_x = (span_left + cl_right_x - elite_w) / 2;
        if (elite_x < 0) elite_x = 0;
        for (size_t li = static_cast<size_t>(hdr_idx) + 1; li < lines.size(); ++li) {
            size_t ep = lines[li].find(elite_tok);
            if (ep == std::string::npos) continue;
            std::string trail = lines[li].substr(ep + elite_tok.size());
            std::string rebuilt = MakeSpacer(elite_x) + elite_tok + trail;
            if (rebuilt != lines[li]) {
                lines[li] = std::move(rebuilt);
                modified = true;
            }
            handled[li] = true;
        }
    }

    // Align every numeric data line after hdr_idx
    for (size_t li = static_cast<size_t>(hdr_idx) + 1; li < lines.size(); ++li) {
        const std::string& ln = lines[li];
        if (ln.empty()) continue;

        // Find numeric tokens (-?\d+\.\d+%?) while skipping £sprite£ and §X
        std::vector<NumToken> toks;
        size_t i = 0;
        while (i < ln.size()) {
            unsigned char c = static_cast<unsigned char>(ln[i]);
            if (c == BYTE_SECTION && i + 1 < ln.size()) { i += 2; continue; }
            if ((c == ESCAPE_1 || c == ESCAPE_2 || c == ESCAPE_3 || c == ESCAPE_4) && i + 2 < ln.size()) { i += 3; continue; }
            if (c == BYTE_POUND) {
                size_t j = ln.find(static_cast<char>(BYTE_POUND), i + 1);
                if (j != std::string::npos) { i = j + 1; continue; }
            }
            // Start of a number?
            bool start_num = std::isdigit(c) ||
                ((c == '-' || c == '+') && i + 1 < ln.size() && std::isdigit(static_cast<unsigned char>(ln[i + 1])));
            if (start_num) {
                size_t s0 = i;
                if (c == '-' || c == '+') ++i;
                while (i < ln.size() && std::isdigit(static_cast<unsigned char>(ln[i]))) ++i;
                bool has_dot = false;
                if (i < ln.size() && ln[i] == '.' && i + 1 < ln.size() && std::isdigit(static_cast<unsigned char>(ln[i + 1]))) {
                    has_dot = true;
                    ++i;
                    while (i < ln.size() && std::isdigit(static_cast<unsigned char>(ln[i]))) ++i;
                }
                if (has_dot) {
                    if (i < ln.size() && ln[i] == '%') ++i;
                    NumToken nt;
                    nt.start = s0;
                    nt.end = i;
                    nt.text = ln.substr(s0, i - s0);
                    nt.width = MeasureEncodedRange(nt.text, 0, nt.text.size(), fm);
                    toks.push_back(std::move(nt));
                    continue;
                }
            }
            ++i;
        }
        if (toks.empty() || toks.size() > ncols) continue;

        // Extract label prefix before first number (strip trailing spaces/spacers, keep colors)
        std::string raw_pre = ln.substr(0, toks[0].start);
        std::string pre_trail_colors;
        size_t pre_end = raw_pre.size();
        while (pre_end > 0) {
            unsigned char c = static_cast<unsigned char>(raw_pre[pre_end - 1]);
            if (c == ' ' || c == 0xA0) { --pre_end; continue; }
            if (c == BYTE_POUND && pre_end >= 5) {
                size_t pp = raw_pre.rfind(static_cast<char>(BYTE_POUND), pre_end - 2);
                if (pp != std::string::npos) {
                    int px = 0;
                    if (ParseSpacerPx(raw_pre.substr(pp + 1, pre_end - 1 - (pp + 1)), px)) {
                        pre_end = pp;
                        continue;
                    }
                }
            }
            if (pre_end >= 2 && static_cast<unsigned char>(raw_pre[pre_end - 2]) == BYTE_SECTION) {
                pre_trail_colors.insert(0, raw_pre, pre_end - 2, 2);
                pre_end -= 2;
                continue;
            }
            break;
        }
        std::string label_part = raw_pre.substr(0, pre_end);
        int cur_x = MeasureEncodedRange(label_part, 0, label_part.size(), fm);

        // Extract color codes sitting between consecutive numbers (discarding old spaces/spacers)
        std::vector<std::string> between_colors(toks.size());
        between_colors[0] = pre_trail_colors;
        for (size_t t = 1; t < toks.size(); ++t) {
            std::string gap = ln.substr(toks[t - 1].end, toks[t].start - toks[t - 1].end);
            for (size_t g = 0; g + 1 < gap.size(); ++g) {
                if (static_cast<unsigned char>(gap[g]) == BYTE_SECTION) {
                    between_colors[t].append(gap, g, 2);
                    ++g;
                }
            }
        }

        // Map tokens to portrait column indices:
        //  - Full row (toks.size() == ncols): 0..ncols-1
        //  - Partial row (e.g., Ideal=3 cols at 1,2,3; Corruption=3 cols at 3,4,5; Freedom=1 col at 0):
        //    pick the nearest starting column based on the original x of toks[0]!
        size_t start_col = 0;
        if (toks.size() < ncols) {
            int orig_r0 = MeasureEncodedRange(ln, 0, toks[0].end, fm);
            int best_dist = 1000000;
            for (size_t c = 0; c + toks.size() <= ncols; ++c) {
                int d = std::abs(col_right_x[c] - orig_r0);
                if (d < best_dist) {
                    best_dist = d;
                    start_col = c;
                }
            }
        }

        // Rebuild line with exact pixel spacers (even if a 5-digit overflow happens, clamp gap >= 2px and re-sync on next column!)
        std::string rebuilt = label_part;
        for (size_t t = 0; t < toks.size(); ++t) {
            int target_r = col_right_x[start_col + t];
            int pad = target_r - toks[t].width - cur_x;
            if (pad < 2) pad = 2; // never overlap previous number!
            rebuilt += MakeSpacer(pad);
            rebuilt += between_colors[t];
            rebuilt += toks[t].text;
            cur_x += pad + toks[t].width;
        }
        // Preserve suffix after last number (unit sprites like £mod_pop_thousands_small£, color resets §!)
        rebuilt += ln.substr(toks.back().end);
        handled[li] = true;
        if (lines[li] != rebuilt) {
            lines[li] = std::move(rebuilt);
            modified = true;
        }
    }
    return modified;
}

// ============================================================================
// Engine 3: Universal Space / Spacer 2-Column Panel Aligner
// Handles 000_Province_View tax/estate/pop tooltips, SYS-prov Disp_Tax0 /
// Bureaucrats_Disp, SYS-Disp_Prod, Disp_Trade1~3, Disp_Pop2~3, etc.!
// ============================================================================
struct TwoColRow {
    size_t line_idx;
    std::string left_norm;   // normalized leading indent + left label
    std::string right_part;  // right column text (trimmed of outer leading spaces)
    int left_w;
    int orig_col_x;
    bool had_wide_gap;
};

bool IsDividerOrBlank(const std::string& ln) {
    size_t i = 0;
    while (i < ln.size() && (ln[i] == ' ' || ln[i] == '\t' || static_cast<unsigned char>(ln[i]) == 0xA0)) ++i;
    if (i == ln.size()) return true;
    if (ln.compare(i, 4, "----") == 0) return true;
    return false;
}

bool IsBridgeLine(const std::string& ln) {
    return ln.find("mod_gap_frame") != std::string::npos;
}

bool LooksLikeRightColumnValue(const std::string& s, const IFontMetrics& fm) {
    if (s.empty()) return false;
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c == BYTE_SECTION && i + 1 < s.size()) { i += 2; continue; }
        if (c == ' ' || c == 0xA0) { ++i; continue; }
        size_t sp_end = 0;
        if (IsSpacerAt(s, i, sp_end)) { i = sp_end; continue; }
        break;
    }
    if (i >= s.size()) return false;
    unsigned char c = static_cast<unsigned char>(s[i]);
    if (std::isdigit(c) || c == '+' || c == '-' || c == '(' || c == '[' || c == BYTE_POUND) return true;
    // Allow short column header (e.g., "数量", "总计", "Bought")
    int w = MeasureEncodedRange(s, i, s.size(), fm);
    return (w > 0 && w <= 72);
}

bool ParseTwoColRow(const std::string& ln, size_t line_idx, const IFontMetrics& fm, TwoColRow& out) {
    if (IsDividerOrBlank(ln) || IsBridgeLine(ln)) return false;
    if (ln.find("tbl_") != std::string::npos || ln.find("mod_pop_") != std::string::npos) return false;

    // 1. Normalize leading ASCII spaces into font-independent 4px/space spacers
    size_t i = 0;
    int lead_spaces = 0;
    while (i < ln.size() && (ln[i] == ' ' || static_cast<unsigned char>(ln[i]) == 0xA0)) {
        ++lead_spaces;
        ++i;
    }
    if (i >= ln.size()) return false;
    // Skip indented bullet lines like " - Size: ..."
    if (ln[i] == '-' && i + 1 < ln.size() && ln[i + 1] == ' ') return false;

    std::string lead_norm = (lead_spaces > 0) ? MakeSpacer(lead_spaces * 4) : "";
    size_t content_start = i;

    // 2. Scan left label until first wide gap (>=3 spaces, or space+£Npx£, or >=12px of £Npx£)
    size_t gap_start = std::string::npos;
    size_t gap_end = std::string::npos;
    bool had_wide = false;
    bool saw_content = false;

    while (i < ln.size()) {
        unsigned char c = static_cast<unsigned char>(ln[i]);
        if (c == BYTE_SECTION && i + 1 < ln.size()) { i += 2; continue; }
        if ((c == ESCAPE_1 || c == ESCAPE_2 || c == ESCAPE_3 || c == ESCAPE_4) && i + 2 < ln.size()) {
            saw_content = true;
            i += 3;
            continue;
        }
        size_t sp_end = 0;
        bool is_sp = (c == ' ' || c == 0xA0);
        bool is_px = IsSpacerAt(ln, i, sp_end);
        if (saw_content && (is_sp || is_px)) {
            size_t run_s = i;
            int n_sp = 0;
            int px_sum = 0;
            bool any_px = false;
            while (i < ln.size()) {
                unsigned char cc = static_cast<unsigned char>(ln[i]);
                if (cc == ' ' || cc == 0xA0) { ++n_sp; ++i; continue; }
                size_t se = 0;
                if (IsSpacerAt(ln, i, se)) {
                    int pval = 0;
                    ParseSpacerPx(ln.substr(i + 1, se - i - 2), pval);
                    px_sum += pval;
                    any_px = true;
                    i = se;
                    continue;
                }
                break;
            }
            if (i < ln.size() && (n_sp >= 3 || (any_px && (n_sp >= 1 || px_sum >= 10)))) {
                gap_start = run_s;
                gap_end = i;
                had_wide = true;
                break;
            }
            continue;
        }
        if (c == BYTE_POUND) {
            size_t j = ln.find(static_cast<char>(BYTE_POUND), i + 1);
            if (j != std::string::npos) { saw_content = true; i = j + 1; continue; }
        }
        saw_content = true;
        ++i;
    }

    // 3. Fallback: zero-gap longest-label row ending at ':' or fullwidth '：' (U+FF1A) immediately before §color+digit or digit
    if (!had_wide) {
        size_t k = content_start;
        while (k < ln.size()) {
            unsigned char c = static_cast<unsigned char>(ln[k]);
            if (c == BYTE_SECTION && k + 1 < ln.size()) { k += 2; continue; }
            if ((c == ESCAPE_1 || c == ESCAPE_2 || c == ESCAPE_3 || c == ESCAPE_4) && k + 2 < ln.size()) {
                uint16_t b1 = static_cast<unsigned char>(ln[k + 1]);
                uint16_t b2 = static_cast<unsigned char>(ln[k + 2]);
                uint16_t cp = static_cast<uint16_t>(b1 | (b2 << 8));
                if (c == ESCAPE_2) cp = static_cast<uint16_t>(cp - 0x0E);
                else if (c == ESCAPE_3) cp = static_cast<uint16_t>(cp + 0x900);
                else if (c == ESCAPE_4) cp = static_cast<uint16_t>(cp + 0x8F2);
                k += 3;
                if (cp == 0xFF1A && k < ln.size()) {
                    size_t chk = k;
                    while (chk + 1 < ln.size() && static_cast<unsigned char>(ln[chk]) == BYTE_SECTION) chk += 2;
                    if (chk < ln.size() && (std::isdigit(static_cast<unsigned char>(ln[chk])) || ln[chk] == '-' || ln[chk] == '+')) {
                        gap_start = k;
                        gap_end = k;
                        break;
                    }
                }
                continue;
            }
            if (c == ':' && k + 1 < ln.size()) {
                size_t chk = k + 1;
                while (chk + 1 < ln.size() && static_cast<unsigned char>(ln[chk]) == BYTE_SECTION) chk += 2;
                if (chk < ln.size() && (std::isdigit(static_cast<unsigned char>(ln[chk])) || ln[chk] == '-' || ln[chk] == '+')) {
                    gap_start = k + 1;
                    gap_end = k + 1;
                    break;
                }
            }
            ++k;
        }
    }

    if (gap_start == std::string::npos || gap_end >= ln.size()) return false;
    std::string left_raw = ln.substr(content_start, gap_start - content_start);
    std::string right_raw = ln.substr(gap_end);
    if (!LooksLikeRightColumnValue(right_raw, fm)) return false;

    std::string left_norm = lead_norm + left_raw;
    int lw = MeasureEncodedRange(left_norm, 0, left_norm.size(), fm);
    if (lw <= 0 || lw > 260) return false;

    out.line_idx = line_idx;
    out.left_norm = std::move(left_norm);
    out.right_part = std::move(right_raw);
    out.left_w = lw;
    out.orig_col_x = MeasureEncodedRange(ln, 0, gap_end, fm);
    out.had_wide_gap = had_wide;
    return true;
}

bool AlignSpaceTables(std::vector<std::string>& lines, const IFontMetrics& fm, const std::vector<bool>& handled) {
    bool modified = false;
    std::vector<TwoColRow> group;

    auto flush_group = [&]() {
        if (group.size() >= 2) {
            int wide_cnt = 0;
            int max_lw = 0;
            int max_orig_x = 0;
            for (const auto& r : group) {
                if (r.had_wide_gap) {
                    ++wide_cnt;
                    max_orig_x = std::max(max_orig_x, r.orig_col_x);
                }
                max_lw = std::max(max_lw, r.left_w);
            }
            if (wide_cnt >= 1) {
                int target_x = std::max(max_lw + 14, std::min(max_orig_x, max_lw + 120));
                for (const auto& r : group) {
                    int pad = target_x - r.left_w;
                    if (pad < 4) pad = 4;
                    std::string rebuilt = r.left_norm + MakeSpacer(pad) + r.right_part;
                    if (lines[r.line_idx] != rebuilt) {
                        lines[r.line_idx] = std::move(rebuilt);
                        modified = true;
                    }
                }
            }
        }
        group.clear();
    };

    for (size_t i = 0; i < lines.size(); ++i) {
        if (handled[i]) {
            flush_group();
            continue;
        }
        if (IsBridgeLine(lines[i])) {
            continue; // bridge across £mod_gap_frame£ inside tax/estate tooltips!
        }
        TwoColRow row;
        if (ParseTwoColRow(lines[i], i, fm, row)) {
            group.push_back(std::move(row));
        } else {
            flush_group();
        }
    }
    flush_group();
    return modified;
}

} // namespace

int GetSpriteWidth(const std::string& name) {
    int px = 0;
    if (ParseSpacerPx(name, px)) return px;
    const auto& m = KnownSpriteWidths();
    auto it = m.find(name);
    return (it != m.end()) ? it->second : 0;
}

std::string MakeSpacer(int px) {
    if (px <= 0) return {};
    std::string out;
    while (px >= 80) {
        out += MakeSprite("80px");
        px -= 80;
    }
    while (px > 50) {
        out += MakeSprite("50px");
        px -= 50;
    }
    if (px > 0) {
        out += MakeSprite(std::to_string(px) + "px");
    }
    return out;
}

std::string MakeHBar(int px) {
    if (px <= 0) return {};
    static const int kUnits[] = {320, 160, 80, 40, 20, 10, 5, 4, 3, 2, 1};
    std::string out;
    for (int u : kUnits) {
        while (px >= u) {
            out += MakeSprite("tbl_H" + std::to_string(u));
            px -= u;
        }
    }
    return out;
}

int MeasureEncodedRange(const std::string& s, size_t begin, size_t end, const IFontMetrics& fm) {
    int w = 0;
    size_t i = begin;
    if (end > s.size()) end = s.size();
    while (i < end) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        // Color code §X -> 0px
        if (c == BYTE_SECTION && i + 1 < end) {
            i += 2;
            continue;
        }
        // Inline sprite £name£
        if (c == BYTE_POUND) {
            size_t j = s.find(static_cast<char>(BYTE_POUND), i + 1);
            if (j != std::string::npos && j < end) {
                w += GetSpriteWidth(s.substr(i + 1, j - i - 1));
                i = j + 1;
                continue;
            }
        }
        // EU4dll double-byte escape sequence (0x10..0x13 + 2 bytes -> uint16_t codepoint)
        if ((c == ESCAPE_1 || c == ESCAPE_2 || c == ESCAPE_3 || c == ESCAPE_4) && i + 2 < end) {
            uint16_t b1 = static_cast<unsigned char>(s[i + 1]);
            uint16_t b2 = static_cast<unsigned char>(s[i + 2]);
            uint16_t cp = static_cast<uint16_t>(b1 | (b2 << 8));
            if (c == ESCAPE_2) cp = static_cast<uint16_t>(cp - 0x0E);
            else if (c == ESCAPE_3) cp = static_cast<uint16_t>(cp + 0x900);
            else if (c == ESCAPE_4) cp = static_cast<uint16_t>(cp + 0x8F2);
            if (cp <= 0x98F) cp = 0x2026;
            w += fm.GetCharAdvance(cp);
            i += 3;
            continue;
        }
        // Fallback: raw 3-byte UTF-8 CJK/Kana/Hangul sequence (for UTF-8 direct JP/KR/CN patches)
        if ((c & 0xF0) == 0xE0 && i + 2 < end) {
            unsigned char b1 = static_cast<unsigned char>(s[i + 1]);
            unsigned char b2 = static_cast<unsigned char>(s[i + 2]);
            if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
                uint16_t cp = static_cast<uint16_t>(((c & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F));
                int adv = fm.GetCharAdvance(cp);
                if (adv > 0) {
                    w += adv;
                    i += 3;
                    continue;
                }
            }
        }
        w += fm.GetCharAdvance(static_cast<uint16_t>(c));
        ++i;
    }
    return w;
}

// Heal £sprite\n£ (or £spr\nite£) tokens split across a newline by EU4's pre-wrapper when
// an unaligned non-standard font line temporarily exceeded tooltip maxWidth!
std::string HealBrokenSpriteWraps(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    size_t i = 0;
    const size_t n = s.size();
    while (i < n) {
        if (static_cast<unsigned char>(s[i]) == BYTE_POUND) {
            // Look ahead up to 48 bytes for closing BYTE_POUND containing only [A-Za-z0-9_.\-] and at most one '\n'
            size_t j = i + 1;
            int nl_cnt = 0;
            bool valid = true;
            while (j < n && j < i + 48) {
                unsigned char c = static_cast<unsigned char>(s[j]);
                if (c == BYTE_POUND) break;
                if (c == '\n') {
                    ++nl_cnt;
                    if (nl_cnt > 1) { valid = false; break; }
                } else if (!(std::isalnum(c) || c == '_' || c == '-' || c == '.')) {
                    valid = false;
                    break;
                }
                ++j;
            }
            if (valid && nl_cnt == 1 && j < n && static_cast<unsigned char>(s[j]) == BYTE_POUND && j > i + 2) {
                // Re-emit sprite without the injected '\n'
                for (size_t k = i; k <= j; ++k) {
                    if (s[k] != '\n') out.push_back(s[k]);
                }
                i = j + 1;
                continue;
            }
        }
        out.push_back(s[i]);
        ++i;
    }
    return out;
}

bool RewriteTooltipText(const std::string& in, const IFontMetrics& fm, const AlignConfig& cfg, std::string& out) {
    if (!cfg.enabled || in.empty()) return false;
    const bool has_pound = (in.find(static_cast<char>(BYTE_POUND)) != std::string::npos);
    const bool has_nl = (in.find('\n') != std::string::npos);
    const bool has_tbl = cfg.align_trade_tables && has_pound && (in.find("tbl_V") != std::string::npos);
    const bool has_pop = cfg.align_pop_panels && has_pound && (in.find("mod_pop_") != std::string::npos);
    const bool has_sp  = cfg.align_space_tables && has_nl && (has_pound || in.find("   ") != std::string::npos);
    if (!has_tbl && !has_pop && !has_sp) return false;

    std::string healed = has_pound ? HealBrokenSpriteWraps(in) : in;
    bool changed = (healed != in);
    std::vector<std::string> lines = SplitLines(healed);
    std::vector<bool> handled(lines.size(), false);
    if (has_tbl) {
        changed |= AlignTblVTables(lines, fm, handled);
    }
    if (has_pop) {
        changed |= AlignPopPanels(lines, fm, handled);
    }
    if (has_sp) {
        changed |= AlignSpaceTables(lines, fm, handled);
    }
    if (!changed) return false;
    out = JoinLines(lines);
    return true;
}

} // namespace mt_align
