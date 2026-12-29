# Configure
```bash
cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_MAKE_PROGRAM=ninja -G Ninja -B build
cmake -DFS_ORIGINAL_DATA=data_plus -B build
```

# Build
```bash
cmake --build build --target all -j 6
```

# Tests
```bash
cmake -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DCMAKE_MAKE_PROGRAM=ninja -G Ninja -B build-tests
cmake --build build-tests -j 6
cd build-tests && ctest --output-on-failure
```

# Dependencies & headers
System libraries are resolved with CMake `find_package()`, so their headers live
outside the repo. The prefix depends on the package manager:

- MacPorts: `/opt/local`
- Homebrew: `/opt/homebrew`

Get yours with `port prefix` or `brew --prefix` .

Third-party code downloaded by `FetchContent` lives inside the build tree, not
in the repo:

- CLI11 → `build/_deps/cli11-src/include`
- utfcpp → `build/_deps/utf8cpp-src/source`
- CRCpp → `build/_deps/crccpp-src/inc`
- libADLMIDI → `build/_deps/libadl-src/include`
