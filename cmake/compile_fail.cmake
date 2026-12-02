# add_compile_fail_test(<name> <source> <expected_regex>)
#
# Registers a CTest test that compiles <source> and passes only if the compiler
# output matches <expected_regex>. Use it to check that misuse of the library
# is a compile error with a readable message.
#
# The source is built as an object library that is excluded from the normal
# build, so a broken source never breaks `cmake --build`. The test builds that
# one target. CTest ignores the exit code when PASS_REGULAR_EXPRESSION is set,
# so the expected message is what proves the compilation failed.
#
# Optional argument WILL_COMPILE inverts the test: it then passes only if the
# expected message does not appear. The helper's own self-test uses it.
function(add_compile_fail_test name source expected_regex)
  cmake_parse_arguments(PARSE_ARGV 3 arg "WILL_COMPILE" "" "")

  set(target compile_fail_${name})
  add_library(${target} OBJECT EXCLUDE_FROM_ALL ${source})
  target_link_libraries(${target} PRIVATE reflect_json reflect_json_warnings)

  add_test(NAME compile_fail.${name}
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target ${target} --config $<CONFIG>)
  set_tests_properties(compile_fail.${name} PROPERTIES
    PASS_REGULAR_EXPRESSION "${expected_regex}"
    # Builds in the same tree must not run at the same time.
    RESOURCE_LOCK compile_fail_build
    LABELS compile_fail)
  if(arg_WILL_COMPILE)
    set_tests_properties(compile_fail.${name} PROPERTIES WILL_FAIL TRUE)
  endif()
endfunction()
