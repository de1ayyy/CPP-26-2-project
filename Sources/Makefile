# 터독터독(ter.doc) 빌드 파일
#
#   make        프로그램과 테스트를 빌드함
#   make test   테스트를 실행함
#   make asan   AddressSanitizer로 메모리 오류를 검사하며 테스트를 실행함
#   make odr    같은 이름을 파일마다 다르게 정의했는지(ODR 위반) 검사함 (GCC)
#   make clean  빌드 결과를 지움
#
# 빌드 결과는 build/ 폴더에 생기며 git에 올리지 않음.

CXXFLAGS ?= -O2
CXXFLAGS += -std=c++17 -Wall -Wextra -Wpedantic
CPPFLAGS += -Isrc

BUILD := build
ifeq ($(OS),Windows_NT)
  EXE := .exe
  LDFLAGS += -static -s  # 표준 라이브러리를 함께 넣고, 디버그 기호는 빼서 크기를 줄임
  LDLIBS += -lshell32  # 한글 실행 인자를 UTF-16으로 읽는 CommandLineToArgvW
endif

APP_SRCS := $(wildcard src/*.cpp src/*/*.cpp)
LIB_SRCS := $(filter-out src/main.cpp,$(APP_SRCS))
TEST_SRCS := $(wildcard tests/*.cpp)
HEADERS := $(wildcard src/*/*.h tests/*.h)

APP := $(BUILD)/terdoc$(EXE)
TESTS := $(BUILD)/terdoc_tests$(EXE)
ASAN_TESTS := $(BUILD)/terdoc_tests_asan$(EXE)

.PHONY: all test asan odr clean

# 시작 파일(main.cpp)이 생기기 전에는 테스트만 빌드함
all: $(if $(wildcard src/main.cpp),$(APP)) $(TESTS)

$(APP): $(APP_SRCS) $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(APP_SRCS) -o $@ $(LDFLAGS) $(LDLIBS)

$(TESTS): $(LIB_SRCS) $(TEST_SRCS) $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LIB_SRCS) $(TEST_SRCS) -o $@ $(LDFLAGS)

test: $(TESTS)
	./$(TESTS)

asan: | $(BUILD)
	$(CXX) $(CPPFLAGS) -std=c++17 -Wall -Wextra -Wpedantic -g -O1 -fno-omit-frame-pointer \
	  -fsanitize=address,undefined $(LIB_SRCS) $(TEST_SRCS) -o $(ASAN_TESTS)
	./$(ASAN_TESTS)

# 링크 시간 최적화(-flto)를 켜면 GCC가 모든 파일의 정의를 한꺼번에 보고, 같은
# 이름의 타입이 다르게 정의되어 있으면 알려 줌(-Wodr). 그 경고를 오류로 함
odr: | $(BUILD)
	$(CXX) $(CPPFLAGS) -std=c++17 -O1 -flto -Werror=odr $(LIB_SRCS) $(TEST_SRCS) \
	  -o $(BUILD)/terdoc_odr$(EXE) $(LDFLAGS)

$(BUILD):
	mkdir -p $(BUILD)

clean:
	rm -rf $(BUILD)
