#include "graph_engine/platform/vulkan_upload.hpp"
#include "graph_engine/platform/vulkan_descriptors.hpp"

#include <stdexec/execution.hpp>

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <vector>

int main() {
    using namespace graph_engine;
    platform::VulkanContext context;
    platform::VmaAllocatorOwner allocator(context);
    platform::VulkanTimelineQueue timeline(context);
    async::Runtime runtime(2, 2);
    async::GpuCompletionService completion(runtime);

    asset::UploadBatch batch;
    batch.staging.resize(36);
    batch.commands.push_back({asset::UploadTarget::vertex_buffer, 0, 0, 16});
    batch.commands.push_back({asset::UploadTarget::index_buffer, 0, 16,
                              3 * sizeof(std::uint32_t)});
    batch.commands.push_back({asset::UploadTarget::image, 0, 32, 4, 1, 1});
    auto upload = platform::prepare_upload(context, allocator, batch);
    auto future = upload->submit(completion, timeline);
    const auto [value] = stdexec::sync_wait(std::move(future)).value();
    stdexec::sync_wait(completion.on_empty()).value();
    if (value != 1 || !upload->staging_released() || upload->primitives().size() != 1 ||
        upload->textures().size() != 1)
        return 2;
    shader::Program fragment{shader::Stage::fragment, {}, {},
        {{"Albedo", "Texture2D", "PerMaterial"},
         {"LinearSampler", "SamplerState", "PerMaterial"}}, {}};
    const auto signature = shader::RootSignatureCompiler{}.compile({fragment});
    platform::VulkanPipelineLayout pipeline_layout(context, signature);
    platform::VulkanDescriptorArena descriptors(context, signature, pipeline_layout);
    platform::VulkanSampler sampler(context);
    descriptors.write_image("Albedo", upload->textures().front().view);
    descriptors.write_sampler("LinearSampler", sampler.get());
    if (!descriptors.written("Albedo") || !descriptors.written("LinearSampler")) return 3;
    std::cout << "Vulkan upload timeline: " << value << '\n';
    return 0;
}
