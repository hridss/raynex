# native-test-s2a_coop_duel_ui：D4 决斗界面状态文本（链决斗规则）
NATIVE_TEST_OWN += s2a_coop_duel_ui
.PHONY: native-test-s2a_coop_duel_ui
native-test-s2a_coop_duel_ui:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_duel_ui runtime/tests/t_s2a_coop_duel_ui.c runtime/src/s2a_coop_duel_ui.c runtime/src/s2a_coop_duel.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_duel_ui
TEST_TARGETS += native-test-s2a_coop_duel_ui
