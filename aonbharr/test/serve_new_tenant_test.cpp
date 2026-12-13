//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The file `aonbharrd add-tenant` leaves, against the note TODO/2026-12-07-namespace-and-entries.md
// ("The first tenants"): one format 2 record named by the tenant's id, holding the key's verifier and
// never the key; durable before the key is given; a name already waiting never replaced. The token is
// the one a request presents (RFC 6750 2.1, serve/upload_key.h). And the change `set-tenant` leaves
// ("A single-page app", "Changing a tenant"): one waits for a tenant, and is never replaced.

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/serve/new_tenant.h"
#include "aonbharr/serve/upload_key.h"
#include "dannan/encoding/base.h"
#include "dannan/test/fixtures/sim/disk.h"
#include "dannan/test/fixtures/sim/world.h"

namespace aonbharr::serve {
namespace {

namespace sim = dannan::test::sim;
using dannan::identity::Secret;

const dannan::storage::Path directory = "/var/lib/aonbharr/tenants.d";

NewTenant acme() {
  NewTenant out;
  out.id = "acme";
  out.key_id = "first";
  out.tenant.hosts = {"acme.org", "www.acme.org"};
  out.tenant.entries_max = 1000;
  out.tenant.upload_max = 1 << 20;
  return out;
}

Secret secret(uint8_t fill) {
  const std::vector<uint8_t> bytes(upload_secret_bytes, fill);
  return Secret(std::span<const uint8_t>(bytes));
}

std::string text_of(const Secret& token) { return {reinterpret_cast<const char*>(token.reveal().data()), token.size()}; }

class ServeNewTenant : public ::testing::Test {
 protected:
  std::vector<uint8_t> contents(const std::string& name) {
    auto file = disk.open(directory / name, dannan::storage::OpenMode::reading());
    if (!file.ok()) return {};
    std::vector<uint8_t> out(file.value()->size().or_throw());
    (void)file.value()->read_at(0, out).or_throw();
    return out;
  }
  size_t waiting() {
    const auto listed = disk.list(directory);
    return listed.ok() ? listed.value().size() : 0;
  }

  sim::World world{3};
  sim::Disk disk{world.random};
};

TEST_F(ServeNewTenant, LeavesARecordItsTokenOpens) {
  const auto token = text_of(leave_new_tenant(acme(), secret(7), directory, disk));
  EXPECT_EQ(token, "first." + dannan::encoding::base64url(std::vector<uint8_t>(upload_secret_bytes, 7)));

  const auto left = contents("acme");
  ASSERT_FALSE(left.empty());
  const auto tenant = names::decode_tenant(left);
  EXPECT_EQ(tenant.hosts, acme().tenant.hosts);
  EXPECT_EQ(tenant.entries_max, 1000u);
  EXPECT_EQ(tenant.upload_max, 1u << 20);
  ASSERT_EQ(tenant.upload_keys.size(), 1u);
  EXPECT_EQ(tenant.upload_keys[0].scope, "/");
  const auto field = "Bearer " + token;
  EXPECT_EQ(check_upload_key({field}, "acme", tenant, "/a/b").end, KeyEnd::granted);
  EXPECT_EQ(waiting(), 1u) << "no temporary name stays";
}

TEST_F(ServeNewTenant, TheFileHoldsNoKey) {
  const auto token = text_of(leave_new_tenant(acme(), secret(7), directory, disk));
  const auto left = contents("acme");
  ASSERT_FALSE(left.empty());
  const std::string_view text(reinterpret_cast<const char*>(left.data()), left.size());
  EXPECT_EQ(text.find(std::string(8, '\x07')), std::string_view::npos);
  EXPECT_EQ(text.find(token.substr(token.find('.') + 1)), std::string_view::npos);
}

TEST_F(ServeNewTenant, ANameWaitingIsNeverReplaced) {
  (void)leave_new_tenant(acme(), secret(7), directory, disk);
  const auto before = contents("acme");
  ASSERT_FALSE(before.empty());
  try {
    (void)leave_new_tenant(acme(), secret(8), directory, disk);
    ADD_FAILURE() << "a second record was taken";
  } catch (const std::filesystem::filesystem_error& error) {
    EXPECT_EQ(error.code(), std::errc::file_exists) << error.what();
  }
  EXPECT_EQ(contents("acme"), before);
  EXPECT_EQ(waiting(), 1u);
}

TEST_F(ServeNewTenant, IsDurableOnceTheTokenIsGiven) {
  (void)leave_new_tenant(acme(), secret(7), directory, disk);
  disk.crash();
  EXPECT_NO_THROW((void)names::decode_tenant(contents("acme")));
}

TEST_F(ServeNewTenant, GivesNoTokenWhereTheDiskFails) {
  disk.cut_after(0);
  EXPECT_THROW((void)leave_new_tenant(acme(), secret(7), directory, disk), std::runtime_error);
}

TEST_F(ServeNewTenant, WhatARecordCannotCarryLeavesNothing) {
  auto asked = acme();
  asked.id = "../acme";
  EXPECT_THROW((void)leave_new_tenant(asked, secret(7), directory, disk), std::invalid_argument);
  asked = acme();
  asked.key_id = "First Key";
  EXPECT_THROW((void)leave_new_tenant(asked, secret(7), directory, disk), std::invalid_argument);
  asked = acme();
  asked.tenant.hosts = {"www.acme.org", "acme.org"};
  EXPECT_THROW((void)leave_new_tenant(asked, secret(7), directory, disk), names::BadTenant);
  EXPECT_EQ(waiting(), 0u);
}

names::TenantChange policy(const std::string& value) {
  names::TenantChange change;
  change.left = 1765411200;
  change.headers = {{names::SecurityHeader::content_security_policy, value}};
  return change;
}

TEST_F(ServeNewTenant, LeavesAChangeBesideTheRecord) {
  (void)leave_new_tenant(acme(), secret(7), directory, disk);
  EXPECT_EQ(leave_tenant_change("acme", policy("default-src 'self'"), directory, disk), directory / "acme.change");
  disk.crash();  // it is durable once the command says it is left
  EXPECT_EQ(waiting(), 2u);
  EXPECT_EQ(names::decode_tenant_change(contents("acme.change")), policy("default-src 'self'"));
}

TEST_F(ServeNewTenant, AChangeWaitingIsNeverReplaced) {
  (void)leave_tenant_change("acme", policy("a"), directory, disk);
  try {
    (void)leave_tenant_change("acme", policy("b"), directory, disk);
    ADD_FAILURE() << "a second change was taken";
  } catch (const std::filesystem::filesystem_error& error) {
    EXPECT_EQ(error.code(), std::errc::file_exists) << error.what();
    EXPECT_NE(std::string(error.what()).find("acme.change"), std::string::npos) << error.what();
  }
  EXPECT_EQ(names::decode_tenant_change(contents("acme.change")), policy("a"));
  EXPECT_NO_THROW((void)leave_tenant_change("zed", policy("b"), directory, disk)) << "another tenant's is its own";
  EXPECT_EQ(waiting(), 2u);
}

TEST_F(ServeNewTenant, AChangeNoRecordCouldCarryLeavesNothing) {
  EXPECT_THROW((void)leave_tenant_change("../acme", policy("a"), directory, disk), std::invalid_argument);
  EXPECT_THROW((void)leave_tenant_change("acme", policy("a\n"), directory, disk), names::BadTenant);
  EXPECT_THROW((void)leave_tenant_change("acme", names::TenantChange{}, directory, disk), names::BadTenant);
  disk.cut_after(0);
  EXPECT_THROW((void)leave_tenant_change("acme", policy("a"), directory, disk), std::runtime_error);
  disk.crash();
  EXPECT_EQ(waiting(), 0u);
}

}  // namespace
}  // namespace aonbharr::serve
