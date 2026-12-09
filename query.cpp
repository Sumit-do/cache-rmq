#include <cache_rmq/index.hpp>

#include <charconv>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <system_error>

namespace {
using Index = cache_rmq::Index<std::int64_t>;

template<class Int>
Int number(const std::string& token) {
    Int value{};
    const char* end = token.data() + token.size();
    auto parsed = std::from_chars(token.data(), end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end)
        throw std::invalid_argument("invalid decimal integer");
    return value;
}

template<class Function>
void read_rows(std::istream& stream, const std::string& source, Function consume) {
    // Bound even malformed records without buffering an entire line of arbitrary length.
    char line[257];
    std::size_t line_number = 0;
    while (stream.getline(line, sizeof(line))) {
        ++line_number;
        std::string record(line, static_cast<std::size_t>(stream.gcount()) - (stream.eof() ? 0 : 1));
        std::istringstream row(record);
        row >> std::ws;
        if (row.eof()) continue;
        try {
            consume(row);
        } catch (const std::invalid_argument& e) {
            throw std::runtime_error(source + ":" + std::to_string(line_number) + ": " + e.what());
        } catch (const std::out_of_range& e) {
            throw std::runtime_error(source + ":" + std::to_string(line_number) + ": " + e.what());
        }
    }
    if (stream.bad() || !stream.eof())
        throw std::runtime_error(source + ":" + std::to_string(line_number + 1) +
                                 ": read error or record exceeds 256 bytes");
}

Index load_index(const std::string& path, std::size_t budget) {
    std::ifstream file(path);
    if (!file) throw std::runtime_error("cannot open values file: " + path);
    std::vector<std::int64_t> values;
    read_rows(file, path, [&](std::istream& row) {
        std::string token, extra;
        if (!(row >> token) || (row >> extra)) throw std::invalid_argument("expected one value");
        if (values.size() >= budget / sizeof(std::int64_t))
            throw std::length_error("input alone exceeds index payload budget");
        values.push_back(number<std::int64_t>(token));
    });
    return Index(values, budget);
}

void emit_answers(const Index& index, std::istream& file, const std::string& source) {
    read_rows(file, source, [&](std::istream& row) {
        std::string first, last, extra;
        if (!(row >> first >> last) || (row >> extra))
            throw std::invalid_argument("expected two space-separated endpoints");
        auto answer = index.minimum(number<std::size_t>(first), number<std::size_t>(last));
        if (!(std::cout << answer << '\n')) throw std::runtime_error("output write failed");
    });
    if (!std::cout.flush()) throw std::runtime_error("output flush failed");
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string(argv[1]) == "--help") {
        std::cout << "Usage: cache-rmq VALUES_FILE QUERIES_FILE|- [MAX_INDEX_MIB]\n"
                     "One signed 64-bit value per row; one zero-based inclusive pair per query.\n";
        return 0;
    }
    if (argc < 3 || argc > 4) {
        std::cerr << "Usage: cache-rmq VALUES_FILE QUERIES_FILE|- [MAX_INDEX_MIB]\n";
        return 2;
    }
    try {
        constexpr std::size_t mib = 1024 * 1024;
        auto budget = argc == 4 ? number<std::size_t>(argv[3]) : 256;
        if (budget > std::numeric_limits<std::size_t>::max() / mib)
            throw std::length_error("payload budget too large");
        auto index = load_index(argv[1], budget * mib);
        if (std::string(argv[2]) == "-") {
            emit_answers(index, std::cin, "stdin");
        } else {
            std::ifstream file(argv[2]);
            if (!file) throw std::runtime_error("cannot open queries file: " + std::string(argv[2]));
            emit_answers(index, file, argv[2]);
        }
    } catch (const std::exception& e) {
        std::cerr << "cache-rmq: " << e.what() << '\n';
        return 1;
    }
}
