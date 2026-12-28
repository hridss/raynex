# native-test-s2a_pad_probe：面键定位（runtime/include/s2a_pad_probe.h）。被测 s2a_pad_probe.c 调 pad.c 的排列接口，两个源一起链
NATIVE_TEST_OWN += s2a_pad_probe
.PHONY: native-test-s2a_pad_probe
native-test-s2a_pad_probe:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_pad_probe runtime/tests/t_s2a_pad_probe.c \
	  runtime/src/s2a_pad_probe.c runtime/src/pad.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_pad_probe
TEST_TARGETS += native-test-s2a_pad_probe
