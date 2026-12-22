// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "types.h"
namespace gene {
// A provider-neutral boundary. No provider catalog, account, network, or SDK
// dependency.
class SourceBoundary {
public:
  enum class Source { Local, External };
  Source source = Source::Local;
  bool visualAllowed() const { return source == Source::Local; }
  bool enterExternal(bool reviewApproved, bool localStopped,
                     bool externalStopped) {
    if (!reviewApproved || !localStopped || !externalStopped)
      return false;
    source = Source::External;
    return true;
  }
  void leaveExternal() { source = Source::Local; }
  static bool activationAvailable() { return false; }
};
} // namespace gene
