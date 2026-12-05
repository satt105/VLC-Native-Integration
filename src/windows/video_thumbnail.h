#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace vni
{
// The thumbnail File Explorer shows for a local file, as PNG bytes. Empty when Windows has none.
[[nodiscard]] std::vector<std::byte> ReadShellThumbnail(const std::string& utf8_path, int size = 512);
}
