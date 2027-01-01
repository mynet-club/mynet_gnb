CC ?= cc
CFLAGS ?= -O1 -g -Wall -Wextra -Werror -std=c99 -D_POSIX_C_SOURCE=200809L
GNB_HEADER_FLAGS := -std=c11 -Wno-unused-variable
ifneq (,$(findstring clang,$(shell $(CC) --version 2>/dev/null)))
GNB_HEADER_FLAGS += -Wno-deprecated-non-prototype
endif

PRODUCT_FLAGS := $(GNB_HEADER_FLAGS) -I../mynet/utc -I../mynet/proxy -I../mynet/integration
OUT := ../build/tests
UTC_SRCS := ../mynet/utc/gnb_utc.c ../mynet/utc/gnb_utc_service.c ../mynet/utc/gnb_utc_hub.c ../mynet/utc/gnb_utc_hub_exec.c ../libs/ed25519/sha512.c
UTC_HDRS := ../mynet/integration/gnb_managed_state.h ../mynet/utc/gnb_utc.h ../mynet/utc/gnb_utc_service.h ../mynet/utc/gnb_utc_hub.h ../mynet/utc/gnb_utc_hub_exec.h \
	../src/gnb.h ../src/gnb_index_frame_type.h ../src/gnb_pingpong_frame_type.h \
	../src/gnb_route_frame.h ../src/gnb_uf_node_frame_type.h ../src/gnb_ur1_frame_type.h \
	../libs/ed25519/sha512.h Makefile

ANDROID := ../mynet/platform/android
TESTS := $(OUT)/test_friend_lan $(OUT)/test_lan_path $(OUT)/test_android_wifi_proof $(OUT)/test_proxy_current $(OUT)/test_utc_forwarding $(OUT)/test_frame_valid $(OUT)/test_android_driver $(OUT)/test_extensions $(OUT)/test_android_poll \
	$(OUT)/test_proxy_multi_exit \
	$(OUT)/test_utc_policy \
	$(OUT)/test_utc_runtime \
	$(OUT)/test_utc_service \
	$(OUT)/test_utc_crash \
	$(OUT)/test_utc_hub_contract \
	$(OUT)/test_utc_hub_exec \
	$(OUT)/test_utc_hub_service \
	$(OUT)/test_utc_epoch

.PHONY: check clean

# The utc-v2 contract fixture lives in the UTC repo. A missing fixture used to
# leave the cross-language cases silently unexecuted; resolve the sibling
# workspace by default and fail loudly when it is absent.
HUB_V2_DIR ?= $(abspath $(CURDIR)/../../mynet_utc/tests/fixtures/hub_v2)
export HUB_V2_FIXTURE ?= $(HUB_V2_DIR)/projection.txt
export HUB_V2_NEGATIVES ?= $(HUB_V2_DIR)/negatives.txt

$(OUT):
	@mkdir -p $(OUT)

$(OUT)/test_utc_crash: test_utc_crash.c $(UTC_SRCS) $(UTC_HDRS) | $(OUT)
	$(CC) $(CFLAGS) $(PRODUCT_FLAGS) -DGNB_UTC_TESTING -I../src -I../libs test_utc_crash.c $(UTC_SRCS) -pthread -o $@

$(OUT)/test_utc_hub_contract: test_utc_hub_contract.c ../mynet/utc/gnb_utc_hub.c ../mynet/utc/gnb_utc_hub.h Makefile | $(OUT)
	$(CC) $(CFLAGS) $(PRODUCT_FLAGS) -I../src test_utc_hub_contract.c ../mynet/utc/gnb_utc_hub.c -o $@

$(OUT)/test_utc_%: test_utc_%.c $(UTC_SRCS) $(UTC_HDRS) | $(OUT)
	$(CC) $(CFLAGS) $(PRODUCT_FLAGS) -I../src -I../libs $< $(UTC_SRCS) -pthread -o $@

$(OUT)/test_extensions: test_extensions.c ../mynet/integration/gnb_extensions.c ../mynet/integration/gnb_extensions.h ../mynet/proxy/gnb_proxy.h $(UTC_SRCS) $(UTC_HDRS) | $(OUT)
	$(CC) $(CFLAGS) $(PRODUCT_FLAGS) -DGNB_NO_PROBE -DGNB_ANDROID_BUILD=1 -I../src -I../libs $< ../mynet/integration/gnb_extensions.c $(UTC_SRCS) -pthread -o $@

$(OUT)/test_android_driver: test_android_driver.c $(ANDROID)/gnb_drv_android.c $(ANDROID)/gnb_android.h ../src/gnb.h Makefile | $(OUT)
	$(CC) $(CFLAGS) $(GNB_HEADER_FLAGS) -I../src -I../libs -I$(ANDROID) $< $(ANDROID)/gnb_drv_android.c -o $@

$(OUT)/test_android_poll: test_android_poll.c $(ANDROID)/gnb_android_poll.c $(ANDROID)/gnb_android_poll.h ../src/gnb.h Makefile | $(OUT)
	$(CC) $(CFLAGS) $(GNB_HEADER_FLAGS) -I../src -I../libs -I$(ANDROID) $< $(ANDROID)/gnb_android_poll.c -o $@

$(OUT)/test_frame_valid: test_frame_valid.c ../src/gnb_frame_valid.h ../src/gnb_payload16.h ../src/gnb_def.h ../src/gnb_core_frame_type_defs.h $(wildcard ../src/*frame_type.h) ../src/gnb_route_frame.h Makefile | $(OUT)
	$(CC) $(CFLAGS) $(GNB_HEADER_FLAGS) -I../src $< -o $@

# GCC warns on the existing bounded group-name copy. Keep the warning
# visible on the product object and retain -Werror on the test harness.
ifeq (,$(findstring clang,$(shell $(CC) --version 2>/dev/null)))
$(OUT)/proxy_multi_exit.o: private_proxy_flags := -Wno-error=format-truncation
endif
$(OUT)/proxy_multi_exit.o: ../mynet/proxy/gnb_proxy.c ../mynet/proxy/gnb_gateway_pins.h ../mynet/proxy/gnb_proxy.h ../mynet/integration/gnb_extensions.h ../src/gnb.h Makefile | $(OUT)
	$(CC) $(CFLAGS) $(private_proxy_flags) $(PRODUCT_FLAGS) -I../src -I../libs -c $< -o $@

$(OUT)/test_proxy_multi_exit: test_proxy_multi_exit.c $(OUT)/proxy_multi_exit.o Makefile | $(OUT)
	$(CC) $(CFLAGS) $(PRODUCT_FLAGS) -I../src -I../libs $< $(OUT)/proxy_multi_exit.o -pthread -lm -o $@

ifeq ($(shell uname -s),Linux)
TESTS += $(OUT)/test_lan_openwrt
endif
$(OUT)/test_android_wifi_proof: test_android_wifi_proof.c ../src/gnb_android_wifi_proof.h | $(OUT)
	$(CC) $(CFLAGS) $< -o $@

$(OUT)/test_friend_lan: test_friend_lan.c ../src/gnb_friend_lan.h | $(OUT)
	$(CC) $(CFLAGS) $< -o $@

$(OUT)/test_sg02: test_sg02.c test_proxy_multi_exit.c ../mynet/proxy/gnb_proxy.c ../mynet/proxy/gnb_gateway_pins.h ../mynet/proxy/gnb_proxy.h ../src/gnb.h Makefile | $(OUT)
	$(CC) $(CFLAGS) $(PRODUCT_FLAGS) -DGNB_TEST_SG02 -I../src -I../libs $< ../mynet/proxy/gnb_proxy.c -pthread -lm -o $@

check: $(TESTS)
	sh test_friend_lan_gate.sh
	$(OUT)/test_friend_lan
	$(OUT)/test_android_wifi_proof
	$(OUT)/test_lan_path
ifeq ($(shell uname -s),Linux)
	$(OUT)/test_lan_openwrt
endif
	$(OUT)/test_proxy_current
	$(OUT)/test_utc_forwarding
	$(OUT)/test_frame_valid
	$(OUT)/test_android_driver
	$(OUT)/test_extensions
	$(OUT)/test_android_poll
	$(OUT)/test_proxy_multi_exit
	$(OUT)/test_utc_policy
	$(OUT)/test_utc_runtime
	$(OUT)/test_utc_service
	$(OUT)/test_utc_crash
	$(OUT)/test_utc_hub_contract
	$(OUT)/test_utc_hub_exec
	$(OUT)/test_utc_hub_service
	$(OUT)/test_utc_epoch

clean:
	rm -f $(TESTS) $(OUT)/test_utc_forwarding.o

# Link only the production paths exercised by the loopback fixture.
FORWARD_SRCS := $(addprefix ../src/gnb_,node.c primary_worker.c unified_forwarding.c \
                address.c payload16.c hash32.c alloc.c log.c time.c) ../libs/hash/murmurhash.c
FORWARD_HDRS := $(UTC_HDRS) $(wildcard ../src/*.h ../mynet/integration/*.h ../mynet/proxy/*.h)
FORWARD_FLAGS := $(PRODUCT_FLAGS) -DGNB_NO_PROBE -std=gnu11 -I../src -I../libs -DNO_GZIP=1
ifeq ($(shell uname -s),Darwin)
FORWARD_LD := -Wl,-dead_strip
else
FORWARD_LD := -Wl,--gc-sections
endif

$(OUT)/test_utc_forwarding.o: test_utc_forwarding.c $(FORWARD_HDRS) | $(OUT)
	$(CC) $(filter-out -D_POSIX_C_SOURCE=200809L,$(CFLAGS)) $(FORWARD_FLAGS) -c $< -o $@

$(OUT)/test_utc_forwarding: $(OUT)/test_utc_forwarding.o $(FORWARD_SRCS) $(UTC_SRCS) $(FORWARD_HDRS)
	$(CC) $(filter-out -Werror -Wall -Wextra -D_POSIX_C_SOURCE=200809L,$(CFLAGS)) $(FORWARD_FLAGS) \
		-ffunction-sections -fdata-sections $< $(FORWARD_SRCS) $(UTC_SRCS) -pthread $(FORWARD_LD) -o $@

.PHONY: check-forwarding
check-forwarding: $(OUT)/test_utc_forwarding
	$(OUT)/test_utc_forwarding

# Reuse the historical fixtures against today's Proxy and integration sources.
PROXY_FIXTURE := ../packages/1.6.8-dev/p1-route-proxy/tests
PROXY_CURRENT := $(PROXY_FIXTURE)/test_proxy_conf.c $(PROXY_FIXTURE)/stubs.c \
                 ../mynet/proxy/gnb_proxy.c ../mynet/integration/gnb_extensions.c
$(OUT)/test_proxy_current: $(PROXY_CURRENT) $(FORWARD_HDRS) | $(OUT)
	$(CC) $(filter-out -Werror -Wall -Wextra -D_POSIX_C_SOURCE=200809L,$(CFLAGS)) $(FORWARD_FLAGS) \
		-ffunction-sections -fdata-sections $(PROXY_CURRENT) -pthread $(FORWARD_LD) -o $@

.PHONY: check-extension-matrix
check-extension-matrix:
	sh check_extension_matrix.sh

# Opt-in host checks require the corresponding sibling project and SDK.
.PHONY: check-android-host check-ios-host
check-android-host:
	sh check_android_host.sh

check-ios-host:
	bash check_ios_host.sh

.PHONY: check-proxy
check-proxy: $(OUT)/test_proxy_current $(OUT)/test_proxy_multi_exit
	$(OUT)/test_proxy_current
	$(OUT)/test_proxy_multi_exit

LAN_SRCS := $(addprefix ../src/gnb_,address.c payload16.c hash32.c alloc.c time.c) ../libs/hash/murmurhash.c \
    $(addprefix ../libs/ed25519/,keypair.c fe.c ge.c sc.c sign.c verify.c) $(UTC_SRCS)
ifeq ($(shell uname -s),Darwin)
LAN_FRAMEWORKS := -framework IOKit -framework CoreFoundation
endif
$(OUT)/test_lan_path: test_lan_path.c ../src/gnb_node_worker.c $(FORWARD_HDRS) $(LAN_SRCS) | $(OUT)
	$(CC) $(filter-out -Werror -Wall -Wextra -D_POSIX_C_SOURCE=200809L,$(CFLAGS)) $(FORWARD_FLAGS) \
		-ffunction-sections -fdata-sections $< $(LAN_SRCS) -pthread $(FORWARD_LD) $(LAN_FRAMEWORKS) -o $@

# Exercise the guest bridge with the production probe policy, not GNB_NO_PROBE.
ifeq ($(shell uname -s),Linux)
$(OUT)/test_lan_openwrt: test_lan_path.c ../src/gnb_node_worker.c $(FORWARD_HDRS) $(LAN_SRCS) ../mynet/probe/gnb_probe.c | $(OUT)
	$(CC) $(filter-out -Werror -Wall -Wextra -D_POSIX_C_SOURCE=200809L,$(CFLAGS)) $(filter-out -DGNB_NO_PROBE,$(FORWARD_FLAGS)) -DGNB_OPENWRT_BUILD=1 \
		-ffunction-sections -fdata-sections $< $(LAN_SRCS) ../mynet/probe/gnb_probe.c -pthread $(FORWARD_LD) -o $@
endif
