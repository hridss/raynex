# native-test-s2a_coop_mapview：E1 地图队友标识的投影与箭头数学
NATIVE_TEST_OWN += s2a_coop_mapview
.PHONY: native-test-s2a_coop_mapview
native-test-s2a_coop_mapview:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_mapview runtime/tests/t_s2a_coop_mapview.c runtime/src/s2a_coop_mapview.c -lm
	$(BUILD)/tests/t_s2a_coop_mapview
TEST_TARGETS += native-test-s2a_coop_mapview
