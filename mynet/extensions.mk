# Shared by the desktop and OpenWrt builds. Android reads the same source list.
MYNET_SRCS := $(shell cat mynet/extensions.list)
GNB_CORE_OBJS += $(MYNET_SRCS:.c=.o)
GNB_CFLAGS += -I./mynet/integration -I./mynet/utc -I./mynet/proxy

# Keep all users of the core layout in sync on incremental builds.
MYNET_HEADER_USERS := $(wildcard src/*.c src/*/*.c) $(MYNET_SRCS)
$(MYNET_HEADER_USERS:.c=.o): mynet/extensions.list mynet/extensions.mk \
    src/gnb.h src/gnb_worker.h src/gnb_worker_type.h src/gnb_unified_forwarding.h \
    src/gnb_frame_valid.h src/gnb_index_frame_type.h src/gnb_route_frame.h $(wildcard mynet/integration/*.h mynet/utc/*.h mynet/proxy/*.h)
