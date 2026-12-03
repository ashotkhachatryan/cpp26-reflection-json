// A text reader in strict mode, for tests of the RFC 8259 rules.
#pragma once

#include <reflect_json/core/json_text_reader.hpp>

#include <istream>
#include <string_view>

class strict_text_reader : public reflect_json::JsonTextReader {
public:
    explicit strict_text_reader(std::string_view json) : JsonTextReader(json) { StrictMode(true); }
    explicit strict_text_reader(std::istream& stream) : JsonTextReader(stream) { StrictMode(true); }
};
