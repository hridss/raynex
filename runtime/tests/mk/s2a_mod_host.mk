# native-test-s2a_mod_host：B1 合成模块装载/卸载/重装/零回调验收（链合成夹具与宿主装载器）
NATIVE_TEST_OWN += s2a_mod_host
.PHONY: native-test-s2a_mod_host
native-test-s2a_mod_host:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -Iruntime/src -Imods/botw_coop/fixtures -o $(BUILD)/tests/t_s2a_mod_host runtime/tests/t_s2a_mod_host.c runtime/src/s2a_mod_host.c mods/botw_coop/fixtures/synthetic_mod.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_mod_host
TEST_TARGETS += native-test-s2a_mod_host
