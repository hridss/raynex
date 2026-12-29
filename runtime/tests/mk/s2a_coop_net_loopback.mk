# native-test-s2a_coop_net_loopback：N4 本机 UDP 回环（房主开房 + 访客）
NATIVE_TEST_OWN += s2a_coop_net_loopback
.PHONY: native-test-s2a_coop_net_loopback
native-test-s2a_coop_net_loopback:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_net_loopback runtime/tests/t_s2a_coop_net_loopback.c runtime/src/s2a_coop_net.c runtime/src/s2a_coop_proto.c runtime/src/s2a_coop_astree.c runtime/src/s2a_coop_chunk.c runtime/src/s2a_coop_event.c runtime/src/s2a_coop_pvp.c runtime/src/s2a_coop_anim.c runtime/src/s2a_coop_enemy.c runtime/src/s2a_coop_obj.c runtime/src/s2a_coop_party.c runtime/src/s2a_coop_inv.c runtime/src/s2a_coop_worldev.c runtime/src/s2a_coop_progev.c runtime/src/s2a_coop_obj_events.c runtime/src/s2a_coop_misc_events.c runtime/src/s2a_coop_host.c runtime/src/s2a_coop_config.c runtime/src/s2a_coop_sched.c runtime/src/s2a_coop_roster.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_net_loopback
TEST_TARGETS += native-test-s2a_coop_net_loopback
