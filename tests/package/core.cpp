#include <reflect_json/core/json_text_reader.hpp>

int main() {
    reflect_json::JsonTextReader reader("[1]");
    return reader.Read() ? 0 : 1;
}
