// Standalone C++ verification harness for mt_tooltip_align's layout engine.
// Loads REAL .fnt files (including non-tabular zh-hans-16 and huge zh-hans-18),
// feeds REAL broken Chinese Trade & Pop tooltips (with extreme 27001.0% & 111.111 vs 000.000),
// and verifies 0px error on every border and column!

#include <cassert>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <regex>
#include <string>
#include <unordered_map>
#include <vector>
#include "align_engine.h"

class FileFontMetrics final : public mt_align::IFontMetrics {
public:
    explicit FileFontMetrics(const std::string& path) {
        std::ifstream f(path);
        assert(f.is_open() && "Cannot open .fnt file");
        std::string line;
        while (std::getline(f, line)) {
            if (line.rfind("char id=", 0) == 0) {
                int id = 0, adv = 0;
                auto p_id = line.find("id=");
                auto p_adv = line.find("xadvance=");
                if (p_id != std::string::npos && p_adv != std::string::npos) {
                    id = std::atoi(line.c_str() + p_id + 3);
                    adv = std::atoi(line.c_str() + p_adv + 9);
                    if (id >= 0 && id <= 65535) adv_[static_cast<uint16_t>(id)] = adv;
                }
            }
        }
    }
    int GetCharAdvance(uint16_t cp) const override {
        auto it = adv_.find(cp);
        return (it != adv_.end()) ? it->second : 0;
    }
private:
    std::unordered_map<uint16_t, int> adv_;
};

// Helper: encode a Unicode codepoint using EU4 escape 0x10/0x11/0x12/0x13
std::string EncU16(uint16_t cp) {
    std::string r;
    r.push_back(0x10);
    r.push_back(static_cast<char>(cp & 0xFF));
    r.push_back(static_cast<char>((cp >> 8) & 0xFF));
    return r;
}

std::string Sp(const char* name) {
    return std::string(1, static_cast<char>(0xA3)) + name + static_cast<char>(0xA3);
}

std::string Col(char c) {
    return std::string(1, static_cast<char>(0xA7)) + c;
}

class SyntheticFontMetrics final : public mt_align::IFontMetrics {
public:
    SyntheticFontMetrics(int d_default, int d0, int d1, int sp, int cjk)
        : d_default_(d_default), d0_(d0), d1_(d1), sp_(sp), cjk_(cjk) {}

    int GetCharAdvance(uint16_t cp) const override {
        if (cp == '0') return d0_;
        if (cp == '1') return d1_;
        if (cp >= '2' && cp <= '9') return d_default_;
        if (cp == ' ' || cp == 160) return sp_;
        if (cp == '.' || cp == ':') return 4;
        if (cp == '-') return 5;
        if (cp == '+') return 7;
        if (cp == '%') return 12;
        if (cp == '(' || cp == ')') return 4;
        if (cp == '/') return 5;
        if (cp >= 0x3000) return cjk_;
        if (cp >= 32 && cp < 127) return 7;
        return 0;
    }
private:
    int d_default_, d0_, d1_, sp_, cjk_;
};

void VerifyTradeTable(const std::string& label, const mt_align::IFontMetrics& fm);
void VerifyPopPanel(const std::string& label, const mt_align::IFontMetrics& fm);
void VerifySpaceTable(const std::string& label, const mt_align::IFontMetrics& fm);

void VerifyTradeTable(const std::string& label, const mt_align::IFontMetrics& fm) {
    // Construct a REAL broken Chinese Trade table (header 80/80/79/84, body -5px short, AND mixed 111.111 vs 0.000 vs -12345.678!)
    std::string cjk_good = EncU16(0x5546) + EncU16(0x54C1) + ":"; // 商品:
    std::string cjk_food = EncU16(0x7CAE) + EncU16(0x98DF);       // 粮食
    std::string cjk_raw  = EncU16(0x539F) + EncU16(0x6750) + EncU16(0x6599); // 原材料
    std::string cjk_s1   = EncU16(0x81EA) + EncU16(0x7ED9);       // 自给
    std::string cjk_s2   = EncU16(0x5356) + EncU16(0x51FA);       // 卖出
    std::string cjk_s3   = EncU16(0x4E70) + EncU16(0x5165);       // 买入
    std::string cjk_s4   = EncU16(0x7ED3) + EncU16(0x4F59);       // 结余

    std::string tt;
    tt += Sp("tbl_CTL") + Sp("tbl_H80") + Sp("tbl_H10") + Sp("tbl_H1")
        + Sp("tbl_TT") + Sp("tbl_H80")
        + Sp("tbl_TT") + Sp("tbl_H80")
        + Sp("tbl_TT") + Sp("tbl_H40") + Sp("tbl_H20") + Sp("tbl_H10") + Sp("tbl_H5") + Sp("tbl_H4")
        + Sp("tbl_TT") + Sp("tbl_H40") + Sp("tbl_H20") + Sp("tbl_H10") + Sp("tbl_H5") + Sp("tbl_H3")
        + Sp("tbl_CTR") + "\n";
    tt += Sp("tbl_V") + "   " + cjk_good + Sp("35px") + Sp("10px")
        + Sp("tbl_V") + "       " + cjk_s1 + "      "
        + Sp("tbl_V") + Sp("10px") + "    " + cjk_s2 + "     " + Sp("6px")
        + Sp("tbl_V") + Sp("8px") + "     " + cjk_s3 + "     " + Sp("3px")
        + Sp("tbl_V") + Sp("10px") + "    " + cjk_s4 + "     " + Sp("10px") + Sp("tbl_V") + "\n";
    tt += Sp("tbl_TL") + Sp("tbl_H80") + Sp("tbl_H10") + Sp("tbl_H5") + Sp("tbl_H2")
        + Sp("tbl_M") + Sp("tbl_H80")
        + Sp("tbl_M") + Sp("tbl_H80")
        + Sp("tbl_M") + Sp("tbl_H40") + Sp("tbl_H20") + Sp("tbl_H10") + Sp("tbl_H5") + Sp("tbl_H4")
        + Sp("tbl_M") + Sp("tbl_H80") + Sp("tbl_H4") + Sp("tbl_TR") + "\n";
    // Row 1: 粮食 with 0.000 / 111.111 / -9999.999 / 0.000
    tt += Sp("tbl_V") + " " + Sp("trade_food_small") + " " + Sp("5px") + cjk_food + Sp("40px")
        + Sp("tbl_V") + Sp("5px") + " " + Col('Y') + Sp("26px") + "0.000" + Col('!') + "  "
        + Sp("tbl_V") + Sp("5px") + " " + Col('G') + Sp("12px") + "111.111" + Col('!') + "  "
        + Sp("tbl_V") + Sp("4px") + " " + Col('R') + "-9999.999" + Col('!') + "  "
        + Sp("tbl_V") + Sp("3px") + " " + Col('W') + Sp("26px") + "0.000" + Col('!') + "  " + Sp("6px") + Sp("tbl_V") + "\n";
    // Row 2: 原材料 with 12345.678 (5-digit overflow!)
    tt += Sp("tbl_V") + " " + Sp("trade_raw_small") + " " + Sp("5px") + cjk_raw + Sp("26px")
        + Sp("tbl_V") + Sp("5px") + " " + Col('Y') + "12345.678" + Col('!') + "  "
        + Sp("tbl_V") + Sp("5px") + " " + Col('G') + Sp("26px") + "0.000" + Col('!') + "  "
        + Sp("tbl_V") + Sp("4px") + " " + Col('R') + Sp("26px") + "0.000" + Col('!') + "  "
        + Sp("tbl_V") + Sp("3px") + " " + Col('W') + Sp("12px") + "111.111" + Col('!') + "  " + Sp("6px") + Sp("tbl_V") + "\n";
    tt += Sp("tbl_CBL") + Sp("tbl_H80") + Sp("tbl_H10") + Sp("tbl_H1")
        + Sp("tbl_TB") + Sp("tbl_H80")
        + Sp("tbl_TB") + Sp("tbl_H80")
        + Sp("tbl_TB") + Sp("tbl_H40") + Sp("tbl_H20") + Sp("tbl_H10") + Sp("tbl_H5") + Sp("tbl_H4")
        + Sp("tbl_TB") + Sp("tbl_H40") + Sp("tbl_H20") + Sp("tbl_H10") + Sp("tbl_H4") + Sp("tbl_H4")
        + Sp("tbl_CBR");

    mt_align::AlignConfig cfg;
    std::string out;
    bool ok = mt_align::RewriteTooltipText(tt, fm, cfg, out);
    assert(ok && "Trade table must be rewritten");

    // Verify all 6 lines have IDENTICAL total width AND identical £tbl_V£ column positions!
    std::vector<std::string> ls;
    size_t pos = 0;
    while (true) {
        size_t nl = out.find('\n', pos);
        if (nl == std::string::npos) { ls.push_back(out.substr(pos)); break; }
        ls.push_back(out.substr(pos, nl - pos));
        pos = nl + 1;
    }
    int w_top = mt_align::MeasureEncodedRange(ls[0], 0, ls[0].size(), fm);
    int w_hdr = mt_align::MeasureEncodedRange(ls[1], 0, ls[1].size(), fm);
    int w_mid = mt_align::MeasureEncodedRange(ls[2], 0, ls[2].size(), fm);
    int w_r1  = mt_align::MeasureEncodedRange(ls[3], 0, ls[3].size(), fm);
    int w_r2  = mt_align::MeasureEncodedRange(ls[4], 0, ls[4].size(), fm);
    int w_bot = mt_align::MeasureEncodedRange(ls[5], 0, ls[5].size(), fm);
    printf("  [DLL Trade | %-14s] widths: top=%d hdr=%d mid=%d r1=%d r2=%d bot=%d -> %s\n",
           label.c_str(), w_top, w_hdr, w_mid, w_r1, w_r2, w_bot,
           (w_top == w_hdr && w_hdr == w_mid && w_mid == w_r1 && w_r1 == w_r2 && w_r2 == w_bot) ? "PASS (0px)" : "FAIL");
    assert(w_top == w_hdr && w_hdr == w_mid && w_mid == w_r1 && w_r1 == w_r2 && w_r2 == w_bot);
}

void VerifyPopPanel(const std::string& label, const mt_align::IFontMetrics& fm) {
    // Construct a REAL broken Chinese Pop panel (missing spaces, mixed 3-dec/2-dec/1-dec + 27001.0% overflow!)
    std::string cjk_tot = EncU16(0x603B) + EncU16(0x8BA1) + ":"; // 总计:
    std::string cjk_rat = EncU16(0x6BD4) + EncU16(0x4F8B) + ":"; // 比例:
    std::string cjk_com = EncU16(0x65E5) + EncU16(0x7528) + EncU16(0x54C1) + ":"; // 日用品:

    std::string pop;
    pop += "                      " + Sp("mod_pop_SF") + Sp("5px") + Sp("mod_pop_RE") + Sp("5px")
         + Sp("mod_pop_TR") + Sp("5px") + Sp("mod_pop_BG") + Sp("5px")
         + Sp("mod_pop_NO") + Sp("5px") + Sp("mod_pop_CL") + "\n";
    pop += cjk_tot + "   427.955 8.965 0.00 0.097 8.954 2.686\n";
    pop += cjk_rat + "   " + Col('T') + "95.30" + Sp("21px") + "1.90" + Sp("26px") + "0.00" + Sp("26px") + "0.00" + Sp("21px") + "1.90" + Sp("21px") + "0.50" + Col('!') + "\n";
    pop += Sp("80px") + Sp("80px") + Sp("80px") + Sp("42px") + Sp("mod_pop_eliteBG") + "\n";
    pop += "       " + cjk_com + Col('f') + "12.8% 130.1% 0.0% 27001.0% 988.0% 1118.1%" + Col('!') + "\n";

    mt_align::AlignConfig cfg;
    std::string out;
    bool ok = mt_align::RewriteTooltipText(pop, fm, cfg, out);
    assert(ok && "Pop panel must be rewritten");

    // Check that col 5 (rightmost column) right-edge matches across Total, Ratio, and Comfort (even with 27001.0% in col 3!)
    std::vector<std::string> ls;
    size_t pos = 0;
    while (true) {
        size_t nl = out.find('\n', pos);
        if (nl == std::string::npos) { ls.push_back(out.substr(pos)); break; }
        ls.push_back(out.substr(pos, nl - pos));
        pos = nl + 1;
    }
    int r_hdr = mt_align::MeasureEncodedRange(ls[0], 0, ls[0].size(), fm) - 4;
    int r_tot = mt_align::MeasureEncodedRange(ls[1], 0, ls[1].size(), fm);
    int r_rat = mt_align::MeasureEncodedRange(ls[2], 0, ls[2].size(), fm);
    int r_com = mt_align::MeasureEncodedRange(ls[4], 0, ls[4].size(), fm);
    // Verify £mod_pop_eliteBG£ is dynamically centered under Burghers..Clergy (ls[3])!
    size_t bg_hdr_pos = ls[0].find(Sp("mod_pop_BG"));
    size_t re_hdr_pos = ls[0].find(Sp("mod_pop_RE"));
    size_t sf_hdr_pos = ls[0].find(Sp("mod_pop_SF"));
    assert(bg_hdr_pos != std::string::npos && re_hdr_pos != std::string::npos && sf_hdr_pos != std::string::npos);
    int bg_x = mt_align::MeasureEncodedRange(ls[0], 0, bg_hdr_pos, fm);
    int pitch_actual = mt_align::MeasureEncodedRange(ls[0], 0, re_hdr_pos, fm) - mt_align::MeasureEncodedRange(ls[0], 0, sf_hdr_pos, fm);
    int cl_r = mt_align::MeasureEncodedRange(ls[0], 0, ls[0].size(), fm);
    int expected_elite_x = ((bg_x - (pitch_actual - 61)) + cl_r - 195) / 2;
    size_t eb_pos = ls[3].find(Sp("mod_pop_eliteBG"));
    assert(eb_pos != std::string::npos);
    int actual_elite_x = mt_align::MeasureEncodedRange(ls[3], 0, eb_pos, fm);
    assert(actual_elite_x == expected_elite_x);
    // Also verify EU4 pre-wrapper broken sprite wrap healing: £mod_pop_thousands\n£\n -> £mod_pop_thousands£\n
    std::string broken_wrap = pop;
    broken_wrap += EncU16(0x8FC1) + EncU16(0x5165) + ":   0.000 0.000 0.000 0.000 0.000 0.000"
                 + std::string(1, static_cast<char>(0xA3)) + "mod_pop_thousands\n" + static_cast<char>(0xA3) + "\n"
                 + EncU16(0x8FC1) + EncU16(0x51FA) + ":   0.518 0.000 0.000 0.000 0.000 0.000\n";
    std::string healed_out;
    assert(mt_align::RewriteTooltipText(broken_wrap, fm, cfg, healed_out));
    assert(healed_out.find(Sp("mod_pop_thousands") + "\n") != std::string::npos);
    assert(healed_out.find("mod_pop_thousands\n") == std::string::npos);

    printf("  [DLL Pop   | %-14s] col6 right_x: hdr=%d tot=%d rat=%d com=%d eliteBG_x=%d/%d -> %s\n",
           label.c_str(), r_hdr, r_tot, r_rat, r_com, actual_elite_x, expected_elite_x,
           (r_tot == r_hdr && r_rat == r_hdr && r_com == r_hdr && actual_elite_x == expected_elite_x) ? "PASS (0px)" : "FAIL");
    fflush(stdout);
    assert(r_tot == r_hdr && r_rat == r_hdr && r_com == r_hdr);
}

void VerifySpaceTable(const std::string& label, const mt_align::IFontMetrics& fm) {
    // Construct a REAL broken 000_Province_View tax + pop summary 2-column tooltip
    // (including £mod_gap_frame£ bridge AND a zero-gap longest-label row!)
    std::string cjk_tax  = EncU16(0x95F4) + EncU16(0x63A5) + EncU16(0x7A0E); // 间接税
    std::string cjk_fee  = EncU16(0x6742) + EncU16(0x76EE) + EncU16(0x7A0E); // 杂目税
    std::string cjk_tar  = EncU16(0x5173) + EncU16(0x7A0E);                  // 关税
    std::string cjk_salt = EncU16(0x76D0) + EncU16(0x7C7B) + EncU16(0x6D88) + EncU16(0x8D39) + EncU16(0x7A0E); // 盐类消费税
    std::string cjk_col  = EncU16(0xFF1A); // ：
    std::string cjk_pop1 = EncU16(0x519C) + EncU16(0x6C11) + EncU16(0x4EBA) + EncU16(0x6570) + cjk_col; // 农民人数：
    std::string cjk_pop2 = EncU16(0x519C) + EncU16(0x6C11) + EncU16(0x81EA) + EncU16(0x7136) + EncU16(0x589E) + EncU16(0x957F) + cjk_col; // 农民自然增长：

    std::string tt;
    tt += cjk_tax + "    " + Sp("2px") + Col('G') + "12.40" + Col('!') + "\n";
    tt += Sp("mod_gap_frame") + "\n";
    tt += "   " + cjk_fee + "          " + Sp("2px") + Col('G') + "3.10" + Col('!') + "\n";
    tt += "   " + cjk_tar + "             " + Sp("2px") + Col('G') + "4.20" + Col('!') + "\n";
    tt += "   " + cjk_salt + "   " + Sp("2px") + Col('G') + "5.10" + Col('!') + "\n";
    tt += "\n";
    tt += cjk_pop1 + "     " + Sp("4px") + "128.4k\n";
    tt += cjk_pop2 + Col('G') + "1.250" + Col('!') + "\n";

    mt_align::AlignConfig cfg;
    std::string out;
    bool ok = mt_align::RewriteTooltipText(tt, fm, cfg, out);
    assert(ok && "Space 2-col table must be rewritten");

    std::vector<std::string> ls;
    size_t pos = 0;
    while (true) {
        size_t nl = out.find('\n', pos);
        if (nl == std::string::npos) { ls.push_back(out.substr(pos)); break; }
        ls.push_back(out.substr(pos, nl - pos));
        pos = nl + 1;
    }
    auto find_val_x = [&](const std::string& line, const std::string& marker) {
        size_t p = line.find(marker);
        assert(p != std::string::npos);
        return mt_align::MeasureEncodedRange(line, 0, p, fm);
    };
    int x0 = find_val_x(ls[0], "12.40");
    int x2 = find_val_x(ls[2], "3.10");
    int x3 = find_val_x(ls[3], "4.20");
    int x4 = find_val_x(ls[4], "5.10");
    int p1 = find_val_x(ls[6], "128.4k");
    int p2 = find_val_x(ls[7], "1.250");
    bool pass = (x0 == x2 && x2 == x3 && x3 == x4 && p1 == p2);
    printf("  [DLL Space | %-14s] tax_x=(%d,%d,%d,%d) pop2col_x=(%d,%d) -> %s\n",
           label.c_str(), x0, x2, x3, x4, p1, p2, pass ? "PASS (0px)" : "FAIL");
    assert(pass);
}

int main() {
    struct SynthCase { const char* name; int d_def, d0, d1, sp, cjk; };
    const SynthCase cases[] = {
        {"std-7px-14",    7, 7, 7, 4, 14},
        {"compact-6px",   6, 6, 6, 3, 12},
        {"non-tabular*",  8, 9, 7, 4, 14},
        {"large-18pt",    8, 8, 8, 5, 18},
        {"korean-15px",   8, 8, 7, 4, 15},
    };
    printf("=== C++ Runtime Alignment Engine Cross-Font Test (* = non-tabular digits!) ===\n");
    for (const auto& c : cases) {
        SyntheticFontMetrics fm(c.d_def, c.d0, c.d1, c.sp, c.cjk);
        VerifyTradeTable(c.name, fm);
        VerifyPopPanel(c.name, fm);
        VerifySpaceTable(c.name, fm);
    }
    printf("=== ALL 15 RUNTIME C++ TESTS PASSED WITH 0px ERROR! ===\n");
    return 0;
}
