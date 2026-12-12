#!local build overrides — 不纳入版本控制（根目录 svn:ignore 已覆盖本文件）
#
# 编译期默认语言：把 CHDK/LANG/chinese.lng 烘进固件（lib/lang/lang_str.h 由
# tools/makelang 从 gui_lang.h + english.lng + chinese.lng 生成），缺字自动回退英文。
# 运行时仍可在「CHDK Settings → Language」切到卡上的其它语言包。
#
# 依赖：中文字形来自 CHDK/FONTS/CJK.RBF（菜单）与 CJK16.RBF（OSD/对话框），
#       译文改动后必须重跑 python3 zh/gen_cjk_font.py 并做 --check。
OPT_DEFAULT_LANG=chinese
