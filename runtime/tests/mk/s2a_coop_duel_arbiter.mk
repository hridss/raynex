# native-test-s2a_coop_duel_arbiter：D3 房主姿态裁决，链 duel_host/duel/duel_proto/pvp/anim
NATIVE_TEST_OWN += s2a_coop_duel_arbiter
.PHONY: native-test-s2a_coop_duel_arbiter
native-test-s2a_coop_duel_arbiter:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_duel_arbiter runtime/tests/t_s2a_coop_duel_arbiter.c runtime/src/s2a_coop_duel_arbiter.c runtime/src/s2a_coop_duel_host.c runtime/src/s2a_coop_duel.c runtime/src/s2a_coop_duel_proto.c runtime/src/s2a_coop_pvp.c runtime/src/s2a_coop_anim.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_duel_arbiter
TEST_TARGETS += native-test-s2a_coop_duel_arbiter
