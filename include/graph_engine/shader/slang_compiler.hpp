#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace graph_engine::shader {

class SlangCompiler {
public:
    [[nodiscard]] std::vector<std::uint32_t> compile_spirv(std::string_view source,
                                                           std::string_view entry_point) const;
};

} // namespace graph_engine::shader
