#!/bin/bash
# Maxwell PRMT（字节重排）四个发射入口 R / I / C / RC：严格解释实际发射的 IR，期望按 PTX ISA prmt 表独立算（CPU 检查，不跑 GPU）。
# 门禁覆盖：compat/tree/src/Ryujinx.Graphics.Shader/Instructions/InstEmitBitfield.cs compat/tree/src/Ryujinx.Graphics.Shader/Instructions/InstEmit.cs compat/tree/src/Ryujinx.Graphics.Shader/Decoders/InstDecoders.cs tests/ampere_isa/prmt_ir* tests/maxwell_prmt_ir_test.sh
set -u
H=$(cd "$(dirname "$0")/.." && pwd)
python3 "$H/tests/ampere_isa/prmt_ir_test.py"
