# native-test-s2a_coop_enemyscale：B6 敌人生命加成（人数百分比与已受伤换算）
NATIVE_TEST_OWN += s2a_coop_enemyscale
.PHONY: native-test-s2a_coop_enemyscale
native-test-s2a_coop_enemyscale:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_enemyscale runtime/tests/t_s2a_coop_enemyscale.c runtime/src/s2a_coop_enemyscale.c
	$(BUILD)/tests/t_s2a_coop_enemyscale
TEST_TARGETS += native-test-s2a_coop_enemyscale
