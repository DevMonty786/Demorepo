# Targets:  make test   - native unit tests of the core (Linux/macOS/MSYS2)
#           make win32  - 32-bit Windows exe (best for Winlator/Wine, runs on 64-bit Windows too)
#           make win64  - 64-bit Windows exe
CORE     = src/xpcore.cpp src/sample.cpp src/colors.cpp
CXXFLAGS = -std=gnu++17 -O2 -Wall -Wextra
WINLIBS  = -lcomctl32 -lcomdlg32 -lgdi32 -luser32 -lshell32
WINLD    = -mwindows -static -static-libgcc -static-libstdc++ -s

test: build/core_test
	./build/core_test
build/core_test: tests/core_test.cpp $(CORE) src/*.hpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) -g -fsanitize=address,undefined -o $@ tests/core_test.cpp $(CORE)

win32: dist/MsstyleEditorXP-x86.exe
win64: dist/MsstyleEditorXP-x64.exe
dist/MsstyleEditorXP-x86.exe: src/main_win.cpp $(CORE) src/*.hpp
	mkdir -p dist
	i686-w64-mingw32-g++ $(CXXFLAGS) -o $@ src/main_win.cpp $(CORE) $(WINLD) $(WINLIBS)
dist/MsstyleEditorXP-x64.exe: src/main_win.cpp $(CORE) src/*.hpp
	mkdir -p dist
	x86_64-w64-mingw32-g++ $(CXXFLAGS) -o $@ src/main_win.cpp $(CORE) $(WINLD) $(WINLIBS)
clean:
	rm -rf build dist
.PHONY: test win32 win64 clean
