//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/node/stand_down.h"

#include <filesystem>
#include <stdexcept>
#include <system_error>

#include "dannan/identity/durable_file.h"

namespace aonbharr::node {
namespace {

using Outcome = dannan::membership::StandDown::Outcome;

// What came of one word, and whether its file goes.
struct Said {
  std::string line;
  bool done = true;
  bool warn = false;
};

Said said_of(const std::string& name, const dannan::membership::StandDown& result) {
  switch (result.outcome) {
    case Outcome::stood_down: {
      const auto silent = result.silent_for ? ", unheard for " + std::to_string(result.silent_for->count() / 1000) + " s" : std::string();
      return {name + " is stood down here" + silent + ": stand it down on every other live member as well; until each has, no tenant is added or changed"};
    }
    case Outcome::already_stood_down:
      return {name + " was already stood down here: nothing changed"};
    case Outcome::not_a_member:
      return {name + " is not a member here: nothing to stand down", true, true};
    case Outcome::reachable:
      return {name + " was heard from within dead_after and is not stood down: a member that is up leaves by draining", true, true};
  }
  return {name + ": an outcome not known", true, true};
}

}  // namespace

dannan::storage::Path leave_stand_down(const dannan::identity::NodeId& member, const dannan::storage::Path& directory, dannan::storage::FileSystem& files) {
  const auto path = directory / dannan::identity::to_string(member);
  try {
    dannan::identity::durable_create_file(path, {}, files);
  } catch (const std::filesystem::filesystem_error& error) {
    if (error.code() != std::errc::file_exists) throw std::runtime_error("leaving the word in " + directory.string() + ": " + error.what());
  }
  return path;
}

std::vector<std::string> take_up_stand_downs(const dannan::storage::Path& directory, dannan::storage::FileSystem& files,
                                             const std::function<dannan::membership::StandDown(const dannan::identity::NodeId&)>& stand_down,
                                             const dannan::status::ScopedLogger& log) {
  std::vector<std::string> out;
  const auto listed = files.list(directory);
  if (!listed.ok()) {
    if (listed.error().kind == dannan::storage::ErrorClass::absent) return out;
    out.push_back("the members left to stand down in " + directory.string() + " cannot be listed: " + dannan::storage::describe(listed.error()));
    log.error(out.back());
    return out;
  }
  for (const auto& entry : listed.value()) {
    const auto member = dannan::identity::NodeId::parse(entry.name);
    Said said;
    if (!member) {
      said = {(directory / entry.name).string() + " is not a node's id, and is left alone", false, true};
    } else {
      try {
        said = said_of(entry.name, stand_down(*member));
      } catch (const std::invalid_argument&) {
        said = {entry.name + " is this node: a node does not stand itself down", true, true};
      } catch (const std::exception& error) {
        said = {entry.name + " is not stood down: " + error.what() + "; its word stays, and is taken up again at the next reload", false, true};
      }
    }
    if (said.done) {
      const auto removed = files.remove(directory / entry.name);
      if (!removed.ok() && removed.error().kind != dannan::storage::ErrorClass::absent)
        said.line += "; its word stays, as it could not be removed: " + dannan::storage::describe(removed.error());
    }
    said.warn ? log.warn(said.line) : log.info(said.line);
    out.push_back(std::move(said.line));
  }
  return out;
}

}  // namespace aonbharr::node
