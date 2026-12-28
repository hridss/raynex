# native-test-s2a_coop_astree：动作树单测，还要链 s2a_coop_proto.c（SipHash / join code）
NATIVE_TEST_OWN += s2a_coop_astree
.PHONY: native-test-s2a_coop_astree
native-test-s2a_coop_astree:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_astree runtime/tests/t_s2a_coop_astree.c runtime/src/s2a_coop_astree.c runtime/src/s2a_coop_proto.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_astree
TEST_TARGETS += native-test-s2a_coop_astree
