# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
# 内存数据报夹具直接包含 s2a_coop_net.c，其他组件与 UDP 回环测试相同。
COOP_NET_FIXTURES := s2a_coop_net_room s2a_coop_net_roster s2a_coop_net_astree s2a_coop_net_enemy
NATIVE_TEST_OWN += $(COOP_NET_FIXTURES)
.PHONY: $(addprefix native-test-,$(COOP_NET_FIXTURES))
$(addprefix native-test-,$(COOP_NET_FIXTURES)): native-test-%:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_$* runtime/tests/t_$*.c \
	    $(addprefix runtime/src/s2a_coop_,$(addsuffix .c,proto astree chunk event pvp anim enemy obj party \
	        inv worldev progev obj_events misc_events host config sched roster)) $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_$*
TEST_TARGETS += $(addprefix native-test-,$(COOP_NET_FIXTURES))
