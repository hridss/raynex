# native-test-s2a_coop_storyspot：B4 共享过场起始矩阵的选用
NATIVE_TEST_OWN += s2a_coop_storyspot
.PHONY: native-test-s2a_coop_storyspot
native-test-s2a_coop_storyspot:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_storyspot runtime/tests/t_s2a_coop_storyspot.c runtime/src/s2a_coop_storyspot.c -lm
	$(BUILD)/tests/t_s2a_coop_storyspot
TEST_TARGETS += native-test-s2a_coop_storyspot
