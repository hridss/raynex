# native-test-s2a_coop_event：可靠事件单测，链 s2a_coop_proto.c（SipHash / join code）
NATIVE_TEST_OWN += s2a_coop_event
.PHONY: native-test-s2a_coop_event
native-test-s2a_coop_event:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_event runtime/tests/t_s2a_coop_event.c runtime/src/s2a_coop_event.c runtime/src/s2a_coop_proto.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_event
TEST_TARGETS += native-test-s2a_coop_event
