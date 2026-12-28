# native-test-s2a_coop_chunk：SWCK 分片 / 重组单测，链 s2a_coop_proto.c（SipHash / join code）
NATIVE_TEST_OWN += s2a_coop_chunk
.PHONY: native-test-s2a_coop_chunk
native-test-s2a_coop_chunk:
	@mkdir -p $(BUILD)/tests
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_UNIT_TEST -o $(BUILD)/tests/t_s2a_coop_chunk runtime/tests/t_s2a_coop_chunk.c runtime/src/s2a_coop_chunk.c runtime/src/s2a_coop_proto.c $(S2A_HOST_WEAK)
	$(BUILD)/tests/t_s2a_coop_chunk
TEST_TARGETS += native-test-s2a_coop_chunk
