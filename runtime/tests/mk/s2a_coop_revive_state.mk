# native-test-s2a_coop_revive_state：倒地/复活状态，链 REVIVE 事件编解码
NATIVE_TEST_OWN += s2a_coop_revive_state
.PHONY: native-test-s2a_coop_revive_state
native-test-s2a_coop_revive_state:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_revive_state runtime/tests/t_s2a_coop_revive_state.c runtime/src/s2a_coop_revive_state.c runtime/src/s2a_coop_misc_events.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_revive_state
TEST_TARGETS += native-test-s2a_coop_revive_state
