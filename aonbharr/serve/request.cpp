//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/request.h"

#include <utility>

#include "aonbharr/names/path.h"
#include "dannan/encoding/base.h"

namespace aonbharr::serve {

using dannan::http::Exchange;
using dannan::http::Response;
using dannan::http::Status;
using Field = boost::beast::http::field;

Response plain(Status status, std::string_view reason) {
  Response out;
  out.status = status;
  out.headers.set(Field::content_type, "text/plain; charset=utf-8");
  out.body = std::string(reason) + "\n";
  return out;
}

void refuse(Exchange& exchange, Status status, std::string_view reason) { exchange.respond(plain(status, reason)); }

void try_again(Exchange& exchange, std::string_view reason) {
  auto out = plain(Status::service_unavailable, reason);
  out.headers.set(Field::retry_after, "1");
  exchange.respond(std::move(out));
}

std::string entity_tag(const names::Entry& entry) { return "\"" + dannan::encoding::hex(entry.content.id) + "\""; }

std::optional<Target> read_target(Exchange& exchange, std::shared_ptr<const names::Tenants> tenants) {
  const auto refused = [&exchange](Status status, std::string_view reason) {
    refuse(exchange, status, reason);
    return std::nullopt;
  };
  const auto& head = exchange.head();
  if (head.count(Field::host) != 1) return refused(Status::bad_request, "a request names its Host exactly once");
  const std::string_view host(head[Field::host].data(), head[Field::host].size());
  const std::string_view target(head.target().data(), head.target().size());

  Target out;
  const auto question = target.find('?');
  if (question != std::string_view::npos) out.query = target.substr(question);
  try {
    out.path = names::normalise_path(target.substr(0, question));
  } catch (const names::BadPath& why) {
    return refused(Status::bad_request, why.what());
  }
  if (!tenants) {
    try_again(exchange, "the server is starting");
    return std::nullopt;
  }
  const auto tenant = tenants->hosts.select(host);
  if (!tenant) return refused(Status::misdirected_request, "this host is not served here");
  const auto record = tenants->records.find(*tenant);
  out.tenant = record->first;
  out.record = &record->second;
  out.tenants = std::move(tenants);
  return out;
}

void refuse_key(dannan::http::Exchange& exchange, KeyEnd end) {
  const auto refused = refusal(end);
  auto out = plain(static_cast<dannan::http::Status>(refused.status), "this needs a key of the tenant's for this path");
  out.headers.set(boost::beast::http::field::www_authenticate, refused.challenge);
  exchange.respond(std::move(out));
}

dannan::json::object version_of(const dagda::heads::RegisterVersion& version) {
  return {{"stamp", std::to_string(version.stamp)}, {"node", to_string(version.node)}};
}

}  // namespace aonbharr::serve
