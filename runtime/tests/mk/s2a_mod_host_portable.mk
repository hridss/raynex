# native-test-s2a_mod_host_portable：D1 非 Apple 装载分支（空实现）可编译可跑
NATIVE_TEST_OWN += s2a_mod_host_portable
.PHONY: native-test-s2a_mod_host_portable
native-test-s2a_mod_host_portable:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -DS2A_MOD_HOST_HAVE_DLOPEN=0 -DS2A_MOD_LIB_SUFFIX='".so"' -o $(BUILD)/tests/t_s2a_mod_host_portable runtime/tests/t_s2a_mod_host_portable.c runtime/src/s2a_mod_host.c
	$(BUILD)/tests/t_s2a_mod_host_portable
TEST_TARGETS += native-test-s2a_mod_host_portable
