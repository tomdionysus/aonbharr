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

namespace {

Response unavailable(std::string_view reason) {
  auto out = plain(Status::service_unavailable, reason);
  out.headers.set(Field::retry_after, "1");
  return out;
}

}  // namespace

void try_again(Exchange& exchange, std::string_view reason) { exchange.respond(unavailable(reason)); }

Response key_refused(KeyEnd end) {
  const auto refused = refusal(end);
  auto out = plain(static_cast<Status>(refused.status), "this needs a key of the tenant's for this path");
  out.headers.set(Field::www_authenticate, refused.challenge);
  return out;
}

Reply::Reply(std::shared_ptr<Exchange> exchange, std::shared_ptr<const names::Tenant> tenant) : _exchange(std::move(exchange)), _tenant(std::move(tenant)) {}

void Reply::respond(Response response) const {
  add_headers(response.headers);
  _exchange->respond(std::move(response));
}

void Reply::refuse(Status status, std::string_view reason) const { respond(plain(status, reason)); }

void Reply::try_again(std::string_view reason) const { respond(unavailable(reason)); }

void Reply::begin(Status status, dannan::http::Headers headers, uint64_t length, std::function<void(bool ok)> ready) const {
  add_headers(headers);
  _exchange->begin(status, std::move(headers), length, std::move(ready));
}

void Reply::add_headers(dannan::http::Headers& headers) const {
  for (const auto& header : _tenant->headers) headers.set(header.name, header.value);
}

std::string entity_tag(const names::Entry& entry) { return "\"" + dannan::encoding::hex(entry.content.id) + "\""; }

std::optional<Target> read_target(const std::shared_ptr<Exchange>& exchange, std::shared_ptr<const names::Tenants> tenants, std::size_t line_bytes) {
  const auto refused = [&exchange](Status status, std::string_view reason) {
    refuse(*exchange, status, reason);
    return std::nullopt;
  };
  const auto& head = exchange->head();
  if (head.count(Field::host) != 1) return refused(Status::bad_request, "a request names its Host exactly once");
  const std::string_view host(head[Field::host].data(), head[Field::host].size());
  const std::string_view target(head.target().data(), head.target().size());
  if (target.size() > line_bytes) return refused(Status::uri_too_long, "the request's target is longer than is taken here");

  const auto question = target.find('?');
  std::string path;
  try {
    path = names::normalise_path(target.substr(0, question));
  } catch (const names::BadPath& why) {
    return refused(Status::bad_request, why.what());
  }
  if (!tenants) {
    try_again(*exchange, "the server is starting");
    return std::nullopt;
  }
  const auto tenant = tenants->hosts.select(host);
  if (!tenant) return refused(Status::misdirected_request, "this host is not served here");
  const auto found = tenants->records.find(*tenant);
  const std::shared_ptr<const names::Tenant> record(std::move(tenants), &found->second);
  std::string query(question == std::string_view::npos ? std::string_view{} : target.substr(question));
  return Target{Reply(exchange, record), found->first, record, std::move(path), std::move(query)};
}

dannan::json::object version_of(const dagda::heads::RegisterVersion& version) {
  return {{"stamp", std::to_string(version.stamp)}, {"node", to_string(version.node)}};
}

}  // namespace aonbharr::serve
