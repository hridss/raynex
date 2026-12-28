# native-test-s2a_coop_duel_udp_d4：独立决斗 UDP 双端控制帧演练（host/arbiter + RXD1 + UDP）
NATIVE_TEST_OWN += s2a_coop_duel_udp_d4
.PHONY: native-test-s2a_coop_duel_udp_d4
native-test-s2a_coop_duel_udp_d4:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_duel_udp_d4 runtime/tests/t_s2a_coop_duel_udp_d4.c runtime/src/s2a_coop_duel_udp.c runtime/src/s2a_coop_duel_proto.c runtime/src/s2a_coop_duel.c runtime/src/s2a_coop_duel_host.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_duel_udp_d4
TEST_TARGETS += native-test-s2a_coop_duel_udp_d4
