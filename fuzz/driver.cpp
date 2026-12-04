// Runs a fuzz target on the corpus and on random changes to it, for
// compilers without libFuzzer. An input that makes the target fail is left
// in crash-input, because the failure ends the program.
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size);

namespace {

std::string read_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

void run(const std::string& input) {
    try {
        LLVMFuzzerTestOneInput(reinterpret_cast<const std::uint8_t*>(input.data()), input.size());
    } catch (const std::exception& error) {
        std::cerr << "unexpected exception: " << error.what() << "\ninput:\n" << input << '\n';
        std::ofstream("crash-input", std::ios::binary) << input;
        std::exit(1);
    }
}

class mutator {
public:
    mutator(std::vector<std::string> corpus, unsigned seed) : corpus_(std::move(corpus)), random_(seed) {}

    std::string next() {
        std::string text = pick(corpus_);
        for (std::size_t i = below(8) + 1; i > 0; --i) {
            change(text);
        }
        if (text.size() > 4096) {
            text.resize(4096);
        }
        return text;
    }

private:
    std::size_t below(std::size_t n) { return std::uniform_int_distribution<std::size_t>(0, n - 1)(random_); }
    const std::string& pick(const std::vector<std::string>& from) { return from[below(from.size())]; }

    void change(std::string& text) {
        static const std::vector<std::string> pieces = {
            "{", "}", "[", "]", ":", ",", "\"", "'", "\\", "\\u", "\\ud83d", "null", "true", "-", "1e999", "0x", ".",
            "NaN", "Infinity", "/*", "*/", "//", "\n", "new X(", ")", "\"$type\":", "\"$id\":\"1\"", "\"$ref\":\"1\"",
            "\"$values\":[", "..", "[?(@", "=~ /a*/", "99999999999999999999", "\xff", "\xe2\x82", "undefined"};
        const std::size_t at = below(text.size() + 1);
        switch (below(6)) {
        case 0: text.insert(at, pick(pieces)); break;
        case 1: text.erase(at, below(8) + 1); break;
        case 2: text.insert(at, 1, static_cast<char>(below(256))); break;
        case 3:
            if (at < text.size()) {
                text[at] = static_cast<char>(below(256));
            }
            break;
        case 4: text.insert(at, text.substr(below(text.size() + 1), below(64))); break;
        default: {
            const std::string& other = pick(corpus_);
            text.insert(at, other.substr(below(other.size() + 1), below(64)));
        }
        }
    }

    std::vector<std::string> corpus_;
    std::mt19937 random_;
};

} // namespace

int main(int argc, char** argv) {
    int seconds = 10;
    unsigned seed = std::random_device{}();
    std::vector<std::string> corpus = {""};
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument.starts_with("-seconds=")) {
            seconds = std::atoi(argument.data() + 9);
        } else if (argument.starts_with("-seed=")) {
            seed = static_cast<unsigned>(std::strtoul(argument.data() + 6, nullptr, 10));
        } else if (std::filesystem::is_directory(argument)) {
            for (const auto& entry : std::filesystem::recursive_directory_iterator(argument)) {
                if (entry.is_regular_file()) {
                    corpus.push_back(read_file(entry.path()));
                }
            }
        } else {
            corpus.push_back(read_file(argument));
        }
    }
    std::cout << "seed " << seed << ", " << corpus.size() << " inputs\n" << std::flush;
    for (const std::string& input : corpus) {
        run(input);
    }
    mutator inputs(corpus, seed);
    std::size_t count = 0;
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    for (; std::chrono::steady_clock::now() < end; ++count) {
        run(inputs.next());
    }
    std::cout << count << " runs\n";
}
