# native-test-s2a_coop_duel_d4：D4 离线双端演练，链 s2a_coop_duel.c + s2a_coop_duel_proto.c
NATIVE_TEST_OWN += s2a_coop_duel_d4
.PHONY: native-test-s2a_coop_duel_d4
native-test-s2a_coop_duel_d4:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_duel_d4 runtime/tests/t_s2a_coop_duel_d4.c runtime/src/s2a_coop_duel.c runtime/src/s2a_coop_duel_proto.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_duel_d4
TEST_TARGETS += native-test-s2a_coop_duel_d4
