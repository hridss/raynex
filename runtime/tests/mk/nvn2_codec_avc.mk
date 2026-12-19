# native-test-nvn2_codec_avc：nvn2_codec.c 的安卓档在苹果宿主上跑同一份 t_nvn2_codec.c（-DS2A_CV_NO_VT：不用 VideoToolbox，H.264 走 libavc 垫片 android/codecs/s2a_avc.c，
#   与安卓 libs2a_avc.a 同一份源码；VP9 / VP8 走真 libvpx，同安卓）。VideoToolbox 专属小节（H.264 编码、AV1 硬解、VP9 系统后端）按宏 / 探测跳过，
#   其余小节（H.264 两帧红、参数集在初始化里、逐帧对拍 FFmpeg 参考）原样核安卓路径。
# libavc 源码包按 android/codecs/build.sh 的固定内容 SHA 取本机缓存 ${S2A_BUILD_CACHE:-~/.cache/raynex-build}/codecs/sources/<sha>.tar.gz（门禁不联网），
#   先按 avc_source.py 核内容 SHA；宿主静态库按 SHA 缓存在 $(BUILD)/avc-host-<sha>。没有源码包直接红（rc≠0）：跳过会让安卓 H.264 路径绿着失效。
#   门禁机不设 S2A_BUILD_CACHE，默认路径 ~/.cache/raynex-build/codecs/sources/ 下已有这个包（与共享构建缓存同一根）
NATIVE_TEST_OWN += nvn2_codec_avc
ifeq ($(S2A_UNAME),Darwin)
.PHONY: native-test-nvn2_codec_avc
native-test-nvn2_codec_avc:
	@mkdir -p $(BUILD)/tests
	sha=$$(sed -n 's/^avc_content_sha=//p' android/codecs/build.sh) && arc="$${S2A_BUILD_CACHE:-$$HOME/.cache/raynex-build}/codecs/sources/$$sha.tar.gz" && \
	if [ ! -f "$$arc" ]; then echo "🔴 native-test-nvn2_codec_avc：本机没有 libavc 源码包 $$arc（先跑 android/codecs/build.sh --prepare-sources 预置，或设 S2A_BUILD_CACHE 指到有它的缓存）" >&2; exit 1; fi && \
	avc=$(abspath $(BUILD))/avc-host-$$sha && \
	if [ ! -f "$$avc/build/libavcdec.a" ]; then \
	  rm -rf "$$avc.tmp" && mkdir -p "$$avc.tmp/source" && \
	  python3 -c 'import importlib.util,sys; s=importlib.util.spec_from_file_location("a","android/codecs/avc_source.py"); m=importlib.util.module_from_spec(s); s.loader.exec_module(m); m.verify(sys.argv[1],sys.argv[2])' "$$arc" "$$sha" && \
	  tar -xzf "$$arc" -C "$$avc.tmp/source" && \
	  cmake -S "$$avc.tmp/source" -B "$$avc.tmp/build" -DSYSTEM_NAME=Darwin -DSYSTEM_PROCESSOR=arm64 -DENABLE_TESTS=OFF -DENABLE_MVC=OFF -DENABLE_SVC=OFF -DCMAKE_BUILD_TYPE=Release >/dev/null && \
	  cmake --build "$$avc.tmp/build" --target libavcdec --parallel 4 >/dev/null && \
	  rm -rf "$$avc" && mv "$$avc.tmp" "$$avc"; \
	fi && [ -f "$$avc/build/libavcdec.a" ] && \
	vpxlib=$$(bash services/vpx/build.sh osx-arm64 | tail -1) && [ -f "$$vpxlib" ] && \
	$(CC) $(CFLAGS) $(NATIVE_INC) -DS2A_CV_NO_VT -fobjc-arc -Igraphics/nvn/gfx/nvn -Igraphics/nvn/gfx/nvn/include -Igraphics/nvn/host -I"$$avc/source/common" -I"$$avc/source/decoder" -o $(BUILD)/tests/t_nvn2_codec_avc \
	  graphics/nvn/tests/t_nvn2_codec.c graphics/nvn/gfx/nvn/nvn2_codec.c graphics/nvn/gfx/nvn/nvn2_vi.c graphics/nvn/gfx/nvn/nvn2.c graphics/nvn/gfx/tex/nvn_deswizzle.c graphics/nvn/gfx/nvn/nvn_tex.c \
	  android/codecs/s2a_avc.c "$$avc/build/libavcdec.a" "$$vpxlib" $(call S2A_WEAK_U,nvntest) \
	  -framework VideoToolbox -framework CoreMedia -framework CoreVideo -framework CoreFoundation && \
	timeout 60 $(BUILD)/tests/t_nvn2_codec_avc
TEST_TARGETS += native-test-nvn2_codec_avc
endif
