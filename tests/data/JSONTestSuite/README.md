# JSONTestSuite parsing tests

`test_parsing/` and `LICENSE` are copied unchanged from
https://github.com/nst/JSONTestSuite at commit
`1ef36fa01286573e846ac449e8683f8833c5b26a` (2024-11-22), MIT licence.

- `y_` files must be accepted and `n_` files rejected; the strict reader
  does both for every file.
- `i_` files may go either way. The strict reader's results are pinned in
  `tests/core/json_test_suite_test.cpp`:

| Files | Result | Why |
| --- | --- | --- |
| `i_number_*` (huge or tiny exponents, integers beyond 64 bits) | accepted | Floats become infinity or zero (D20); integers become `BigInteger`. |
| `i_string_*surrogate*`, `i_object_key_lone_2nd_surrogate` | accepted | A `\u` escape for half a surrogate pair becomes U+FFFD (D15). |
| `i_string_UTF-8_invalid_sequence`, `i_string_UTF8_surrogate_U+D800`, `i_string_invalid_utf-8`, `i_string_iso_latin_1`, `i_string_lone_utf8_continuation_byte`, `i_string_not_in_unicode_range`, `i_string_overlong_sequence_*`, `i_string_truncated-utf-8` | rejected | Strings must be well-formed UTF-8 (D19). |
| `i_string_UTF-16LE_with_BOM`, `i_string_utf16BE_no_BOM`, `i_string_utf16LE_no_BOM` | rejected | Input must be UTF-8. |
| `i_structure_500_nested_arrays` | rejected | Deeper than the default MaxDepth of 64. |
| `i_structure_UTF-8_BOM_empty_object` | rejected from a string, accepted from a stream | A stream skips a UTF-8 byte order mark at its start; a string doesn't. |
