// wordstat -- a tiny C++17 / STL program used as a Docker training exercise (TP).
//
// What it does : counts the words of a text and prints the N most frequent ones.
// Why it exists: it has the SAME "mode switch" as SecureCloud_Client, so you can practise
//                the deployment ideas on a program small enough to read in 5 minutes.
//
//   APP_MODE=production (default) : quiet, strict (an empty input is an error)
//   APP_MODE=test                 : verbose (diagnostics on stderr), uses a built-in sample if input is empty
//
// Usage:  wordstat [--top N] [--file PATH] [--out PATH] [--selftest] [--version]
//         (reads standard input when --file is not given)
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr const char* kVersion = "1.0.0";

// Lower-case a word and keep only letters/digits ("Hello," -> "hello").
std::string normalize(const std::string& raw) {
    std::string out;
    for (unsigned char c : raw) {
        if (std::isalnum(c)) out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

// Count words; std::map keeps keys sorted, which makes the output deterministic.
std::map<std::string, int> countWords(const std::string& text) {
    std::map<std::string, int> counts;
    std::istringstream stream(text);
    std::string token;
    while (stream >> token) {
        const std::string word = normalize(token);
        if (!word.empty()) ++counts[word];
    }
    return counts;
}

// Sort by frequency (desc), then alphabetically, and keep the first `top` entries.
std::vector<std::pair<std::string, int>> topWords(const std::map<std::string, int>& counts, std::size_t top) {
    std::vector<std::pair<std::string, int>> v(counts.begin(), counts.end());
    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) {
        return a.second != b.second ? a.second > b.second : a.first < b.first;
    });
    if (v.size() > top) v.resize(top);
    return v;
}

// Built-in tests: the Docker build runs them, so a broken program never becomes an image.
int selfTest() {
    int failed = 0;
    auto check = [&](bool ok, const char* name) {
        std::cerr << (ok ? "  PASS " : "  FAIL ") << name << '\n';
        if (!ok) ++failed;
    };
    const auto c = countWords("Docker docker, DOCKER! image image container");
    check(c.at("docker") == 3, "case and punctuation are ignored");
    check(c.at("image") == 2, "plain counting");
    check(c.size() == 3, "three distinct words");
    const auto t = topWords(c, 2);
    check(t.size() == 2 && t[0].first == "docker" && t[1].first == "image", "top 2 order");
    check(countWords("  ,,, !!! ").empty(), "punctuation only gives no word");
    std::cerr << (failed == 0 ? "selftest: all passed\n" : "selftest: FAILED\n");
    return failed == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    // --- the mode switch: read ONE environment variable, once, at start-up ---
    const char* modeEnv = std::getenv("APP_MODE");
    const std::string mode = modeEnv ? modeEnv : "production";
    if (mode != "production" && mode != "test") {
        std::cerr << "ERROR: APP_MODE must be 'production' or 'test' (got '" << mode << "')\n";
        return 2;
    }
    const bool verbose = (mode == "test");

    std::size_t top = 5;
    std::string file, outPath;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--selftest") return selfTest();
        if (a == "--version") { std::cout << "wordstat " << kVersion << '\n'; return 0; }
        if (a == "--top"  && i + 1 < argc) top = static_cast<std::size_t>(std::max(1, std::atoi(argv[++i])));
        else if (a == "--file" && i + 1 < argc) file = argv[++i];
        else if (a == "--out"  && i + 1 < argc) outPath = argv[++i];
        else { std::cerr << "ERROR: unknown argument '" << a << "'\n"; return 2; }
    }

    // --- read the input ---
    std::string text;
    if (!file.empty()) {
        std::ifstream in(file);
        if (!in) { std::cerr << "ERROR: cannot read '" << file << "'\n"; return 1; }
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    } else {
        text.assign(std::istreambuf_iterator<char>(std::cin), std::istreambuf_iterator<char>());
    }
    if (text.find_first_not_of(" \t\r\n") == std::string::npos) {
        if (!verbose) { std::cerr << "ERROR: empty input (production mode is strict)\n"; return 1; }
        text = "to be or not to be that is the question";   // test mode: a sample so the demo always works
        std::cerr << "[test] empty input: using the built-in sample\n";
    }

    const auto counts = countWords(text);
    const auto best = topWords(counts, top);
    if (verbose) std::cerr << "[test] mode=test distinct_words=" << counts.size() << " top=" << top << '\n';

    // --- print, and optionally write the same report to a file (practise Docker volumes with --out) ---
    std::ostringstream report;
    for (const auto& [word, n] : best) report << n << '\t' << word << '\n';
    std::cout << report.str();
    if (!outPath.empty()) {
        std::ofstream out(outPath, std::ios::trunc);       // trunc: running twice gives the SAME file (idempotent)
        if (!out) { std::cerr << "ERROR: cannot write '" << outPath << "'\n"; return 1; }
        out << report.str();
    }
    return 0;
}
