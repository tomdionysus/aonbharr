//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// Inversion of control, enforced (CLAUDE.md, "Style"). Outside the composition root and the
// adapters, nothing names a clock, a timer, the environment, a thread, a socket, a process or a file, a
// concrete adapter, or a lock that is not Dannan's. Lugh's node_ioc_check_test.cpp is the
// model; a rule from the first commit, so any hit fails. The library and the daemon are checked;
// the tests and fuzz targets are not the service. Comments are not searched: a comment naming
// getenv is not a call.

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#ifndef AONBHARR_SOURCE_DIR
#error "AONBHARR_SOURCE_DIR must name the source tree"
#endif

namespace {

struct Pattern {
  std::string name;
  // Plain text every match contains: only a line holding one goes to the regex, which is slow,
  // and which stays the judge.
  std::vector<std::string> needles;
  std::regex regex;
  // A line the pattern must catch, so a pattern that has stopped matching anything, or whose
  // needles miss what its regex catches, fails here rather than passing everything.
  std::string example;

  bool matches(const std::string& line) const {
    const auto holds = [&](const std::string& needle) { return line.find(needle) != std::string::npos; };
    return std::any_of(needles.begin(), needles.end(), holds) && std::regex_search(line, regex);
  }
};

std::vector<Pattern> patterns() {
  return {
      // A clock's now(), not a member of ours that happens to be called now.
      {"::now()", {"::now()"}, std::regex(R"(\b(?:\w+_clock|Clock)::now\(\))"), "auto t = std::chrono::system_clock::now();"},
      {"std::time(", {"std::time("}, std::regex(R"(std::time\()"), "const auto t = std::time(nullptr);"},
      {"getenv", {"getenv"}, std::regex(R"(\bgetenv\b)"), "const char* home = std::getenv(\"HOME\");"},
      {"gethostname", {"gethostname"}, std::regex(R"(\bgethostname\b)"), "gethostname(name, sizeof name);"},
      {"thread",
       {"thread", "std::async", "std::condition_variable"},
       std::regex(R"(std::j?thread\b|\bthread_pool\b|std::this_thread\b|std::async\b|std::condition_variable\w*)"),
       "std::thread worker([] {});"},
      // An address (asio::ip::make_address) is a value; a socket, or what makes one, is not.
      {"socket",
       {"tcp::", "udp::", "::socket", "local::"},
       std::regex(R"(\b(?:tcp|udp|stream_protocol|datagram_protocol)::(?:socket|acceptor|resolver|iostream)\b|(?:^|[^\w>:])::socket\s*\()"),
       "tcp::socket socket(executor);"},
      // Whoever runs the event loop hands out its executor, and Dannan's Time its timers.
      {"event loop or timer",
       {"io_context", "system_executor", "_timer", "signal_set"},
       std::regex(R"(\bio_context\b|\bsystem_executor\b|\b(?:steady|system|high_resolution|deadline)_timer\b|\bsignal_set\b)"),
       "boost::asio::steady_timer timer(executor);"},
      {"fork/exec/popen",
       {"fork", "exec", "popen", "posix_spawn", "system"},
       std::regex(R"(\b(?:fork|vfork|execv\w*|execl\w*|popen|posix_spawn\w*|system)\s*\()"),
       "if (fork() == 0) {"},
      // Files are reached through dannan::storage::FileSystem, to read as to write; a path is a
      // value, and so is the error dannan::identity::durable_create_file throws.
      {"file access",
       {"ofstream", "ifstream", "std::fstream", "fopen", "filesystem::"},
       std::regex(R"(std::[io]?fstream\b|\bfopen\s*\(|std::filesystem::(?!path\b|filesystem_error\b)\w+)"),
       "std::filesystem::remove_all(path);"},
      {"randomness", {"RAND_bytes", "random_device"}, std::regex(R"(\bRAND_bytes\b|std::random_device\b)"), "RAND_bytes(out, 32);"},
      // A POSIX call on a file, at global scope: ::open, ::write, ::rename and the rest.
      {"POSIX file call",
       {"::open", "::creat", "::write", "::unlink", "::rename", "::link", "::mkdir", "::fsync", "::ftruncate"},
       std::regex(R"((?:^|[^\w.>:])::(?:open|creat|write|unlink|rename|link|mkdir|fsync|ftruncate)\s*\()"),
       "const auto put = ::write(fd, data, size);"},
      {"terminal", {"isatty", "tcgetattr", "tcsetattr"}, std::regex(R"(\b(?:isatty|tcgetattr|tcsetattr)\b)"), "if (::isatty(1) == 1) {"},
      // The process's own memory: locking, mapping and limits.
      {"process memory",
       {"CRYPTO_secure_malloc_init", "mlock", "mmap", "setrlimit"},
       std::regex(R"(\bCRYPTO_secure_malloc_init\b|\bmlock(?:all)?\b|\bmmap\b|\bsetrlimit\b)"),
       "setrlimit(RLIMIT_CORE, &none);"},
      // Every crypto call goes through Dannan's ports (CLAUDE.md, P0): no OpenSSL by name.
      {"crypto library", {"EVP_", "SSL_", "openssl/"}, std::regex(R"(\bEVP_\w+|\bSSL_\w+|<openssl/)"), "EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new(key, nullptr);"},
      // Dannan's clocks and environment are the process's: only the composition root reaches for
      // them.
      {"Dannan clock or environment",
       {"SteadyTimeSource", "SystemWallClock", "steady_time_source", "system_wall_clock", "process_environment", "ProcessEnvironment"},
       std::regex(R"(\b(?:SteadyTimeSource|SystemWallClock|steady_time_source|system_wall_clock|process_environment|ProcessEnvironment)\b)"),
       "const auto& wall = dannan::contract::system_wall_clock();"},
      // The store is reached through the dagda::Context the root injects; only the root makes the
      // node behind it. Its options (dagda::NodeOptions) are a value, read from the settings.
      {"concrete store", {"dagda::Node"}, std::regex(R"(\bdagda::Node\b)"), "auto store = std::make_unique<dagda::Node>(node, options);"},
      // The real thing behind a port of Dannan's.
      {"concrete adapter",
       {"Posix", "StandardSuite", "StreamListener", "dannan::Node"},
       std::regex(R"(\bPosix[A-Z]\w+|\bStandardSuite\b|\bStreamListener\b|\bdannan::Node\b)"),
       "dannan::storage::PosixFileSystem disk;"},
      // Every lock is one of Dannan's (dannan/contract/thread_safety.h), so the thread-safety
      // analysis sees every one.
      {"unchecked lock",
       {"std::mutex", "std::shared_mutex", "std::recursive_mutex", "std::lock_guard", "std::unique_lock", "std::scoped_lock", "std::shared_lock"},
       std::regex(R"(std::(?:mutex|shared_mutex|recursive_mutex|lock_guard|unique_lock|scoped_lock|shared_lock)\b)"),
       "std::lock_guard<std::mutex> lock(_mutex);"},
      // No process-global holders: a static variable that is not constant. A function's
      // declaration has a parenthesis before its end, so it is not one.
      {"static mutable state",
       {"static ", "thread_local"},
       std::regex(R"(^\s*(?:inline\s+)?static\s+(?!constexpr\b|const\b)[\w:<>]+[\w:<>,\s*&]*\s+\w+\s*[=;{]|\bthread_local\b)"),
       "static std::vector<int> cache;"},
  };
}

// Exempt from every pattern: the composition root, and the adapters, whose job is to be the one
// place that names the real thing. Add each adapter here as it is written.
const std::set<std::string> adapters = {
    "tools/aonbharrd.cpp",
};

// The text with // and /* */ comments blanked, line breaks kept, string literals kept.
std::string strip_comments(const std::string& text) {
  std::string out;
  out.reserve(text.size());
  for (std::size_t i = 0; i < text.size();) {
    if (text[i] == '"') {
      std::size_t j = i + 1;
      while (j < text.size() && text[j] != '"') j += text[j] == '\\' ? 2 : 1;
      out.append(text, i, std::min(j + 1, text.size()) - i);
      i = j + 1;
    } else if (text.compare(i, 2, "//") == 0) {
      const auto end = text.find('\n', i);
      i = end == std::string::npos ? text.size() : end;
    } else if (text.compare(i, 2, "/*") == 0) {
      const auto close = text.find("*/", i + 2);
      const auto end = close == std::string::npos ? text.size() : close + 2;
      out.append(static_cast<std::size_t>(std::count(text.begin() + static_cast<std::ptrdiff_t>(i), text.begin() + static_cast<std::ptrdiff_t>(end), '\n')),
                 '\n');
      i = end;
    } else {
      out.push_back(text[i++]);
    }
  }
  return out;
}

// Every .cpp, .h and .h.in of the library and the daemon, by repository-relative path.
std::vector<std::string> service_sources(const std::filesystem::path& root) {
  std::vector<std::string> out;
  for (const auto* top : {"aonbharr", "tools"}) {
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root / top)) {
      if (!entry.is_regular_file()) continue;
      const auto name = entry.path().filename().string();
      const auto extension = entry.path().extension();
      if (extension != ".cpp" && extension != ".h" && !name.ends_with(".h.in")) continue;
      const auto relative = entry.path().lexically_relative(root).generic_string();
      if (relative.starts_with("aonbharr/test/") || relative.starts_with("aonbharr/fuzz/")) continue;
      out.push_back(relative);
    }
  }
  std::sort(out.begin(), out.end());
  return out;
}

const Pattern& named(const std::vector<Pattern>& all, const std::string& name) {
  return *std::find_if(all.begin(), all.end(), [&](const Pattern& p) { return p.name == name; });
}

}  // namespace

TEST(IocCheck, EveryPatternCatchesWhatItForbids) {
  for (const auto& pattern : patterns()) EXPECT_TRUE(pattern.matches(pattern.example)) << pattern.name;
}

TEST(IocCheck, WhatTheStyleForbidsIsForbidden) {
  // What CLAUDE.md, "Style", keeps to the root and the adapters, one line for each way to name it.
  const auto all = patterns();
  for (const std::string line : {
           "boost::asio::ip::tcp::socket socket(executor);",
           "tcp::acceptor acceptor(context, endpoint);",
           "asio::ip::udp::resolver resolver(executor);",
           "const int fd = ::socket(AF_INET, SOCK_STREAM, 0);",
           "boost::asio::io_context io;",
           "asio::post(asio::system_executor(), work);",
           "boost::asio::steady_timer timer(executor);",
           "asio::signal_set signals(executor, SIGTERM);",
           "std::this_thread::sleep_for(delay);",
           "auto later = std::async(std::launch::async, work);",
           "std::condition_variable changed;",
           "std::ifstream in(path);",
           "if (std::filesystem::exists(path)) return;",
           "for (const auto& entry : std::filesystem::directory_iterator(path)) {",
           "thread_local int depth = 0;",
           "dannan::storage::PosixFileSystem disk;",
           "dannan::crypto::openssl::StandardSuite crypto;",
           "dannan::listen::StreamListener accepting(io, config, &time);",
       }) {
    EXPECT_TRUE(std::any_of(all.begin(), all.end(), [&](const Pattern& pattern) { return pattern.matches(line); })) << line;
  }
}

TEST(IocCheck, OursAreNotTheirs) {
  // A member called now(), a namespace-qualified call, a word that only contains one, a lock of
  // Dannan's, and statics that are constant or are functions.
  const auto all = patterns();
  EXPECT_FALSE(named(all, "::now()").matches("const auto t = _time.now();"));
  EXPECT_FALSE(named(all, "POSIX file call").matches("socket.write(buffer);"));
  EXPECT_FALSE(named(all, "POSIX file call").matches("boost::asio::write(stream, buffer);"));
  EXPECT_FALSE(named(all, "unchecked lock").matches("dannan::contract::Lock lock(_mutex);"));
  EXPECT_FALSE(named(all, "fork/exec/popen").matches("const auto ecosystem = 1;"));
  EXPECT_FALSE(named(all, "concrete store").matches("dagda::NodeOptions store_options(const Settings& read);"));
  EXPECT_FALSE(named(all, "Dannan clock or environment").matches("const dannan::config::Environment& _environment;"));
  EXPECT_TRUE(named(all, "Dannan clock or environment").matches("const dannan::config::ProcessEnvironment environment;"));
  EXPECT_FALSE(named(all, "static mutable state").matches("static constexpr int most = 4;"));
  EXPECT_FALSE(named(all, "static mutable state").matches("static const std::string name = \"x\";"));
  EXPECT_FALSE(named(all, "static mutable state").matches("static_assert(sizeof(int) == 4);"));
  EXPECT_FALSE(named(all, "static mutable state").matches("  static Outcome parse(std::string_view text);"));
  EXPECT_TRUE(named(all, "static mutable state").matches("  static int calls = 0;"));
  // Dannan's ports, a path, an error, an address, and a parameter that is the port and not its adapter.
  for (const std::string line : {
           "dannan::storage::FileSystem& files;",
           "const std::filesystem::path name(text);",
           "} catch (const std::filesystem::filesystem_error& error) {",
           "const auto parsed = boost::asio::ip::make_address(text, error);",
           "boost::asio::any_io_executor executor;",
           "const dannan::Nodes& nodes;",
           "_time.after(delay, [] {});",
       }) {
    EXPECT_TRUE(std::none_of(all.begin(), all.end(), [&](const Pattern& pattern) { return pattern.matches(line); })) << line;
  }
}

TEST(IocCheck, CommentsAreNotSearched) {
  EXPECT_EQ(strip_comments("a; // getenv\nb;"), "a; \nb;");
  EXPECT_EQ(strip_comments("a; /* getenv\n fork() */ b;"), "a; \n b;");
  EXPECT_EQ(strip_comments("auto s = \"// not a comment\";"), "auto s = \"// not a comment\";");
  EXPECT_EQ(strip_comments("auto s = \"a \\\" // b\"; // c"), "auto s = \"a \\\" // b\"; ");
}

TEST(IocCheck, NothingOutsideTheCompositionRootAndTheAdapters) {
  const std::filesystem::path root(AONBHARR_SOURCE_DIR);
  const auto sources = service_sources(root);
  // Near the tree's own count, and raised as it grows, so a scan that finds less than the tree holds
  // fails rather than passing everything.
  ASSERT_GE(sources.size(), 60u) << "the source tree was not found at " << root;
  for (const auto& adapter : adapters) EXPECT_TRUE(std::filesystem::exists(root / adapter)) << adapter << " is listed as an adapter and does not exist";

  const auto all = patterns();
  std::vector<std::string> hits;
  for (const auto& relative : sources) {
    if (adapters.count(relative) != 0) continue;
    std::ifstream in(root / relative, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    std::istringstream lines(strip_comments(text.str()));
    std::string line;
    for (int number = 1; std::getline(lines, line); ++number) {
      for (const auto& pattern : all) {
        if (pattern.matches(line)) hits.push_back(relative + ":" + std::to_string(number) + ": " + pattern.name + ": " + line);
      }
    }
  }
  std::string report;
  for (const auto& hit : hits) report += hit + "\n";
  EXPECT_TRUE(hits.empty()) << "outside the composition root (tools/aonbharrd.cpp) and the adapters, nothing may name these:\n" << report;
}
