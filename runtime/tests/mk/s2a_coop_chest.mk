# native-test-s2a_coop_chest：B3 对端开箱失败关箱的落地判定
NATIVE_TEST_OWN += s2a_coop_chest
.PHONY: native-test-s2a_coop_chest
native-test-s2a_coop_chest:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_chest runtime/tests/t_s2a_coop_chest.c runtime/src/s2a_coop_chest.c
	$(BUILD)/tests/t_s2a_coop_chest
TEST_TARGETS += native-test-s2a_coop_chest
