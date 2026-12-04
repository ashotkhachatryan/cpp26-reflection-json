add_executable(reflect_json_tests
  regression_test.cpp
  smoke_test.cpp
  core/big_integer_test.cpp
  core/date_format_test.cpp
  core/date_time_test.cpp
  core/decimal_test.cpp
  core/exact_numbers_test.cpp
  core/exceptions_test.cpp
  core/json_position_test.cpp
  core/json_reader_skip_test.cpp
  core/json_reader_test.cpp
  core/json_round_trip_test.cpp
  core/json_text_reader_test.cpp
  core/json_text_reader_errors_test.cpp
  core/json_text_reader_lenient_test.cpp
  core/json_text_reader_lines_test.cpp
  core/json_text_reader_numbers_test.cpp
  core/json_text_reader_read_as_test.cpp
  core/json_text_reader_stream_test.cpp
  core/json_test_suite_test.cpp
  core/json_text_reader_strings_test.cpp
  core/json_text_reader_utf8_test.cpp
  core/json_text_writer_numbers_test.cpp
  core/json_text_writer_strings_test.cpp
  core/json_text_writer_test.cpp
  core/json_token_test.cpp
  core/json_writer_test.cpp
  dom/json_path_query_test.cpp
  dom/json_path_test.cpp
  dom/jtoken_test.cpp
  dom/jconstructor_test.cpp
  dom/jtoken_merge_test.cpp
  dom/jtoken_reader_test.cpp
  dom/jtoken_value_test.cpp
  dom/jtoken_navigation_test.cpp
  dom/jtoken_ownership_test.cpp
  dom/jtoken_change_test.cpp
  dom/jtoken_compare_test.cpp
  dom/jtoken_parse_test.cpp
  dom/jtoken_write_test.cpp
  dom/jtoken_writer_test.cpp
  converters/string_enum_converter_test.cpp
  serialization/annotations_test.cpp
  serialization/accessors_test.cpp
  serialization/callbacks_test.cpp
  serialization/conditional_test.cpp
  serialization/constructor_test.cpp
  serialization/date_converters_test.cpp
  serialization/date_parse_test.cpp
  serialization/date_settings_test.cpp
  serialization/date_test.cpp
  serialization/decimal_test.cpp
  serialization/dom_test.cpp
  serialization/extension_data_test.cpp
  serialization/polymorphism_test.cpp
  serialization/read_errors_test.cpp
  serialization/reference_loop_test.cpp
  serialization/strict_mode_test.cpp
  serialization/contract_test.cpp
  serialization/converter_test.cpp
  serialization/default_value_handling_test.cpp
  serialization/deserialize_collections_test.cpp
  serialization/deserialize_test.cpp
  serialization/enum_test.cpp
  serialization/factory_test.cpp
  serialization/member_selection_test.cpp
  serialization/naming_strategy_test.cpp
  serialization/null_value_handling_test.cpp
  serialization/populate_test.cpp
  serialization/required_test.cpp
  serialization/runtime_contract_test.cpp
  serialization/runtime_converter_test.cpp
  serialization/serialization_errors_test.cpp
  serialization/settings_test.cpp
  serialization/serialize_test.cpp
  serialization/time_text_test.cpp
  serialization/type_category_test.cpp
  serialization/variant_test.cpp
  serialization/contract_resolver_test.cpp
  serialization/references_test.cpp
  serialization/type_name_test.cpp
  serialization/type_registry_test.cpp
  serialization/write_errors_test.cpp
  types/types_test.cpp)
target_link_libraries(reflect_json_tests PRIVATE
  reflect_json::reflect_json reflect_json_warnings Catch2::Catch2WithMain)
target_compile_definitions(reflect_json_tests PRIVATE
  REFLECT_JSON_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")

include(Catch)
catch_discover_tests(reflect_json_tests)

include(compile_fail)
add_compile_fail_test(static_assert_message compile_fail/static_assert_message.cpp
  "reflect_json compile-fail self-test")
add_compile_fail_test(compiles_cleanly compile_fail/compiles_cleanly.cpp
  "error:" WILL_COMPILE)
add_compile_fail_test(duplicate_property_name compile_fail/duplicate_property_name.cpp
  "the JSON property name 'id' is used twice in 'Both'")
add_compile_fail_test(unsupported_type compile_fail/unsupported_type.cpp
  "this type can't be serialized")
add_compile_fail_test(deserialize_raw_pointer compile_fail/deserialize_raw_pointer.cpp
  "raw pointers can't be deserialized")
add_compile_fail_test(repeated_json_property compile_fail/repeated_json_property.cpp
  "the member 'value' of 'Twice' has more than one JsonProperty annotation")
add_compile_fail_test(renamed_duplicate compile_fail/renamed_duplicate.cpp
  "the JSON property name 'id' is used twice in 'Clash'")
add_compile_fail_test(naming_collision compile_fail/naming_collision.cpp
  "the JSON property name 'value' is used twice in 'Clash'")
add_compile_fail_test(private_constructor compile_fail/private_constructor.cpp
  "the constructor of 'Hidden' that reading would use isn't public")
add_compile_fail_test(ambiguous_constructor compile_fail/ambiguous_constructor.cpp
  "unable to find a constructor to use for type 'Ambiguous'")
add_compile_fail_test(two_json_constructors compile_fail/two_json_constructors.cpp
  "more than one constructor of 'Twice' is marked JsonConstructor")
add_compile_fail_test(converter_wrong_type compile_fail/converter_wrong_type.cpp
  "names a converter that can't convert the type it is attached to")
add_compile_fail_test(item_converter_on_scalar compile_fail/item_converter_on_scalar.cpp
  "JsonItemConverter goes on a member that is a sequence or a map")
add_compile_fail_test(duplicate_enum_member compile_fail/duplicate_enum_member.cpp
  "enum name 'Second' already exists on enum 'Twice'")
add_compile_fail_test(ambiguous_variant compile_fail/ambiguous_variant.cpp
  "the variant alternatives 'int' and 'long int' are both written as an integer")
add_compile_fail_test(variant_bytes compile_fail/variant_bytes.cpp
  "can't be chosen by the shape of its JSON value")
add_compile_fail_test(factory_with_parameters compile_fail/factory_with_parameters.cpp
  "the Factory of 'Thing' must take no arguments and return the class")
add_compile_fail_test(factory_not_a_function compile_fail/factory_not_a_function.cpp
  "the Factory of 'Thing' must be a function or a static member function")
add_compile_fail_test(unsupported_map_key compile_fail/unsupported_map_key.cpp
  "this map key type can't be written as a JSON property name")
add_compile_fail_test(callback_not_const compile_fail/callback_not_const.cpp
  "reflect_json: the callback .* must be const")
add_compile_fail_test(callback_with_parameters compile_fail/callback_with_parameters.cpp
  "reflect_json: the callback .* can't have parameters")
add_compile_fail_test(callback_virtual compile_fail/callback_virtual.cpp
  "reflect_json: the callback .* can't be virtual")
add_compile_fail_test(callback_static compile_fail/callback_static.cpp
  "reflect_json: the callback .* can't be static")
add_compile_fail_test(callback_returns compile_fail/callback_returns.cpp
  "reflect_json: the callback .* must return void")
add_compile_fail_test(extension_data_not_a_map compile_fail/extension_data_not_a_map.cpp
  "reflect_json: JsonExtensionData needs a map with std::string keys")
add_compile_fail_test(accessor_two_setters compile_fail/accessor_two_setters.cpp
  "has more than one setter")
add_compile_fail_test(accessor_getter_not_const compile_fail/accessor_getter_not_const.cpp
  "can't be a JsonGetter")
add_compile_fail_test(accessor_name_clash compile_fail/accessor_name_clash.cpp
  "is used twice in")
add_compile_fail_test(on_error_parameter compile_fail/on_error_parameter.cpp
  "reflect_json: the callback .* must take an ErrorContext&")
add_compile_fail_test(on_error_static compile_fail/on_error_static.cpp
  "reflect_json: the callback .* can't be static")

if(TARGET reflect_json_example)
  # The example must run and reach its last line.
  add_test(NAME example COMMAND reflect_json_example)
  set_tests_properties(example PROPERTIES
    PASS_REGULAR_EXPRESSION "Expected error: Could not convert string to integer: old\\. Path 'Age'")
endif()

# The installed package works in another project.
if(REFLECT_JSON_INSTALL)
  add_test(NAME package COMMAND ${CMAKE_COMMAND}
    -DBUILD_DIR=${PROJECT_BINARY_DIR} -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/package_work
    -DEXPECTED_VERSION=${PROJECT_VERSION} -DTOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE} -DGCC_TRUNK_ROOT=${GCC_TRUNK_ROOT}
    -DFLAGS=${CMAKE_CXX_FLAGS} -DBUILD_TYPE=${CMAKE_BUILD_TYPE}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/package/run.cmake)
endif()

# The code in the README works, and is the code in examples/samples.cpp.
if(TARGET reflect_json_samples)
  add_test(NAME samples COMMAND reflect_json_samples ${CMAKE_CURRENT_BINARY_DIR}/samples.json)
endif()
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME readme COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/readme.py --check)
endif()
