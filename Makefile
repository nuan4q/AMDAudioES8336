DEVELOPER_DIR ?= /Applications/Xcode.app/Contents/Developer
SDK           := $(shell DEVELOPER_DIR=$(DEVELOPER_DIR) xcrun --show-sdk-path)
CXX           := $(shell DEVELOPER_DIR=$(DEVELOPER_DIR) xcrun --find clang++)
KMOD_CC       := $(shell DEVELOPER_DIR=$(DEVELOPER_DIR) xcrun --find clang)

KEXT_NAME     := AMDAudioES8336
BUNDLE_ID     := com.david.AMDAudioES8336
VERSION       := 2.1.2

BUILD_DIR     := build
OBJ_DIR       := $(BUILD_DIR)/obj
KEXT_DIR      := $(BUILD_DIR)/$(KEXT_NAME).kext
KEXT_BIN      := $(KEXT_DIR)/Contents/MacOS/$(KEXT_NAME)

SRCS := \
	src/DWI2CController.cpp \
	src/AMDGpioController.cpp \
	src/ES8336Codec.cpp \
	src/AMDMicEngine.cpp \
	src/AMDSpeakerEngine.cpp \
	src/AMDAudioDevice.cpp

OBJS := $(patsubst src/%.cpp,$(OBJ_DIR)/%.o,$(SRCS))
KMOD_INFO_C := $(OBJ_DIR)/kmod_info.c
KMOD_INFO_O := $(OBJ_DIR)/kmod_info.o

COMMON_FLAGS := \
	-arch x86_64 \
	-mmacosx-version-min=12.6 \
	-isysroot $(SDK) \
	-I$(SDK)/System/Library/Frameworks/Kernel.framework/Headers \
	-I$(SDK)/System/Library/Frameworks/Kernel.framework/PrivateHeaders \
	-IMacKernelSDK/Headers \
	-DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT \
	-mkernel -fno-builtin -fno-common \
	-O2 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations -Wno-inconsistent-missing-override

CXXFLAGS := $(COMMON_FLAGS) -fapple-kext -std=c++17 -fno-rtti -fno-exceptions
CFLAGS   := $(COMMON_FLAGS)

LDFLAGS := \
	-arch x86_64 \
	-mmacosx-version-min=12.6 \
	-isysroot $(SDK) \
	-Xlinker -kext \
	-nostdlib \
	-lkmodc++ -lkmod -lcc_kext

.PHONY: all clean verify

all: $(KEXT_BIN)

$(OBJ_DIR):
	@mkdir -p $(OBJ_DIR)

$(OBJ_DIR)/%.o: src/%.cpp | $(OBJ_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(KMOD_INFO_C): | $(OBJ_DIR)
	@printf '%s\n' \
		'#include <mach/mach_types.h>' \
		'extern kern_return_t _start(kmod_info_t *ki, void *data);' \
		'extern kern_return_t _stop(kmod_info_t *ki, void *data);' \
		'__private_extern__ kern_return_t (*_realmain)(kmod_info_t *, void *) = 0;' \
		'__private_extern__ kern_return_t (*_antimain)(kmod_info_t *, void *) = 0;' \
		'__attribute__((visibility("default"))) kmod_info_t kmod_info = {' \
		'  0, KMOD_INFO_VERSION, (uint32_t)-1, "$(BUNDLE_ID)", "$(VERSION)", -1, 0, 0, 0, 0, _start, _stop' \
		'};' \
		'__private_extern__ int _kext_apple_cc = __APPLE_CC__;' > $@

$(KMOD_INFO_O): $(KMOD_INFO_C)
	$(KMOD_CC) $(CFLAGS) -c $< -o $@

$(KEXT_BIN): $(OBJS) $(KMOD_INFO_O) src/Info.plist
	@mkdir -p $(KEXT_DIR)/Contents/MacOS
	$(CXX) $(LDFLAGS) $(OBJS) $(KMOD_INFO_O) -o $(KEXT_BIN)
	@cp src/Info.plist $(KEXT_DIR)/Contents/Info.plist
	@plutil -lint $(KEXT_DIR)/Contents/Info.plist
	@codesign --force --deep --sign - $(KEXT_DIR)
	@codesign --verify --deep --strict $(KEXT_DIR)
	@echo "=== Built & signed $(KEXT_DIR) ==="

verify: $(KEXT_BIN)
	@file $(KEXT_BIN)
	@plutil -lint $(KEXT_DIR)/Contents/Info.plist
	@codesign --verify --deep --strict $(KEXT_DIR)
	@kmutil inspect --bundle-path $(KEXT_DIR) 2>&1 || true

clean:
	@rm -rf $(BUILD_DIR)
