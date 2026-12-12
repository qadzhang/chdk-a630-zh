# logs/worklog.md — 过程记录

> 本文件是**唯一**的过程记录存放处（AGENTS.md §10）。文档（含 AGENTS.md）不写日志。
> 记录按时间追加，只写事实与结论，不写计划。

---

## 2026-12-09 · 全量汉化收尾：枚举标签 + 模块界面串 + 重出包

### 改动

1. **写死的枚举显示标签（54 处，0 处跳过）**
   - `core/gui.c` 51 处（包围/自动 ISO/调试/空间条/景深/时钟/视频/曝光类型/曲线/覆盖/ND/画质/闪光/
     降噪/全景/触摸屏/温度/OSD 隐藏/USB/直方图/DNG/斑马纹/文本框/用户菜单/RAW 切换/ALT 电源/开关），
     含 `gui_tv_enum_type`（`Ev 步进`/`短曝光`/`长曝光`，保留 `#ifdef CAM_EXT_TV_RANGE` 结构）、
     `gui_clock_indicator_modes`（`下午`/`下`/`.`）、`gui_raw_type_string()` 的 `"Off"` → `"关闭"`。
   - `core/gui_script.c` 2 处（脚本参数 `默认`、自动启动 `关闭/开启/一次/ALT`）。
   - `modules/scrdump.c` 1 处（`取景/位图/两者`）。
   - 前置核查：54 个 `MENU_ENUM*` 值表全部只用于显示（无字符串比较、无持久化）；
     宽度约束：ALT 帮助屏状态列 6 单位、OSD 状态行 12 单位、OSD 杂项行 9 单位，译文均未超。

2. **OSD 取值与模块内写死的英文界面串（116 处，0 处跳过）**
   - `core/`：`gui_osd.c`（`" Disabled"`→`" 禁用"`、`NO / OVERRIDES`→`禁用 / 覆盖`、
     时钟 AM/PM 改为 `上午/下午` 且 `strlen()`→`utf8_units()`、任务列表标题与 `%10s` 行改为
     `utf8_pad_units()` 右对齐 + `未知`）、`console.c`（控制台标题）、`gui_script.c`（`无脚本`、
     脚本版本警告、`warning[50]`→`[80]`）。
   - `modules/`：`edgeoverlay`、`exmem_inspector`（含按原文列位对齐的中文表头）、
     `file_shelter`（标题/操作提示/状态串/帮助全文/警告；`osdbuf[dispw]=0` 字节截断改为
     `utf8_clip_units()`，并新增 `#include "cjk_font.h"`）、`firmware_crc`、`gui_debug`、
     `gui_fselect`（弹出菜单项/对话框/进度条）、`gui_palette`（页标题/颜色名/操作提示，
     右对齐改为 `utf8_units()` 计算，并新增 `#include "cjk_font.h"`）、`module_inspector`、
     `raw_merge`、`scrdump`（菜单项 + 子菜单标题 + 模块名）、`eyefi`（状态串/进度条/取消）、
     `games/gui_reversi`（标题）、`games/gui_tetris`（统计标签，按 9/10 单位补齐保持数值列对齐）。
   - **有意不译**：文件浏览器 `<Up>` / `<Dir>` / `???`（该行按字节列宽拼装，插中文会让后续列错位）、
     直方图 `EXP`、`<USB>`、`<-- CHDK` / `<-- Canon`、内存区域名 `MEM/ARAM/EXMEM`、
     OSD 技术前缀（`TV:`/`AV:`/`ISO:`/`BRACKET:`/`SD :`/`NL :`/`FL :` 等）、
     `printf`/`console_printf`/`DryosDebugMsg` 调试输出、文件路径与模块符号名。

### 字库与自检

- `python3 -I zh/gen_cjk_font.py --preview --charset-out zh/charset.txt`
  → `CHDK/FONTS/CJK.RBF` 24x24 / **592 字形** / 43828 B；`CJK16.RBF` 16x16 / 592 字形 / 20148 B
  （上一轮为 78 字形）。运行时常驻内存合计约 64 KB。
- `python3 -I zh/gen_cjk_font.py --check` → 两行 OK（592 码点全覆盖）。
- `python3 -I zh/check_lng.py` → `english.lng: 672 条 chinese.lng: 672 条`；未翻译 3 条
  （ID 13 `RAW`、177 `CPU           :`、558 `%-20s %-14s`，均为技术词/格式串）；其余全部通过。
- `bash zh/host_test/run.sh` → **3765/3765 PASS**（上一轮基线 1195/1195；增长来自真实字库
  闭环用例随字形数增加）。

### 构建与产物

- `make PLATFORM=a630 PLATFORMSUB=100c clean` → `make … firzipsubcomplete`：**0 error**，
  38 个模块；`main.elf` text 92416 / data 42472 / bss 14120 = 149008 B。
- `bin/caminfo.txt` 最新一行：`MEMISOSIZE used: 0x24610`（上一轮 0x24530，+224 B）。
- 产物：`DISKBOOT.BIN` 136356 B、`PS.FIR` 137104 B、
  `a630-100c-1.7.0-6358.zip` 411292 B、`a630-100c-1.7.0-6358-full.zip` 942356 B。
- 构建日志仍只有主机侧 `finsig_vxworks/finsig_dryos` 的 2 条 `'j' may be used uninitialized`
  与 3 条缺参考二进制的 `CAUTION!`（无 `PRIMARY.BIN`，属正常）。

### 探针（从 zip 取裸固件）

- `DISKBOOT.BIN`：命中 `主菜单`/`确定`/`取消`/`返回`/`斑马纹`/`直方图`/`屏幕信息`/`包围曝光`/
  `调色板`，以及 `A/CHDK/FONTS/CJK.RBF`、`A/CHDK/FONTS/CJK16.RBF`。
- 模块 `.flt`：`scrdump`(`计划转储`)、`fshelter`(`备份成功`)、`palette`(`系统颜色`)、
  `exmemins`(`检查器`)、`modinsp`(`模块检查器`)、`eyefi`(`正在测试网络`)、`reversi`(`黑白棋`)、
  `tetris`(`最高分`)、`fwcrc`(`已写入`) 全部命中。
- 发行包结构核对：**小包不含 `CHDK/FONTS`**（0 条），full 包含 77 条 FONTS 条目
  → 交付说明已写明“小包升级必须另拷两套 CJK 字库，否则中文显示为缺字方框”。

### 交付

- 新建 `dist/`：`a630-100c-1.7.0-6358-full.zip`、`a630-100c-1.7.0-6358.zip`、`README.md`（安装说明）。
- 新建 `logs/worklog.md`（本文件）。
- `svn status`：30 个已跟踪文件被修改 + 8 项未版本化新增
  （`AGENTS.md`、`CHDK/FONTS/CJK.RBF`、`CHDK/FONTS/CJK16.RBF`、`CHDK/LANG/chinese.lng`、
  `include/cjk_font.h`、`lib/font/cjk_font.c`、`toolchain/`、`zh/`）；`localbuildconf.inc` 被 `svn:ignore` 覆盖。

### 未覆盖 / 风险

- **没有 A630 真机验证**；两条 CJK 绘制循环（`rbf_draw_cjk()` / `draw_cjk_glyph()`）仅编译验证 +
  共享取样函数测试。
- 两套字库常驻内存约 64 KB（上一轮约 8.5 KB），真机内存余量未验证。
- 表头/标签列位是按文本单位手工对齐的静态字面量，改译文需重新核对列位。

---

## 2026-12-09 · 交付物收敛为单一完整包（用户要求）

- 用户指出：不含字库的小包里中文全是方框，没有实用价值 → **不再交付小包**。
- 已删除 `dist/a630-100c-1.7.0-6358.zip`；`dist/` 现在只有
  `a630-100c-1.7.0-6358-full.zip`（942356 B）+ `README.md`。
- 交付包自检：内含 `DISKBOOT.BIN` 136356 B、`PS.FIR` 137104 B、`CHDK/FONTS/CJK.RBF` 43828 B、
  `CHDK/FONTS/CJK16.RBF` 20148 B、`CHDK/LANG/chinese.lng` 18735 B、38 个 `CHDK/MODULES/*.flt`。
- `dist/README.md` 改写为「只有一个包、解压即用」，并写明两个字库文件不要删、
  缺字库时中文显示为缺字方框（不会崩）。
- `AGENTS.md` 同步：§2 `dist/` 行、§3 实测产物、§9.3、§9.5 —— 明确
  “构建顺带产出的小包只留在 `bin/`，不进 `dist/`、不要发给用户”。
- 构建目标未改（`firzipsubcomplete` 仍会产出两个 zip）；固件与模块内容与上一条记录一致，未重编。

---

## 2026-12-12 · 安装说明按 A630 实机特性重写（用户指出原步骤不成立）

### 起因

用户指出 `dist/README.md` 的安装步骤在 A630 上不成立（「A630 哪有这些东西」）。复核后确认原文有 5 处硬错误：

1. 写「开机时按 `FUNC/SET`（A630 的 `<ALT>` 键）」——A630 的 `<ALT>` 键是**打印/共享键**
   （`platform/a630/platform_camera.h:38-40`：默认 `KEY_PRINT`，可切 `KEY_DISPLAY`），要**短按**。
2. 写「Canon 菜单 → 固件版本项」查固件版本——A630 没有这一项；正确做法是卡根建空文件 `ver.req` →
   回放模式开机 → 先按住 FUNC./SET 再按 DISP，显示 `Firmware Ver GM1.00C`。
3. 写「开机 → MENU → 固件更新 → 选中 PS.FIR」——「固件更新…」**只在回放模式开机时出现**，
   A630 用背面**模式开关**拨 ▶（没有独立回放键），拍摄模式开机看不到；也不是"选中文件"，是选中菜单项后确认 OK。
4. 完全没写自动加载的硬性条件——2011 年前机型只能 **FAT16**（FAT32 / exFAT 不行）+ `BOOTDISK` 标记
   + **写保护 LOCK**；「制作可引导卡…」在菜单「杂项 → SD 卡」下，且必须先手动加载成功一次才能执行。
5. 没写大卡方案——A630 支持多分区（`CAM_MULTIPART=1`），>4GB 需双分区（本固件自带
   「把卡分成两个分区 / 交换分区」）。

### 核对依据

- 仓库：`platform/a630/platform_camera.h`（ALT 键）、`platform/a630/kbd.c:26`（KEY_PRINT 键位）、
  `core/gui.c:848-858,976`（SD 卡子菜单挂在「杂项」下，含制作可引导卡 / 分区两项）、
  `platform/generic/wrappers.c:174`（`_UpdateMBROnFlash(0, 0x40, "BOOTDISK")`）、
  `core/gui_lang.h` + `CHDK/LANG/chinese.lng`（菜单路径译文：杂项 / SD 卡 / 制作可引导卡… /
  `<ALT>` 模式按键 / 把卡分成两个分区 / 交换分区 / *** 已完成 ***）。
- 外部：CHDK wiki「Prepare your SD card」「FAQ」（2011 年前机型只支持 FAT16/FAT12 引导、必须锁卡、
  回放模式才出 Firm Update、`ver.req` + SET+DISP 查版本）；A630/A640 官方用户手册（回放模式菜单页为
  播放/打印/设置/我的相机；背面右上角是模式开关，打印/共享键带蓝灯）；多份 A630 实战教程
  （固件更新项在第一页最底部、蓝灯闪一次表示加载成功、相机提示"卡被锁定"仍可存照片）。

### 改动

- `dist/README.md` 重写 §1（新增 1.1 查固件版本、1.2 按键位置表）、§3（3.1 卡准备 / 3.2 手动加载 /
  3.3 自动加载三条件与步骤 / 3.4 双分区 / 3.5 常见问题表）、§5（补 FAT16 + LOCK 限制）、
  §6（补「安装步骤未在真机执行」行）；§2 把 `PS.FIR` / `DISKBOOT.BIN` 的用途写清。
  唯一交付包与"小包不作交付"的说明保持不变。
- `AGENTS.md`：新增 §1.1「A630 装机要点」，并在「当前进度」与 §9.5 交付说明里要求安装步骤按 §1.1 写。

### 未做 / 风险

- 固件与模块**未重编**，发行包字节与上一条记录一致。
- 新发现（未修）：`platform/a630/platform_camera.h:39` 的 `CAM_ALT_BUTTON_NAMES { "Print", "Display" }`
  是平台层写死的英文显示标签，会出现在「CHDK 设置 → `<ALT>` 模式按键」里，本轮未汉化；
  若要汉化需重生成字库（当前 592 字形缺「印」等字）并重编、重新出包 —— 待用户确认。
- 安装步骤本身仍**未在 A630 真机上执行**。

---

## 2026-12-12 · 真机开机实测通过 + git 仓库整理（停在提交前一步）

### 真机结果（用户反馈）

- 用户按重写后的 `dist/README.md` 在 A630 上实测：**开机测试正常**（手动加载成功、中文界面正常）。
- 据此更正 `dist/README.md` 与 `AGENTS.md` 里"未在真机验证"的表述；仍**未逐项验证**：RAW / 脚本 /
  各模块 / 两套字库约 64 KB 的内存余量。

### git 整理

- 现状：SVN 工作副本（r6358），30 个已修改 + 10 项未版本化新增 + 177 项被忽略的构建产物；原先没有 git 仓库。
- `git init -b main`；新增 `.gitignore`、`.gitattributes`、根 `README.md`、`tools/docker/autobuild/cfg/.gitkeep`
  （该目录在 SVN 里是版本化空目录，git 存不了空目录）。
- **入库**：SVN 版本化文件 8638 + 本项目新增 21 = **8659 个文件 / 83.8 MB**（最大单文件 419 KB）。
  新增清单：`.gitattributes` `.gitignore` `AGENTS.md` `README.md` `CHDK/FONTS/CJK.RBF` `CHDK/FONTS/CJK16.RBF`
  `CHDK/LANG/chinese.lng` `dist/README.md` `include/cjk_font.h` `lib/font/cjk_font.c` `localbuildconf.inc`
  `logs/worklog.md` `tools/docker/autobuild/cfg/.gitkeep` `zh/`（8 个文件）。
- **不入库**：`toolchain/`（约 900 MB）、`bin/`、`dist/*.zip`（走 GitHub Releases）、`revision.inc`、`.svn/`、
  全部 `*.o *.a *.elf *.syms *.bin *.dump *.flt`、主机侧 `tools/*` 可执行文件、
  `platform/a630/sub/100c/PRIMARY.BIN`（0 字节占位）。
- `localbuildconf.inc` 有意入库（`OPT_DEFAULT_LANG=chinese`；缺它编译期默认语言会回退英文）。
- 校验（`svn status --xml -v --no-ignore` 双向核对 `git check-ignore` + 暂存区比对）：
  版本化文件被误忽略 0、SVN 忽略但未被 git 忽略 0、漏暂存 0、多余 0、违禁文件 0。
  过程中抓出并修掉一个真问题：`.gitignore` 原用通配符 `/platform/*/sub/*/bin_compat.h`，
  会误伤上游版本化文件 `platform/g7x2/sub/120a/bin_compat.h` → 改成精确路径
  `/platform/a630/sub/100c/bin_compat.h`。
- **构建侧改动（1 行）**：`Makefile` 的 "copy modules" 规则加 `mkdir -p $(chdk)/MODULES`
  —— `CHDK/MODULES` 在 SVN 是版本化空目录，git 新克隆里不存在会让 `cp` 失败。不影响固件内容，未重编。
- 未做：未 `git commit`、未创建 GitHub 仓库、未推送（按用户要求停在提交前一步）。

---

## 2026-12-12 · 语言包 UTF-8 校验（修「菜单中文全变 ？」）

### 起因（真机反馈）

- 用户在 A630 上保存设置后重启，CHDK 菜单的中文全部变成 `？`。
- 排查（只读，未改卡）：卡上 `A/CHDK/OSD__4.CFG` 的 `id=135 conf.lang_file = 'A/CHDK/LANG/RUSSIAN.LNG'`
  （默认应为空）→ 开机 `gui_lang_init()`（`lib/lang/lang_str.c:17`）加载它并覆盖内置中文；
  `RUSSIAN.LNG` 是 CP1251 单字节编码，而渲染层只按 UTF-8 解码（`utf8_next()` 对非法字节返回 `?`）→ 非 ASCII 全变 `？`。
  卡上两套字库与仓库**字节完全一致**，排除字库问题。
- 根因是设计缺口：仓库 21 个 `.lng` 中只有 `chinese.lng`、`dutch.lng` 是 UTF-8，其余 19 个是单字节编码，
  在本固件上选哪个都会变成 `？`。

### 改动

1. `lib/lang/lang.c`：新增 `lang_buf_is_utf8()` / `lang_file_is_utf8()`（规则与 `utf8_next()` 一致），
   `lang_parse_from_mem()` 开头做整包校验，非 UTF-8 直接 `return 0`（不触碰字符串表，保持当前语言）。
2. `include/lang.h`：声明 `lang_file_is_utf8()`。
3. `core/gui.c` `gui_draw_lang_selected()`：选到非 UTF-8 包时弹提示并 `return`，**不写 `conf.lang_file`**。
4. `core/gui_lang.h`：新增 `LANG_LANG_FILE_NOT_UTF8 688`，`GUI_LANG_ITEMS` 687 → 688。
5. `CHDK/LANG/english.lng`：ISO-8859-1 → UTF-8（仅 3 个 `°`，`0xB0` → `C2 B0`）+ 追加 ID 688。
   副作用是好的：内置回退串里的 Latin-1 字符以后也不会再显示成 `？`，英文也仍可在菜单里切换。
6. `CHDK/LANG/chinese.lng`：追加 ID 688；ID 451「重置菜单字体」→「重置语言与字体」（它本来就会清空 `conf.lang_file`）。
7. `zh/check_lng.py`：`english.lng` 改按 UTF-8 解析；新增「可切换 UTF-8 包 / 单字节包」报告并断言 chinese+english 为 UTF-8。

### 自检与构建

- 字库重生成：**593 字形**（+1）；`CJK.RBF` 43902 B、`CJK16.RBF` 20182 B；`--check` 两行 OK。
- `python3 zh/check_lng.py`：673 / 673 条，未翻译 3 条（13 / 177 / 558），可切换 UTF-8 包 = chinese / dutch / english。
- `bash zh/host_test/run.sh`：**3770/3770 PASS**（上一基线 3765/3765）。
- `make … firzipsubcomplete`：0 error，38 个模块；`MEMISOSIZE used: 0x24720`（上一轮 0x24610，+272 B）；
  `main.elf` 149280 B；`DISKBOOT.BIN` 136620 B、`PS.FIR` 137368 B、full zip 942980 B。
- 探针：`DISKBOOT.BIN` 命中 `该语言文件不是`、`重置语言与字体`、`主菜单`/`确定`/`取消` 与两条字库路径串；
  `scrdump`/`fshelter`/`palette` 模块命中各自中文串。

### 交付与未覆盖

- `dist/` 换成新的 `a630-100c-1.7.0-6358-full.zip`（942980 B）；`dist/README.md`、AGENTS.md 同步。
- 用户自行在相机里用「重置语言与字体」恢复中文（未改卡）。**旧包不刷机的话，非 UTF-8 语言包仍会被加载**——
  新固件才会拒绝；刷机后即使配置里留着旧的语言文件名，也只会被拒绝、界面保持内置中文。
- 仍未逐项验证：RAW / 脚本 / 各模块 / 两套字库约 64 KB 的内存余量。

---

## 2026-12-12 · 发行 zip 改为随仓库入库（用户要求）

- 维护者已完成首次提交（`56e8f29`，8659 个文件），尚未配置远程、未推送。
- 用户要求把发行包也放进 git：`.gitignore` 去掉 `/dist/*.zip`，
  `dist/a630-100c-1.7.0-6358-full.zip`（942980 B）入库 → 暂存后共 **8660 个文件 / 约 84.7 MB**。
  `bin/` 里构建产出的两个 zip 仍然不入库。
- 同步文档：`AGENTS.md`（§2 `dist/` 行、§11 入库/不入库清单与"发行 zip 走 Releases"的旧说法）、
  根 `README.md`（`dist/` 行）。
- 注意：以后每次重出包都要重新 `git add dist/a630-100c-1.7.0-6358-full.zip` 覆盖，否则仓库里的 zip 会过期。
