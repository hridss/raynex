#!/bin/bash
# 每 draw 指令数检查判定（tools/perf_draw_judge.py）合成 runs.tsv 单测：绿 / 红 / 省 / A/A 作废 / 边界 / 多份录像取最坏 / 读数不全
# 门禁覆盖：tools/perf_draw_judge.py tools/perf_draw_check.sh
set -u; H=$(cd "$(dirname "$0")/.." && pwd)
exec "${S2A_PY:-$HOME/.raynex/venv/bin/python3}" "$H/tests/perf_draw_judge_test.py"
