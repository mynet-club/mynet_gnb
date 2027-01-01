# Shared by the desktop and OpenWrt builds. Android reads the same source list.
MYNET_SRCS := $(shell cat mynet/extensions.list)
WITH_PROBE ?= 1
ifeq ($(WITH_PROBE),0)
MYNET_SRCS := $(filter-out mynet/probe/%,$(MYNET_SRCS))
GNB_CFLAGS += -DGNB_NO_PROBE
else ifneq ($(WITH_PROBE),1)
$(error WITH_PROBE must be 0 or 1)
endif
WITH_PROXY ?= 1
WITH_UTC ?= 1
ifeq ($(WITH_PROXY),0)
MYNET_SRCS := $(filter-out mynet/proxy/%,$(MYNET_SRCS))
GNB_CFLAGS += -DGNB_NO_PROXY
else ifneq ($(WITH_PROXY),1)
$(error WITH_PROXY must be 0 or 1)
endif
ifeq ($(WITH_UTC),0)
MYNET_SRCS := $(filter-out mynet/utc/%,$(MYNET_SRCS))
GNB_CFLAGS += -DGNB_NO_UTC
else ifneq ($(WITH_UTC),1)
$(error WITH_UTC must be 0 or 1)
endif
GNB_CORE_OBJS += $(MYNET_SRCS:.c=.o)
GNB_CFLAGS += -I./mynet/integration -I./mynet/utc -I./mynet/proxy

# Keep all users of the core layout in sync on incremental builds.
MYNET_HEADER_USERS := $(wildcard src/*.c src/*/*.c) $(MYNET_SRCS)
# Make does not track changed compiler flags between builds.
MYNET_FEATURES := build/.gnb-features-$(WITH_PROXY)$(WITH_UTC)$(WITH_PROBE)
$(MYNET_FEATURES):
	@mkdir -p build
	@rm -f build/.gnb-features-???
	@touch $@

$(MYNET_HEADER_USERS:.c=.o): $(MYNET_FEATURES) mynet/extensions.list mynet/extensions.mk \
    src/gnb.h src/gnb_worker.h src/gnb_worker_type.h src/gnb_unified_forwarding.h \
    src/gnb_frame_valid.h src/gnb_index_auto.h src/gnb_conf_type.h src/gnb_index_frame_type.h src/gnb_route_frame.h $(wildcard mynet/integration/*.h mynet/utc/*.h mynet/proxy/*.h)
