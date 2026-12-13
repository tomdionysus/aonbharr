//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// TODO/2026-12-07-namespace-and-entries.md: "Tenants" (a host two tenants claim is served by
// neither), "Reads, writes and bounds" (the index rule, a second lookup only on a miss), "A
// single-page app" (the fallback last, its exceptions matched as a scope is), and the tenant record's upload key scope, matched at segment boundaries. RFC
// 9110 7.2 (Host is uri-host and an optional port) and 4.2.3 (the host compared without case); RFC 3986 3.2.3 (port is digits, possibly none); RFC 6125 6.4.3
// (a wildcard is the whole left label and covers one label).

#include <gtest/gtest.h>

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/path.h"
#include "aonbharr/names/route.h"

namespace aonbharr::names {
namespace {

Tenant serving(std::vector<std::string> hosts) {
  Tenant tenant;
  tenant.hosts = std::move(hosts);
  return tenant;
}

ReadRules indexed(std::string index) { return ReadRules{std::move(index), {}, {}}; }

HostTable table() {
  return HostTable({
      {"acme", serving({"example.org", "www.example.org"})},
      {"wild", serving({"*.example.org"})},
      {"other", serving({"other.net"})},
  });
}

TEST(NamesRoute, SelectsTheTenantAHostNames) {
  const HostTable hosts = table();
  const std::vector<std::pair<std::string, std::string>> selected = {
      {"example.org", "acme"},   {"EXAMPLE.org", "acme"},       {"example.org:443", "acme"},   {"example.org:", "acme"},
      {"example.org.", "acme"},  {"example.org.:8080", "acme"}, {"example.org:65535", "acme"}, {"www.example.org", "acme"},
      {"a.example.org", "wild"}, {"A.Example.Org", "wild"},     {"other.net", "other"},
  };
  for (const auto& [field, tenant] : selected) EXPECT_EQ(hosts.select(field), std::optional<std::string>(tenant)) << field;
}

TEST(NamesRoute, SelectsNothingForWhatNoTenantServes) {
  const HostTable hosts = table();
  const std::vector<std::string> none = {
      "",
      ".",
      ":443",
      "unknown.org",
      "a.b.example.org",
      "org",
      "*.example.org",
      "example.org..",
      "example.org:65536",
      "example.org:123456",
      "example.org:x",
      "example.org:-1",
      "example.org:443:443",
      "exa%6Dple.org",
      "example org",
      "[::1]",
      "[::1]:443",
      "example.org\r",
      std::string(host_field_max_bytes + 1, 'a'),
  };
  for (const auto& field : none) EXPECT_EQ(hosts.select(field), std::nullopt) << field;
}

TEST(NamesRoute, ServesAHostTwoTenantsClaimFromNeither) {
  const HostTable hosts({
      {"x", serving({"*.shared.org", "only-x.org", "shared.org"})},
      {"y", serving({"*.shared.org", "shared.org"})},
      {"z", serving({"shared.org"})},
  });
  EXPECT_EQ(hosts.select("shared.org"), std::nullopt);
  EXPECT_EQ(hosts.select("a.shared.org"), std::nullopt);
  EXPECT_EQ(hosts.select("only-x.org"), std::optional<std::string>("x"));
  const std::vector<HostConflict> expected = {
      {"*.shared.org", {"x", "y"}},
      {"shared.org", {"x", "y", "z"}},
  };
  EXPECT_EQ(hosts.conflicts(), expected);
}

TEST(NamesRoute, PlansTheIndexRuleLookups) {
  EXPECT_EQ(plan_read("/a/b", indexed("index.html")), (ReadPlan{"/a/b", "/a/b/index.html", true}));
  EXPECT_EQ(plan_read("/a/", indexed("index.html")), (ReadPlan{"/a/", "/a/index.html", false}));
  EXPECT_EQ(plan_read("/", indexed("index.html")), (ReadPlan{"/", "/index.html", false}));
  EXPECT_EQ(plan_read("/", indexed("default%20page.htm")), (ReadPlan{"/", "/default%20page.htm", false}));
  EXPECT_EQ(plan_read("/a/b", indexed("")), (ReadPlan{"/a/b", std::nullopt, false}));
  EXPECT_EQ(plan_read("/a/", indexed("")), (ReadPlan{"/a/", std::nullopt, false}));

  const std::string fits = "/" + std::string(path_max_bytes - 1 - 11, 'p');
  EXPECT_EQ(plan_read(fits, indexed("index.html")), (ReadPlan{fits, fits + "/index.html", true}));
  const std::string over = fits + "p";
  EXPECT_EQ(plan_read(over, indexed("index.html")), (ReadPlan{over, std::nullopt, false}));
}

// "A single-page app", "The fallback": the path, the index rule, then the fallback, if no excepted
// prefix covers the path.
TEST(NamesRoute, PlansTheFallbackLast) {
  const ReadRules rules{"index.html", "/index.html", {"/.well-known", "/assets/"}};
  EXPECT_EQ(plan_read("/a/b", rules), (ReadPlan{"/a/b", "/a/b/index.html", true, "/index.html"}));
  EXPECT_EQ(plan_read("/users/j.smith", rules), (ReadPlan{"/users/j.smith", "/users/j.smith/index.html", true, "/index.html"}));
  EXPECT_EQ(plan_read("/a/", rules), (ReadPlan{"/a/", "/a/index.html", false, "/index.html"}));
  EXPECT_EQ(plan_read("/assets/gone.js", rules), (ReadPlan{"/assets/gone.js", "/assets/gone.js/index.html", true, std::nullopt}));
  EXPECT_EQ(plan_read("/.well-known", rules).fallback, std::nullopt);
  EXPECT_EQ(plan_read("/.well-known/a", rules).fallback, std::nullopt);
  EXPECT_EQ(plan_read("/.well-knowns", rules).fallback, std::optional<std::string>("/index.html"));

  // A key is looked up once.
  EXPECT_EQ(plan_read("/", rules), (ReadPlan{"/", "/index.html", false, std::nullopt}));
  EXPECT_EQ(plan_read("/index.html", rules).fallback, std::nullopt);

  // Without the index rule, and where the index's key would be too long.
  EXPECT_EQ(plan_read("/a", (ReadRules{"", "/app.html", {}})), (ReadPlan{"/a", std::nullopt, false, "/app.html"}));
  const std::string longest = "/" + std::string(path_max_bytes - 1, 'p');
  EXPECT_EQ(plan_read(longest, rules), (ReadPlan{longest, std::nullopt, false, "/index.html"}));
}

TEST(NamesRoute, TakesItsRulesFromTheRecord) {
  Tenant tenant = serving({"a.org"});
  tenant.index = "home.html";
  tenant.fallback = "/app.html";
  tenant.fallback_except = {"/assets/"};
  EXPECT_EQ(rules_of(tenant), (ReadRules{"home.html", "/app.html", {"/assets/"}}));
}

TEST(NamesRoute, CoversPathsAtSegmentBoundaries) {
  const std::vector<std::pair<std::string, std::string>> covered = {
      {"/", "/"},         {"/", "/a/b"},       {"/site/", "/site/"},   {"/site/", "/site/a"}, {"/site/", "/site/a/b"},
      {"/site", "/site"}, {"/site", "/site/"}, {"/site", "/site/a/b"},
  };
  for (const auto& [scope, path] : covered) EXPECT_TRUE(scope_covers(scope, path)) << scope << " " << path;
  const std::vector<std::pair<std::string, std::string>> not_covered = {
      {"/site/", "/site"}, {"/site/", "/sites/a"}, {"/site", "/sites"}, {"/site", "/sit"}, {"/site", "/"}, {"/a/b", "/a"}, {"/a/b", "/a/bc"}, {"", "/a"},
  };
  for (const auto& [scope, path] : not_covered) EXPECT_FALSE(scope_covers(scope, path)) << scope << " " << path;
}

}  // namespace
}  // namespace aonbharr::names
