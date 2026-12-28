# native-test-s2a_coop_duel_udp：独立决斗 RXD1 的 UDP 承载回环，链编解码（不连 SW129）
NATIVE_TEST_OWN += s2a_coop_duel_udp
.PHONY: native-test-s2a_coop_duel_udp
native-test-s2a_coop_duel_udp:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_duel_udp runtime/tests/t_s2a_coop_duel_udp.c runtime/src/s2a_coop_duel_udp.c runtime/src/s2a_coop_duel_proto.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_duel_udp
TEST_TARGETS += native-test-s2a_coop_duel_udp
