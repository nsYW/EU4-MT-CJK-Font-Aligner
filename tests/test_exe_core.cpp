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

    // 5. Modern M&T 3.0 pop alignment (GV51_*%, 5-col IdealSize, EliteBG, unit icons) + DXT5 non-mod4 .dds warning
    {
        fs::path v3_mod = tmp / L"v3_modern_mod";
        fs::create_directories(v3_mod / L"localisation", ec);
        fs::create_directories(v3_mod / L"interface" / L"localisation" / L"modifiers", ec);

        std::string pop_v3 =
            "\xEF\xBB\xBF"
            "l_english:\n"
            " Disp_Pop0_Header: \"\\n\\n\\n                      \xC2\xA3""mod_pop_SF\xC2\xA3\xC2\xA3""5px\xC2\xA3\xC2\xA3""mod_pop_RE\xC2\xA3\xC2\xA3""5px\xC2\xA3\xC2\xA3""mod_pop_TR\xC2\xA3\xC2\xA3""5px\xC2\xA3\xC2\xA3""mod_pop_BG\xC2\xA3\xC2\xA3""5px\xC2\xA3\xC2\xA3""mod_pop_NO\xC2\xA3\xC2\xA3""5px\xC2\xA3\xC2\xA3""mod_pop_CL\xC2\xA3\\n\"\n"
            " Disp_Pop0_PopTotal: \"总计/\xC2\xA3""mod_pop_thousands_small\xC2\xA3:  [GV_SF_Total]  [GV_RE_Total]  [GV_NM_Total]  [GV_BG_Total]  [GV_NO_Total]  [GV_CL_Total]\\n\"\n"
            " Disp_Pop0_PopRatio: \"比例/\xC2\xA3""mod_pop_percentage2\xC2\xA3:  \xC2\xA7T[GV_SF_Ratio]  [GV_RE_Ratio]  [GV_NM_Ratio]  [GV_BG_Ratio]  [GV_NO_Ratio]  [GV_CL_Ratio]\xC2\xA7!\\n\\n\"\n"
            " Disp_Pop0_PopBirth: \"自然增长：  \xC2\xA7Y[GV_SF_Birth]  [GV_RE_Birth]  [GV_NM_Birth]  [GV_BG_Birth]  [GV_NO_Birth]  [GV_CL_Birth]\xC2\xA7!\\n\"\n"
            " Disp_Pop0_PopIn: \"迁入：  \xC2\xA7G[GV_SF_In]  [GV_RE_In]  [GV_NM_In]  [GV_BG_In]  [GV_NO_In]  [GV_CL_In]\xC2\xA7!\\n\"\n"
            " Disp_Pop0_PopOut: \"迁出：  \xC2\xA7R[GV_SF_Out]  [GV_RE_Out]  [GV_NM_Out]  [GV_BG_Out]  [GV_NO_Out]  [GV_CL_Out]\xC2\xA7!\\n\"\n"
            " Disp_Pop0_Promoted: \"晋升：  \xC2\xA7Y[GV_SF_Promoted]  [GV_RE_Promoted]  [GV_NM_Promoted]  [GV_BG_Promoted]  [GV_NO_Promoted]  [GV_CL_Promoted]\xC2\xA7!\\n\"\n"
            " Disp_Pop0_Demoted: \"降级：  \xC2\xA7Y[GV_SF_Demoted]  [GV_RE_Demoted]  [GV_NM_Demoted]  [GV_BG_Demoted]  [GV_NO_Demoted]  [GV_CL_Demoted]\xC2\xA7!\\n\"\n"
            " Disp_Pop0_IdealSize: \"理想值：  \xC2\xA7Y[GV_Ideal_ResidentSize]  [GV_Ideal_NomadSize]  [GV_Ideal_BurgherSize]  [GV_Ideal_NobleSize]  [GV_Ideal_ClergySize]\xC2\xA7!\\n\\n\"\n"
            " Disp_Pop0_EliteBG: \"\xC2\xA3""80px\xC2\xA3\xC2\xA3""80px\xC2\xA3\xC2\xA3""80px\xC2\xA3\xC2\xA3""42px\xC2\xA3\xC2\xA3""mod_pop_eliteBG\xC2\xA3\\n\"\n"
            " Disp_Pop0_FoodExpec: \"粮食：  \xC2\xA7v[GV51_SF_FillFoodD]%  [GV51_RE_FillFoodD]%  [GV51_NM_FillFoodD]%  [GV51_BG_FillFoodD]%  [GV51_NO_FillFoodD]%  [GV51_CL_FillFoodD]%\xC2\xA7!\\n\"\n"
            " Disp_Pop0_LifeExpec: \"一丁丂七  \xC2\xA7v[GV51_SF_FillLifeD]%  [GV51_RE_FillLifeD]%  [GV51_NM_FillLifeD]%  [GV51_BG_FillLifeD]%  [GV51_NO_FillLifeD]%  [GV51_CL_FillLifeD]%\xC2\xA7!\\n\"\n"
            " Disp_Pop0_ComfortExpec: \"日用品：  \xC2\xA7""f[GV51_SF_FillComfortD]%  [GV51_RE_FillComfortD]%  [GV51_NM_FillComfortD]%  [GV51_BG_FillComfortD]%  [GV51_NO_FillComfortD]%  [GV51_CL_FillComfortD]%\xC2\xA7!\\n\"\n"
            " Disp_Pop0_LuxuryExpec: \"奢侈品：  \xC2\xA7Q[GV51_SF_FillLuxuryD]%  [GV51_RE_FillLuxuryD]%  [GV51_NM_FillLuxuryD]%  [GV51_BG_FillLuxuryD]%  [GV51_NO_FillLuxuryD]%  [GV51_CL_FillLuxuryD]%\xC2\xA7!\\n\"\n"
            " Disp_Pop0_Knowledge: \"\\n知识：  \xC2\xA7u[GV51_SF_FillKnowledgeD]%  [GV51_RE_FillKnowledgeD]%  [GV51_NM_FillKnowledgeD]%  [GV51_BG_FillKnowledgeD]%  [GV51_NO_FillKnowledgeD]%  [GV51_CL_FillKnowledgeD]%\xC2\xA7!\"\n"
            " Disp_Pop0_Freedom: \"\\n自由度：  \xC2\xA7T[GV_SF_Freedom]\xC2\xA7!\\n注：表格中人口数据单位为千\"\n"
            " Disp_Pop0_Header_Rural: \"\\n\\n\\n\"\n"
            " Disp_Pop0_Header_Urban: \"\\n\\n\\n\"\n"
            " Disp_Pop0_Header_Elite: \"[GV_Ideal_BurgherSize] [GV_Ideal_NobleSize] [GV_Ideal_ClergySize]\"\n"
            " Disp_Pop1_Header: \"\\n\\n\\n\"\n"
            " Disp_Pop1_EliteBG: \"\xC2\xA3""80px\xC2\xA3\xC2\xA3""mod_pop_eliteBG\xC2\xA3\\n\"\n"
            " Disp_Pop1_Wealth: \"财富：  [GV_SF_Wealth]\"\n"
            " Disp_Pop1_WageIncome: \"工资：  [GV_SF_IncomeProd]\"\n"
            " Disp_Pop1_PropertyInc: \"资产：  [GV_SF_IncomePrp]\"\n"
            " Disp_Pop1_TradeMoneyIncome: \"贸易：  [GV_SF_IncomeTradeValue]\"\n"
            " Disp_Pop1_CorruptionInc: \"贪腐：  [GV_BG_IncomeCrpt]\"\n"
            " Disp_Pop1_Consumption: \"消费：  [GV_SF_SpendProd]\"\n"
            " Disp_Pop1_Investment: \"投资：  [GV_SF_SpendPrp]\"\n"
            " Disp_Pop1_Taxes: \"所得税：  [GV_SF_SpendTax]\"\n"
            " Disp_Pop1_TaxRate: \"税率：  [GV_SF_SpendTaxR]\"\n";
        std::string pv_v3 =
            "\xEF\xBB\xBF"
            "l_english:\n"
            " province_tab1_pop1_b_tt: \"\\n\xC2\xA3""mod_classes\xC2\xA3\\n自然增长： [GV_SF_Birth] [GV_NM_Birth]\\n迁入： [GV_SF_In] [GV_NM_In]\\n迁出： [GV_SF_Out] [GV_NM_Out]\\n晋升： [GV_SF_Promoted] [GV_NM_Promoted]\\n降级： [GV_SF_Demoted] [GV_NM_Demoted]\\n\"\n"
            " province_tab1_pop1_d_tt: \"\\n\xC2\xA3""mod_classes\xC2\xA3\\n粮食： [GV51_SF_FillFoodD]% [GV51_NM_FillFoodD]%\\n必需品： [GV51_SF_FillLifeD]% [GV51_NM_FillLifeD]%\\n日用品： [GV51_SF_FillComfortD]% [GV51_NM_FillComfortD]%\\n奢侈品： [GV51_SF_FillLuxuryD]% [GV51_NM_FillLuxuryD]%\\n\"\n"
            " province_tab1_pop2_b_tt: \"\\n\xC2\xA3""mod_classes\xC2\xA3\\n自然增长： [GV_RE_Birth]\\n迁入： [GV_RE_In]\\n\"\n"
            " province_tab1_pop2_d_tt: \"\\n\xC2\xA3""mod_classes\xC2\xA3\\n粮食： [GV51_RE_FillFoodD]%\\n必需品： [GV51_RE_FillLifeD]%\\n\"\n";
        assert(mt_core::WriteFileBytes((v3_mod / L"localisation" / L"SYS-Disp_Pop_l_english.yml").wstring(), pop_v3));
        assert(mt_core::WriteFileBytes((v3_mod / L"localisation" / L"000_Province_View_l_english.yml").wstring(), pv_v3));

        assert(mt_core::WriteFileBytes((v3_mod / L"interface" / L"localisation.gfx").wstring(),
            "spriteTypes = { spriteType = { name = \"GFX_mod_pop_SF\" texturefile = \"interface/localisation/modifiers/mod_pop_SF.png\" } }\n"));
        assert(mt_core::WriteFileBytes((v3_mod / L"interface" / L"localisation" / L"modifiers" / L"mod_pop_SF.png").wstring(), "PNG"));
        std::string fake_dxt5(128, '\0');
        fake_dxt5[0] = 'D'; fake_dxt5[1] = 'D'; fake_dxt5[2] = 'S'; fake_dxt5[3] = ' ';
        fake_dxt5[16] = 61;
        fake_dxt5[84] = 'D'; fake_dxt5[85] = 'X'; fake_dxt5[86] = 'T'; fake_dxt5[87] = '5';
        assert(mt_core::WriteFileBytes((v3_mod / L"interface" / L"localisation" / L"modifiers" / L"mod_pop_SF.dds").wstring(), fake_dxt5));

        mt_core::GenerateOptions opt_v3;
        opt_v3.fnt_path = (tmp / L"fonts" / L"zh_std.fnt").wstring();
        opt_v3.out_dir = (tmp / L"out_v3").wstring();
        opt_v3.user_yml_src = v3_mod.wstring();
        opt_v3.sync_gfx = false;
        auto rep_v3 = mt_core::GenerateAlignedMod(opt_v3);
        printf("[v3-pop+dxt5 ] ok=%d err=%dpx aligned=%d dxt5_warn=%d\n",
               rep_v3.ok ? 1 : 0, rep_v3.max_err_px, rep_v3.user_ymls_aligned, rep_v3.dxt5_dds_warnings);
        assert(rep_v3.ok && rep_v3.max_err_px == 0 && rep_v3.user_ymls_aligned == 2);
        assert(rep_v3.dxt5_dds_warnings == 1);
        assert(rep_v3.log.find("mod_pop_SF.dds (61px->64px)") != std::string::npos);

        std::string out_pop, out_pv;
        assert(mt_core::ReadFileBytes((fs::path(opt_v3.out_dir) / L"localisation" / L"SYS-Disp_Pop_l_english.yml").wstring(), out_pop));
        assert(mt_core::ReadFileBytes((fs::path(opt_v3.out_dir) / L"localisation" / L"000_Province_View_l_english.yml").wstring(), out_pv));
        assert(out_pop.find("[GV51_SF_FillFoodD]%") != std::string::npos);
        assert(out_pop.find("[GV_Ideal_NobleSize]") != std::string::npos);
        assert(out_pop.find("mod_pop_percentage1") != std::string::npos);
        assert(out_pop.find("mod_pop_thousands") != std::string::npos);
        assert(out_pop.find("mod_pop_needs") != std::string::npos);
        assert(out_pop.find("mod_pop_income") != std::string::npos);
        assert(out_pop.find("mod_pop_spending") != std::string::npos);
        assert(out_pop.find("注：表格中人口数据单位为千") != std::string::npos);
        // For d=7px + cjk=14px: p1_lead=96, pitch=66 -> EliteBG at 96+198-4=290 = 80+80+80+50
        assert(out_pop.find("Disp_Pop0_EliteBG: \"\xC2\xA3""80px\xC2\xA3\xC2\xA3""80px\xC2\xA3\xC2\xA3""80px\xC2\xA3\xC2\xA3""50px\xC2\xA3\xC2\xA3""mod_pop_eliteBG\xC2\xA3\\n\"") != std::string::npos);
        assert(out_pv.find("[GV51_SF_FillFoodD]%") != std::string::npos);
        assert(out_pv.find("mod_pop_thousands") != std::string::npos);
        assert(out_pv.find("mod_pop_percentage1") != std::string::npos);
    }

    // 6. Optional EU4 binary signature compatibility test via EU4_TEST_EXE env var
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
