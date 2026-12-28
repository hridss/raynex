# native-test-s2a_coop_events_apply：W2/W7 事件汇聚（GONE / 敌人武器 / 倒地），链各纯状态模块
NATIVE_TEST_OWN += s2a_coop_events_apply
.PHONY: native-test-s2a_coop_events_apply
native-test-s2a_coop_events_apply:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_events_apply runtime/tests/t_s2a_coop_events_apply.c runtime/src/s2a_coop_events_apply.c runtime/src/s2a_coop_worldev.c runtime/src/s2a_coop_misc_events.c runtime/src/s2a_coop_revive_state.c runtime/src/s2a_coop_prog_state.c runtime/src/s2a_coop_fx_state.c runtime/src/s2a_coop_inv.c runtime/src/s2a_coop_progev.c runtime/src/s2a_coop_obj_events.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_events_apply
TEST_TARGETS += native-test-s2a_coop_events_apply
