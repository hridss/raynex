# native-test-s2a_coop_leave：B2 跟随对端离开副本的目标点选择
NATIVE_TEST_OWN += s2a_coop_leave
.PHONY: native-test-s2a_coop_leave
native-test-s2a_coop_leave:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_leave runtime/tests/t_s2a_coop_leave.c runtime/src/s2a_coop_leave.c
	$(BUILD)/tests/t_s2a_coop_leave
TEST_TARGETS += native-test-s2a_coop_leave
