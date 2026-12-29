#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
# 门禁路由：mods/botw_coop/ runtime/src/s2a_coop_* runtime/src/s2a_mod_*
set -eu
bash mods/botw_coop/tests/sites_verify_test.sh
echo "Mac 联机插件装载与玩法回归期望全部通过 → 全部通过"
