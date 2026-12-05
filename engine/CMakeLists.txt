# The Hashigo LPF audio engine. Plain C++17, no JUCE, no plugin code.
# Later plugins can reuse this folder (the ladder, the mixer with its dividers, the VCA, Strike, follower, gate and CV).

add_library(hashigo_engine STATIC
    src/Engine.cpp
    src/Resampling.cpp
)

target_include_directories(hashigo_engine PUBLIC include)
target_compile_features(hashigo_engine PUBLIC cxx_std_17)

if(HASHIGO_BUILD_TESTS)
    add_executable(hashigo_engine_test tests/engine_test.cpp)
    target_link_libraries(hashigo_engine_test PRIVATE hashigo_engine)
    add_test(NAME engine COMMAND hashigo_engine_test)
endif()
