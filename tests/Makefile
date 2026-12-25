CC ?= cc
CFLAGS ?= -O1 -g -Wall -Wextra -Werror -std=c99 -D_POSIX_C_SOURCE=200809L
GNB_HEADER_FLAGS := -std=c11 -Wno-unused-variable
ifneq (,$(findstring clang,$(shell $(CC) --version 2>/dev/null)))
GNB_HEADER_FLAGS += -Wno-deprecated-non-prototype
endif

PRODUCT_FLAGS := $(GNB_HEADER_FLAGS) -I../mynet/utc -I../mynet/proxy -I../mynet/integration
OUT := ../build/tests
UTC_SRCS := ../mynet/utc/gnb_utc.c ../mynet/utc/gnb_utc_service.c ../mynet/utc/gnb_utc_hub.c ../mynet/utc/gnb_utc_hub_exec.c ../libs/ed25519/sha512.c
UTC_HDRS := ../mynet/utc/gnb_utc.h ../mynet/utc/gnb_utc_service.h ../mynet/utc/gnb_utc_hub.h ../mynet/utc/gnb_utc_hub_exec.h \
	../src/gnb.h ../src/gnb_index_frame_type.h ../src/gnb_pingpong_frame_type.h \
	../src/gnb_route_frame.h ../src/gnb_uf_node_frame_type.h ../src/gnb_ur1_frame_type.h \
	../libs/ed25519/sha512.h Makefile

ANDROID := ../mynet/platform/android
TESTS := $(OUT)/test_frame_valid $(OUT)/test_android_driver $(OUT)/test_extensions $(OUT)/test_android_poll \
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
	$(CC) $(CFLAGS) $(PRODUCT_FLAGS) -DGNB_ANDROID_BUILD=1 -I../src -I../libs $< ../mynet/integration/gnb_extensions.c $(UTC_SRCS) -pthread -o $@

$(OUT)/test_android_driver: test_android_driver.c $(ANDROID)/gnb_drv_android.c $(ANDROID)/gnb_android.h ../src/gnb.h Makefile | $(OUT)
	$(CC) $(CFLAGS) $(GNB_HEADER_FLAGS) -I../src -I../libs -I$(ANDROID) $< $(ANDROID)/gnb_drv_android.c -o $@

$(OUT)/test_android_poll: test_android_poll.c $(ANDROID)/gnb_android_poll.c $(ANDROID)/gnb_android_poll.h ../src/gnb.h Makefile | $(OUT)
	$(CC) $(CFLAGS) $(GNB_HEADER_FLAGS) -I../src -I../libs -I$(ANDROID) $< $(ANDROID)/gnb_android_poll.c -o $@

$(OUT)/test_frame_valid: test_frame_valid.c ../src/gnb_frame_valid.h ../src/gnb_payload16.h ../src/gnb_def.h ../src/gnb_core_frame_type_defs.h $(wildcard ../src/*frame_type.h) ../src/gnb_route_frame.h Makefile | $(OUT)
	$(CC) $(CFLAGS) $(GNB_HEADER_FLAGS) -I../src $< -o $@

check: $(TESTS)
	$(OUT)/test_frame_valid
	$(OUT)/test_android_driver
	$(OUT)/test_extensions
	$(OUT)/test_android_poll
	$(OUT)/test_utc_policy
	$(OUT)/test_utc_runtime
	$(OUT)/test_utc_service
	$(OUT)/test_utc_crash
	$(OUT)/test_utc_hub_contract
	$(OUT)/test_utc_hub_exec
	$(OUT)/test_utc_hub_service
	$(OUT)/test_utc_epoch

clean:
	rm -f $(TESTS)
