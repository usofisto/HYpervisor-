CXX      = g++
AS       = g++
CXXFLAGS = -std=c++20 -Wall -Wextra -Wno-unused-parameter -Wno-unused-variable \
           -m64 -O2 -DSENTINEL_USER_BUILD=1
ASFLAGS  = -c -m64 -masm=intel
LDFLAGS  = -static -lws2_32

BUILD    = build
BIN      = $(BUILD)/bin
OBJDIR   = $(BUILD)/obj

CORE_SRC   = core/status.cpp core/cpuid.cpp
VMX_SRC    = vmx/vmcs.cpp
EPT_SRC    = ept/ept.cpp
VMEXIT_SRC = vmexit/vmexit.cpp
SYSCALL_SRC = syscall/syscall.cpp
SVC_SRC    = service/driver_loader.cpp
ASM_SRC    = vmx/vmx_asm.S

LIB_SRC    = $(CORE_SRC) $(VMX_SRC) $(EPT_SRC) $(VMEXIT_SRC) $(SYSCALL_SRC) $(SVC_SRC)
LIB_OBJ    = $(patsubst %.cpp,$(OBJDIR)/%.o,$(LIB_SRC))
ASM_OBJ    = $(patsubst %.S,$(OBJDIR)/%.o,$(ASM_SRC))

CLI_SRC    = cli/cli.cpp
TEST_SRC   = tests/test_core.cpp

ifeq ($(OS),Windows_NT)
	MKDIR = if not exist "$(subst /,\,$1)" mkdir "$(subst /,\,$1)"
	RM = rmdir /s /q
	LS = dir
else
	MKDIR = mkdir -p "$1"
	RM = rm -rf
	LS = ls -la
endif

.PHONY: all clean test info

all: $(BIN)/sentinel-cli.exe $(BIN)/sentinel-test.exe
	@echo Build complete.
	@$(LS) "$(subst /,\,$(BIN))"

$(BIN)/sentinel-cli.exe: $(OBJDIR)/cli/cli.o $(LIB_OBJ) $(ASM_OBJ) | $(BIN)
	$(CXX) -o $@ $^ $(LDFLAGS)

$(BIN)/sentinel-test.exe: $(OBJDIR)/tests/test_core.o $(LIB_OBJ) $(ASM_OBJ) | $(BIN)
	$(CXX) -o $@ $^ $(LDFLAGS)

$(OBJDIR)/%.o: %.cpp | $(OBJDIR)
	@$(call MKDIR,$(dir $@))
	$(CXX) $(CXXFLAGS) -I. -c -o $@ $<

$(OBJDIR)/%.o: %.S | $(OBJDIR)
	@$(call MKDIR,$(dir $@))
	$(AS) $(ASFLAGS) -o $@ $<

$(BIN):
	@$(call MKDIR,$(BIN))

$(OBJDIR):
	@$(call MKDIR,$(OBJDIR))

test: $(BIN)/sentinel-test.exe
	$(BIN)/sentinel-test.exe

info: $(BIN)/sentinel-cli.exe
	$(BIN)/sentinel-cli.exe info

clean:
	-$(RM) "$(subst /,\,$(BUILD))"
