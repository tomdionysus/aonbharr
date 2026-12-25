//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The daemon, run as a process. The version rule (CLAUDE.md, "Branches and tags"): `aonbharrd
// --version` prints the project's number, as Dannan's node-program helper words it ("<name>
// <version> (dannan x.y.z)"), and exits 0. Its settings are the helper's and Aonbharr's
// (node/settings.h), listed by --help; a setting that cannot be used, or one a node needs and was
// not given, stops it with exit 2 and one line naming it; a command word it does not know exits 2.
// `aonbharrd add-tenant` (the namespace note, "The first tenants") leaves a tenant's record in the
// node's state and prints its upload key once, only as the user the state belongs to; `aonbharrd
// set-tenant` ("A single-page app", "Changing a tenant") leaves a change there, and says so and no
// more. The daemon starts on the example configuration the package installs, given only what that
// file leaves to the operator, answers /health, and stops with exit 0 on SIGTERM, as the unit stops it.

#include <arpa/inet.h>
#include <fcntl.h>
#include <gtest/gtest.h>
#include <netinet/in.h>
#include <poll.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant.h"
#include "aonbharr/names/tenant_change.h"
#include "aonbharr/serve/upload_key.h"
#include "aonbharr/test/fixtures/tls_material.h"
#include "aonbharr/version.h"
#include "dannan/identity/signing.h"
#include "dannan/test/fixtures/temp_dir.h"
#include "lugh/client/testing.h"

namespace {

// Runs the daemon with `arguments`, which may end in a redirection, and no AONBHARR_* variable (the
// build nodes have no /etc/aonbharr): its exit code and what it printed to stdout.
std::pair<int, std::string> run_apart(const std::string& arguments) {
  const std::string command = "env -i " AONBHARRD_BINARY " " + arguments;
  FILE* pipe = popen(command.c_str(), "r");
  if (pipe == nullptr) return {-1, "popen failed"};
  std::string printed;
  std::array<char, 256> buffer{};
  while (fgets(buffer.data(), static_cast<int>(buffer.size()), pipe) != nullptr) printed += buffer.data();
  const int status = pclose(pipe);
  return {WIFEXITED(status) ? WEXITSTATUS(status) : -1, printed};
}

// The same, both streams.
std::pair<int, std::string> run(const std::string& arguments) { return run_apart(arguments + " 2>&1"); }

}  // namespace

TEST(Aonbharrd, VersionFlagPrintsTheProjectVersion) {
  const auto [code, printed] = run("--version");
  EXPECT_EQ(code, 0) << printed;
  const std::string expected = "aonbharrd " + std::string(aonbharr::version) + " (dannan ";
  EXPECT_EQ(printed.substr(0, expected.size()), expected) << printed;
}

TEST(Aonbharrd, HelpListsAonbharrsSettings) {
  const auto [code, printed] = run("--help");
  EXPECT_EQ(code, 0) << printed;
  for (const char* flag :
       {"--storage-data-path", "--storage-data-limit", "--storage-data-reserve-free", "--https-listen-port", "--https-tls-certificate", "--cluster-state"})
    EXPECT_NE(printed.find(flag), std::string::npos) << flag;
  EXPECT_NE(printed.find("AONBHARR_STORAGE_DATA_PATH"), std::string::npos) << printed;
}

TEST(Aonbharrd, ANodeWithoutItsStateIsRefusedAsASetting) {
  const auto [code, printed] = run("--storage-data-path /nonexistent --storage-data-limit 1000");
  EXPECT_EQ(code, 2) << printed;
  EXPECT_EQ(printed.rfind("aonbharrd: ", 0), 0u) << printed;
}

// A spool bound under one whole upload would refuse it for ever, so the node does not start with one.
// Were it to start, node.seconds ends it.
TEST(Aonbharrd, ASpoolThatCannotHoldAnUploadIsRefusedAsASetting) {
  const dannan::test::TempDir state;
  const auto key = state.path() / "cluster.key";
  std::ofstream(key) << "a test's cluster";
  const auto [code, printed] = run("--node-seconds 1 --cluster-custody-passphrase-env UNSET --cluster-listen-address 127.0.0.1 --cluster-state " +
                                   state.path().string() + " --cluster-key " + key.string() + " --storage-data-path " + (state.path() / "data").string() +
                                   " --storage-data-limit 1000000000 --spool-limit 4096");
  EXPECT_EQ(code, 2) << printed;
  EXPECT_NE(printed.find("spool.limit"), std::string::npos) << printed;
}

// Both listeners speak TLS and nothing else off loopback, so a node without a certificate for each does not
// start. The operations listener is on loopback by default, where it serves plain HTTP, so it is moved off.
TEST(Aonbharrd, AListenerWithoutItsCertificateIsRefusedAsASetting) {
  const dannan::test::TempDir state;
  const auto key = state.path() / "cluster.key";
  std::ofstream(key) << "a test's cluster";
  const auto node = "--node-seconds 1 --cluster-custody-passphrase-env UNSET --cluster-listen-address 127.0.0.1 --cluster-state " + state.path().string() +
                    " --cluster-key " + key.string() + " --storage-data-path " + (state.path() / "data").string() + " --storage-data-limit 1000000000";
  const auto [code, printed] = run(node);
  EXPECT_EQ(code, 2) << printed;
  EXPECT_NE(printed.find("https.tls.certificate"), std::string::npos) << printed;

  const auto paths = aonbharr::test::write_self_signed(state.path(), "server", aonbharr::test::ml_dsa_key());
  const auto [second, said] =
      run(node + " --https-tls-certificate " + paths.chain.string() + " --https-tls-key " + paths.key.string() + " --operations-listen-address 0.0.0.0");
  EXPECT_EQ(second, 2) << said;
  EXPECT_NE(said.find("operations.tls.certificate"), std::string::npos) << said;
}

TEST(Aonbharrd, AMissingConfigFileIsRefusedAsASetting) {
  const auto [code, printed] = run("--config /nonexistent/aonbharr.yaml");
  EXPECT_EQ(code, 2) << printed;
  EXPECT_NE(printed.find("/nonexistent/aonbharr.yaml"), std::string::npos) << printed;
}

TEST(Aonbharrd, AnUnknownCommandWordExitsTwo) {
  const auto [code, printed] = run("frobnicate");
  EXPECT_EQ(code, 2) << printed;
}

namespace {

const std::string acme = " --tenant-id acme --tenant-hosts acme.org --tenant-entries-max 1000 --tenant-upload-max 1048576";

// The line of `printed` that is a token of the key `first`, empty for none.
std::string token_in(const std::string& printed) {
  const auto at = printed.find("first.");
  return at == std::string::npos ? std::string() : printed.substr(at, printed.find('\n', at) - at);
}

}  // namespace

TEST(Aonbharrd, AddTenantLeavesItsRecordAndPrintsItsKeyOnce) {
  const dannan::test::TempDir state;
  const auto asked = "add-tenant --cluster-state " + state.path().string() + acme;
  const auto [code, printed] = run(asked);
  ASSERT_EQ(code, 0) << printed;
  const auto token = token_in(printed);
  ASSERT_EQ(token.size(), 6u + 43u) << printed;

  const auto left = state.path() / "tenants.d" / "acme";
  std::ifstream file(left, std::ios::binary);
  const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  const auto tenant = aonbharr::names::decode_tenant(bytes);
  EXPECT_EQ(aonbharr::serve::check_upload_key({"Bearer " + token}, "acme", tenant, "/a").end, aonbharr::serve::KeyEnd::granted);
  using std::filesystem::perms;
  EXPECT_EQ(std::filesystem::status(left).permissions(), perms::owner_read | perms::owner_write);
  EXPECT_EQ(std::filesystem::status(left.parent_path()).permissions(), perms::owner_all);

  // Waiting already: refused, and no key shown.
  const auto [again, said] = run(asked);
  EXPECT_EQ(again, 1) << said;
  EXPECT_EQ(token_in(said), "") << said;
}

TEST(Aonbharrd, AddTenantRefusesAStateThatIsNotItsUsers) {
  const dannan::test::TempDir own;
  // Root can give a directory away; anyone else is not the owner of the root directory.
  const bool root = ::geteuid() == 0;
  if (root) {
    ASSERT_EQ(::chown(own.path().c_str(), 1, 1), 0);
  }
  const std::string state = root ? own.path().string() : "/";
  const auto [code, printed] = run("add-tenant --cluster-state " + state + acme);
  EXPECT_EQ(code, 1) << printed;
  EXPECT_NE(printed.find(state), std::string::npos) << printed;
  EXPECT_EQ(token_in(printed), "") << printed;
  EXPECT_FALSE(std::filesystem::exists(std::filesystem::path(state) / "tenants.d"));
}

TEST(Aonbharrd, AddTenantNamesASettingItCannotUse) {
  const auto [stateless, without] = run("add-tenant" + acme);
  EXPECT_EQ(stateless, 2) << without;
  EXPECT_NE(without.find("cluster.state"), std::string::npos) << without;
  const dannan::test::TempDir state;
  const auto [code, printed] = run("add-tenant --cluster-state " + state.path().string() + " --tenant-id acme");
  EXPECT_EQ(code, 2) << printed;
  EXPECT_NE(printed.find("tenant."), std::string::npos) << printed;
}

TEST(Aonbharrd, SetTenantLeavesAChangeAndSaysItIsLeft) {
  const dannan::test::TempDir state;
  const std::string at = "set-tenant --cluster-state " + state.path().string() + " --tenant-id acme";
  const auto before = std::chrono::system_clock::now();
  const auto [code, printed] = run(at + " --tenant-fallback /index.html --tenant-referrer-policy= --tenant-headers=X-Robots-Tag:noindex");
  ASSERT_EQ(code, 0) << printed;
  EXPECT_NE(printed.find("left for the daemon"), std::string::npos) << printed;
  EXPECT_NE(printed.find("reload"), std::string::npos) << printed;

  const auto left = state.path() / "tenants.d" / "acme.change";
  std::ifstream file(left, std::ios::binary);
  const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  const auto change = aonbharr::names::decode_tenant_change(bytes);
  EXPECT_EQ(change.fallback, "/index.html");
  EXPECT_FALSE(change.cache);
  EXPECT_EQ(change.headers, (std::vector<aonbharr::names::TenantHeader>{{"referrer-policy", ""}, {"x-robots-tag", "noindex"}}));
  EXPECT_GE(change.left, std::chrono::duration_cast<std::chrono::seconds>(before.time_since_epoch()).count());

  // One waits for a tenant: a second is refused, naming the file.
  const auto [again, said] = run(at + " --tenant-fallback /other.html");
  EXPECT_EQ(again, 1) << said;
  EXPECT_NE(said.find(left.string()), std::string::npos) << said;
}

TEST(Aonbharrd, SetTenantTakesHostsBoundsAndTheIndex) {
  const dannan::test::TempDir state;
  const auto [code, printed] = run("set-tenant --cluster-state " + state.path().string() + acme + " --tenant-index index.html");
  ASSERT_EQ(code, 0) << printed;
  std::ifstream file(state.path() / "tenants.d" / "acme.change", std::ios::binary);
  const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  const auto change = aonbharr::names::decode_tenant_change(bytes);
  EXPECT_EQ(change.hosts, (std::vector<std::string>{"acme.org"}));
  EXPECT_EQ(change.entries_max, 1000u);
  EXPECT_EQ(change.upload_max, 1048576u);
  EXPECT_EQ(change.index, "index.html");
}

TEST(Aonbharrd, SetTenantRefusesWhatAddTenantDoes) {
  const auto [stateless, without] = run("set-tenant --tenant-id acme --tenant-fallback /index.html");
  EXPECT_EQ(stateless, 2) << without;
  EXPECT_NE(without.find("cluster.state"), std::string::npos) << without;
  const dannan::test::TempDir state;
  const auto [nothing, said] = run("set-tenant --cluster-state " + state.path().string() + " --tenant-id acme");
  EXPECT_EQ(nothing, 2) << said;
  EXPECT_FALSE(std::filesystem::exists(state.path() / "tenants.d"));

  const dannan::test::TempDir own;
  const bool root = ::geteuid() == 0;
  if (root) {
    ASSERT_EQ(::chown(own.path().c_str(), 1, 1), 0);
  }
  const std::string other = root ? own.path().string() : "/";
  const auto [code, printed] = run("set-tenant --cluster-state " + other + " --tenant-id acme --tenant-fallback /index.html");
  EXPECT_EQ(code, 1) << printed;
  EXPECT_FALSE(std::filesystem::exists(std::filesystem::path(other) / "tenants.d"));
}

namespace {

// The daemon left running, both its streams read here. Every wait is bounded, and one still running
// when this goes is killed.
class RunningDaemon {
 public:
  RunningDaemon(std::vector<std::string> arguments, std::vector<std::string> environment) {
    arguments.insert(arguments.begin(), AONBHARRD_BINARY);
    std::array<int, 2> ends{};
    if (::pipe2(ends.data(), O_CLOEXEC) != 0) return;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, ends[1], STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&actions, ends[1], STDERR_FILENO);
    if (::posix_spawn(&_pid, AONBHARRD_BINARY, &actions, nullptr, pointers(arguments).data(), pointers(environment).data()) != 0) _pid = -1;
    posix_spawn_file_actions_destroy(&actions);
    ::close(ends[1]);
    _output = ends[0];
  }
  ~RunningDaemon() {
    if (_pid > 0) {
      ::kill(_pid, SIGKILL);
      ::waitpid(_pid, nullptr, 0);
    }
    if (_output >= 0) ::close(_output);
  }
  RunningDaemon(const RunningDaemon&) = delete;
  RunningDaemon& operator=(const RunningDaemon&) = delete;

  // Reads until a whole line holds `text`, and gives that line; empty when the output ends or
  // the wait does first.
  std::string line_with(std::string_view text) {
    do {
      const auto at = _printed.find(text);
      const auto end = at == std::string::npos ? at : _printed.find('\n', at);
      if (end != std::string::npos) return _printed.substr(at, end - at);
    } while (read_more());
    return {};
  }

  // Sends SIGTERM and reads to the end of the output: the exit code, or -1 for any other end.
  int stop() {
    if (_pid <= 0) return -1;
    ::kill(_pid, SIGTERM);
    while (read_more()) {
    }
    if (!_ended) return -1;
    int status = 0;
    ::waitpid(_pid, &status, 0);
    _pid = -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  }

  const std::string& printed() const { return _printed; }

 private:
  static constexpr int wait_ms = 60000;

  static std::vector<char*> pointers(std::vector<std::string>& texts) {
    std::vector<char*> out;
    for (auto& text : texts) out.push_back(text.data());
    out.push_back(nullptr);
    return out;
  }

  bool read_more() {
    pollfd waited{_output, POLLIN, 0};
    if (::poll(&waited, 1, wait_ms) <= 0) return false;
    std::array<char, 4096> buffer{};
    const auto got = ::read(_output, buffer.data(), buffer.size());
    _ended = got <= 0;
    if (!_ended) _printed.append(buffer.data(), static_cast<std::size_t>(got));
    return !_ended;
  }

  pid_t _pid = -1;
  int _output = -1;
  bool _ended = false;
  std::string _printed;
};

// The status line of a GET of `path`, with `fields` besides, from a loopback port over plain HTTP, empty for no answer.
std::string status_line(int port, const std::string& path, const std::string& fields = {}) {
  const int connection = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (connection < 0) return {};
  const timeval bound{10, 0};
  ::setsockopt(connection, SOL_SOCKET, SO_RCVTIMEO, &bound, sizeof bound);
  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_port = htons(static_cast<uint16_t>(port));
  to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  std::string answer;
  const std::string request = "GET " + path + " HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n" + fields + "\r\n";
  if (::connect(connection, reinterpret_cast<const sockaddr*>(&to), sizeof to) == 0 &&
      ::send(connection, request.data(), request.size(), MSG_NOSIGNAL) == static_cast<ssize_t>(request.size())) {
    std::array<char, 1024> buffer{};
    for (ssize_t got = 0; answer.find("\r\n") == std::string::npos && (got = ::recv(connection, buffer.data(), buffer.size(), 0)) > 0;)
      answer.append(buffer.data(), static_cast<std::size_t>(got));
  }
  ::close(connection);
  return answer.substr(0, answer.find("\r\n"));
}

// A new member's home as the README's steps leave it: the shipped configuration, and beside it only what
// the file leaves to the operator, the bound on the store and this machine's paths and ports.
struct ShippedMember {
  ShippedMember() {
    using std::filesystem::perms;
    for (const char* name : {"state", "data", "credentials"}) {
      std::filesystem::create_directory(home.path() / name);
      std::filesystem::permissions(home.path() / name, perms::owner_all);
    }
    std::ofstream(at("cluster.key")) << "a test's cluster";
    std::filesystem::permissions(at("cluster.key"), perms::owner_read | perms::owner_write);
    given = {"--config",
             AONBHARR_EXAMPLE_CONFIG,
             "--cluster-state",
             at("state"),
             "--cluster-key",
             at("cluster.key"),
             "--cluster-listen-address",
             "127.0.0.1",
             "--storage-data-path",
             at("data"),
             "--storage-data-limit",
             "1000000000",
             "--https-listen-port",
             "0",
             "--operations-listen-port",
             "0"};
    // The custody made once the configuration and the key are in place, its root printed once, alone on
    // stdout, and kept as the credential the file names, where systemd would leave it.
    std::string init = "--init-custody";
    for (const auto& each : given) init += " " + each;
    const auto [status, root] = run_apart(init);
    made = status;
    std::ofstream(at("credentials") + "/aonbharr-custody") << root;
  }
  std::string at(const char* name) const { return (home.path() / name).string(); }
  std::string credentials() const { return "CREDENTIALS_DIRECTORY=" + at("credentials"); }

  dannan::test::TempDir home;
  std::vector<std::string> given;
  int made = -1;
};

// The operations port in the daemon's line that says it is up, 0 for none.
int operations_port(const std::string& up) {
  const std::string_view before = "operations on port ";
  const auto port = up.find(before);
  return port == std::string::npos ? 0 : std::stoi(up.substr(port + before.size()));
}

}  // namespace

// The whole composition root, on the file an operator is given. Beside it is only what the file leaves
// to them: the bound on the store, and this machine's paths and ports in place of the system's.
TEST(Aonbharrd, StartsOnTheShippedConfigurationAnswersHealthAndStopsCleanly) {
  const ShippedMember member;
  ASSERT_EQ(member.made, 0);
  RunningDaemon daemon(member.given, {member.credentials()});
  const auto up = daemon.line_with(" is up: files on port ");
  ASSERT_NE(up, "") << daemon.printed();
  const int operations = operations_port(up);
  ASSERT_NE(operations, 0) << up;
  // The listeners open before the store is writable, and /health is 503 until it is. Another process's
  // state has no event to wait on here, so it is asked again, as a proxy's check asks, to a deadline.
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
  std::string health = status_line(operations, "/health");
  while (health == "HTTP/1.1 503 Service Unavailable" && std::chrono::steady_clock::now() < deadline) {
    ::poll(nullptr, 0, 50);
    health = status_line(operations, "/health");
  }
  EXPECT_EQ(health, "HTTP/1.1 200 OK") << daemon.printed();
  EXPECT_EQ(daemon.stop(), 0) << daemon.printed();
}

// A member whose issuer is out of reach starts, and says to that issuer's token that it cannot tell
// (503), while a token of another issuer, or none, is nobody's (401).
TEST(Aonbharrd, AnIssuerOutOfReachStopsNoStartAndItsTokensAre503) {
  const ShippedMember member;
  ASSERT_EQ(member.made, 0);
  auto given = member.given;
  given.insert(given.end(), {"--admin-issuers", "https://127.0.0.1:1"});
  RunningDaemon daemon(given, {member.credentials()});
  const auto up = daemon.line_with(" is up: files on port ");
  const int operations = operations_port(up);
  ASSERT_NE(operations, 0) << daemon.printed();
  const auto key = dannan::identity::SigningKey::generate(dannan::identity::SigningAlgorithm::es256);
  const auto bearing = [&key](const std::string& issuer) {
    return "Authorization: Bearer " +
           lugh::client::testing::sign_access_token(key, "k1",
                                                    {{"iss", issuer},
                                                     {"sub", "u1"},
                                                     {"aud", "aonbharr"},
                                                     {"client_id", "console"},
                                                     {"exp", 4'000'000'000},
                                                     {"jti", "j1"},
                                                     {"scope", "aonbharr:read"}}) +
           "\r\n";
  };
  EXPECT_EQ(status_line(operations, "/api/v1/tenants", bearing("https://127.0.0.1:1")), "HTTP/1.1 503 Service Unavailable") << daemon.printed();
  EXPECT_EQ(status_line(operations, "/api/v1/tenants", bearing("https://other.example")), "HTTP/1.1 401 Unauthorized");
  EXPECT_EQ(status_line(operations, "/api/v1/tenants"), "HTTP/1.1 401 Unauthorized");
  EXPECT_EQ(daemon.stop(), 0) << daemon.printed();
}
