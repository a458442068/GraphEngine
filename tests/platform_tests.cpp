#include "graph_engine/platform/vulkan_barriers.hpp"
#include "graph_engine/platform/vulkan_pipeline_layout.hpp"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("root signature produces Vulkan descriptor set plans") {
    using namespace graph_engine::shader;
    Program vertex{Stage::vertex, {}, {}, {{"Camera", "ConstantBuffer", "PerView"}}, {}};
    Program fragment{Stage::fragment, {}, {},
        {{"Camera", "ConstantBuffer", "PerView"},
         {"Albedo", "Texture2D", "PerMaterial"},
         {"LinearSampler", "SamplerState", "PerMaterial"}}, {}};
    const auto signature = RootSignatureCompiler{}.compile({vertex, fragment});
    const auto sets = graph_engine::platform::plan_descriptor_sets(signature);
    REQUIRE(sets.size() == 3);
    REQUIRE(sets[0].bindings.empty());
    REQUIRE(sets[1].bindings.size() == 1);
    REQUIRE(sets[1].bindings[0].type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
    REQUIRE(sets[1].bindings[0].stages ==
        (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT));
    REQUIRE(sets[2].bindings.size() == 2);
}

TEST_CASE("resource states map to synchronization2 scopes") {
    using graph_engine::platform::resource_state_scope;
    using graph_engine::render::ResourceState;
    const auto shader = resource_state_scope(ResourceState::shader_read);
    REQUIRE((shader.access & VK_ACCESS_2_SHADER_READ_BIT) != 0);
    REQUIRE(shader.layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    const auto transfer = resource_state_scope(ResourceState::transfer_destination);
    REQUIRE(transfer.stages == VK_PIPELINE_STAGE_2_COPY_BIT);
    REQUIRE(transfer.layout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    const auto present = resource_state_scope(ResourceState::present);
    REQUIRE(present.layout == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
}
