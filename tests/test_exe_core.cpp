// Self-contained C++ verification suite for mt_core (Chinese, Japanese, Korean CJK fonts + ValuePad + .gfx + .gui).
// Zero external dependencies or local paths required; optionally reads EU4_TEST_EXE env var for binary sig check.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include "mt_core.h"

namespace fs = std::filesystem;

static std::string BuildSyntheticFnt(const char* face, int digit_advs[10], int sp_adv, int minus_adv,
                                     int cjk_start, int cjk_end, int cjk_w, int cjk_adv,
                                     bool add_kana, bool add_kerning) {
    std::ostringstream os;
    os << "info face=\"" << face << "\" size=16\n"
       << "common lineHeight=18\n"
       << "page id=0 file=\"" << face << ".dds\"\n"
       << "char id=32 x=0 y=0 width=2 height=16 xoffset=0 yoffset=0 xadvance=" << sp_adv << " page=0 chnl=15\n"
       << "char id=160 x=0 y=0 width=2 height=16 xoffset=0 yoffset=0 xadvance=" << sp_adv << " page=0 chnl=15\n"
       << "char id=37 x=0 y=0 width=11 height=16 xoffset=0 yoffset=0 xadvance=13 page=0 chnl=15\n"
       << "char id=45 x=0 y=0 width=5 height=16 xoffset=0 yoffset=0 xadvance=" << minus_adv << " page=0 chnl=15\n"
       << "char id=46 x=0 y=0 width=3 height=16 xoffset=0 yoffset=0 xadvance=5 page=0 chnl=15\n"
       << "char id=58 x=0 y=0 width=3 height=16 xoffset=0 yoffset=0 xadvance=5 page=0 chnl=15\n";
    for (int d = 0; d < 10; ++d) {
        os << "char id=" << ('0' + d) << " x=0 y=0 width=7 height=16 xoffset=0 yoffset=0 xadvance="
           << digit_advs[d] << " page=0 chnl=15\n";
    }
    for (int cp = cjk_start; cp <= cjk_end; ++cp) {
        os << "char id=" << cp << " x=0 y=0 width=" << cjk_w << " height=16 xoffset=0 yoffset=0 xadvance="
           << cjk_adv << " page=0 chnl=15\n";
    }
    if (add_kana) {
        for (int cp = 0x3042; cp <= 0x3093; ++cp)
            os << "char id=" << cp << " x=0 y=0 width=" << cjk_w << " height=16 xoffset=0 yoffset=0 xadvance=" << cjk_adv << " page=0 chnl=15\n";
        for (int cp = 0x30A2; cp <= 0x30F3; ++cp)
            os << "char id=" << cp << " x=0 y=0 width=" << cjk_w << " height=16 xoffset=0 yoffset=0 xadvance=" << cjk_adv << " page=0 chnl=15\n";
    }
    os << "char id=12289 x=0 y=0 width=" << cjk_w << " height=16 xoffset=0 yoffset=0 xadvance=" << cjk_adv << " page=0 chnl=15\n";
    if (add_kerning) {
        os << "kerning first=49 second=46 amount=-1\n"
           << "kerning first=48 second=49 amount=-1\n";
    }
    return os.str();
}

int main() {
    fs::path tmp = fs::temp_directory_path() / L"mt_cjk_aligner_core_test";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp / L"fonts", ec);

    const std::string sample_core_gfx =
        "bitmapfonts = {\n"
        "  bitmapfont = {\n"
        "    name = \"ToolTip_Font\"\n"
        "    path = \"gfx/fonts/vic_18\"\n"
        "  }\n"
        "  bitmapfont = {\n"
        "    name = \"ToolTip_Font_Big\"\n"
        "    path = \"gfx/fonts/vic_18\"\n"
        "  }\n"
        "}\n";

    printf("=== MT CJK Font Aligner Core Unit Tests ===\n");

    // 1. Chinese font (standard 7px digits + 14px Hanzi + kerning)
    {
        int dig[10] = {7,7,7,7,7,7,7,7,7,7};
        fs::path fp = tmp / L"fonts" / L"zh_std.fnt";
        assert(mt_core::WriteFileBytes(fp.wstring(), BuildSyntheticFnt("zh_std", dig, 4, 5, 0x4E00, 0x4E80, 14, 14, false, true)));
        mt_core::GenerateOptions opt;
        opt.lang = mt_core::UiLang::Zh;
        opt.fnt_path = fp.wstring();
        opt.out_dir = (tmp / L"out_zh_std").wstring();
        opt.tpl_core_gfx = sample_core_gfx;
        auto rep = mt_core::GenerateAlignedMod(opt);
        printf("[zh-standard ] ok=%d dig=%dpx cjk=%dpx vpad=%d gfx=%d ymls=%d\n",
               rep.ok ? 1 : 0, rep.out_digit_px, rep.out_cjk_px, rep.valuepad_emitted ? 1 : 0,
               rep.gfx_changes, rep.table_ymls_emitted ? 1 : 0);
        assert(rep.ok && rep.out_digit_px == 7 && rep.out_cjk_px == 14 && !rep.valuepad_emitted && !rep.table_ymls_emitted);
        assert(fs::is_regular_file(fs::path(opt.out_dir) / L"gfx" / L"fonts" / L"zh_std.fnt"));
        assert(fs::is_regular_file(fs::path(opt.out_dir) / L"customizable_localization" / L"zz_mt_pop_3dec_fix.txt"));
        assert(!fs::exists(fs::path(opt.out_dir) / L"decoded"));
        mt_core::FontMetrics out_fm;
        std::string err;
        assert(out_fm.LoadFromFile((fs::path(opt.out_dir) / L"gfx" / L"fonts" / L"zh_std.fnt").wstring(), err));
        assert(out_fm.kern.empty()); // digit kerning stripped
    }

    // 2. Japanese font (non-tabular digits 0=9, 1=6, 2-9=8; 16px Kana+Kanji -> keeps 16px without overlap + emits ValuePad)
    {
        int dig[10] = {9,6,8,8,8,8,8,8,8,8};
        fs::path fp = tmp / L"fonts" / L"ja_16.fnt";
        assert(mt_core::WriteFileBytes(fp.wstring(), BuildSyntheticFnt("ja_16", dig, 5, 6, 0x4E00, 0x4E40, 15, 16, true, true)));
        mt_core::FontMetrics in_fm;
        std::string err;
        assert(in_fm.LoadFromFile(fp.wstring(), err, mt_core::UiLang::Ja));
        assert(in_fm.has_kana && in_fm.has_hanzi && !in_fm.has_hangul && !in_fm.digits_tabular && in_fm.cjk == 16);

        mt_core::GenerateOptions opt;
        opt.lang = mt_core::UiLang::Ja;
        opt.fnt_path = fp.wstring();
        opt.out_dir = (tmp / L"out_ja").wstring();
        opt.tpl_core_gfx = sample_core_gfx;
        auto rep = mt_core::GenerateAlignedMod(opt);
        printf("[ja-16-mixed ] ok=%d dig=%dpx cjk=%dpx vpad=%d gfx=%d ymls=%d\n",
               rep.ok ? 1 : 0, rep.out_digit_px, rep.out_cjk_px, rep.valuepad_emitted ? 1 : 0,
               rep.gfx_changes, rep.table_ymls_emitted ? 1 : 0);
        assert(rep.ok && rep.out_digit_px == 8 && rep.out_cjk_px == 16 && rep.valuepad_emitted && !rep.table_ymls_emitted);
        assert(fs::is_regular_file(fs::path(opt.out_dir) / L"localisation" / L"replace" / L"zz_mt_valuepad_l_english.yml"));
        assert(rep.log.find("ワンクリック整列生成") != std::string::npos);
    }

    // 3. Korean font (pure Hangul 0xAC00..0xAD00, ZERO Hanzi, 14px bitmap -> snaps to 14px + emits ValuePad for 8px digits)
    {
        int dig[10] = {8,8,8,8,8,8,8,8,8,8};
        fs::path fp = tmp / L"fonts" / L"ko_hangul.fnt";
        assert(mt_core::WriteFileBytes(fp.wstring(), BuildSyntheticFnt("ko_hangul", dig, 4, 5, 0xAC00, 0xAD00, 14, 15, false, false)));
        mt_core::FontMetrics in_fm;
        std::string err;
        assert(in_fm.LoadFromFile(fp.wstring(), err, mt_core::UiLang::Ko));
        assert(in_fm.has_hangul && !in_fm.has_hanzi && !in_fm.has_kana && in_fm.cjk == 15);

        mt_core::GenerateOptions opt;
        opt.lang = mt_core::UiLang::Ko;
        opt.fnt_path = fp.wstring();
        opt.out_dir = (tmp / L"out_ko").wstring();
        opt.tpl_core_gfx = sample_core_gfx;
        auto rep = mt_core::GenerateAlignedMod(opt);
        printf("[ko-hangul   ] ok=%d dig=%dpx cjk=%dpx vpad=%d gfx=%d ymls=%d\n",
               rep.ok ? 1 : 0, rep.out_digit_px, rep.out_cjk_px, rep.valuepad_emitted ? 1 : 0,
               rep.gfx_changes, rep.table_ymls_emitted ? 1 : 0);
        assert(rep.ok && rep.out_digit_px == 8 && rep.out_cjk_px == 14 && rep.valuepad_emitted && !rep.table_ymls_emitted);
        assert(rep.log.find("원클릭 정렬 생성") != std::string::npos);
    }

    // 4. EU4 double-byte codec round-trip test across Chinese, Japanese, and Korean strings
    {
        std::string sample = "粮食/塩/곡물 123.4% 日本語ひらがなカタカナ 한국어한글";
        std::string enc = mt_core::EncodeEu4Utf8(sample);
        std::string dec = mt_core::DecodeEu4Utf8(enc);
        assert(dec == sample);
        assert(mt_core::HasEu4EscapeBytes(enc));
        assert(!mt_core::HasEu4EscapeBytes(sample));
        printf("[cjk-codec   ] round-trip PASS\n");
    }

    // 4b. Universal user .yml auto-alignment: Japanese UTF-8 Trade + Korean EU4-escaped Pop (0px & original text preserved!)
    {
        int dig_ja[10] = {9,6,8,8,8,8,8,8,8,8};
        fs::path fp_ja = tmp / L"fonts" / L"ja_yml.fnt";
        assert(mt_core::WriteFileBytes(fp_ja.wstring(), BuildSyntheticFnt("ja_yml", dig_ja, 4, 5, 0x4E00, 0x9FFF, 15, 16, true, true)));

        // Create a broken Japanese Trade table .yml (plain UTF-8)
        fs::path ja_loc_dir = tmp / L"ja_mod" / L"localisation";
        fs::create_directories(ja_loc_dir, ec);
        std::string ja_trade =
            "\xEF\xBB\xBF"
            "l_english:\n"
            " Disp_Trade0_Cent: \"タイトル\\n£tbl_CTL££tbl_H80££tbl_CTR£\\n£tbl_V£  商品:  £tbl_V£ 自給 £tbl_V£ 売却 £tbl_V£ 購入 £tbl_V£ 収支 £tbl_V£\\n£tbl_TL££tbl_H80££tbl_TR£\\n[Sector_Disp]\\nフッター\"\n"
            " Disp_Food: \"£tbl_V£ £trade_food_small£  食料  £tbl_V£ [GV_TradeDisplay_SectorSubsistEarn1] £tbl_V£ [GV_TradeDisplay_SectorEarn1] £tbl_V£ [GV_TradeDisplay_SectorSpend1] £tbl_V£ [Balance_Good1_Col] £tbl_V£\\n\"\n"
            " Disp_Timber: \"£tbl_V£ £trade_timber_small£  木材  £tbl_V£ [GV_TradeDisplay_SectorSubsistEarn10] £tbl_V£ [GV_TradeDisplay_SectorEarn10] £tbl_V£ [GV_TradeDisplay_SectorSpend10] £tbl_V£ [Balance_Good10_Col] £tbl_V£\\n£tbl_CBL££tbl_H80££tbl_CBR£\"\n";
        assert(mt_core::WriteFileBytes((ja_loc_dir / L"SYS-Disp_Trade_l_english.yml").wstring(), ja_trade));

        mt_core::GenerateOptions opt_ja;
        opt_ja.lang = mt_core::UiLang::Ja;
        opt_ja.fnt_path = fp_ja.wstring();
        opt_ja.user_yml_src = (tmp / L"ja_mod").wstring();
        opt_ja.out_dir = (tmp / L"out_ja_yml").wstring();
        opt_ja.tpl_core_gfx = sample_core_gfx;
        auto rep_ja = mt_core::GenerateAlignedMod(opt_ja);
        printf("[ja-user-yml ] ok=%d err=%dpx scanned=%d aligned=%d\n",
               rep_ja.ok ? 1 : 0, rep_ja.max_err_px, rep_ja.user_ymls_scanned, rep_ja.user_ymls_aligned);
        assert(rep_ja.ok && rep_ja.max_err_px == 0 && rep_ja.user_ymls_aligned == 1);
        std::string out_ja;
        assert(mt_core::ReadFileBytes((fs::path(opt_ja.out_dir) / L"localisation" / L"SYS-Disp_Trade_l_english.yml").wstring(), out_ja));
        assert(!mt_core::HasEu4EscapeBytes(out_ja)); // preserved UTF-8
        assert(out_ja.find("食料") != std::string::npos && out_ja.find("売却") != std::string::npos && out_ja.find("木材") != std::string::npos);
        assert(out_ja.find("粮食") == std::string::npos); // NEVER overwritten with Chinese!

        // Create a broken Korean Pop panel .yml (EU4 0x10..0x13 escaped!)
        int dig_ko[10] = {8,8,8,8,8,8,8,8,8,8};
        fs::path fp_ko = tmp / L"fonts" / L"ko_yml.fnt";
        assert(mt_core::WriteFileBytes(fp_ko.wstring(), BuildSyntheticFnt("ko_yml", dig_ko, 4, 5, 0xAC00, 0xD7A3, 14, 15, false, false)));

        fs::path ko_loc_dir = tmp / L"ko_mod" / L"localisation";
        fs::create_directories(ko_loc_dir, ec);
        std::string ko_pop_plain =
            "l_english:\n"
            " Disp_Pop0_Header: \"\\n\\n\\n£88px££mod_pop_SF££mod_pop_RE£\\n\"\n"
            " Disp_Pop0_PopTotal: \"총인구:   [GV_SF_Total] [GV_RE_Total]\\n\"\n"
            " Disp_Pop0_PopRatio: \"비율:  §T[GV_SF_Ratio] [GV_RE_Ratio]§!\\n\"\n"
            " Disp_Pop0_LifeExpec: \"£mod_pop_needs£필수품:  §v[GV_SF_FillLifeD]%§!\\n\"\n"
            " Disp_Pop1_Header: \"\\n\\n\\n£112px££mod_pop_SF£\\n\"\n"
            " Disp_Pop1_Wealth: \"총자산:  §v[GV_SF_Wealth]§!\\n\"\n";
        std::string ko_pop_esc = "\xEF\xBB\xBF" + mt_core::EncodeEu4Utf8(ko_pop_plain);
        assert(mt_core::WriteFileBytes((ko_loc_dir / L"SYS-Disp_Pop_l_english.yml").wstring(), ko_pop_esc));

        mt_core::GenerateOptions opt_ko;
        opt_ko.lang = mt_core::UiLang::Ko;
        opt_ko.fnt_path = fp_ko.wstring();
        opt_ko.user_yml_src = (ko_loc_dir / L"SYS-Disp_Pop_l_english.yml").wstring();
        opt_ko.out_dir = (tmp / L"out_ko_yml").wstring();
        auto rep_ko = mt_core::GenerateAlignedMod(opt_ko);
        printf("[ko-user-yml ] ok=%d err=%dpx scanned=%d aligned=%d\n",
               rep_ko.ok ? 1 : 0, rep_ko.max_err_px, rep_ko.user_ymls_scanned, rep_ko.user_ymls_aligned);
        assert(rep_ko.ok && rep_ko.max_err_px == 0 && rep_ko.user_ymls_aligned == 1);
        std::string out_ko_raw;
        assert(mt_core::ReadFileBytes((fs::path(opt_ko.out_dir) / L"localisation" / L"SYS-Disp_Pop_l_english.yml").wstring(), out_ko_raw));
        assert(mt_core::HasEu4EscapeBytes(out_ko_raw)); // preserved EU4 double-byte encoding!
        std::string out_ko_dec = mt_core::DecodeEu4Utf8(out_ko_raw);
        assert(out_ko_dec.find("총인구:") != std::string::npos && out_ko_dec.find("필수품:") != std::string::npos && out_ko_dec.find("총자산:") != std::string::npos);
        assert(out_ko_dec.find("总计:") == std::string::npos); // NEVER overwritten with Chinese!
    }

    // 5. Optional EU4 binary signature compatibility test via EU4_TEST_EXE env var
    {
        char* env_exe = nullptr;
        size_t env_len = 0;
        if (_dupenv_s(&env_exe, &env_len, "EU4_TEST_EXE") == 0 && env_exe && env_exe[0]) {
            std::wstring ep = mt_core::Utf8ToWide(env_exe);
            if (fs::is_regular_file(ep, ec) && !ec) {
                auto cr = mt_core::CheckEu4BinaryCompat(ep);
                printf("[eu4-compat  ] ok=%d GetReq=0x%X Render=0x%X\n",
                       cr.Compatible() ? 1 : 0, cr.get_req_rva, cr.render_rva);
                assert(cr.Compatible());
            }
        }
        if (env_exe) std::free(env_exe);
    }

    fs::remove_all(tmp, ec);
    printf("=== ALL CORE TESTS PASSED! ===\n");
    return 0;
}
