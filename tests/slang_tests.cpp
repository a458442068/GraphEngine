#include "graph_engine/shader/slang_compiler.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstdint>

TEST_CASE("Slang compiles a compute shader to SPIR-V") {
    constexpr auto source = R"(
        [shader("compute")]
        [numthreads(1, 1, 1)]
        void main(uint3 id : SV_DispatchThreadID) {}
    )";
    const auto spirv = graph_engine::shader::SlangCompiler{}.compile_spirv(source, "main");
    REQUIRE_FALSE(spirv.empty());
    REQUIRE(spirv.front() == 0x07230203U);
}

TEST_CASE("Slang preserves source diagnostics") {
    using Catch::Matchers::ContainsSubstring;
    REQUIRE_THROWS_WITH(
        graph_engine::shader::SlangCompiler{}.compile_spirv("not valid Slang", "main"),
        ContainsSubstring("load Slang module"));
}
