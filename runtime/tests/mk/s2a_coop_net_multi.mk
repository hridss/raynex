# native-test-s2a_coop_net_multi：N4 房主 + 2 访客本机 UDP 回环
NATIVE_TEST_OWN += s2a_coop_net_multi
.PHONY: native-test-s2a_coop_net_multi
native-test-s2a_coop_net_multi:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_net_multi runtime/tests/t_s2a_coop_net_multi.c runtime/src/s2a_coop_net.c runtime/src/s2a_coop_proto.c runtime/src/s2a_coop_astree.c runtime/src/s2a_coop_chunk.c runtime/src/s2a_coop_event.c runtime/src/s2a_coop_pvp.c runtime/src/s2a_coop_anim.c runtime/src/s2a_coop_enemy.c runtime/src/s2a_coop_obj.c runtime/src/s2a_coop_party.c runtime/src/s2a_coop_inv.c runtime/src/s2a_coop_worldev.c runtime/src/s2a_coop_progev.c runtime/src/s2a_coop_obj_events.c runtime/src/s2a_coop_misc_events.c runtime/src/s2a_coop_host.c runtime/src/s2a_coop_config.c runtime/src/s2a_coop_sched.c runtime/src/s2a_coop_roster.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_net_multi
TEST_TARGETS += native-test-s2a_coop_net_multi
