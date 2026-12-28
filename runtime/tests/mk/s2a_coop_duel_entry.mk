# native-test-s2a_coop_duel_entry：D4 决斗会话入口（RXD1 独立 UDP + 规则/裁决/界面状态 + SW129 隔离）
NATIVE_TEST_OWN += s2a_coop_duel_entry
.PHONY: native-test-s2a_coop_duel_entry
native-test-s2a_coop_duel_entry:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_duel_entry runtime/tests/t_s2a_coop_duel_entry.c runtime/src/s2a_coop_duel_entry.c runtime/src/s2a_coop_duel.c runtime/src/s2a_coop_duel_host.c runtime/src/s2a_coop_duel_arbiter.c runtime/src/s2a_coop_duel_ui.c runtime/src/s2a_coop_duel_udp.c runtime/src/s2a_coop_duel_proto.c runtime/src/s2a_coop_pvp.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_duel_entry
TEST_TARGETS += native-test-s2a_coop_duel_entry
