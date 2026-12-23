// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "cdrip.h"
namespace gene {
void encodeCdTrack(CdReader &, const CdTrack &, const QJsonObject &tags,
                   const QString &format, int quality, int output,
                   const std::function<void(int)> &progress);
}
