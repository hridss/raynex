# native-test-s2a_coop_duel_host：D3 房主裁决状态机，链 s2a_coop_duel.c + s2a_coop_duel_proto.c + s2a_coop_duel_host.c
NATIVE_TEST_OWN += s2a_coop_duel_host
.PHONY: native-test-s2a_coop_duel_host
native-test-s2a_coop_duel_host:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_duel_host runtime/tests/t_s2a_coop_duel_host.c runtime/src/s2a_coop_duel_host.c runtime/src/s2a_coop_duel.c runtime/src/s2a_coop_duel_proto.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_duel_host
TEST_TARGETS += native-test-s2a_coop_duel_host
