#!/bin/bash
#-------------------------------------------------------------------
# 宿主侧渲染层回归测试
#
# 编译 lib/font/cjk_font.c（用 zh/host_test/cjk_host_shim.h 顶替 CHDK 头文件）
# 加测试用例，覆盖：UTF-8 解码 / 文本单位与截断 / CJK1 加载与头部校验 /
# 码点二分查表 / 最近邻缩放与位序 / 真实字库与字符集闭环。
#
# 用法: bash zh/host_test/run.sh
#-------------------------------------------------------------------
set -u

cd "$(dirname "$0")/../.." || exit 1
ROOT=$PWD
CC=${CC:-gcc}
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT

if ! $CC -O2 -Wall -Wextra -DCJK_FONT_HOST_TEST -Izh/host_test -Iinclude \
        -o "$OUT/test_cjk" zh/host_test/test_cjk.c lib/font/cjk_font.c; then
    echo "编译失败"
    exit 1
fi

"$OUT/test_cjk" "$ROOT"
rc=$?

if [ $rc -eq 0 ]; then
    echo "RESULT: PASS"
else
    echo "RESULT: FAIL"
fi
exit $rc
