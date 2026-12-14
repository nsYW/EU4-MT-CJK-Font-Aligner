#define NOMINMAX
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <filesystem>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "mt_core.h"
#include "resource.h"

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace fs = std::filesystem;

namespace {

using mt_core::UiLang;

static const wchar_t* kRegPrefKey = L"Software\\MT_AlignTool";

// Control IDs
enum {
    IDC_CB_LANG = 1000,
    IDC_CB_FONT = 1001,
    IDC_BTN_REFRESH_FONTS,
    IDC_BTN_BROWSE_FNT,
    IDC_LBL_FONT_INFO,
    IDC_ED_YML_SRC,
    IDC_BTN_BROWSE_YML_FILE,
    IDC_BTN_BROWSE_YML_DIR,
    IDC_BTN_CLEAR_YML,
    IDC_BTN_GENERATE,
    IDC_BTN_OPEN_OUT,

    IDC_LBL_DLL_STATUS,
    IDC_BTN_BROWSE_EU4,
    IDC_BTN_INSTALL_DLL,
    IDC_BTN_UNINSTALL_DLL,

    IDC_BTN_TOGGLE_ADV,
    IDC_BTN_OPEN_ROOT_OUT,
    IDC_LBL_STATUS,

    // Advanced drawer controls
    IDC_GRP_ADV,
    IDC_CHK_SYNC_GFX,
    IDC_CB_GFX_SCOPE,
    IDC_CHK_BUNDLE_FONTS,
    IDC_CHK_SYNC_GUI,
    IDC_ED_GUI_FROM,
    IDC_ED_GUI_TO,
    IDC_BTN_SYNC_GUI_NOW,
    IDC_CHK_DEPLOY,
    IDC_ED_DEPLOY_DIR,
    IDC_BTN_BROWSE_DEPLOY,
    IDC_BTN_NORM_FNT,
    IDC_ED_LOG,
};

struct UiStrings {
    const wchar_t* font_face;
    const wchar_t* win_title;
    const wchar_t* hdr_title;
    const wchar_t* hdr_subtitle;

    const wchar_t* grp_mod;
    const wchar_t* lbl_font;
    const wchar_t* btn_refresh_fnt;
    const wchar_t* btn_browse_fnt;
    const wchar_t* lbl_yml_src;
    const wchar_t* cue_yml_src;
    const wchar_t* btn_browse_yml_file;
    const wchar_t* btn_browse_yml_dir;
    const wchar_t* btn_clear_yml;
    const wchar_t* btn_gen;
    const wchar_t* btn_open_out;

    const wchar_t* grp_dll;
    const wchar_t* btn_browse_eu4;
    const wchar_t* btn_install_dll;
    const wchar_t* btn_update_dll;
    const wchar_t* btn_uninstall_dll;

    const wchar_t* btn_adv_show;
    const wchar_t* btn_adv_hide;
    const wchar_t* btn_open_root;
    const wchar_t* status_ready;

    const wchar_t* grp_adv;
    const wchar_t* chk_gfx;
    const wchar_t* gfx_scope_0;
    const wchar_t* gfx_scope_1;
    const wchar_t* gfx_scope_2;
    const wchar_t* chk_bundle;
    const wchar_t* chk_gui;
    const wchar_t* btn_sync_gui_now;
    const wchar_t* chk_deploy;
    const wchar_t* btn_browse_deploy;
    const wchar_t* lbl_norm_fnt;
    const wchar_t* btn_norm_fnt;

    const wchar_t* tag_local_font;
    const wchar_t* tag_custom_font;

    // Dialogs & dynamic messages
    const wchar_t* dlg_fnt_title;
    const wchar_t* dlg_fnt_filter_fnt;
    const wchar_t* dlg_fnt_filter_all;
    const wchar_t* dlg_yml_title;
    const wchar_t* dlg_yml_filter;
    const wchar_t* dlg_yml_dir_title;
    const wchar_t* dlg_eu4_title;
    const wchar_t* dlg_deploy_title;
    const wchar_t* dlg_gui_dir_title;

    const wchar_t* msg_tip;
    const wchar_t* msg_err;
    const wchar_t* msg_done;
    const wchar_t* msg_dir_not_exist;
    const wchar_t* msg_pick_fnt_first;
    const wchar_t* msg_pick_fnt_above;
    const wchar_t* msg_deploy_dir_missing;

    const wchar_t* info_select_fnt;
    const wchar_t* info_read_fail;
    const wchar_t* info_check_digit;
    const wchar_t* info_tabular_ok;
    const wchar_t* info_non_tabular;
    const wchar_t* info_cjk_width;
    const wchar_t* info_native_compat;
    const wchar_t* info_auto_vpad_gfx;

    const wchar_t* status_refreshed_pre;
    const wchar_t* status_refreshed_post;
    const wchar_t* status_drop_fnt;
    const wchar_t* status_drop_yml;
    const wchar_t* status_drop_eu4;
    const wchar_t* status_drop_mod;
    const wchar_t* status_drop_none;

    const wchar_t* dll_not_found;
    const wchar_t* dll_installed_prefix;
    const wchar_t* dll_not_installed_prefix;
    const wchar_t* dll_compat_ok;
    const wchar_t* dll_compat_mismatch;
    const wchar_t* dll_loader_ok;
    const wchar_t* dll_loader_missing;
    const wchar_t* dll_eu4_running;
    const wchar_t* dll_mismatch_confirm;
    const wchar_t* dll_mismatch_title;
    const wchar_t* dll_res_missing;
    const wchar_t* dll_write_locked;
    const wchar_t* dll_write_locked_title;
    const wchar_t* dll_install_status;
    const wchar_t* dll_install_ok_body_pre;
    const wchar_t* dll_install_ok_body_post;
    const wchar_t* dll_install_ok_title;
    const wchar_t* dll_del_locked;
    const wchar_t* dll_del_fail_title;
    const wchar_t* dll_uninstalled_status;
    const wchar_t* dll_uninstalled_body;
    const wchar_t* dll_uninstalled_title;

    const wchar_t* gen_running_pre;
    const wchar_t* gen_running_post;
    const wchar_t* gen_done_status;
    const wchar_t* gen_ok_title;
    const wchar_t* gen_ok_head_pre;
    const wchar_t* gen_ok_head_post;
    const wchar_t* gen_ok_opt_fnt_1;
    const wchar_t* gen_ok_opt_fnt_2;
    const wchar_t* gen_ok_opt_fnt_3;
    const wchar_t* gen_ok_pop3;
    const wchar_t* gen_ok_vpad;
    const wchar_t* gen_ok_user_yml_pre;
    const wchar_t* gen_ok_user_yml_post;
    const wchar_t* gen_ok_no_yml_overwrite;
    const wchar_t* gen_ok_gfx_pre;
    const wchar_t* gen_ok_gfx_post;
    const wchar_t* gen_ok_bundle_pre;
    const wchar_t* gen_ok_bundle_post;
    const wchar_t* gen_ok_gui_pre;
    const wchar_t* gen_ok_gui_post;
    const wchar_t* gen_ok_out_dir;
    const wchar_t* gen_ok_open_ask;
    const wchar_t* gen_fail_status;
    const wchar_t* gen_fail_title;

    const wchar_t* norm_fail_title;
    const wchar_t* norm_done_status;
    const wchar_t* norm_done_body_pre;
    const wchar_t* norm_done_title;

    const wchar_t* gui_need_diff;
    const wchar_t* gui_confirm_pre;
    const wchar_t* gui_confirm_mid;
    const wchar_t* gui_confirm_post;
    const wchar_t* gui_confirm_title;
    const wchar_t* gui_done_status_pre;
    const wchar_t* gui_done_status_post;
    const wchar_t* gui_done_body_1;
    const wchar_t* gui_done_body_2;
    const wchar_t* gui_done_body_3;
};

static const UiStrings kLangStrings[3] = {
    // 0: Simplified Chinese (中文)
    {
        L"Microsoft YaHei UI",
        L"M&T 表格一键对齐工具（中日韩）",
        L"M&T 表格一键对齐工具（免 Python 独立版）",
        L"推荐直接用方案 A（输出修改后的文件直接覆盖替换原文件）；支持拖入 .fnt 或目录",

        L" 【推荐】方案 A：一键生成 0px 覆盖替换文件（直接覆盖原文件，无需新建 Mod） ",
        L"选择字体：",
        L"刷新",
        L"浏览 .fnt...",
        L"译文(可选)：",
        L"留空=只修字库；可选或拖入自己的 .yml 或 localisation 目录自动对齐",
        L"选.yml",
        L"选目录",
        L"清空",
        L"一键生成覆盖替换文件",
        L"打开输出",

        L" 【可选】方案 B：一键安装通用对齐 DLL（Steam/GOG 1.37 运行时自动对齐） ",
        L"换游戏目录...",
        L"一键安装通用对齐 DLL 到游戏",
        L"更新通用对齐 DLL 到最新版",
        L"卸载",

        L"▸ 高级选项（.gui 同步 / 强契约规范化 / 日志）",
        L"▾ 收起高级选项",
        L"打开输出总目录",
        L"就绪（支持直接拖入 .fnt 文件或目录）",

        L" 高级选项（自动记住上次设置） ",
        L"输出整份 .gfx：",
        L"智能匹配全档位整份 core.gfx（推荐，零缺字）",
        L"同步 Tooltip + 正文/聊天字体（16/18pt）",
        L"仅同步 Tooltip 字体（ToolTip_Font / ToolTip_Font_Big）",
        L"额外复制未修改的配套字库图集（.dds 等，直接覆盖已有字库目录时无需勾选）",
        L"同步 .gui 字体名：",
        L"单独同步 interface/.gui",
        L"生成后直接覆盖目标目录：",
        L"选目录...",
        L"方案 1 单独工具：把当前 .fnt 规范化为 M&T 标准契约（数字7/空格4/全角14）",
        L"一键规范化 .fnt",

        L"本地字库",
        L"自定义",

        L"选择你要用的中日韩字体 (.fnt)",
        L"BMFont 字体文件 (*.fnt)",
        L"所有文件 (*.*)",
        L"选择要自动对齐的翻译文件 (.yml)",
        L"EU4 本地化文件 (*.yml)",
        L"选择包含译文 .yml 的 localisation（或 Mod）目录",
        L"选择 Europa Universalis IV 安装目录（含 eu4.exe）",
        L"选择目标 Mod 根目录（含 localisation/）",
        L"选择要同步 .gui 字体的 interface 目录",

        L"提示",
        L"错误",
        L"完成",
        L"目录尚不存在：\n",
        L"请先选择一个 .fnt 字体文件！",
        L"请先在上方选择一个 .fnt 字体文件！",
        L"你勾选了自动覆盖到 Mod 目录，但该目录不存在！",

        L"请选择或拖入一个中日韩 (CJK) 字体 .fnt 文件",
        L"读取字体失败：",
        L"体检：数字 ",
        L"px 等宽 ✓",
        L"px 非等宽（点击后自动修为等宽）",
        L"  |  全角 ",
        L"原生兼容 M&T，无需额外补丁",
        L"将自动生成补白表与 .gfx 绑定",

        L"已刷新字库：共检测到 ",
        L" 个中日韩 (CJK) 字体",
        L"已通过拖放选中字体：",
        L"已通过拖放选中待对齐译文：",
        L"已通过拖放设置 EU4 目录：",
        L"已通过拖放设置译文目录：",
        L"拖入的文件不是 .fnt / .yml，也不是有效的 EU4 / 翻译目录",

        L"未自动找到 EU4 目录，请点右侧「换游戏目录...」或直接拖入目录",
        L"已安装 ✓",
        L"未安装",
        L"Steam/GOG 1.37 兼容 ✓",
        L"⚠ 版本特征码不匹配",
        L"双字节引导器 ✓",
        L"未检测到 version.dll",
        L"检测到 EU4 游戏正在运行！\n\n请先完全关闭 EU4 游戏后再安装或卸载插件。",
        L"当前 eu4.exe 未匹配到 1.37 字体 Hook 特征码（可能是旧版本或非标准二进制），DLL 安装后将自动跳过挂钩而不生效。\n\n是否仍要继续复制文件？",
        L"版本兼容性提示",
        L"找不到内置的 mt_tooltip_align.dll 资源！",
        L"写入失败！请先完全关闭正在运行的 EU4 游戏后再点安装。",
        L"写入被占用",
        L"通用对齐 DLL 已安装到 ",
        L"通用对齐 DLL 已安装到：\n",
        L"\n\n直接启动游戏即可对任意中日韩字库自动对齐！",
        L"安装成功",
        L"无法删除插件文件，请先关闭正在运行的 EU4 游戏！",
        L"删除失败",
        L"已从游戏目录卸载通用对齐 DLL",
        L"已移除通用对齐 DLL 插件。",
        L"卸载完成",

        L"正在为 ",
        L" 生成 0px 覆盖替换文件...",
        L"完成！已生成覆盖替换文件 → ",
        L"生成成功（0px 误差）",
        L"已为 ",
        L" 生成修改后的 0px 对齐文件！\n请将输出目录里的子文件夹直接复制覆盖到你的翻译目录即可：\n\n",
        L"• 已输出优化版字库 gfx/fonts/（数字=",
        L"px / 全角=",
        L"px，无粘连）\n",
        L"• 已生成全语种通用 3 位小数对齐补丁（pop_3dec）\n",
        L"• 已自动生成 ValuePad 补白补丁（全语种通用）\n",
        L"• 已自动对齐你的译文 .yml（共输出 ",
        L" 个文件，保留原语种与原编码，0px 误差）\n",
        L"• 未覆盖任何游戏译文 .yml（完全保留原译文）\n",
        L"• 已输出整份 .gfx 字体绑定（更新 ",
        L" 处）\n",
        L"• 已自动打包配套字库（.fnt + .dds 共 ",
        L" 个文件）\n",
        L"• 已同步 .gui 字体指定（",
        L" 处）\n",
        L"\n输出目录：\n",
        L"\n\n是否现在打开成品文件夹？",
        L"生成失败：",
        L"生成失败",

        L"规范化失败",
        L"规范化完成 → ",
        L"已按 M&T 标准契约规范化（数字7 / 空格4 / 全角CJK 14，未改动 .dds）！\n\n输出位置：\n",
        L"规范化完成",

        L"请输入不同的原字体名和目标字体名（如 Main_16 → vic_18）。",
        L"确定将 ",
        L" 下所有 .gui 中的：\n\n  font = \"",
        L"\"\n\n（修改前会自动生成 .bak-font-sync 备份）",
        L"确认批量同步 .gui",
        L".gui 同步完成：共替换 ",
        L" 处",
        L"同步完成！修改了 ",
        L" 个 .gui 文件，共替换 ",
        L" 处。",
    },
    // 1: Japanese (日本語)
    {
        L"Yu Gothic UI",
        L"M&T 表ワンクリック整列ツール（日中韓）",
        L"M&T 表ワンクリック整列ツール（Python 不要・単体版）",
        L"推奨：プラン A（修正済みファイルを出力してそのまま上書き置換・DLL 不要）。D&D 対応",

        L" 【推奨】プラン A：0px 上書き置換ファイルを一括生成（既存ファイルへ上書き） ",
        L"フォント：",
        L"再読込",
        L"参照 .fnt...",
        L"翻訳(任意)：",
        L"空欄=フォントのみ；翻訳 .yml や localisation フォルダをドロップで自動整列",
        L".yml",
        L"フォルダ",
        L"クリア",
        L"上書き置換ファイルを一括生成",
        L"出力を開く",

        L" 【任意】プラン B：汎用整列 DLL を一括導入（Steam/GOG 1.37 リアルタイム整列） ",
        L"ゲーム場所...",
        L"汎用整列 DLL をゲームへ一括導入",
        L"汎用整列 DLL を最新版に更新",
        L"削除",

        L"▸ 詳細オプション（.gui 同期 / 規格正規化 / ログ）",
        L"▾ 詳細オプションを閉じる",
        L"出力ルートを開く",
        L"準備完了（.fnt やフォルダのドラッグ＆ドロップに対応）",

        L" 詳細オプション（設定は自動保存されます） ",
        L"完全 .gfx を出力：",
        L"全サイズ自動マッチ core.gfx（推奨・文字欠け防止）",
        L"Tooltip＋本文/チャットフォントを同期（16/18pt）",
        L"Tooltip フォントのみ同期（ToolTip_Font / ToolTip_Font_Big）",
        L"未変更の関連フォント画像（.dds 等）もコピー（既存フォルダへ上書きする場合は不要）",
        L".gui フォント名同期：",
        L"interface/.gui のみ同期",
        L"生成後に直接上書き：",
        L"選択...",
        L"単体正規化：選択中 .fnt を M&T 標準規格へ正規化（数字7/空白4/全角14）",
        L".fnt を一括正規化",

        L"ローカル",
        L"カスタム",

        L"使用する日中韓フォント (.fnt) を選択",
        L"BMFont フォントファイル (*.fnt)",
        L"すべてのファイル (*.*)",
        L"自動整列する翻訳ファイル (.yml) を選択",
        L"EU4 ローカライズファイル (*.yml)",
        L"翻訳 .yml を含む localisation（または Mod）フォルダを選択",
        L"Europa Universalis IV インストール先を選択（eu4.exe を含む）",
        L"対象 Mod ルートフォルダを選択（localisation/ を含む）",
        L".gui フォントを同期する interface フォルダを選択",

        L"お知らせ",
        L"エラー",
        L"完了",
        L"フォルダがまだ存在しません：\n",
        L"先に .fnt フォントファイルを選択してください！",
        L"先に上部で .fnt フォントファイルを選択してください！",
        L"Mod フォルダ自動上書きが有効ですが、指定フォルダが存在しません！",

        L"日中韓 (CJK) フォントの .fnt ファイルを選択またはドロップしてください",
        L"フォント読込失敗：",
        L"診断：数字 ",
        L"px 等幅 ✓",
        L"px 非等幅（生成時に自動で等幅化）",
        L"  |  全角 ",
        L"M&T 標準互換・追加パッチ不要",
        L"ValuePad と .gfx バインドを自動生成",

        L"フォント一覧を更新しました：計 ",
        L" 個の CJK フォントを検出",
        L"ドロップからフォントを選択しました：",
        L"ドロップから整列対象の翻訳を設定しました：",
        L"ドロップから EU4 フォルダを設定しました：",
        L"ドロップから翻訳フォルダを設定しました：",
        L"ドロップされた項目は .fnt / .yml または有効な EU4 / 翻訳フォルダではありません",

        L"EU4 フォルダ未検出。右の「ゲーム場所...」またはフォルダをドロップしてください",
        L"導入済み ✓",
        L"未導入",
        L"Steam/GOG 1.37 互換 ✓",
        L"⚠ バージョン署名不一致",
        L"version.dll 検出 ✓",
        L"version.dll 未検出",
        L"EU4 が実行中です！\n\n先に EU4 を完全に終了してから導入または削除を行ってください。",
        L"この eu4.exe は 1.37 フォント署名と一致しません（旧版または非対応ビルドの可能性）。導入してもフックは安全にスキップされます。\n\nそれでもコピーを続行しますか？",
        L"バージョン互換性の確認",
        L"内蔵の mt_tooltip_align.dll リソースが見つかりません！",
        L"書き込みに失敗しました。実行中の EU4 を完全に終了してから再度お試しください。",
        L"ファイル使用中",
        L"汎用整列 DLL を導入しました → ",
        L"汎用整列 DLL を以下へ導入しました：\n",
        L"\n\nそのままゲームを起動すれば、任意の日中韓フォントで自動整列されます！",
        L"導入完了",
        L"プラグインを削除できません。実行中の EU4 を終了してから再試行してください。",
        L"削除失敗",
        L"ゲームフォルダから汎用整列 DLL を削除しました",
        L"汎用整列 DLL プラグインを削除しました。",
        L"削除完了",

        L"",
        L" 用の 0px 上書き置換ファイルを生成中...",
        L"完了！上書き置換ファイルを出力しました → ",
        L"生成成功（誤差 0px）",
        L"",
        L" 用の 0px 修正ファイルを生成しました！\n出力フォルダ内の各サブフォルダをお使いの翻訳フォルダへそのまま上書きコピーしてください：\n\n",
        L"• 最適化フォントを出力しました: gfx/fonts/（数字=",
        L"px / 全角=",
        L"px、重なり防止）\n",
        L"• 全言語共通の小数3桁ズレ修正（pop_3dec）を生成しました\n",
        L"• ValuePad パディングパッチを自動生成しました（全言語共通）\n",
        L"• 翻訳 .yml を自動整列しました（計 ",
        L" ファイル、元の翻訳・文字コードを保持・誤差 0px）\n",
        L"• 翻訳テキスト .yml は一切出力・上書きしません\n",
        L"• 完全な .gfx フォント設定を出力しました（",
        L" 箇所更新）\n",
        L"• 関連フォント（.fnt + .dds 計 ",
        L" ファイル）を自動同梱しました\n",
        L"• .gui フォント指定を同期しました（",
        L" 箇所）\n",
        L"\n出力フォルダ：\n",
        L"\n\n今すぐ出力フォルダを開きますか？",
        L"生成失敗：",
        L"生成失敗",

        L"正規化失敗",
        L"正規化完了 → ",
        L"M&T 標準規格（数字7 / 空白4 / 全角CJK 14、.dds 無変更）へ正規化しました！\n\n出力先：\n",
        L"正規化完了",

        L"異なる元フォント名と変換先フォント名を入力してください（例：Main_16 → vic_18）。",
        L"",
        L" 内のすべての .gui について次を置換しますか？\n\n  font = \"",
        L"\"\n\n（変更前に .bak-font-sync バックアップを自動作成します）",
        L".gui 一括同期の確認",
        L".gui 同期完了：",
        L" 箇所置換",
        L"同期完了！",
        L" 個の .gui ファイルを更新し、計 ",
        L" 箇所を置換しました。",
    },
    // 2: Korean (한국어)
    {
        L"Malgun Gothic",
        L"M&T 표 원클릭 정렬 도구 (한중일)",
        L"M&T 표 원클릭 정렬 도구 (Python 불필요 단독판)",
        L"권장: 방안 A (수정된 파일을 출력해 기존 파일에 바로 덮어쓰기, DLL 불필요). 드래그 앤 드롭 지원",

        L" 【권장】방안 A: 0px 덮어쓰기용 수정 파일 원클릭 생성 (기존 파일에 바로 덮어쓰기) ",
        L"글꼴 선택:",
        L"새로고침",
        L".fnt 찾아보기",
        L"번역(선택):",
        L"비움=글꼴만; 번역 .yml 또는 localisation 폴더를 드롭하면 자동 정렬",
        L".yml",
        L"폴더",
        L"비우기",
        L"덮어쓰기용 수정 파일 생성",
        L"출력 폴더",

        L" 【선택】방안 B: 범용 정렬 DLL 원클릭 설치 (Steam/GOG 1.37 실시간 자동 정렬) ",
        L"게임 폴더...",
        L"범용 정렬 DLL 게임에 원클릭 설치",
        L"범용 정렬 DLL 최신 버전으로 업데이트",
        L"제거",

        L"▸ 고급 옵션 (.gui 동기화 / 규격 정규화 / 로그)",
        L"▾ 고급 옵션 접기",
        L"출력 루트 열기",
        L"준비됨 (.fnt 파일 또는 폴더 드래그 앤 드롭 지원)",

        L" 고급 옵션 (설정이 자동 저장됩니다) ",
        L"전체 .gfx 출력:",
        L"전 크기 자동 매칭 core.gfx (권장, 글자 누락 방지)",
        L"Tooltip + 본문/채팅 글꼴 동기화 (16/18pt)",
        L"Tooltip 글꼴만 동기화 (ToolTip_Font / ToolTip_Font_Big)",
        L"수정되지 않은 관련 글꼴 텍스처(.dds 등)도 복사 (기존 폴더에 덮어쓰기 시 불필요)",
        L".gui 글꼴명 동기화:",
        L"interface/.gui 단독 동기화",
        L"생성 후 대상 폴더에 바로 덮어쓰기:",
        L"폴더 선택...",
        L"단독 정규화: 현재 .fnt를 M&T 표준 규격으로 정규화 (숫자7/공백4/전각14)",
        L".fnt 원클릭 정규화",

        L"로컬 글꼴",
        L"사용자 지정",

        L"사용할 한중일 글꼴 (.fnt) 선택",
        L"BMFont 글꼴 파일 (*.fnt)",
        L"모든 파일 (*.*)",
        L"자동 정렬할 번역 파일 (.yml) 선택",
        L"EU4 로컬라이제이션 파일 (*.yml)",
        L"번역 .yml이 포함된 localisation(또는 Mod) 폴더 선택",
        L"Europa Universalis IV 설치 폴더 선택 (eu4.exe 포함)",
        L"대상 Mod 루트 폴더 선택 (localisation/ 포함)",
        L".gui 글꼴을 동기화할 interface 폴더 선택",

        L"알림",
        L"오류",
        L"완료",
        L"폴더가 아직 존재하지 않습니다:\n",
        L"먼저 .fnt 글꼴 파일을 선택하세요!",
        L"먼저 위에서 .fnt 글꼴 파일을 선택하세요!",
        L"Mod 폴더 자동 덮어쓰기가 선택되어 있지만 해당 폴더가 존재하지 않습니다!",

        L"한중일 (CJK) 글꼴 .fnt 파일을 선택하거나 끌어다 놓으세요",
        L"글꼴 읽기 실패: ",
        L"진단: 숫자 ",
        L"px 고정폭 ✓",
        L"px 가변폭 (생성 시 자동 고정폭 보정)",
        L"  |  전각 ",
        L"M&T 기본 호환, 추가 패치 불필요",
        L"ValuePad 및 .gfx 바인딩 자동 생성",

        L"글꼴 목록 새로고침 완료: 총 ",
        L"개의 CJK 글꼴 감지됨",
        L"드래그 앤 드롭으로 글꼴 선택됨: ",
        L"드래그 앤 드롭으로 정렬할 번역 설정됨: ",
        L"드래그 앤 드롭으로 EU4 폴더 설정됨: ",
        L"드래그 앤 드롭으로 번역 폴더 설정됨: ",
        L"드롭된 항목은 .fnt / .yml 또는 유효한 EU4 / 번역 폴더가 아닙니다",

        L"EU4 폴더를 찾지 못했습니다. 오른쪽「게임 폴더...」또는 폴더를 끌어다 놓으세요",
        L"설치됨 ✓",
        L"미설치",
        L"Steam/GOG 1.37 호환 ✓",
        L"⚠ 버전 시그니처 불일치",
        L"version.dll 확인 ✓",
        L"version.dll 없음",
        L"EU4 게임이 실행 중입니다!\n\n먼저 EU4를 완전히 종료한 뒤 설치 또는 제거를 진행하세요.",
        L"현재 eu4.exe에서 1.37 글꼴 시그니처를 찾지 못했습니다 (구버전 또는 비표준 빌드일 수 있음). 설치해도 안전하게 건너뛰어 적용되지 않습니다.\n\n그래도 파일을 복사하시겠습니까?",
        L"버전 호환성 확인",
        L"내장된 mt_tooltip_align.dll 리소스를 찾을 수 없습니다!",
        L"쓰기에 실패했습니다! 실행 중인 EU4를 완전히 종료한 뒤 다시 시도하세요.",
        L"파일 사용 중",
        L"범용 정렬 DLL 설치 완료 → ",
        L"범용 정렬 DLL이 다음 위치에 설치되었습니다:\n",
        L"\n\n게임을 실행하면 모든 한중일 글꼴에서 자동으로 표가 정렬됩니다!",
        L"설치 완료",
        L"플러그인 파일을 삭제할 수 없습니다. 실행 중인 EU4를 먼저 종료하세요!",
        L"삭제 실패",
        L"게임 폴더에서 범용 정렬 DLL을 제거했습니다",
        L"범용 정렬 DLL 플러그인을 제거했습니다.",
        L"제거 완료",

        L"",
        L" 용 0px 덮어쓰기 파일 생성 중...",
        L"완료! 덮어쓰기용 수정 파일 생성 완료 → ",
        L"생성 성공 (0px 오차)",
        L"",
        L" 용 0px 수정 파일을 생성했습니다!\n출력 폴더 안의 하위 폴더를 사용 중인 번역 폴더에 그대로 덮어쓰기하세요:\n\n",
        L"• 최적화 글꼴 출력 완료: gfx/fonts/ (숫자=",
        L"px / 전각=",
        L"px, 겹침 방지)\n",
        L"• 전 언어 공용 소수 3자리 보정(pop_3dec) 생성 완료\n",
        L"• ValuePad 패딩 패치 자동 생성 완료 (모든 언어 공용)\n",
        L"• 번역 .yml 자동 정렬 완료 (총 ",
        L"개 파일, 원본 언어·인코딩 유지, 0px 오차)\n",
        L"• 번역 텍스트 .yml 파일은 출력하거나 덮어쓰지 않습니다\n",
        L"• 전체 .gfx 글꼴 바인딩 출력 완료 (",
        L"곳 변경)\n",
        L"• 관련 글꼴 (.fnt + .dds 총 ",
        L"개 파일) 자동 번들 완료\n",
        L"• .gui 글꼴 지정 동기화 완료 (",
        L"곳)\n",
        L"\n출력 폴더:\n",
        L"\n\n지금 출력 폴더를 여시겠습니까?",
        L"생성 실패: ",
        L"생성 실패",

        L"정규화 실패",
        L"정규화 완료 → ",
        L"M&T 표준 규격(숫자7 / 공백4 / 전각 CJK 14, .dds 무변경)으로 정규화했습니다!\n\n출력 경로:\n",
        L"정규화 완료",

        L"서로 다른 원본 글꼴명과 대상 글꼴명을 입력하세요 (예: Main_16 → vic_18).",
        L"",
        L" 폴더의 모든 .gui 파일에서 다음을 치환하시겠습니까?\n\n  font = \"",
        L"\"\n\n(수정 전 .bak-font-sync 백업이 자동 생성됩니다)",
        L".gui 일괄 동기화 확인",
        L".gui 동기화 완료: 총 ",
        L"곳 치환",
        L"동기화 완료! ",
        L"개의 .gui 파일을 수정하고 총 ",
        L"곳을 치환했습니다.",
    },
};

struct FontItem {
    bool is_local = false;
    bool is_custom = false;
    std::wstring mod_tag;
    std::wstring filename;
    std::wstring path;
};

struct SavedPrefs {
    bool has_lang = false;
    UiLang lang = UiLang::Zh;
    bool sync_gfx = true;
    int gfx_scope = 0;
    bool bundle_fonts = false;
    bool sync_gui = false;
    std::wstring gui_from = L"Main_16";
    std::wstring gui_to = L"vic_18";
    bool deploy_enabled = false;
    std::wstring deploy_dir;
    bool adv_open = false;
    std::wstring last_fnt;
    std::wstring last_yml_src;
    std::wstring last_eu4_dir;
};

struct AppState {
    HINSTANCE hInst = nullptr;
    HWND hWnd = nullptr;
    HFONT hFont = nullptr;
    HFONT hFontBold = nullptr;
    HFONT hFontTitle = nullptr;
    HFONT hFontMono = nullptr;
    int dpi = 96;
    UiLang lang = UiLang::Zh;

    std::wstring exe_dir;
    std::wstring eu4_dir;
    std::wstring eu4_compat_cached_dir;
    mt_core::Eu4CompatReport eu4_compat;
    std::wstring last_out_dir;
    std::vector<FontItem> fonts;
    std::wstring selected_fnt;
    bool adv_open = false;

    // Control handles
    HWND lblTitle = nullptr, lblSubtitle = nullptr, cbLang = nullptr;
    HWND grpMod = nullptr, lblFont = nullptr, cbFont = nullptr, btnRefreshFnt = nullptr, btnBrowseFnt = nullptr;
    HWND lblFontInfo = nullptr, lblYmlSrc = nullptr, edYmlSrc = nullptr;
    HWND btnBrowseYmlFile = nullptr, btnBrowseYmlDir = nullptr, btnClearYml = nullptr;
    HWND btnGen = nullptr, btnOpenOut = nullptr;
    HWND grpDll = nullptr, lblDllStatus = nullptr, btnBrowseEu4 = nullptr;
    HWND btnDll = nullptr, btnUninstall = nullptr;
    HWND btnToggleAdv = nullptr, btnOpenRoot = nullptr, lblStatus = nullptr;

    HWND grpAdv = nullptr, chkGfx = nullptr, cbGfxScope = nullptr, chkBundle = nullptr;
    HWND chkGui = nullptr, edGuiFrom = nullptr, lblGuiArrow = nullptr, edGuiTo = nullptr, btnSyncGuiNow = nullptr;
    HWND chkDeploy = nullptr, edDeploy = nullptr, btnBrowseDeploy = nullptr;
    HWND lblNormFnt = nullptr, btnNormFnt = nullptr, edLog = nullptr;
    std::vector<HWND> adv_controls;
    std::vector<HWND> normal_font_controls;
    std::vector<HWND> bold_font_controls;

    int S(int px) const { return MulDiv(px, dpi, 96); }
};

AppState g;

const UiStrings& T() {
    return kLangStrings[static_cast<int>(g.lang)];
}

UiLang DetectSystemUiLang() {
    LANGID lid = GetUserDefaultUILanguage();
    WORD primary = PRIMARYLANGID(lid);
    if (primary == LANG_JAPANESE) return UiLang::Ja;
    if (primary == LANG_KOREAN) return UiLang::Ko;
    return UiLang::Zh;
}

bool IsEu4Running() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    bool found = false;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"eu4.exe") == 0) {
                found = true;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

std::wstring GetEditText(HWND h) {
    if (!h) return {};
    int len = GetWindowTextLengthW(h);
    std::wstring s(len, L'\0');
    GetWindowTextW(h, s.data(), len + 1);
    return s;
}

// ============================================================================
// Persistent Preferences (HKCU\Software\MT_AlignTool)
// ============================================================================
bool RegReadDword(HKEY hk, const wchar_t* name, DWORD& out) {
    DWORD type = 0, sz = sizeof(out);
    return RegQueryValueExW(hk, name, nullptr, &type, reinterpret_cast<LPBYTE>(&out), &sz) == ERROR_SUCCESS && type == REG_DWORD;
}

bool RegReadStr(HKEY hk, const wchar_t* name, std::wstring& out) {
    DWORD type = 0, sz = 0;
    if (RegQueryValueExW(hk, name, nullptr, &type, nullptr, &sz) != ERROR_SUCCESS || type != REG_SZ || sz < sizeof(wchar_t)) {
        return false;
    }
    std::wstring buf(sz / sizeof(wchar_t), L'\0');
    if (RegQueryValueExW(hk, name, nullptr, &type, reinterpret_cast<LPBYTE>(buf.data()), &sz) != ERROR_SUCCESS) return false;
    while (!buf.empty() && buf.back() == L'\0') buf.pop_back();
    out = std::move(buf);
    return true;
}

void RegWriteDword(HKEY hk, const wchar_t* name, DWORD val) {
    RegSetValueExW(hk, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&val), sizeof(val));
}

void RegWriteStr(HKEY hk, const wchar_t* name, const std::wstring& val) {
    RegSetValueExW(hk, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(val.c_str()),
                   static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t)));
}

SavedPrefs LoadPrefs() {
    SavedPrefs p;
    HKEY hk = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegPrefKey, 0, KEY_READ, &hk) != ERROR_SUCCESS) return p;
    DWORD v = 0;
    if (RegReadDword(hk, L"Lang", v) && v <= 2) { p.has_lang = true; p.lang = static_cast<UiLang>(v); }
    if (RegReadDword(hk, L"SyncGfx", v)) p.sync_gfx = (v != 0);
    if (RegReadDword(hk, L"GfxScope", v) && v <= 2) p.gfx_scope = static_cast<int>(v);
    if (RegReadDword(hk, L"BundleFonts", v)) p.bundle_fonts = (v != 0);
    if (RegReadDword(hk, L"SyncGui", v)) p.sync_gui = (v != 0);
    if (RegReadDword(hk, L"DeployEnabled", v)) p.deploy_enabled = (v != 0);
    if (RegReadDword(hk, L"AdvOpen", v)) p.adv_open = (v != 0);
    RegReadStr(hk, L"GuiFrom", p.gui_from);
    RegReadStr(hk, L"GuiTo", p.gui_to);
    RegReadStr(hk, L"DeployDir", p.deploy_dir);
    RegReadStr(hk, L"LastFnt", p.last_fnt);
    RegReadStr(hk, L"LastYmlSrc", p.last_yml_src);
    RegReadStr(hk, L"LastEu4Dir", p.last_eu4_dir);
    RegCloseKey(hk);
    return p;
}

void SavePrefs() {
    if (!g.hWnd) return;
    HKEY hk = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegPrefKey, 0, nullptr, 0, KEY_WRITE, nullptr, &hk, nullptr) != ERROR_SUCCESS) return;
    RegWriteDword(hk, L"Lang", static_cast<DWORD>(g.lang));
    if (g.chkGfx)     RegWriteDword(hk, L"SyncGfx", (SendMessageW(g.chkGfx, BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1u : 0u);
    if (g.cbGfxScope) {
        int s = static_cast<int>(SendMessageW(g.cbGfxScope, CB_GETCURSEL, 0, 0));
        RegWriteDword(hk, L"GfxScope", (s >= 0 && s <= 2) ? static_cast<DWORD>(s) : 0u);
    }
    if (g.chkBundle) RegWriteDword(hk, L"BundleFonts", (SendMessageW(g.chkBundle, BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1u : 0u);
    if (g.chkGui)    RegWriteDword(hk, L"SyncGui", (SendMessageW(g.chkGui, BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1u : 0u);
    if (g.edGuiFrom) RegWriteStr(hk, L"GuiFrom", GetEditText(g.edGuiFrom));
    if (g.edGuiTo)   RegWriteStr(hk, L"GuiTo", GetEditText(g.edGuiTo));
    if (g.chkDeploy) RegWriteDword(hk, L"DeployEnabled", (SendMessageW(g.chkDeploy, BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1u : 0u);
    if (g.edDeploy)  RegWriteStr(hk, L"DeployDir", GetEditText(g.edDeploy));
    RegWriteDword(hk, L"AdvOpen", g.adv_open ? 1u : 0u);
    RegWriteStr(hk, L"LastFnt", g.selected_fnt);
    if (g.edYmlSrc) RegWriteStr(hk, L"LastYmlSrc", GetEditText(g.edYmlSrc));
    RegWriteStr(hk, L"LastEu4Dir", g.eu4_dir);
    RegCloseKey(hk);
}

std::wstring FormatFontItemLabel(const FontItem& item) {
    if (item.is_local) return L"[" + std::wstring(T().tag_local_font) + L"] " + item.filename;
    if (item.is_custom) return L"[" + std::wstring(T().tag_custom_font) + L"] " + item.filename;
    return L"[" + item.mod_tag + L"] " + item.filename;
}

std::string LoadEmbeddedResource(int res_id) {
    HRSRC hr = FindResourceW(g.hInst, MAKEINTRESOURCEW(res_id), RT_RCDATA);
    if (!hr) return {};
    HGLOBAL hg = LoadResource(g.hInst, hr);
    if (!hg) return {};
    DWORD sz = SizeofResource(g.hInst, hr);
    const char* p = static_cast<const char*>(LockResource(hg));
    if (!p || sz == 0) return {};
    return std::string(p, sz);
}

std::string LoadLocalOrEmbedded(const fs::path& local_rel, int res_id) {
    std::string data;
    fs::path p = fs::path(g.exe_dir) / local_rel;
    std::error_code ec;
    if (fs::is_regular_file(p, ec) && !ec && mt_core::ReadFileBytes(p.wstring(), data)) {
        return data;
    }
    return LoadEmbeddedResource(res_id);
}

std::vector<std::wstring> DetectSteamLibraries() {
    std::vector<std::wstring> libs;
    std::set<std::wstring> seen;
    auto add_lib = [&](std::wstring p) {
        for (auto& ch : p) if (ch == L'/') ch = L'\\';
        while (!p.empty() && p.back() == L'\\') p.pop_back();
        if (p.empty()) return;
        std::wstring low = p;
        std::transform(low.begin(), low.end(), low.begin(), ::towlower);
        std::error_code ec;
        if (seen.insert(low).second && fs::is_directory(fs::path(p) / L"steamapps", ec) && !ec) {
            libs.push_back(p);
        }
    };

    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        wchar_t buf[MAX_PATH] = {};
        DWORD sz = sizeof(buf);
        if (RegQueryValueExW(hKey, L"SteamPath", nullptr, nullptr, reinterpret_cast<LPBYTE>(buf), &sz) == ERROR_SUCCESS) {
            std::wstring steam_root(buf);
            add_lib(steam_root);
            std::string vdf;
            if (mt_core::ReadFileBytes((fs::path(steam_root) / L"steamapps" / L"libraryfolders.vdf").wstring(), vdf)) {
                std::regex path_re(R"(\"path\"\s+\"([^\"]+)\")");
                for (std::sregex_iterator it(vdf.begin(), vdf.end(), path_re), end; it != end; ++it) {
                    std::string raw = (*it)[1].str();
                    std::string unesc;
                    for (size_t i = 0; i < raw.size(); ++i) {
                        if (raw[i] == '\\' && i + 1 < raw.size() && raw[i + 1] == '\\') { unesc.push_back('\\'); ++i; }
                        else unesc.push_back(raw[i]);
                    }
                    add_lib(mt_core::Utf8ToWide(unesc));
                }
            }
        }
        RegCloseKey(hKey);
    }

    for (const wchar_t* c : {
        L"C:\\Program Files (x86)\\Steam", L"C:\\Program Files\\Steam",
        L"D:\\SteamLibrary", L"D:\\Steam", L"E:\\SteamLibrary", L"E:\\Steam", L"F:\\SteamLibrary",
    }) {
        add_lib(c);
    }
    return libs;
}

std::wstring DetectEu4Dir() {
    std::error_code ec;
    for (const auto& lib : DetectSteamLibraries()) {
        fs::path p = fs::path(lib) / L"steamapps" / L"common" / L"Europa Universalis IV";
        if (fs::is_regular_file(p / L"eu4.exe", ec) && !ec) return p.wstring();
    }
    return {};
}

// Detect Chinese, Japanese, or Korean UI .fnt files
bool IsCjkUiFnt(const fs::path& p) {
    std::error_code ec;
    if (!fs::is_regular_file(p, ec) || ec) return false;
    auto sz = fs::file_size(p, ec);
    if (ec || sz < 80000) return false;
    std::wstring fn = p.filename().wstring();
    std::wstring fl = fn;
    std::transform(fl.begin(), fl.end(), fl.begin(), ::towlower);
    if (fl.find(L"map") != std::wstring::npos || fl.find(L"-80") != std::wstring::npos ||
        fl.find(L"-90") != std::wstring::npos || fl.find(L"noblescarlet") != std::wstring::npos) {
        return false;
    }
    std::string raw;
    if (!mt_core::ReadFileBytes(p.wstring(), raw)) return false;
    return (raw.find("char id=20013 ") != std::string::npos ||
            raw.find("char id=19968 ") != std::string::npos ||
            raw.find("char id=12354 ") != std::string::npos ||
            raw.find("char id=12398 ") != std::string::npos ||
            raw.find("char id=12450 ") != std::string::npos ||
            raw.find("char id=44032 ") != std::string::npos ||
            raw.find("char id=54620 ") != std::string::npos ||
            raw.find("char id=51060 ") != std::string::npos);
}

std::wstring ReadModDisplayName(const fs::path& mod_dir) {
    std::string raw;
    if (mt_core::ReadFileBytes((mod_dir / L"descriptor.mod").wstring(), raw)) {
        std::regex re(R"(^\s*name\s*=\s*\"([^\"]+)\")");
        std::istringstream ss(raw);
        std::string ln;
        while (std::getline(ss, ln)) {
            std::smatch m;
            if (std::regex_search(ln, m, re)) {
                std::wstring w = mt_core::Utf8ToWide(m[1].str());
                if (w.size() > 18) w = w.substr(0, 17) + L"…";
                return w;
            }
        }
    }
    return mod_dir.filename().wstring();
}

void DetectFonts(bool keep_custom_items = false) {
    std::vector<FontItem> prev_customs;
    if (keep_custom_items) {
        std::error_code ec;
        for (const auto& fi : g.fonts) {
            if (fi.is_custom && fs::is_regular_file(fs::path(fi.path), ec) && !ec) {
                prev_customs.push_back(fi);
            }
        }
    }
    g.fonts.clear();
    std::set<std::wstring> seen;
    auto add = [&](bool is_local, bool is_custom, const std::wstring& mod_tag, const fs::path& p) {
        std::error_code ec;
        std::wstring ap = fs::absolute(p, ec).wstring();
        std::wstring low = ap;
        std::transform(low.begin(), low.end(), low.begin(), ::towlower);
        if (!seen.insert(low).second) return;
        g.fonts.push_back({is_local, is_custom, mod_tag, p.filename().wstring(), ap});
    };

    auto scan_fnt_dir = [&](const fs::path& dir, bool is_local, const std::wstring& mod_tag) {
        std::error_code ec;
        if (!fs::is_directory(dir, ec) || ec) return;
        std::vector<fs::path> ps;
        for (const auto& de : fs::directory_iterator(dir, ec)) {
            if (de.path().extension() == L".fnt" && IsCjkUiFnt(de.path())) ps.push_back(de.path());
        }
        std::sort(ps.begin(), ps.end());
        for (const auto& p : ps) add(is_local, false, mod_tag, p);
    };

    scan_fnt_dir(fs::path(g.exe_dir) / L"gfx" / L"fonts", true, L"");

    for (const auto& lib : DetectSteamLibraries()) {
        fs::path ws = fs::path(lib) / L"steamapps" / L"workshop" / L"content" / L"236850";
        std::error_code ec;
        if (!fs::is_directory(ws, ec) || ec) continue;
        std::vector<fs::path> mods;
        for (const auto& de : fs::directory_iterator(ws, ec)) {
            if (de.is_directory(ec)) mods.push_back(de.path());
        }
        std::sort(mods.begin(), mods.end());
        for (const auto& mod_dir : mods) {
            fs::path fdir = mod_dir / L"gfx" / L"fonts";
            if (!fs::is_directory(fdir, ec) || ec) continue;
            std::vector<fs::path> ps;
            for (const auto& fe : fs::directory_iterator(fdir, ec)) {
                if (fe.path().extension() == L".fnt" && IsCjkUiFnt(fe.path())) ps.push_back(fe.path());
            }
            if (!ps.empty()) {
                std::wstring mname = ReadModDisplayName(mod_dir);
                std::sort(ps.begin(), ps.end());
                for (const auto& p : ps) add(false, false, mname, p);
            }
        }
    }

    for (const auto& ci : prev_customs) {
        add(false, true, L"", fs::path(ci.path));
    }
}

int SelectOrAddFontPath(const std::wstring& raw_path) {
    std::error_code ec;
    std::wstring ap = fs::absolute(fs::path(raw_path), ec).wstring();
    std::wstring low = ap;
    std::transform(low.begin(), low.end(), low.begin(), ::towlower);
    for (size_t i = 0; i < g.fonts.size(); ++i) {
        std::wstring il = g.fonts[i].path;
        std::transform(il.begin(), il.end(), il.begin(), ::towlower);
        if (il == low) {
            SendMessageW(g.cbFont, CB_SETCURSEL, static_cast<WPARAM>(i), 0);
            g.selected_fnt = g.fonts[i].path;
            return static_cast<int>(i);
        }
    }
    FontItem fi;
    fi.is_custom = true;
    fi.filename = fs::path(ap).filename().wstring();
    fi.path = ap;
    g.fonts.push_back(fi);
    std::wstring lbl = FormatFontItemLabel(fi);
    int idx = static_cast<int>(SendMessageW(g.cbFont, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(lbl.c_str())));
    SendMessageW(g.cbFont, CB_SETCURSEL, idx, 0);
    g.selected_fnt = ap;
    return idx;
}

void RebuildFontCombo(const std::wstring& prefer_path) {
    SendMessageW(g.cbFont, CB_RESETCONTENT, 0, 0);
    std::wstring prefer_low = prefer_path;
    std::transform(prefer_low.begin(), prefer_low.end(), prefer_low.begin(), ::towlower);

    int sel_idx = -1;
    int oppo_idx = -1;
    for (size_t i = 0; i < g.fonts.size(); ++i) {
        std::wstring lbl = FormatFontItemLabel(g.fonts[i]);
        SendMessageW(g.cbFont, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(lbl.c_str()));
        std::wstring pl = g.fonts[i].path;
        std::transform(pl.begin(), pl.end(), pl.begin(), ::towlower);
        if (!prefer_low.empty() && pl == prefer_low) sel_idx = static_cast<int>(i);
        std::wstring fnl = g.fonts[i].filename;
        std::transform(fnl.begin(), fnl.end(), fnl.begin(), ::towlower);
        if (fnl.find(L"opposans-18b") != std::wstring::npos) oppo_idx = static_cast<int>(i);
    }

    if (sel_idx < 0 && !prefer_path.empty()) {
        std::error_code ec;
        if (fs::is_regular_file(fs::path(prefer_path), ec) && !ec) {
            sel_idx = SelectOrAddFontPath(prefer_path);
        }
    }
    if (sel_idx < 0) sel_idx = (oppo_idx >= 0) ? oppo_idx : 0;

    if (!g.fonts.empty() && sel_idx >= 0 && sel_idx < static_cast<int>(g.fonts.size())) {
        SendMessageW(g.cbFont, CB_SETCURSEL, sel_idx, 0);
        g.selected_fnt = g.fonts[static_cast<size_t>(sel_idx)].path;
    } else {
        g.selected_fnt.clear();
    }
}

std::wstring PickFolderDialog(HWND owner, const wchar_t* title) {
    std::wstring result;
    IFileDialog* pfd = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pfd)))) {
        DWORD opts = 0;
        pfd->GetOptions(&opts);
        pfd->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        pfd->SetTitle(title);
        if (SUCCEEDED(pfd->Show(owner))) {
            IShellItem* psi = nullptr;
            if (SUCCEEDED(pfd->GetResult(&psi))) {
                PWSTR path = nullptr;
                if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                    result = path;
                    CoTaskMemFree(path);
                }
                psi->Release();
            }
        }
        pfd->Release();
    }
    return result;
}

std::wstring PickFntFileDialog(HWND owner) {
    wchar_t buf[MAX_PATH] = {};
    std::wstring filter;
    filter += T().dlg_fnt_filter_fnt;
    filter.push_back(L'\0');
    filter += L"*.fnt";
    filter.push_back(L'\0');
    filter += T().dlg_fnt_filter_all;
    filter.push_back(L'\0');
    filter += L"*.*";
    filter.push_back(L'\0');
    filter.push_back(L'\0');

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = T().dlg_fnt_title;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) return buf;
    return {};
}

std::wstring PickYmlFileDialog(HWND owner) {
    wchar_t buf[MAX_PATH] = {};
    std::wstring filter;
    filter += T().dlg_yml_filter;
    filter.push_back(L'\0');
    filter += L"*.yml";
    filter.push_back(L'\0');
    filter += T().dlg_fnt_filter_all;
    filter.push_back(L'\0');
    filter += L"*.*";
    filter.push_back(L'\0');
    filter.push_back(L'\0');

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = T().dlg_yml_title;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) return buf;
    return {};
}

void OpenFolderInExplorer(const std::wstring& dir) {
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(fs::path(dir), ec) || ec) {
        MessageBoxW(g.hWnd, (std::wstring(T().msg_dir_not_exist) + dir).c_str(), T().msg_tip, MB_ICONINFORMATION);
        return;
    }
    ShellExecuteW(g.hWnd, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void AppendLog(const std::string& utf8_msg) {
    std::wstring w = mt_core::Utf8ToWide(utf8_msg);
    std::wstring crlf;
    crlf.reserve(w.size() + 64);
    for (size_t i = 0; i < w.size(); ++i) {
        if (w[i] == L'\n' && (i == 0 || w[i - 1] != L'\r')) crlf.push_back(L'\r');
        crlf.push_back(w[i]);
    }
    crlf += L"\r\n";
    int len = GetWindowTextLengthW(g.edLog);
    SendMessageW(g.edLog, EM_SETSEL, len, len);
    SendMessageW(g.edLog, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(crlf.c_str()));
}

void SetStatus(const std::wstring& msg) {
    SetWindowTextW(g.lblStatus, msg.c_str());
}

void RefreshFontInfo() {
    if (g.selected_fnt.empty()) {
        SetWindowTextW(g.lblFontInfo, T().info_select_fnt);
        return;
    }
    mt_core::FontMetrics fm;
    std::string err;
    if (!fm.LoadFromFile(g.selected_fnt, err, g.lang)) {
        SetWindowTextW(g.lblFontInfo, (std::wstring(T().info_read_fail) + mt_core::Utf8ToWide(err)).c_str());
        return;
    }
    std::wstring stem = fs::path(g.selected_fnt).stem().wstring();
    g.last_out_dir = (fs::path(g.exe_dir) / L"输出" / (L"覆盖文件_" + stem)).wstring();
    std::wstring info = std::wstring(T().info_check_digit) + std::to_wstring(fm.d) +
                        (fm.digits_tabular ? T().info_tabular_ok : T().info_non_tabular) +
                        T().info_cjk_width + std::to_wstring(fm.cjk) + L"px  |  " +
                        ((fm.digits_tabular && fm.d == 7 && fm.minus == 5)
                             ? T().info_native_compat
                             : T().info_auto_vpad_gfx);
    SetWindowTextW(g.lblFontInfo, info.c_str());
}

void EnsureEu4CompatChecked() {
    std::error_code ec;
    fs::path exe = fs::path(g.eu4_dir) / L"eu4.exe";
    if (g.eu4_dir.empty() || !fs::is_regular_file(exe, ec) || ec) {
        g.eu4_compat_cached_dir.clear();
        g.eu4_compat = {};
        return;
    }
    if (g.eu4_compat_cached_dir == g.eu4_dir) return;
    g.eu4_compat = mt_core::CheckEu4BinaryCompat(exe.wstring());
    g.eu4_compat_cached_dir = g.eu4_dir;
}

void RefreshDllStatus() {
    std::error_code ec;
    if (g.eu4_dir.empty() || !fs::is_regular_file(fs::path(g.eu4_dir) / L"eu4.exe", ec) || ec) {
        SetWindowTextW(g.lblDllStatus, T().dll_not_found);
        SetWindowTextW(g.btnDll, T().btn_install_dll);
        EnableWindow(g.btnUninstall, FALSE);
        return;
    }
    EnsureEu4CompatChecked();
    bool installed = fs::is_regular_file(fs::path(g.eu4_dir) / L"plugins" / L"mt_tooltip_align.dll", ec) && !ec;
    bool has_loader = fs::is_regular_file(fs::path(g.eu4_dir) / L"version.dll", ec) && !ec;

    std::wstring status = std::wstring(installed ? T().dll_installed_prefix : T().dll_not_installed_prefix)
                        + L"  |  " + (g.eu4_compat.Compatible() ? T().dll_compat_ok : T().dll_compat_mismatch)
                        + L"  |  " + (has_loader ? T().dll_loader_ok : T().dll_loader_missing);
    SetWindowTextW(g.lblDllStatus, status.c_str());
    SetWindowTextW(g.btnDll, installed ? T().btn_update_dll : T().btn_install_dll);
    EnableWindow(g.btnUninstall, installed ? TRUE : FALSE);
}

void RecreateUiFonts() {
    HFONT oldFont = g.hFont;
    HFONT oldBold = g.hFontBold;
    HFONT oldTitle = g.hFontTitle;
    const wchar_t* face = T().font_face;

    g.hFont      = CreateFontW(-g.S(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
    g.hFontBold  = CreateFontW(-g.S(14), 0, 0, 0, FW_BOLD,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
    g.hFontTitle = CreateFontW(-g.S(18), 0, 0, 0, FW_BOLD,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);

    if (g.lblTitle) SendMessageW(g.lblTitle, WM_SETFONT, reinterpret_cast<WPARAM>(g.hFontTitle), TRUE);
    for (HWND h : g.normal_font_controls) {
        if (h) SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(g.hFont), TRUE);
    }
    for (HWND h : g.bold_font_controls) {
        if (h) SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(g.hFontBold), TRUE);
    }

    if (oldFont) DeleteObject(oldFont);
    if (oldBold) DeleteObject(oldBold);
    if (oldTitle) DeleteObject(oldTitle);
}

void ApplyLanguage() {
    RecreateUiFonts();

    SetWindowTextW(g.hWnd, T().win_title);
    SetWindowTextW(g.lblTitle, T().hdr_title);
    SetWindowTextW(g.lblSubtitle, T().hdr_subtitle);

    SetWindowTextW(g.grpMod, T().grp_mod);
    SetWindowTextW(g.lblFont, T().lbl_font);
    SetWindowTextW(g.btnRefreshFnt, T().btn_refresh_fnt);
    SetWindowTextW(g.btnBrowseFnt, T().btn_browse_fnt);
    SetWindowTextW(g.lblYmlSrc, T().lbl_yml_src);
    SendMessageW(g.edYmlSrc, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(T().cue_yml_src));
    SetWindowTextW(g.btnBrowseYmlFile, T().btn_browse_yml_file);
    SetWindowTextW(g.btnBrowseYmlDir, T().btn_browse_yml_dir);
    SetWindowTextW(g.btnClearYml, T().btn_clear_yml);
    SetWindowTextW(g.btnGen, T().btn_gen);
    SetWindowTextW(g.btnOpenOut, T().btn_open_out);

    SetWindowTextW(g.grpDll, T().grp_dll);
    SetWindowTextW(g.btnBrowseEu4, T().btn_browse_eu4);
    SetWindowTextW(g.btnUninstall, T().btn_uninstall_dll);

    SetWindowTextW(g.btnToggleAdv, g.adv_open ? T().btn_adv_hide : T().btn_adv_show);
    SetWindowTextW(g.btnOpenRoot, T().btn_open_root);
    SetStatus(T().status_ready);

    SetWindowTextW(g.grpAdv, T().grp_adv);
    SetWindowTextW(g.chkGfx, T().chk_gfx);
    SetWindowTextW(g.chkBundle, T().chk_bundle);
    SetWindowTextW(g.chkGui, T().chk_gui);
    SetWindowTextW(g.btnSyncGuiNow, T().btn_sync_gui_now);
    SetWindowTextW(g.chkDeploy, T().chk_deploy);
    SetWindowTextW(g.btnBrowseDeploy, T().btn_browse_deploy);
    SetWindowTextW(g.lblNormFnt, T().lbl_norm_fnt);
    SetWindowTextW(g.btnNormFnt, T().btn_norm_fnt);

    int scope_sel = static_cast<int>(SendMessageW(g.cbGfxScope, CB_GETCURSEL, 0, 0));
    if (scope_sel < 0 || scope_sel > 2) scope_sel = 0;
    SendMessageW(g.cbGfxScope, CB_RESETCONTENT, 0, 0);
    SendMessageW(g.cbGfxScope, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(T().gfx_scope_0));
    SendMessageW(g.cbGfxScope, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(T().gfx_scope_1));
    SendMessageW(g.cbGfxScope, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(T().gfx_scope_2));
    SendMessageW(g.cbGfxScope, CB_SETCURSEL, scope_sel, 0);

    int font_sel = static_cast<int>(SendMessageW(g.cbFont, CB_GETCURSEL, 0, 0));
    SendMessageW(g.cbFont, CB_RESETCONTENT, 0, 0);
    for (const auto& fi : g.fonts) {
        std::wstring lbl = FormatFontItemLabel(fi);
        SendMessageW(g.cbFont, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(lbl.c_str()));
    }
    if (font_sel >= 0 && font_sel < static_cast<int>(g.fonts.size())) {
        SendMessageW(g.cbFont, CB_SETCURSEL, font_sel, 0);
    }

    RefreshFontInfo();
    RefreshDllStatus();
    InvalidateRect(g.hWnd, nullptr, TRUE);
}

void UpdateWindowSize() {
    int client_w = g.S(680);
    int client_h = g.adv_open ? g.S(708) : g.S(408);
    RECT rc = {0, 0, client_w, client_h};
    DWORD style = static_cast<DWORD>(GetWindowLongPtrW(g.hWnd, GWL_STYLE));
    DWORD ex = static_cast<DWORD>(GetWindowLongPtrW(g.hWnd, GWL_EXSTYLE));
    AdjustWindowRectEx(&rc, style, FALSE, ex);
    SetWindowPos(g.hWnd, nullptr, 0, 0, rc.right - rc.left, rc.bottom - rc.top, SWP_NOMOVE | SWP_NOZORDER);
    int sw = g.adv_open ? SW_SHOW : SW_HIDE;
    for (HWND h : g.adv_controls) ShowWindow(h, sw);
}

void DoRefreshFonts() {
    std::wstring keep = g.selected_fnt;
    DetectFonts(true);
    RebuildFontCombo(keep);
    RefreshFontInfo();
    SetStatus(std::wstring(T().status_refreshed_pre) + std::to_wstring(g.fonts.size()) + T().status_refreshed_post);
}

void HandleDropFiles(HDROP hDrop) {
    UINT count = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
    bool handled = false;
    for (UINT i = 0; i < count; ++i) {
        wchar_t buf[MAX_PATH] = {};
        if (!DragQueryFileW(hDrop, i, buf, MAX_PATH)) continue;
        fs::path p(buf);
        std::error_code ec;
        if (fs::is_regular_file(p, ec) && !ec) {
            std::wstring ext = p.extension().wstring();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
            if (ext == L".fnt") {
                SelectOrAddFontPath(p.wstring());
                RefreshFontInfo();
                SetStatus(std::wstring(T().status_drop_fnt) + p.filename().wstring());
                handled = true;
            } else if (ext == L".yml") {
                SetWindowTextW(g.edYmlSrc, p.wstring().c_str());
                SetStatus(std::wstring(T().status_drop_yml) + p.filename().wstring());
                handled = true;
            }
        } else if (fs::is_directory(p, ec) && !ec) {
            if (fs::is_regular_file(p / L"eu4.exe", ec) && !ec) {
                g.eu4_dir = p.wstring();
                RefreshDllStatus();
                SetStatus(std::wstring(T().status_drop_eu4) + g.eu4_dir);
                handled = true;
            } else if ((fs::is_directory(p / L"localisation", ec) && !ec) ||
                       (fs::is_regular_file(p / L"descriptor.mod", ec) && !ec)) {
                fs::path loc_p = (fs::is_directory(p / L"localisation", ec) && !ec) ? (p / L"localisation") : p;
                SetWindowTextW(g.edYmlSrc, loc_p.wstring().c_str());
                // Also scan fonts inside dropped Mod if any
                fs::path fdir = p / L"gfx" / L"fonts";
                if (fs::is_directory(fdir, ec) && !ec) {
                    for (const auto& fe : fs::directory_iterator(fdir, ec)) {
                        if (fe.path().extension() == L".fnt" && IsCjkUiFnt(fe.path())) {
                            SelectOrAddFontPath(fe.path().wstring());
                            RefreshFontInfo();
                            break;
                        }
                    }
                }
                SetStatus(std::wstring(T().status_drop_mod) + loc_p.wstring());
                handled = true;
            } else {
                // Scan dropped folder for .fnt or .yml files
                std::vector<fs::path> found_fnt;
                bool has_yml = false;
                for (const auto& fe : fs::directory_iterator(p, ec)) {
                    std::wstring ex = fe.path().extension().wstring();
                    std::transform(ex.begin(), ex.end(), ex.begin(), ::towlower);
                    if (ex == L".fnt" && fs::is_regular_file(fe.path(), ec)) found_fnt.push_back(fe.path());
                    else if (ex == L".yml" && fs::is_regular_file(fe.path(), ec)) has_yml = true;
                }
                if (!found_fnt.empty()) {
                    std::sort(found_fnt.begin(), found_fnt.end());
                    int first_idx = -1;
                    for (const auto& fp : found_fnt) {
                        int idx = SelectOrAddFontPath(fp.wstring());
                        if (first_idx < 0) first_idx = idx;
                    }
                    if (first_idx >= 0) {
                        SendMessageW(g.cbFont, CB_SETCURSEL, first_idx, 0);
                        g.selected_fnt = g.fonts[static_cast<size_t>(first_idx)].path;
                        RefreshFontInfo();
                        SetStatus(std::wstring(T().status_drop_fnt) + found_fnt[0].filename().wstring());
                        handled = true;
                    }
                }
                if (has_yml) {
                    SetWindowTextW(g.edYmlSrc, p.wstring().c_str());
                    SetStatus(std::wstring(T().status_drop_yml) + p.wstring());
                    handled = true;
                }
            }
        }
    }
    DragFinish(hDrop);
    if (handled) {
        SavePrefs();
    } else {
        SetStatus(T().status_drop_none);
    }
}

// Locate an interface .gfx file from user's local folder, font's parent mod, yml mod, deploy dir, or EU4 install dir.
std::string LoadInterfaceGfxFile(const wchar_t* filename, const std::wstring& fnt_path,
                                 const std::wstring& yml_src, const std::wstring& deploy_dir) {
    std::vector<fs::path> candidates;
    candidates.push_back(fs::path(g.exe_dir) / L"interface" / filename);
    if (!fnt_path.empty()) {
        fs::path fnt_dir = fs::path(fnt_path).parent_path();
        candidates.push_back(fnt_dir.parent_path().parent_path() / L"interface" / filename);
        candidates.push_back(fnt_dir.parent_path() / L"interface" / filename);
    }
    if (!yml_src.empty()) {
        fs::path yp(yml_src);
        candidates.push_back(yp.parent_path() / L"interface" / filename);
        candidates.push_back(yp.parent_path().parent_path() / L"interface" / filename);
        candidates.push_back(yp / L"interface" / filename);
    }
    if (!deploy_dir.empty()) {
        candidates.push_back(fs::path(deploy_dir) / L"interface" / filename);
    }
    if (!g.eu4_dir.empty()) {
        candidates.push_back(fs::path(g.eu4_dir) / L"interface" / filename);
    }
    std::error_code ec;
    for (const auto& p : candidates) {
        std::string data;
        if (fs::is_regular_file(p, ec) && !ec && mt_core::ReadFileBytes(p.wstring(), data)) {
            return data;
        }
    }
    return {};
}

void DoOneClickGenerate() {
    std::error_code ec;
    if (g.selected_fnt.empty() || !fs::is_regular_file(fs::path(g.selected_fnt), ec) || ec) {
        MessageBoxW(g.hWnd, T().msg_pick_fnt_first, T().msg_tip, MB_ICONWARNING);
        return;
    }

    mt_core::GenerateOptions opt;
    opt.lang = g.lang;
    opt.fnt_path = g.selected_fnt;
    std::wstring stem = fs::path(g.selected_fnt).stem().wstring();
    opt.out_dir = (fs::path(g.exe_dir) / L"输出" / (L"覆盖文件_" + stem)).wstring();
    g.last_out_dir = opt.out_dir;

    opt.smart_optimize_fnt = true;
    opt.emit_table_ymls = false;
    opt.user_yml_src = GetEditText(g.edYmlSrc);
    std::wstring dep_hint = (SendMessageW(g.chkDeploy, BM_GETCHECK, 0, 0) == BST_CHECKED) ? GetEditText(g.edDeploy) : L"";
    opt.tpl_core_gfx = LoadInterfaceGfxFile(L"core.gfx", opt.fnt_path, opt.user_yml_src, dep_hint);
    opt.tpl_chatfonts_gfx = LoadInterfaceGfxFile(L"chatfonts.gfx", opt.fnt_path, opt.user_yml_src, dep_hint);

    opt.auto_fix_digits = true;
    opt.sync_gfx = (SendMessageW(g.chkGfx, BM_GETCHECK, 0, 0) == BST_CHECKED);
    int scope_idx = static_cast<int>(SendMessageW(g.cbGfxScope, CB_GETCURSEL, 0, 0));
    static const char* kScopes[3] = {"full_family", "tooltip_and_ui", "tooltip_only"};
    opt.gfx_scope = (scope_idx >= 0 && scope_idx < 3) ? kScopes[scope_idx] : "full_family";
    opt.bundle_fonts = (SendMessageW(g.chkBundle, BM_GETCHECK, 0, 0) == BST_CHECKED);
    opt.fallback_fonts_dir = (fs::path(g.exe_dir) / L"gfx" / L"fonts").wstring();

    opt.sync_gui = (SendMessageW(g.chkGui, BM_GETCHECK, 0, 0) == BST_CHECKED);
    opt.in_gui_dir = (fs::path(g.exe_dir) / L"interface").wstring();
    opt.gui_from = mt_core::WideToUtf8(GetEditText(g.edGuiFrom));
    opt.gui_to = mt_core::WideToUtf8(GetEditText(g.edGuiTo));

    if (SendMessageW(g.chkDeploy, BM_GETCHECK, 0, 0) == BST_CHECKED) {
        opt.deploy_dir = GetEditText(g.edDeploy);
        if (opt.deploy_dir.empty() || !fs::is_directory(fs::path(opt.deploy_dir), ec) || ec) {
            MessageBoxW(g.hWnd, T().msg_deploy_dir_missing, T().msg_tip, MB_ICONWARNING);
            return;
        }
    }

    SavePrefs();
    SetStatus(std::wstring(T().gen_running_pre) + stem + T().gen_running_post);
    EnableWindow(g.btnGen, FALSE);
    UpdateWindow(g.hWnd);

    mt_core::GenerateReport rep = mt_core::GenerateAlignedMod(opt);
    EnableWindow(g.btnGen, TRUE);
    AppendLog(rep.log);

    if (rep.ok) {
        SetStatus(std::wstring(T().gen_done_status) + opt.out_dir);
        std::wstring msg = std::wstring(T().gen_ok_head_pre) + stem + T().gen_ok_head_post
                         + T().gen_ok_opt_fnt_1 + std::to_wstring(rep.out_digit_px)
                         + T().gen_ok_opt_fnt_2 + std::to_wstring(rep.out_cjk_px) + T().gen_ok_opt_fnt_3
                         + T().gen_ok_pop3
                         + (rep.valuepad_emitted ? T().gen_ok_vpad : L"")
                         + (opt.sync_gfx && rep.gfx_changes > 0 ? (std::wstring(T().gen_ok_gfx_pre) + std::to_wstring(rep.gfx_changes) + T().gen_ok_gfx_post) : L"")
                         + (rep.bundled_font_files > 0 ? (std::wstring(T().gen_ok_bundle_pre) + std::to_wstring(rep.bundled_font_files) + T().gen_ok_bundle_post) : L"")
                         + (rep.gui_replacements > 0 ? (std::wstring(T().gen_ok_gui_pre) + std::to_wstring(rep.gui_replacements) + T().gen_ok_gui_post) : L"")
                         + (rep.user_ymls_aligned > 0
                                ? (std::wstring(T().gen_ok_user_yml_pre) + std::to_wstring(rep.user_ymls_aligned) + T().gen_ok_user_yml_post)
                                : std::wstring(T().gen_ok_no_yml_overwrite))
                         + T().gen_ok_out_dir + opt.out_dir + T().gen_ok_open_ask;
        if (MessageBoxW(g.hWnd, msg.c_str(), T().gen_ok_title, MB_YESNO | MB_ICONINFORMATION) == IDYES) {
            OpenFolderInExplorer(opt.out_dir);
        }
    } else {
        SetStatus(std::wstring(T().gen_fail_status) + mt_core::Utf8ToWide(rep.error));
        MessageBoxW(g.hWnd, mt_core::Utf8ToWide(rep.error).c_str(), T().gen_fail_title, MB_ICONERROR);
    }
}

void DoOneClickInstallDll() {
    if (IsEu4Running()) {
        MessageBoxW(g.hWnd, T().dll_eu4_running, T().msg_tip, MB_ICONWARNING);
        return;
    }
    std::error_code ec;
    if (g.eu4_dir.empty() || !fs::is_regular_file(fs::path(g.eu4_dir) / L"eu4.exe", ec) || ec) {
        g.eu4_dir = PickFolderDialog(g.hWnd, T().dlg_eu4_title);
        RefreshDllStatus();
        if (g.eu4_dir.empty() || !fs::is_regular_file(fs::path(g.eu4_dir) / L"eu4.exe", ec) || ec) return;
    }
    EnsureEu4CompatChecked();
    if (!g.eu4_compat.Compatible()) {
        if (MessageBoxW(g.hWnd, T().dll_mismatch_confirm, T().dll_mismatch_title, MB_YESNO | MB_ICONWARNING) != IDYES) {
            return;
        }
    }
    std::string dll_bytes = LoadLocalOrEmbedded(fs::path(L"输出") / L"方案3-通用对齐DLL" / L"mt_tooltip_align.dll", IDR_ALIGN_DLL);
    std::string ini_bytes = LoadLocalOrEmbedded(fs::path(L"输出") / L"方案3-通用对齐DLL" / L"mt_tooltip_align.ini", IDR_ALIGN_INI);
    if (dll_bytes.empty()) {
        MessageBoxW(g.hWnd, T().dll_res_missing, T().msg_err, MB_ICONERROR);
        return;
    }
    fs::path pdir = fs::path(g.eu4_dir) / L"plugins";
    if (!mt_core::WriteFileBytes((pdir / L"mt_tooltip_align.dll").wstring(), dll_bytes) ||
        (!ini_bytes.empty() && !mt_core::WriteFileBytes((pdir / L"mt_tooltip_align.ini").wstring(), ini_bytes))) {
        MessageBoxW(g.hWnd, T().dll_write_locked, T().dll_write_locked_title, MB_ICONERROR);
        return;
    }
    SavePrefs();
    RefreshDllStatus();
    SetStatus(std::wstring(T().dll_install_status) + pdir.wstring());
    std::ostringstream lss;
    lss << "[DLL] " << mt_core::WideToUtf8(std::wstring(T().dll_install_status) + pdir.wstring())
        << " (GetReq=0x" << std::hex << g.eu4_compat.get_req_rva
        << ", Render=0x" << g.eu4_compat.render_rva << ")";
    AppendLog(lss.str());
    MessageBoxW(g.hWnd, (std::wstring(T().dll_install_ok_body_pre) + pdir.wstring() + T().dll_install_ok_body_post).c_str(),
                T().dll_install_ok_title, MB_ICONINFORMATION);
}

void DoUninstallDll() {
    if (g.eu4_dir.empty()) return;
    if (IsEu4Running()) {
        MessageBoxW(g.hWnd, T().dll_eu4_running, T().msg_tip, MB_ICONWARNING);
        return;
    }
    fs::path pdir = fs::path(g.eu4_dir) / L"plugins";
    std::error_code ec;
    bool any = false;
    for (const wchar_t* fn : {L"mt_tooltip_align.dll", L"mt_tooltip_align.ini", L"mt_tooltip_align.log"}) {
        fs::path p = pdir / fn;
        if (fs::exists(p, ec)) {
            if (!fs::remove(p, ec)) {
                MessageBoxW(g.hWnd, T().dll_del_locked, T().dll_del_fail_title, MB_ICONERROR);
                return;
            }
            any = true;
        }
    }
    RefreshDllStatus();
    if (any) {
        SetStatus(T().dll_uninstalled_status);
        MessageBoxW(g.hWnd, T().dll_uninstalled_body, T().dll_uninstalled_title, MB_ICONINFORMATION);
    }
}

void DoStandaloneNormalizeFnt() {
    std::error_code ec;
    if (g.selected_fnt.empty() || !fs::is_regular_file(fs::path(g.selected_fnt), ec) || ec) {
        MessageBoxW(g.hWnd, T().msg_pick_fnt_above, T().msg_tip, MB_ICONWARNING);
        return;
    }
    fs::path outp = fs::path(g.exe_dir) / L"输出" / (L"规范化_" + fs::path(g.selected_fnt).filename().wstring());
    mt_core::FntRewriteStats st;
    std::string err;
    if (!mt_core::NormalizeFntToContract(g.selected_fnt, outp.wstring(), 14, st, err, g.lang)) {
        MessageBoxW(g.hWnd, mt_core::Utf8ToWide(err).c_str(), T().norm_fail_title, MB_ICONERROR);
        return;
    }
    std::string msg = "[Normalize .fnt] glyphs=" + std::to_string(st.changed_glyphs) +
                      " removed_kerning=" + std::to_string(st.removed_kernings) +
                      " -> " + mt_core::WideToUtf8(outp.wstring());
    AppendLog(msg);
    SetStatus(std::wstring(T().norm_done_status) + outp.wstring());
    MessageBoxW(g.hWnd, (std::wstring(T().norm_done_body_pre) + outp.wstring()).c_str(),
                T().norm_done_title, MB_ICONINFORMATION);
}

void DoStandaloneSyncGui() {
    std::string f1 = mt_core::WideToUtf8(GetEditText(g.edGuiFrom));
    std::string f2 = mt_core::WideToUtf8(GetEditText(g.edGuiTo));
    if (f1.empty() || f2.empty() || f1 == f2) {
        MessageBoxW(g.hWnd, T().gui_need_diff, T().msg_tip, MB_ICONWARNING);
        return;
    }
    std::error_code ec;
    fs::path idir = fs::path(g.exe_dir) / L"interface";
    if (!fs::is_directory(idir, ec) || ec) {
        std::wstring picked = PickFolderDialog(g.hWnd, T().dlg_gui_dir_title);
        if (picked.empty()) return;
        idir = picked;
    }
    std::wstring ask = std::wstring(T().gui_confirm_pre) + idir.wstring() + T().gui_confirm_mid +
                       mt_core::Utf8ToWide(f1) + L"\"  →  \"" + mt_core::Utf8ToWide(f2) + T().gui_confirm_post;
    if (MessageBoxW(g.hWnd, ask.c_str(), T().gui_confirm_title, MB_YESNO | MB_ICONQUESTION) != IDYES) return;

    auto res = mt_core::SyncGuiFonts(idir.wstring(), idir.wstring(), f1, f2, true);
    AppendLog("[.gui] " + f1 + " -> " + f2 + ": files=" + std::to_string(res.files_modified) +
              ", replacements=" + std::to_string(res.total_replacements));
    SetStatus(std::wstring(T().gui_done_status_pre) + std::to_wstring(res.total_replacements) + T().gui_done_status_post);
    MessageBoxW(g.hWnd, (std::wstring(T().gui_done_body_1) + std::to_wstring(res.files_modified) +
                         T().gui_done_body_2 + std::to_wstring(res.total_replacements) + T().gui_done_body_3).c_str(),
                T().msg_done, MB_ICONINFORMATION);
}

HWND MakeCtrl(const wchar_t* cls, const wchar_t* txt, DWORD style, int x, int y, int w, int h, int id,
              HFONT font = nullptr, bool track_normal = true, bool track_bold = false) {
    HWND hw = CreateWindowExW(0, cls, txt, WS_CHILD | WS_VISIBLE | style,
                              g.S(x), g.S(y), g.S(w), g.S(h), g.hWnd,
                              reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g.hInst, nullptr);
    SendMessageW(hw, WM_SETFONT, reinterpret_cast<WPARAM>(font ? font : g.hFont), TRUE);
    if (track_bold) g.bold_font_controls.push_back(hw);
    else if (track_normal && !font) g.normal_font_controls.push_back(hw);
    return hw;
}

void BuildControls(HWND hwnd) {
    g.hWnd = hwnd;
    HDC hdc = GetDC(hwnd);
    g.dpi = GetDeviceCaps(hdc, LOGPIXELSX);
    ReleaseDC(hwnd, hdc);

    SavedPrefs prefs = LoadPrefs();
    g.lang = prefs.has_lang ? prefs.lang : DetectSystemUiLang();
    g.adv_open = prefs.adv_open;

    const wchar_t* face = T().font_face;
    g.hFont      = CreateFontW(-g.S(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
    g.hFontBold  = CreateFontW(-g.S(14), 0, 0, 0, FW_BOLD,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
    g.hFontTitle = CreateFontW(-g.S(18), 0, 0, 0, FW_BOLD,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
    g.hFontMono  = CreateFontW(-g.S(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Consolas");

    // Header + Language Switcher (top-right)
    g.lblTitle    = MakeCtrl(L"STATIC", T().hdr_title, 0, 18, 14, 514, 26, 0, g.hFontTitle, false, false);
    g.cbLang      = MakeCtrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, 544, 14, 120, 120, IDC_CB_LANG);
    SendMessageW(g.cbLang, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"中文 (简体)"));
    SendMessageW(g.cbLang, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"日本語"));
    SendMessageW(g.cbLang, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"한국어"));
    SendMessageW(g.cbLang, CB_SETCURSEL, static_cast<int>(g.lang), 0);
    g.lblSubtitle = MakeCtrl(L"STATIC", T().hdr_subtitle, SS_ENDELLIPSIS, 18, 42, 646, 18, 0);

    // Card 1: Pure Mod (Recommended primary workflow)
    g.grpMod           = MakeCtrl(L"BUTTON", T().grp_mod, BS_GROUPBOX, 16, 68, 648, 152, 0);
    g.lblFont          = MakeCtrl(L"STATIC", T().lbl_font, 0, 30, 94, 78, 22, 0);
    g.cbFont           = MakeCtrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 110, 90, 360, 220, IDC_CB_FONT);
    g.btnRefreshFnt    = MakeCtrl(L"BUTTON", T().btn_refresh_fnt, BS_PUSHBUTTON | WS_TABSTOP, 476, 90, 68, 25, IDC_BTN_REFRESH_FONTS);
    g.btnBrowseFnt     = MakeCtrl(L"BUTTON", T().btn_browse_fnt, BS_PUSHBUTTON | WS_TABSTOP, 550, 90, 100, 25, IDC_BTN_BROWSE_FNT);
    g.lblFontInfo      = MakeCtrl(L"STATIC", L"", SS_ENDELLIPSIS, 30, 120, 620, 20, IDC_LBL_FONT_INFO);
    g.lblYmlSrc        = MakeCtrl(L"STATIC", T().lbl_yml_src, 0, 30, 146, 78, 22, 0);
    g.edYmlSrc         = MakeCtrl(L"EDIT", prefs.last_yml_src.c_str(), WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, 110, 144, 330, 23, IDC_ED_YML_SRC);
    SendMessageW(g.edYmlSrc, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(T().cue_yml_src));
    g.btnBrowseYmlFile = MakeCtrl(L"BUTTON", T().btn_browse_yml_file, BS_PUSHBUTTON | WS_TABSTOP, 446, 143, 54, 25, IDC_BTN_BROWSE_YML_FILE);
    g.btnBrowseYmlDir  = MakeCtrl(L"BUTTON", T().btn_browse_yml_dir, BS_PUSHBUTTON | WS_TABSTOP, 504, 143, 68, 25, IDC_BTN_BROWSE_YML_DIR);
    g.btnClearYml      = MakeCtrl(L"BUTTON", T().btn_clear_yml, BS_PUSHBUTTON | WS_TABSTOP, 576, 143, 74, 25, IDC_BTN_CLEAR_YML);
    g.btnGen           = MakeCtrl(L"BUTTON", T().btn_gen, BS_DEFPUSHBUTTON | WS_TABSTOP, 30, 176, 514, 32, IDC_BTN_GENERATE, g.hFontBold, false, true);
    g.btnOpenOut       = MakeCtrl(L"BUTTON", T().btn_open_out, BS_PUSHBUTTON | WS_TABSTOP, 550, 176, 100, 32, IDC_BTN_OPEN_OUT);

    // Card 2: Runtime DLL (Optional)
    g.grpDll       = MakeCtrl(L"BUTTON", T().grp_dll, BS_GROUPBOX, 16, 230, 648, 102, 0);
    g.lblDllStatus = MakeCtrl(L"STATIC", L"", SS_ENDELLIPSIS, 30, 254, 514, 22, IDC_LBL_DLL_STATUS);
    g.btnBrowseEu4 = MakeCtrl(L"BUTTON", T().btn_browse_eu4, BS_PUSHBUTTON | WS_TABSTOP, 550, 250, 100, 25, IDC_BTN_BROWSE_EU4);
    g.btnDll       = MakeCtrl(L"BUTTON", T().btn_install_dll, BS_PUSHBUTTON | WS_TABSTOP, 30, 284, 514, 32, IDC_BTN_INSTALL_DLL, g.hFontBold, false, true);
    g.btnUninstall = MakeCtrl(L"BUTTON", T().btn_uninstall_dll, BS_PUSHBUTTON | WS_TABSTOP, 550, 284, 100, 32, IDC_BTN_UNINSTALL_DLL);

    // Footer + Status
    g.btnToggleAdv = MakeCtrl(L"BUTTON", g.adv_open ? T().btn_adv_hide : T().btn_adv_show, BS_PUSHBUTTON | WS_TABSTOP, 16, 342, 396, 26, IDC_BTN_TOGGLE_ADV);
    g.btnOpenRoot  = MakeCtrl(L"BUTTON", T().btn_open_root, BS_PUSHBUTTON | WS_TABSTOP, 524, 342, 140, 26, IDC_BTN_OPEN_ROOT_OUT);
    g.lblStatus    = MakeCtrl(L"STATIC", T().status_ready, SS_ENDELLIPSIS, 18, 376, 646, 20, IDC_LBL_STATUS);

    // Advanced Drawer
    auto addAdv = [&](HWND h) { g.adv_controls.push_back(h); return h; };
    g.grpAdv = addAdv(MakeCtrl(L"BUTTON", T().grp_adv, BS_GROUPBOX, 16, 404, 648, 172, IDC_GRP_ADV));

    g.chkGfx = addAdv(MakeCtrl(L"BUTTON", T().chk_gfx, BS_AUTOCHECKBOX | WS_TABSTOP, 30, 428, 146, 22, IDC_CHK_SYNC_GFX));
    SendMessageW(g.chkGfx, BM_SETCHECK, prefs.sync_gfx ? BST_CHECKED : BST_UNCHECKED, 0);
    g.cbGfxScope = addAdv(MakeCtrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 180, 426, 470, 120, IDC_CB_GFX_SCOPE));
    SendMessageW(g.cbGfxScope, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(T().gfx_scope_0));
    SendMessageW(g.cbGfxScope, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(T().gfx_scope_1));
    SendMessageW(g.cbGfxScope, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(T().gfx_scope_2));
    SendMessageW(g.cbGfxScope, CB_SETCURSEL, prefs.gfx_scope, 0);

    g.chkBundle = addAdv(MakeCtrl(L"BUTTON", T().chk_bundle, BS_AUTOCHECKBOX | WS_TABSTOP, 30, 456, 620, 22, IDC_CHK_BUNDLE_FONTS));
    SendMessageW(g.chkBundle, BM_SETCHECK, prefs.bundle_fonts ? BST_CHECKED : BST_UNCHECKED, 0);

    g.chkGui        = addAdv(MakeCtrl(L"BUTTON", T().chk_gui, BS_AUTOCHECKBOX | WS_TABSTOP, 30, 484, 156, 22, IDC_CHK_SYNC_GUI));
    SendMessageW(g.chkGui, BM_SETCHECK, prefs.sync_gui ? BST_CHECKED : BST_UNCHECKED, 0);
    g.edGuiFrom     = addAdv(MakeCtrl(L"EDIT", prefs.gui_from.c_str(), WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, 190, 483, 108, 23, IDC_ED_GUI_FROM));
    g.lblGuiArrow   = addAdv(MakeCtrl(L"STATIC", L"→", SS_CENTER, 302, 485, 18, 20, 0));
    g.edGuiTo       = addAdv(MakeCtrl(L"EDIT", prefs.gui_to.c_str(), WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, 324, 483, 108, 23, IDC_ED_GUI_TO));
    g.btnSyncGuiNow = addAdv(MakeCtrl(L"BUTTON", T().btn_sync_gui_now, BS_PUSHBUTTON | WS_TABSTOP, 444, 482, 206, 25, IDC_BTN_SYNC_GUI_NOW));

    g.chkDeploy       = addAdv(MakeCtrl(L"BUTTON", T().chk_deploy, BS_AUTOCHECKBOX | WS_TABSTOP, 30, 514, 174, 22, IDC_CHK_DEPLOY));
    SendMessageW(g.chkDeploy, BM_SETCHECK, prefs.deploy_enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    g.edDeploy        = addAdv(MakeCtrl(L"EDIT", prefs.deploy_dir.c_str(), WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, 208, 513, 336, 23, IDC_ED_DEPLOY_DIR));
    g.btnBrowseDeploy = addAdv(MakeCtrl(L"BUTTON", T().btn_browse_deploy, BS_PUSHBUTTON | WS_TABSTOP, 550, 512, 100, 25, IDC_BTN_BROWSE_DEPLOY));

    g.lblNormFnt = addAdv(MakeCtrl(L"STATIC", T().lbl_norm_fnt, SS_ENDELLIPSIS, 30, 545, 468, 20, 0));
    g.btnNormFnt = addAdv(MakeCtrl(L"BUTTON", T().btn_norm_fnt, BS_PUSHBUTTON | WS_TABSTOP, 506, 541, 144, 25, IDC_BTN_NORM_FNT));

    g.edLog = addAdv(MakeCtrl(L"EDIT", L"", WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
                              16, 584, 648, 110, IDC_ED_LOG, g.hFontMono, false, false));

    // Enable drag & drop
    DragAcceptFiles(hwnd, TRUE);

    // Populate fonts & restore last selected font if still valid
    DetectFonts(false);
    RebuildFontCombo(prefs.last_fnt);

    // Restore last EU4 dir or auto-detect
    std::error_code ec;
    if (!prefs.last_eu4_dir.empty() && fs::is_regular_file(fs::path(prefs.last_eu4_dir) / L"eu4.exe", ec) && !ec) {
        g.eu4_dir = prefs.last_eu4_dir;
    } else {
        g.eu4_dir = DetectEu4Dir();
    }

    SetWindowTextW(g.hWnd, T().win_title);
    RefreshFontInfo();
    RefreshDllStatus();
    UpdateWindowSize();
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        BuildControls(hwnd);
        return 0;
    case WM_DROPFILES:
        HandleDropFiles(reinterpret_cast<HDROP>(wp));
        return 0;
    case WM_CTLCOLORSTATIC: {
        HDC hdc = reinterpret_cast<HDC>(wp);
        HWND ctrl = reinterpret_cast<HWND>(lp);
        SetBkMode(hdc, TRANSPARENT);
        if (ctrl == g.lblStatus) SetTextColor(hdc, RGB(30, 95, 175));
        else if (ctrl == g.lblFontInfo || ctrl == g.lblDllStatus) SetTextColor(hdc, RGB(70, 78, 90));
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
    }
    case WM_COMMAND: {
        int id = LOWORD(wp);
        int code = HIWORD(wp);
        if (id == IDC_CB_LANG && code == CBN_SELCHANGE) {
            int sel = static_cast<int>(SendMessageW(g.cbLang, CB_GETCURSEL, 0, 0));
            if (sel >= 0 && sel <= 2) {
                g.lang = static_cast<UiLang>(sel);
                ApplyLanguage();
                SavePrefs();
            }
        } else if (id == IDC_CB_FONT && code == CBN_SELCHANGE) {
            int sel = static_cast<int>(SendMessageW(g.cbFont, CB_GETCURSEL, 0, 0));
            if (sel >= 0 && sel < static_cast<int>(g.fonts.size())) {
                g.selected_fnt = g.fonts[static_cast<size_t>(sel)].path;
                RefreshFontInfo();
                SavePrefs();
            }
        } else if (id == IDC_BTN_REFRESH_FONTS) {
            DoRefreshFonts();
        } else if (id == IDC_BTN_BROWSE_FNT) {
            std::wstring p = PickFntFileDialog(hwnd);
            if (!p.empty()) {
                SelectOrAddFontPath(p);
                RefreshFontInfo();
                SavePrefs();
            }
        } else if (id == IDC_BTN_BROWSE_YML_FILE) {
            std::wstring p = PickYmlFileDialog(hwnd);
            if (!p.empty()) {
                SetWindowTextW(g.edYmlSrc, p.c_str());
                SavePrefs();
            }
        } else if (id == IDC_BTN_BROWSE_YML_DIR) {
            std::wstring d = PickFolderDialog(hwnd, T().dlg_yml_dir_title);
            if (!d.empty()) {
                SetWindowTextW(g.edYmlSrc, d.c_str());
                SavePrefs();
            }
        } else if (id == IDC_BTN_CLEAR_YML) {
            SetWindowTextW(g.edYmlSrc, L"");
            SavePrefs();
        } else if (id == IDC_BTN_GENERATE) {
            DoOneClickGenerate();
        } else if (id == IDC_BTN_OPEN_OUT) {
            OpenFolderInExplorer(g.last_out_dir);
        } else if (id == IDC_BTN_BROWSE_EU4) {
            std::wstring d = PickFolderDialog(hwnd, T().dlg_eu4_title);
            if (!d.empty()) {
                g.eu4_dir = d;
                RefreshDllStatus();
                SavePrefs();
            }
        } else if (id == IDC_BTN_INSTALL_DLL) {
            DoOneClickInstallDll();
        } else if (id == IDC_BTN_UNINSTALL_DLL) {
            DoUninstallDll();
        } else if (id == IDC_BTN_TOGGLE_ADV) {
            g.adv_open = !g.adv_open;
            SetWindowTextW(g.btnToggleAdv, g.adv_open ? T().btn_adv_hide : T().btn_adv_show);
            UpdateWindowSize();
            SavePrefs();
        } else if (id == IDC_BTN_OPEN_ROOT_OUT) {
            OpenFolderInExplorer((fs::path(g.exe_dir) / L"输出").wstring());
        } else if (id == IDC_BTN_BROWSE_DEPLOY) {
            std::wstring d = PickFolderDialog(hwnd, T().dlg_deploy_title);
            if (!d.empty()) {
                SetWindowTextW(g.edDeploy, d.c_str());
                SendMessageW(g.chkDeploy, BM_SETCHECK, BST_CHECKED, 0);
                SavePrefs();
            }
        } else if (id == IDC_CHK_SYNC_GFX || id == IDC_CHK_BUNDLE_FONTS ||
                   id == IDC_CHK_SYNC_GUI || id == IDC_CHK_DEPLOY ||
                   (id == IDC_CB_GFX_SCOPE && code == CBN_SELCHANGE)) {
            SavePrefs();
        } else if (id == IDC_BTN_NORM_FNT) {
            DoStandaloneNormalizeFnt();
        } else if (id == IDC_BTN_SYNC_GUI_NOW) {
            DoStandaloneSyncGui();
        }
        return 0;
    }
    case WM_DESTROY:
        SavePrefs();
        if (g.hFont) DeleteObject(g.hFont);
        if (g.hFontBold) DeleteObject(g.hFontBold);
        if (g.hFontTitle) DeleteObject(g.hFontTitle);
        if (g.hFontMono) DeleteObject(g.hFontMono);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES};
    InitCommonControlsEx(&icc);

    g.hInst = hInst;
    wchar_t mod_path[MAX_PATH] = {};
    GetModuleFileNameW(hInst, mod_path, MAX_PATH);
    g.exe_dir = fs::path(mod_path).parent_path().wstring();
    g.last_out_dir = (fs::path(g.exe_dir) / L"输出").wstring();

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    wc.lpszClassName = L"MT_OneClickAlignWnd";
    RegisterClassExW(&wc);

    SavedPrefs p0 = LoadPrefs();
    UiLang init_lang = p0.has_lang ? p0.lang : DetectSystemUiLang();
    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, kLangStrings[static_cast<int>(init_lang)].win_title,
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 700, 420,
        nullptr, nullptr, hInst, nullptr);

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    CoUninitialize();
    return static_cast<int>(msg.wParam);
}
