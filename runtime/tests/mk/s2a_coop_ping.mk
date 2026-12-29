# native-test-s2a_coop_ping：B8 望远镜指点标记表
NATIVE_TEST_OWN += s2a_coop_ping
.PHONY: native-test-s2a_coop_ping
native-test-s2a_coop_ping:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_ping runtime/tests/t_s2a_coop_ping.c runtime/src/s2a_coop_ping.c runtime/src/s2a_coop_progev.c runtime/src/s2a_coop_misc_events.c
	$(BUILD)/tests/t_s2a_coop_ping
TEST_TARGETS += native-test-s2a_coop_ping
