# AGENTS.md — CHDK A630 汉化固件 · AI 代理操作规范

本仓库是 **CHDK（Canon Hack Development Kit）官方 trunk 的中文本地化项目**，
交付目标：**Canon PowerShot A630（固件 100c）的全面汉化固件**。
任何 AI 代理在本仓库工作前必须通读本文档。

> 本文原先是从 Magic Lantern（墨灯 InkLantern）项目整份移植来的，内容与 CHDK 完全无关，
> 已于 2026-12-08 全部重写。魔灯项目仍在本机 `/home/user/magiclantern`，它的中文字库方案
> 是本项目汉化路线的参考实现（见 §7），但其构建/菜单/内存规则**不适用**于本仓库。

**当前进度**：源码、工具链、构建链路已打通；**CJK 渲染层与字库工具已实现并通过宿主回归**（见 §7、§9）；
`CHDK/LANG/chinese.lng` **已全量翻译（673 条）**，写死的枚举显示标签与模块界面串也已汉化，运行时语言包也加了 **UTF-8 校验**（非 UTF-8 的包整包拒绝，见 §5.1），
发行包已按 §3 重出并放进 `dist/`；`dist/README.md` 的安装步骤已按 A630 实机特性（背面模式开关、打印/共享键、
FAT16 + 写保护锁、回放模式开机才出「固件更新」）重写，并经 **用户真机开机实测通过（2026-12-12）**。
剩余工作：其余功能（RAW / 脚本 / 各模块 / 字库内存余量）逐项验证，以及按需修订译文。
仓库已 `git init -b main` 并完成首次提交（尚未推送），见 §11。

## 1. 基座事实（均已实测）

| 项 | 值 |
|---|---|
| 上游 | 官方 SVN `https://subversion.assembla.com/svn/chdk/trunk`（只读 `guest` / `guest`） |
| 版本 | CHDK **1.7.0**，r**6358**（`svnversion` → `BUILD_SVNREV=6358`，写入 `revision.inc`） |
| 机型 | `a630`，固件子版本 **100c**（唯一，`platform/a630/sub/100c/`） |
| 平台 | **VxWorks** + Digic II（`PLATFORMOS=vxworks`、`DIGIC=20`） |
| 标识 | `PLATFORMID=12602`（0x313A）、`MEMISOSTART=0x94810`、`ROMBASEADDR=0xffc00000`、PROPSET 1 |
| 产物 | `bin/DISKBOOT.BIN`（引导卡方式）、`bin/PS.FIR`（固件更新方式，`pakwif` 打包） |
| 基线 | 首次构建：0 error、38 个模块、`MEMISOSIZE used: 0x23cf0`；加入 CJK 渲染层 `0x24530`；全量汉化后 `0x24610`；UTF-8 语言包校验后 **`0x24720`**（`main.elf` 149280 B） |

A630 平台特性（`platform/a630/notes.txt`）：使用 Propset 1；有真实光圈叶片，**没有 ND 滤镜**；支持多分区卡。
无 `KEYSYS`、无 `DANCING_BITS`、非 Thumb 固件（见 `camera_info.csv` 的 a630 行）。
绘制后端为 `CAM_DRAW_8BIT`（`FONT_WIDTH=8` / `FONT_HEIGHT=16`）。

### 1.1 A630 装机要点（已按源码 + 官方文档核对，并经用户真机开机实测通过；写安装说明必须按这个来）

- **`<ALT>` 键 = 打印/共享键**（`platform/a630/platform_camera.h:38-40`：`CAM_ADJUSTABLE_ALT_BUTTON=1`，
  `CAM_ALT_BUTTON_OPTIONS { KEY_PRINT, KEY_DISPLAY }`，默认 `KEY_PRINT`；菜单「CHDK 设置 → `<ALT>` 模式按键」）。
  **不是 FUNC./SET**、不是长按，而是**短按**；进 `<ALT>` 后再按 MENU 打开 CHDK 菜单。
  `CAM_ALT_BUTTON_NAMES { "Print", "Display" }` 是平台层写死的英文显示标签，本轮未汉化。
- Canon 菜单的「固件更新… / Firm Update…」**只有在回放模式下开机才出现**；A630 用机身背面右上角的
  **模式开关**切 ▶（**没有独立回放键**），以拍摄模式开机看不到这一项。加载成功时打印/共享键蓝灯闪一次并出欢迎画面。
- 查固件版本：卡根建空文件 `ver.req` → 回放模式开机 → 先按住 FUNC./SET 再按 DISP → 显示 `Firmware Ver GM1.00C`
  （A630 的 Canon 菜单里**没有**「固件版本」项）。
- 开机自动加载三条件：**FAT16**（FAT32 / exFAT 不行）+ 已写 `BOOTDISK`
  （`platform/generic/wrappers.c:174` 的 `_UpdateMBROnFlash(0, 0x40, "BOOTDISK")`，
  菜单「杂项 → SD 卡 → 制作可引导卡…」）+ **写保护开关拨到 LOCK**（CHDK 绕过写保护，仍可存照片）。
  老机型直接以拍摄模式开机时自动加载有时不生效。
- A630 支持多分区（`CAM_MULTIPART=1`），>4GB 卡要双分区：小 FAT16 分区只放 `DISKBOOT.BIN`，
  大 FAT32 分区放 `CHDK/` 与 `PS.FIR`；菜单「杂项 → SD 卡 → 把卡分成两个分区 / 交换分区」。
- 手动加载（`PS.FIR`）对卡格式无特殊要求（FAT16 / FAT32 均可），关机即失效、不写 flash。

## 2. 目录导航

| 路径 | 归属 | 说明 |
|---|---|---|
| `core/ include/ lib/ modules/ loader/ platform/ tools/ CHDK/ doc/` | 上游 | 官方代码（含本项目汉化改动） |
| `platform/a630/`、`platform/a630/sub/100c/` | 上游 | A630 平台代码；`sub/100c/` 内含预生成的 `stubs_entry.S` / `stubs_auto.S` |
| `lib/font/rbf_font.c`、`include/font.h` | **本项目改造点** | 菜单（RBF）渲染层：逐码点 + CJK 缩放绘制 |
| `core/gui_draw.c`、`core/gui_draw_text.c`、`core/gui_draw_shapes.c` | **本项目改造点** | 8x16 渲染层（OSD / 消息框 / 对话框）：逐码点 + 2 单位 CJK 单元格 |
| `include/cjk_font.h`、`lib/font/cjk_font.c` | **本项目新增** | CJK1 字库加载 / 码点二分查表 / UTF-8 解码 / 文本单位换算（两条路径共用） |
| `core/gui_lang.h`（665 个 `LANG_*`） | 上游 | 语言 ID 定义 |
| `lib/lang/lang.c`、`lib/lang/lang_str.c`、`lib/lang/Makefile` | 上游 | `.lng` 解析、编译期默认串、`lang_str.h` 生成 |
| `CHDK/LANG/*.lng`（21 个） | 上游 + 本项目 | 运行时语言文件；`chinese.lng` 为本项目新增（UTF-8，**673 条全量译文**，已烘进固件）；`english.lng` 已由 ISO-8859-1 **转为 UTF-8**。运行时**只接受 UTF-8 包**，其余 18 个单字节包会被拒绝（见 §5.1） |
| `CHDK/FONTS/*.rbf` | 上游 | 运行时 RBF 字库 |
| `CHDK/FONTS/CJK.RBF`（24px）、`CJK16.RBF`（16px） | **本项目生成物** | 中文点阵字库，由 `zh/gen_cjk_font.py` 产出，**不要手改** |
| `localbuildconf.inc` | 本项目（不入 SVN，**git 有意入库**） | `OPT_DEFAULT_LANG=chinese`：把中文烘进固件；缺它则编译期默认语言回退英文 |
| `toolchain/` | 本地依赖（**不入 SVN、不入 git**） | 项目自带 ARM 工具链（约 900 MB），见 §4 |
| `zh/` | 本项目工具 | `gen_cjk_font.py`（生成 + `--check` 缺字自检）、`check_lng.py`（ID/占位符/`\n`/引号/编码/宽度预算自检）、`host_test/`（宿主回归）、`charset.txt`、`preview-*.png` |
| `bin/` | 构建产物 | 目录本身受版本控制，但 `svn:ignore` 覆盖 `*.BIN *.FIR *.zip caminfo.txt *.FI2` |
| `dist/` | 交付物 | **唯一**发行包 `a630-100c-1.7.0-6358-full.zip`（自带 `CHDK/FONTS/CJK*.RBF`）+ `README.md` 安装说明；发行 zip **随仓库入库** |
| `README.md`、`.gitignore`、`.gitattributes` | 本项目（git） | 仓库说明与入库规则，见 §11 |
| `logs/worklog.md` | 日志 | **唯一**的过程记录存放处；任何文档不得掺日志 |

## 3. 构建与测试命令

```bash
# 工具链在项目内，不装系统（用户明确要求）
export PATH="$PWD/toolchain/rootfs/usr/bin:$PATH"

# 固件：产出 bin/DISKBOOT.BIN + bin/PS.FIR
make PLATFORM=a630 PLATFORMSUB=100c fir

# 完整发行包：含 CHDK/ 运行时目录（FONTS / LANG / MODULES / SCRIPTS / SYMBOLS …）
make PLATFORM=a630 PLATFORMSUB=100c firzipsubcomplete

# 清理
make PLATFORM=a630 PLATFORMSUB=100c clean
```

实测产物（r6358 + CJK 渲染层 + 全量汉化 + UTF-8 语言包校验）：`bin/DISKBOOT.BIN` 136620 B、`bin/PS.FIR` 137368 B、
`bin/a630-100c-1.7.0-6358-full.zip`（942980 B，含完整 `CHDK/` 运行时目录，**唯一交付包**）。
构建还会顺带产出 `bin/a630-100c-1.7.0-6358.zip`（411739 B，**不含 `CHDK/FONTS`**）——
缺字库时中文全是缺字方框，**不作为交付物、不要发给用户**。
构建日志里 2 条 `warning: 'j' may be used uninitialized` 来自主机侧 `finsig_vxworks/finsig_dryos`，与固件无关。

改了任何用户可见字符串之后，必须按顺序：

```bash
python3 zh/gen_cjk_font.py --preview --charset-out zh/charset.txt  # 1) 重生成两套字库（字符集取自源码与 .lng）
python3 zh/gen_cjk_font.py --check                                  # 2) 缺字自检，必须两行 OK
python3 zh/check_lng.py                                             # 3) 语言文件自检（ID/占位符/\n/引号/编码/宽度预算）
bash zh/host_test/run.sh                                            # 4) 渲染层回归（当前基线 3765/3765 PASS）
make PLATFORM=a630 PLATFORMSUB=100c firzipsubcomplete               # 5) 重出发行包
```

编译期默认语言由 `localbuildconf.inc` 的 `OPT_DEFAULT_LANG=chinese` 决定：`lib/lang/Makefile` 用
`tools/makelang` 从 `gui_lang.h` + `english.lng` + `chinese.lng` 生成 `lib/lang/lang_str.h`（缺 ID 自动回退英文）。
运行时仍可在「CHDK Settings → Language」切到卡上的其它语言包。

## 4. 工具链（项目自带，禁止装进系统）

- 版本：**arm-none-eabi-gcc 8.3.1**（Debian `gcc-arm-none-eabi 15:8-2019-q3-1+b1`）
  + `binutils-arm-none-eabi 2.35.2` + `libnewlib-arm-none-eabi 3.3.0`。
- 布局：deb 包在 `toolchain/_debs/`，已用 `dpkg -x` 解到 `toolchain/rootfs/`
  （只解包，不执行 maintainer 脚本、不动系统）；可执行文件在 `toolchain/rootfs/usr/bin/`，**无需 root**，编译器可重定位。
- 重建方法（缺包时）：
  ```bash
  base=https://mirrors.tuna.tsinghua.edu.cn/debian/pool/main
  curl -LO "$base/g/gcc-arm-none-eabi/gcc-arm-none-eabi_8-2019-q3-1%2Bb1_amd64.deb"
  curl -LO "$base/b/binutils-arm-none-eabi/binutils-arm-none-eabi_2.35.2-2%2B14%2Bb2_amd64.deb"
  curl -LO "$base/n/newlib/libnewlib-arm-none-eabi_3.3.0-1_all.deb"
  for d in *.deb; do dpkg -x "$d" ../rootfs/; done
  ```
- **禁止** `apt install` 交叉工具链或把工具链放进系统目录（用户明确要求项目自留）。
- 版本白名单在 `arm_rules.inc`：`ifneq ($(GCC_VERSION_MAJOR),$(filter …,4 5 8 9 10 11))` → `$(error …)`，
  **GCC 12 直接报错**。本项目固定 GCC 8：≥10 会追加 `-fno-tree-loop-distribute-patterns`（官方为修某些机型无法启动），
  且 GCC 10+ 默认 `-fno-common`，对这份老代码风险更高。**不要**用 `DISABLE_GCC_VERSION_CHECK=1` 绕过。
- 主机侧工具（`tools/` 下 `makelang` / `finsig_*` / `gensig_*` / `pakwif` / `packfi2` / `font_8x16_pack` / `code_gen` /
  `makeexport` 等）用系统 gcc 编译，无需交叉工具链。

## 5. 硬性规则：字符串、字形与文本单位

CHDK 的界面文字走**语言 ID** 与**字形槽**两条链路，排版走**文本单位**。改任何字符串前先 `grep -rn` 全仓库查引用，
以下配对**必须两侧同步**，漏一处不报编译错误，只表现为丢菜单、乱码或错位：

1. **语言 ID ↔ 语言文件**：`core/gui_lang.h` 的 `#define LANG_xxx <n>` ↔ `CHDK/LANG/*.lng`（行格式 `<id> "<text>"`）。
   - 增删 ID 必须同步改 `gui_lang.h` + `CHDK/LANG/english.lng` + `CHDK/LANG/chinese.lng`，
     并把 `gui_lang.h` 末尾的 `GUI_LANG_ITEMS` 同步 +1（本项目新增过 `LANG_LANG_FILE_NOT_UTF8 688`）。
   - **运行时语言包必须是 UTF-8**：`lib/lang/lang.c` 的 `lang_parse_from_mem()` 先做整包 UTF-8 校验
     （`lang_buf_is_utf8()`），非 UTF-8 的包（上游 18 个单字节包）**整包拒绝**、保持当前语言；
     `core/gui.c` 的 `gui_draw_lang_selected()` 还会弹提示且**不写进 `conf.lang_file`**。
   - `lib/lang/lang.c` 的 `lang_parse_from_mem()` **只接受内置串非空的 ID**，且 `MAX_LANGID=0x1000`；
     `.lng` 文本里不能出现未转义的半角 `"`（用 `\"` 或全角“”）。解析按字节进行，UTF-8 安全。
2. **`//CONDITIONAL:` 注释**：`gui_lang.h` 中 ID 后的 `//CONDITIONAL: <cond>` 会在 `lang_str.h` 里生成 `#ifdef`；
   改 ID 时必须保留并同步。
3. **字形覆盖**：译文/源码中出现的每个 ≥0x2000 码点必须存在于 `CHDK/FONTS/CJK.RBF` **和** `CJK16.RBF`，
   否则显示缺字方框。改译文后必须重跑字库生成器并做 `--check`（字符集自动派生，不会脱节）。
4. **编码**：`chinese.lng` 与 `english.lng` 都必须是 **UTF-8 无 BOM**（`english.lng` 已从 ISO-8859-1 转过，
   其中的 `°` 现在是 `C2 B0`）；上游其余 18 个 `.lng` 仍是单字节编码，**不要**拿它们当译文源。
   `tools/makelang.c` 的行缓冲是 `buf[500]` → 单条译文（含转义后）控制在 ~450 字节内。
5. **文本单位不变量（8x16 路径的排版数学）**：1 单位 = `FONT_WIDTH` = 8 px；ASCII/Latin 码点 1 单位，
   CJK（≥0x2000）2 单位。`text_dimensions()`、`draw_string_justified()`、`draw_button()`、OSD 行、
   hexbox/mpopup/calendar/bench 等**全部以单位计**，所以新增排版代码必须用
   `utf8_units()` / `utf8_units_range()` / `utf8_clip()` / `utf8_clip_units()` / `utf8_pad_units()` / `utf8_fit_units()`，
   **禁止**用 `strlen()`、`printf("%-Ns")` 或字节下标截断处理可能含中文的串（会错位，并把 UTF-8 切断）。
   已按单位改造的调用点：`core/gui_draw_text.c`、`core/gui_draw_shapes.c`（`draw_button`）、`core/gui_mbox.c`、
   `core/gui.c`（`shortcut_text` / 过期提示）、`core/gui_osd.c`（状态行 / 杂项行 / DOF 行 / 居中 /
   时钟 AM-PM 指示宽度 / 任务列表 `%10s` 行）、`core/gps.c`、`modules/gui_hexbox.c`、`modules/gui_mpopup.c`、
   `modules/gui_calendar.c`、`modules/gui_bench.c`、`modules/gui_osd_edit.c`、`modules/gui_fselect.c`、
   `modules/gui_palette.c`（右侧提示串按 `utf8_units()` 定位）、`modules/file_shelter.c`（`osdbuf` 截断改
   `utf8_clip_units()`）。
   **例外（有意保留字节列宽）**：`modules/gui_fselect.c` 的文件行按 `NAME_SIZE` / `SIZE_SIZE` / `TIME_SIZE`
   **字节**偏移拼装，因此 `<Up>` / `<Dir>` / `???` 这类列内标记保持英文——插入中文会让后续列错位。
   表头类字面量（如 `modules/exmem_inspector.c`、`modules/module_inspector.c` 的列头）是按文本单位
   手工对齐的静态串，改译文必须重新核对列起始单位。
6. **宽度预算**：消息框按钮固定 6 单位 → **按钮译文 ≤ 3 个汉字**；OSD 状态行 12 单位、杂项行 9 单位；
   `osd_buf[64]`（标签按 12 单位 / 40 字节界限拷贝，见 `osd_set_label()` / `osd_append()`）。
7. **不译清单**：`core/conf.c` 的配置键名（持久化在 `CHDK.CFG`，Lua 脚本亦依赖）、文件名与路径
   （`A/CHDK/...`、`A/CHDK/FONTS`、`A/CHDK/LANG`）、调试输出（`printf` / `console_printf` /
   `DryosDebugMsg` 等）、模块与符号名（`modules/*.flt`、`modules/module_exportlist.c`）、
   技术缩写与 OSD 技术标签（ISO/EV/RAW/DNG/CHDK/ALT/PTP/USB，以及 `"TV:"` `"ISO:"` `"BRACKET:"`
   `"SD :"` `"NL :"` `"FL :"` `"QUALI:"` `"CURVE:"` `"EDGE:"` 这类 OSD 前缀）、
   品牌与区域标记（`<-- CHDK` / `<-- Canon` / `<USB>` / 直方图 `EXP` / 内存区域名 `MEM` `ARAM` `EXMEM`）、
   文件浏览器列内标记（`<Up>` / `<Dir>` / `???`，原因见 §5.5 例外）。
8. **模块导出**：`utf8_units` / `utf8_clip_units` / `utf8_pad_units` 已加入 `modules/module_exportlist.c`；
   `modules/module_hashlist.c` 由 `tools/makeexport` 在构建时**自动重生成，不要手改**。
   模块要用新符号必须先加进 exportlist，否则 `elf2flt` 报 `unknown symbol: 'xxx'`（构建失败）。

## 6. 翻译规范

- 只译用户可见字符串：`.lng` 条目、`core/gui_menu.c` 等处写死的字面量、模块内的提示语。
- 格式守恒：`%` 占位符数量与位置不变；`\n` 保留；内嵌引号用全角“”；中文标点用全角。
- 术语统一（示例）：RAW→RAW（数字底片）、Zebra→斑马纹、Histogram→直方图、OSD→屏幕信息、
  Bracketing→包围曝光、Intervalometer→间隔拍摄、Override→强制覆盖、CHDK Settings→CHDK 设置。
- 改完做 ID/占位符计数自检，对照 `svn diff`；译文里的每个汉字都要过 `zh/gen_cjk_font.py --check`。

## 7. 汉化技术路线（已实现；借鉴魔灯已验证方案）

**约束**：CHDK 的 RBF 字库与内置 8x16 字库都是逐字节渲染（`font` 结构里 `char wTable[256]`，
`rbf_font_char()` 只在 `hdr.charFirst..hdr.charLast` 内取字形；8x16 路径按 `& 0x7f` 取字形），
单个字库最多 256 个字形槽，扣掉 ASCII 只剩一百多个汉字位。

**方案**：不动 RBF 格式，新增独立 CJK 字形库，并在两条渲染路径里解码 UTF-8（与 `/home/user/magiclantern` 的做法一致）。

已落地内容：

- **`include/cjk_font.h` + `lib/font/cjk_font.c`**（新增，`lib/font/Makefile` 已加入 `cjk_font.o`）：
  - CJK1 加载：20 字节头（`magic 0x314B4A43` / `height` / `wbytes` / `count` / `index_off` / `glyphs_off`）+
    升序 `u16` 码点表 + `count × height × wbytes` 的 1-bit 位图（行主序、字节内 LSB 在前）。
    头部边界与**码点严格升序**都会校验（升序是二分查找的前提），两块表全部读完才发布指针，失败即释放。
  - 读卡经 `umalloc` 的 256 字节 uncached 中转（照 `font_read()` 的模式），字库数据 `malloc` 常驻；
    **不长期持有 uncached / DMA 内存**。
  - `cjk_glyph_index()` 二分查表、`cjk_glyph_data()`、`cjk_glyph_pixel()`（最近邻缩放取样，header 内联）。
  - 文本工具：`utf8_next()`（非法序列返回 `'?'` 且至少消费 1 字节，保证遍历前进）、`utf8_units()`、
    `utf8_units_range()`、`utf8_clip()`、`utf8_clip_units()`、`utf8_pad_units()`、`utf8_fit_units()`。
- **两套字库 + 加载钩子**：`A/CHDK/FONTS/CJK.RBF`（24px，菜单路径按当前字体高度缩放）与
  `A/CHDK/FONTS/CJK16.RBF`（16px，8x16 路径 1:1）。`cjk_font_init()` 由 `rbf_load_from_file()`（菜单字体加载/切换）
  与 `draw_init()`（`gui_init()` 内）调用；文件缺失时静默降级为**缺字方框**（布局不变、问题可见）。
- **菜单（RBF）路径** `lib/font/rbf_font.c`：`rbf_char_width()` / `rbf_str_width()` / `rbf_str_clipped_width()` /
  `rbf_draw_char()` / `rbf_draw_string_c()` / `rbf_draw_clipped_string()` 改为逐码点；CJK 按
  `rbf_font_height()` 方形 em 缩放绘制（视觉上与拉丁字形等高），`>0xFF` 的非 CJK 码点回退 `'?'`。
- **8x16 路径** `core/gui_draw.c` + `core/gui_draw_text.c`：`draw_string_clipped()` / `draw_string_justified()` /
  `text_dimensions()` / `draw_string_scaled()` 改为逐码点 + 单位宽度；`draw_cjk_glyph()` 画
  `2*FONT_WIDTH × FONT_HEIGHT` 单元格（含缩放版）；布局调用点按 §5.5 全部改为单位计算。
- **字库生成器** `zh/gen_cjk_font.py`：Python + PIL + **Noto Sans CJK SC Medium**（1-bit 光栅化后笔画约 2px，
  小屏可读性优于 Regular），阈值 96；字符集 = 扫描 `core/ modules/ platform/ loader/ lib/` 的 C 字符串字面量
  与 `CHDK/LANG/*.lng`、`CHDK/SCRIPTS`、`CHDK/LUALIB` 的引号文本中 ≥0x2000 的码点 ∪ 固定中文标点集；
  所有字形共用同一参考窗口（按 `'国'` 定中心），保证标点落在正确位置；`--preview` 回读字库出预览图，
  `--check` 校验无缺字。当前 **593 个字形**（`CJK.RBF` 43902 B、`CJK16.RBF` 20182 B，
  两套常驻内存合计约 64 KB——真机内存余量未验证）。
- **宿主回归** `zh/host_test/run.sh`：用 `cjk_host_shim.h` 顶替 CHDK 头文件编译 `lib/font/cjk_font.c`，
  覆盖 UTF-8 解码（含非法序列与前进保证）、单位/截断/补齐、加载器 13 类头部与文件异常、码点二分、
  字形数据边界、缩放与 LSB 位序、以及**真实字库 + `zh/charset.txt` 闭环**。当前基线 **3770/3770 PASS**
  （随字形数增长；真实字库用例逐码点校验）。
- **未覆盖**：两条绘制循环（`rbf_draw_cjk()` / `draw_cjk_glyph()`）本身只做了编译验证 + 共享取样函数测试；
  **A630 真机已开机实测通过（2026-12-12，用户反馈：加载成功、中文界面正常）**，但 RAW / 脚本 / 各模块 /
  两套字库约 64 KB 的内存余量**未逐项验证**。真机首刷前仍请按 §9.5 核对固件版本。

参考实现：魔灯 `src/rbf_font.c`（CJK1 加载 / 二分 / 缩放绘制 / `utf8_next`）与 `tools/cjk/gen_cjk_font.py`；
CHDK 侧另一条路线见 `Yiduck/chdk-sx220hs-zh`（把 RBF 改成 v4 码点表格式；其 FI2 打包与密钥 A630 用不到）。

## 8. 构建系统禁区

- **没有 `PRIMARY.BIN`**：官方 SVN 不含固件 dump（已核实全树 0 个）。因此**不能**跑 `rebuild-stubs` /
  `run-code-gen` / `rebuild-firmware-crc`；`buildconf.inc` 里的 `OPT_GEN_SIGS=1` / `OPT_GEN_STUBS=1`
  在缺参考二进制时自动跳过（构建日志会打印 `CAUTION! 'signatures_vxworks.h' is not updated …`），属正常现象。
  要重新生成 stubs，必须自备 A630 100c 固件 dump 放到 `platform/a630/sub/100c/PRIMARY.BIN`。
- A630 是 VxWorks：**没有 FI2、没有密钥**（`platform/fi2.inc.txt` 那套只服务 DryOS 机型），
  产物固定为 `DISKBOOT.BIN` + `PS.FIR`；无 `NEED_ENCODED_DISKBOOT`，DISKBOOT.BIN 不需要 dancing-bits 编码。
- 不要改 `camera_list.csv` / `camera_info.csv`（批量构建与 `loader/generic/compat_table.h` 依赖）。
- 不要引入需要 root 或系统安装的构建步骤；下载物与工具链一律留在项目目录内。
- 不要把 CJK 字库改成别的文件名/路径（加载器固定 `A/CHDK/FONTS/CJK.RBF` 与 `CJK16.RBF`）。
- 不要手改 `modules/module_hashlist.c`（自动生成）；新增导出只改 `modules/module_exportlist.c`。
- 本项目只验证了 A630（`CAM_DRAW_8BIT`，8/16）。`CAM_DRAW_YUV`（`FONT_WIDTH=14` / `FONT_HEIGHT=32`）
  机型上 8x16 路径的 CJK 单元格会变成 28×32，**未验证**。

## 9. 交付前验证清单

1. `bash zh/host_test/run.sh` → 全部 PASS（当前基线 **3770/3770**）。
2. `python3 zh/gen_cjk_font.py --check` → `CJK.RBF` 与 `CJK16.RBF` 两行均为 OK（无缺字）；
   `python3 zh/check_lng.py` → ID 覆盖 / 占位符 / `\n` / 引号 / 编码 / 宽度预算全部通过
   （当前未翻译 3 条：ID 13 `RAW`、177 `CPU           :`、558 `%-20s %-14s`，均属技术词或格式串）；并会列出可切换的 UTF-8 语言包（当前 chinese / dutch / english）。
3. `make PLATFORM=a630 PLATFORMSUB=100c firzipsubcomplete` → 0 error；**交付用的 full zip** 内含
   `CHDK/FONTS/CJK.RBF`、`CHDK/FONTS/CJK16.RBF`、`CHDK/LANG/chinese.lng`、`CHDK/MODULES/*.flt`（38 个）
   ——构建顺带产出的 `a630-100c-1.7.0-6358.zip` 不含 `CHDK/FONTS`，**只留在 `bin/`，不进 `dist/`**；
   `DISKBOOT.BIN` 探针命中中文串（如 `主菜单` / `确定` / `取消` / `返回` / `斑马纹` / `直方图`）与两条 CJK 路径串
   `A/CHDK/FONTS/CJK.RBF`、`A/CHDK/FONTS/CJK16.RBF`；模块 `.flt` 探针命中各自的中文串；
   `bin/caminfo.txt` 的 `MEMISOSIZE used` 未异常增长（基线 `0x24720`）。
   注意 `firzipsubcomplete` 打包后会删除 `bin/` 里的裸固件，探针请从 zip 里取。
4. `svn status` 复核：当前为 **35 个已跟踪文件被修改**（`Makefile`（仅加 `mkdir -p $(chdk)/MODULES`，让 git 新克隆也能构建）、
   `CHDK/LANG/english.lng`（ISO-8859-1 → UTF-8）、`core/gui_lang.h`、`include/lang.h`、`lib/lang/lang.c`、
   `core/console.c`、`core/gps.c`、`core/gui.c`、
   `core/gui_draw.c`、`core/gui_draw_shapes.c`、`core/gui_draw_text.c`、`core/gui_mbox.c`、`core/gui_osd.c`、
   `core/gui_script.c`、`lib/font/Makefile`、`lib/font/rbf_font.c`、`modules/edgeoverlay.c`、
   `modules/exmem_inspector.c`、`modules/eyefi.c`、`modules/file_shelter.c`、`modules/firmware_crc.c`、
   `modules/games/gui_reversi.c`、`modules/games/gui_tetris.c`、`modules/gui_bench.c`、`modules/gui_calendar.c`、
   `modules/gui_debug.c`、`modules/gui_fselect.c`、`modules/gui_hexbox.c`、`modules/gui_mpopup.c`、
   `modules/gui_osd_edit.c`、`modules/gui_palette.c`、`modules/module_exportlist.c`、`modules/module_inspector.c`、
   `modules/raw_merge.c`、`modules/scrdump.c`）
   + 未版本化新增（`include/cjk_font.h`、`lib/font/cjk_font.c`、`CHDK/FONTS/CJK*.RBF`、`CHDK/LANG/chinese.lng`、
   `zh/`、`dist/`、`logs/`、`AGENTS.md`、`toolchain/`）；`localbuildconf.inc` 被 `svn:ignore` 覆盖。
   `svn diff` 应只落在字符串、渲染层与本文档所列适配点。
5. 交付说明必须写明：必须是 **A630 固件 100c**；`PS.FIR` 走"固件更新"仅载入内存执行、不写 flash；
   固件版本不确定不要刷；**只交付自带 `CHDK/FONTS/CJK*.RBF` 的 full 包**（缺字库时中文显示为缺字方框）；
   两套字库常驻内存约 64 KB；**A630 真机已开机实测通过（2026-12-12），其余功能未逐项验证**。
   安装步骤必须按 §1.1 的 A630 装机要点写：`<ALT>` 是**打印/共享键**（短按）、
   「固件更新…」需**回放模式开机**（背面模式开关拨 ▶，A630 没有独立回放键）、
   自动加载需 **FAT16 + `BOOTDISK` + 写保护 LOCK**、查固件版本用 `ver.req` + FUNC./SET+DISP；
   **不要写成通用机型的步骤**。

## 10. 其他约束

- 上游只读：SVN 使用 `guest` / `guest` 匿名账号，**不提交、不推送**；所有改动留在工作区。
- 更新上游：`svn update`（会改变 `BUILD_SVNREV`；`revision.inc` 由 Makefile 生成，已被根目录 `svn:ignore` 覆盖）。
- `platform/` 下其他机型与本交付无关，非必要不动。
- `toolchain/` 目录必须保留（含 `_debs/` 与 `rootfs/`）；磁盘紧张时可删 `_debs/`（按 §4 重建）。
- 过程记录一律追加到 `logs/worklog.md`（已建），文档（含本文件）不写日志。

## 11. Git / GitHub 约定（仓库已 `git init -b main` 并完成首次提交，尚未推送）

- **入库**：SVN 版本化的全部上游文件（8638 个）+ 本项目新增 22 个
  （`AGENTS.md`、`README.md`、`.gitignore`、`.gitattributes`、`include/cjk_font.h`、`lib/font/cjk_font.c`、
  `CHDK/LANG/chinese.lng`、`CHDK/FONTS/CJK.RBF`、`CHDK/FONTS/CJK16.RBF`、`zh/`（8 个）、
  `logs/worklog.md`、`dist/README.md`、`dist/a630-100c-1.7.0-6358-full.zip`、`localbuildconf.inc`、`tools/docker/autobuild/cfg/.gitkeep`）
  = **8660 个文件 / 约 84.7 MB**（最大单文件是 0.9 MB 的发行 zip）。
- **不入库**（`.gitignore` 已覆盖，提交前用 `git status --ignored` 复核）：`toolchain/`（约 900 MB）、
  `bin/` 全部产物（含构建产出的两个 zip）、`revision.inc`、`.svn/`、所有 `*.o *.a *.elf *.syms *.bin *.dump *.flt`、
  主机侧编译出的 `tools/*` 可执行文件、`platform/a630/sub/100c/PRIMARY.BIN`（0 字节占位）。
- **绝不提交任何 Canon 固件 dump**。`platform/g7x2/sub/120a/bin_compat.h` 是上游**版本化**文件，
  所以 `.gitignore` 里对 `bin_compat.h` **只能用精确路径** `/platform/a630/sub/100c/bin_compat.h`，
  用通配符会把它误伤掉。
- 发行包 `dist/a630-100c-1.7.0-6358-full.zip` **随仓库入库**（用户要求）；重出包后必须重新 `git add` 覆盖它，
  否则仓库里的 zip 会过期。`bin/` 里构建产出的两个 zip 仍不入库。
- 改了任何用户可见字符串之后，提交前必须跑完 §9 的 1–3 项（字库自检 / 语言自检 / 宿主回归 / 重出包）。
- 上游仍是官方 SVN（`guest` / `guest` 只读）：`.svn` 保留在本地并被 git 忽略，`svn update` 仍可用；
  **不向上游提交**。
- 复核暂存区的办法（可复现）：`svn status --xml -v --no-ignore` 取出「版本化 / 忽略」两组清单，
  双向核对 `git check-ignore`，再比对暂存区 = 版本化 ∪ 上述新增。
