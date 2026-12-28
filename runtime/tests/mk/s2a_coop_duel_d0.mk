# native-test-s2a_coop_duel_d0：D0 离线回放夹具，链 s2a_coop_pvp.c（F2 线段距离）与 s2a_coop_anim.c
NATIVE_TEST_OWN += s2a_coop_duel_d0
.PHONY: native-test-s2a_coop_duel_d0
native-test-s2a_coop_duel_d0:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_duel_d0 runtime/tests/t_s2a_coop_duel_d0.c runtime/src/s2a_coop_pvp.c runtime/src/s2a_coop_anim.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_duel_d0
TEST_TARGETS += native-test-s2a_coop_duel_d0
