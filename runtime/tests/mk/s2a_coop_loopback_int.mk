# native-test-s2a_coop_loopback_int：W 线事件发送→线格式→接收→apply→落地读取 + F4 路由/幂等/代次 集成回环
NATIVE_TEST_OWN += s2a_coop_loopback_int
.PHONY: native-test-s2a_coop_loopback_int
native-test-s2a_coop_loopback_int:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_loopback_int runtime/tests/t_s2a_coop_loopback_int.c runtime/src/s2a_coop_net.c runtime/src/s2a_coop_proto.c runtime/src/s2a_coop_astree.c runtime/src/s2a_coop_chunk.c runtime/src/s2a_coop_event.c runtime/src/s2a_coop_pvp.c runtime/src/s2a_coop_anim.c runtime/src/s2a_coop_enemy.c runtime/src/s2a_coop_obj.c runtime/src/s2a_coop_party.c runtime/src/s2a_coop_inv.c runtime/src/s2a_coop_worldev.c runtime/src/s2a_coop_progev.c runtime/src/s2a_coop_obj_events.c runtime/src/s2a_coop_misc_events.c runtime/src/s2a_coop_host.c runtime/src/s2a_coop_config.c runtime/src/s2a_coop_sched.c runtime/src/s2a_coop_w_bridge.c runtime/src/s2a_coop_events_apply.c runtime/src/s2a_coop_prog_state.c runtime/src/s2a_coop_fx_state.c runtime/src/s2a_coop_revive_state.c runtime/src/s2a_coop_roster.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_loopback_int
TEST_TARGETS += native-test-s2a_coop_loopback_int
