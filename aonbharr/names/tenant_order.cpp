//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/tenant_order.h"

#include <string>
#include <utility>

namespace aonbharr::names {
namespace {

using dannan::net::Reader;
using dannan::net::Writer;

constexpr uint8_t kind_add = 1;
constexpr uint8_t kind_change = 2;
constexpr uint8_t kind_change_begun = 3;

void write_change(Writer& out, const TenantChange& change) {
  if (change.base) throw BadTenant("tenant order: a change with a base");
  out.bytes(encode(change));
}

TenantChange read_change(Reader& in) {
  auto change = decode_tenant_change(in.view_bytes(tenant_change_max_bytes));
  if (change.base) throw BadTenant("tenant order: a change with a base");
  return change;
}

}  // namespace

dannan::net::Bytes encode(const TenantOrder& order) {
  Writer out;
  out.u8(tenant_order_format);
  if (const auto* add = std::get_if<TenantAdd>(&order)) {
    out.u8(kind_add);
    out.fixed(add->identity);
    out.bytes(encode(add->record));
    return out.take();
  }
  const auto& edit = std::get<TenantEdit>(order);
  out.u8(edit.begun ? kind_change_begun : kind_change);
  write_change(out, edit.change);
  if (edit.begun) {
    out.fixed(edit.begun->identity);
    write_change(out, edit.begun->before);
  }
  return out.take();
}

TenantOrder decode_tenant_order(std::span<const uint8_t> bytes) {
  if (bytes.size() > tenant_order_max_bytes) throw BadTenant("tenant order: past the bound");
  try {
    Reader in(bytes);
    if (in.u8() != tenant_order_format) throw BadTenant("tenant order: an unknown format");
    const uint8_t kind = in.u8();
    TenantOrder out;
    if (kind == kind_add) {
      TenantAdd add;
      add.identity = in.fixed<16>();
      add.record = decode_tenant(in.view_bytes(tenant_max_bytes));
      out = std::move(add);
    } else if (kind == kind_change || kind == kind_change_begun) {
      TenantEdit edit;
      edit.change = read_change(in);
      if (kind == kind_change_begun) {
        auto& begun = edit.begun.emplace();
        begun.identity = in.fixed<16>();
        begun.before = read_change(in);
      }
      out = std::move(edit);
    } else {
      throw BadTenant("tenant order: neither an add nor a change");
    }
    in.finish();
    return out;
  } catch (const dannan::net::DecodeError& error) {
    throw BadTenant(std::string("tenant order: ") + error.what());
  }
}

}  // namespace aonbharr::names
