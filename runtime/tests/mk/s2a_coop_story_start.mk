# native-test-s2a_coop_story_start：W6 过场请求排布（参考 event_start_args 字段）
NATIVE_TEST_OWN += s2a_coop_story_start
.PHONY: native-test-s2a_coop_story_start
native-test-s2a_coop_story_start:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_story_start runtime/tests/t_s2a_coop_story_start.c runtime/src/s2a_coop_story_start.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_story_start
TEST_TARGETS += native-test-s2a_coop_story_start
