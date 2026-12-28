# native-test-s2a_coop_fauna：SWCF 小型动物快照，链物种表
NATIVE_TEST_OWN += s2a_coop_fauna
.PHONY: native-test-s2a_coop_fauna
native-test-s2a_coop_fauna:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_fauna runtime/tests/t_s2a_coop_fauna.c runtime/src/s2a_coop_fauna.c runtime/src/s2a_coop_misc_events.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_fauna
TEST_TARGETS += native-test-s2a_coop_fauna
