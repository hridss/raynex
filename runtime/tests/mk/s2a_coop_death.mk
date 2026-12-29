# native-test-s2a_coop_death：B7 倒地 / 复活发送时机
NATIVE_TEST_OWN += s2a_coop_death
.PHONY: native-test-s2a_coop_death
native-test-s2a_coop_death:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_death runtime/tests/t_s2a_coop_death.c runtime/src/s2a_coop_death.c
	$(BUILD)/tests/t_s2a_coop_death
TEST_TARGETS += native-test-s2a_coop_death
