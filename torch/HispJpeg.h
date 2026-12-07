// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstdint>
#include <vector>

namespace marie {
bool encodeJpeg(const std::vector<uint8_t>& nv12, unsigned width, unsigned height,
                unsigned quality, int orientation,
                std::vector<uint8_t>& jpeg);
}
