# CHDK A630 汉化固件

Canon PowerShot **A630（固件 1.00C）** 的 CHDK 中文汉化项目：
基于官方 CHDK 1.7.0 trunk **r6358**，菜单 / OSD / 对话框 / 模块界面全面简体中文，
**编译期默认语言即中文**（`localbuildconf.inc` 的 `OPT_DEFAULT_LANG=chinese`），开机不用再选语言。

- 发行包与安装步骤（A630 专用，务必先读）：[dist/README.md](dist/README.md)
- 代理 / 协作规范（含硬性规则与交付清单）：[AGENTS.md](AGENTS.md)
- 过程记录：[logs/worklog.md](logs/worklog.md)

## 仓库里有什么

| 路径 | 说明 |
|---|---|
| `core/ include/ lib/ modules/ loader/ platform/ tools/ CHDK/ doc/` | 官方 CHDK trunk r6358 源码（含本项目汉化改动） |
| `include/cjk_font.h`、`lib/font/cjk_font.c` | **新增**：CJK1 字库加载 / 码点二分查表 / UTF-8 解码 / 文本单位换算 |
| `lib/font/rbf_font.c`、`core/gui_draw*.c`、`core/gui_mbox.c`、`core/gui_osd.c` 等 | **改造**：菜单 RBF 路径与 8x16 路径的逐码点 CJK 渲染与按单位排版 |
| `CHDK/LANG/chinese.lng` | 简体中文字典（672 条全量译文） |
| `CHDK/FONTS/CJK.RBF`、`CHDK/FONTS/CJK16.RBF` | 生成的中文点阵字库（24px / 16px，各 592 字形） |
| `zh/` | `gen_cjk_font.py`（字库生成 + `--check`）、`check_lng.py`、宿主回归 `host_test/` |
| `localbuildconf.inc` | 编译期默认语言 = chinese |
| `dist/` | 安装说明 `README.md` + 发行包 `a630-100c-1.7.0-6358-full.zip`（随仓库入库） |
| `toolchain/` | 项目自带 ARM 工具链，**不入库**（约 900 MB，重建方法见 AGENTS.md §4） |

## 构建

```bash
export PATH="$PWD/toolchain/rootfs/usr/bin:$PATH"     # 工具链只在项目内，不装系统
make PLATFORM=a630 PLATFORMSUB=100c firzipsubcomplete # 产出 bin/ 下的 DISKBOOT.BIN + PS.FIR + zip
```

改了任何用户可见字符串之后，按顺序重跑（详见 AGENTS.md §3）：

```bash
python3 zh/gen_cjk_font.py --preview --charset-out zh/charset.txt  # 1) 重生成两套字库
python3 zh/gen_cjk_font.py --check                                  # 2) 缺字自检，必须两行 OK
python3 zh/check_lng.py                                             # 3) 语言文件自检
bash zh/host_test/run.sh                                            # 4) 渲染层回归（基线 3765/3765）
make PLATFORM=a630 PLATFORMSUB=100c firzipsubcomplete               # 5) 重出发行包
```

`firzipsubcomplete` 会同时产出两个 zip：含 `CHDK/FONTS` 的 **full 包**（唯一交付物）与不含字库的小包
（中文会显示为缺字方框，**不交付**）。

## 验证状态

| 项 | 状态 |
|---|---|
| 交叉编译（GCC 8.3.1，项目自带工具链） | 0 error，38 个模块 |
| 宿主回归 `bash zh/host_test/run.sh` | 3765/3765 PASS |
| 字库 / 语言文件自检 | 均通过（592 码点全覆盖） |
| 固件与模块字节探针 | 命中中文串与两条字库路径串 |
| **A630 真机** | **已开机实测**：用户反馈加载与使用正常（2026-12-12） |
| 其它机型 / `CAM_DRAW_YUV` 后端 | 未验证 |

## 许可与来源

- CHDK 本体：**GPL v2**（见 `COPYING`、`doc/5_gpl.txt`）；上游为官方 SVN
  `https://subversion.assembla.com/svn/chdk/trunk` r6358，本仓库为只读跟随，**不向上游提交**。
- 中文字库由 `zh/gen_cjk_font.py` 用 **Noto Sans CJK SC**（SIL Open Font License 1.1）光栅化生成。
- 本仓库**不含任何 Canon 固件 dump**（`platform/*/sub/*/PRIMARY.BIN` 只是 0 字节占位，已忽略）。
