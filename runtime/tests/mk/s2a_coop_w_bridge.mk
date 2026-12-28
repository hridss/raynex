# native-test-s2a_coop_w_bridge：W 线事件发送/落地桥（链编解码与状态汇聚）
NATIVE_TEST_OWN += s2a_coop_w_bridge
.PHONY: native-test-s2a_coop_w_bridge
native-test-s2a_coop_w_bridge:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_w_bridge runtime/tests/t_s2a_coop_w_bridge.c runtime/src/s2a_coop_w_bridge.c runtime/src/s2a_coop_progev.c runtime/src/s2a_coop_obj_events.c runtime/src/s2a_coop_inv.c runtime/src/s2a_coop_worldev.c runtime/src/s2a_coop_events_apply.c runtime/src/s2a_coop_prog_state.c runtime/src/s2a_coop_fx_state.c runtime/src/s2a_coop_revive_state.c runtime/src/s2a_coop_misc_events.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_w_bridge
TEST_TARGETS += native-test-s2a_coop_w_bridge
