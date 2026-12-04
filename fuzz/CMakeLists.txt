# Fuzz targets. With Clang they are libFuzzer programs; otherwise a driver
# that mutates the corpus at random runs them:
#   fuzz_reader [-seconds=N] [-seed=N] [corpus files or folders...]
set(REFLECT_JSON_FUZZ_SECONDS 2 CACHE STRING "How long each fuzz test runs under ctest")

function(add_fuzz_target name)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE ${ARGN} reflect_json_warnings)
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(${name} PRIVATE -fsanitize=fuzzer)
    target_link_options(${name} PRIVATE -fsanitize=fuzzer)
    set(time -max_total_time=${REFLECT_JSON_FUZZ_SECONDS})
  else()
    target_sources(${name} PRIVATE driver.cpp)
    set(time -seconds=${REFLECT_JSON_FUZZ_SECONDS})
  endif()
  add_test(NAME ${name} COMMAND ${name} ${time} -seed=1 ${CMAKE_CURRENT_SOURCE_DIR}/corpus)
  # ASan's record of returned stack frames fills up with those that
  # exceptions left, and gets slow.
  set_tests_properties(${name} PROPERTIES LABELS fuzz
    ENVIRONMENT ASAN_OPTIONS=detect_stack_use_after_return=0)
endfunction()

# The tests use one seed, so they do the same each time; without one, the
# driver picks its own.
add_fuzz_target(fuzz_reader reflect_json_core)
add_fuzz_target(fuzz_dom reflect_json_core)
add_fuzz_target(fuzz_json_path reflect_json_core)
add_fuzz_target(fuzz_serializer reflect_json)
