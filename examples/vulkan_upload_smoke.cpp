#include "graph_engine/platform/vulkan_upload.hpp"
#include "graph_engine/platform/vulkan_descriptors.hpp"
#include "graph_engine/platform/vulkan_pipeline.hpp"
#include "graph_engine/shader/slang_compiler.hpp"

#include <stdexec/execution.hpp>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <array>
#include <iostream>
#include <vector>

int run(graph_engine::platform::VulkanContext& context) {
    using namespace graph_engine;
    platform::VmaAllocatorOwner allocator(context);
    platform::VulkanTimelineQueue timeline(context);
    async::Runtime runtime(2, 2);
    async::GpuCompletionService completion(runtime);

    asset::UploadBatch batch;
    batch.staging.resize(116);
    const asset::GltfVertex vertices[]{{{-0.5F, -0.5F, 0.0F}},
                                        {{0.5F, -0.5F, 0.0F}},
                                        {{0.0F, 0.5F, 0.0F}}};
    const std::uint32_t indices[]{0, 1, 2};
    std::memcpy(batch.staging.data(), vertices, sizeof(vertices));
    std::memcpy(batch.staging.data() + 96, indices, sizeof(indices));
    batch.staging[112] = std::byte{0xff};
    batch.staging[115] = std::byte{0xff};
    batch.commands.push_back({asset::UploadTarget::vertex_buffer, 0, 0, sizeof(vertices)});
    batch.commands.push_back({asset::UploadTarget::index_buffer, 0, 96,
                              3 * sizeof(std::uint32_t)});
    batch.commands.push_back({asset::UploadTarget::image, 0, 112, 4, 1, 1});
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

    constexpr auto compute_source = R"(
        [shader("compute")]
        [numthreads(1, 1, 1)]
        void computeMain(uint3 id : SV_DispatchThreadID) {}
    )";
    constexpr auto graphics_source = R"(
        struct VertexInput {
            float3 position : POSITION;
            float3 normal : NORMAL;
            float2 uv : TEXCOORD0;
        };
        struct VertexOutput {
            float4 position : SV_Position;
            float2 uv : TEXCOORD0;
        };
        [shader("vertex")]
        VertexOutput vertexMain(VertexInput input) {
            VertexOutput output;
            output.position = float4(input.position, 1.0);
            output.uv = input.uv;
            return output;
        }
        [shader("fragment")]
        float4 fragmentMain(VertexOutput input) : SV_Target {
            return float4(input.uv, 0.25, 1.0);
        }
    )";
    shader::SlangCompiler compiler;
    const auto compute_spirv = compiler.compile_spirv(compute_source, "computeMain");
    const auto vertex_spirv = compiler.compile_spirv(graphics_source, "vertexMain");
    const auto fragment_spirv = compiler.compile_spirv(graphics_source, "fragmentMain");
    platform::VulkanComputePipeline compute(context, pipeline_layout.get(), compute_spirv,
                                             "main");
    platform::VulkanDepthPipeline depth_pipeline(context, pipeline_layout.get(), vertex_spirv);
    platform::VulkanGraphicsPipeline graphics(context, pipeline_layout.get(), vertex_spirv,
        "main", fragment_spirv, "main", VK_FORMAT_R8G8B8A8_UNORM);

    const VkImageCreateInfo target_info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, nullptr, 0,
        VK_IMAGE_TYPE_2D, VK_FORMAT_R8G8B8A8_UNORM, {64, 64, 1}, 1, 1,
        VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
        VK_SHARING_MODE_EXCLUSIVE, 0, nullptr, VK_IMAGE_LAYOUT_UNDEFINED};
    const auto target = allocator.create_image(target_info, VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE);
    const VkImageCreateInfo depth_info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, nullptr, 0,
        VK_IMAGE_TYPE_2D, VK_FORMAT_D32_SFLOAT, {64, 64, 1}, 1, 1,
        VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_SHARING_MODE_EXCLUSIVE, 0, nullptr,
        VK_IMAGE_LAYOUT_UNDEFINED};
    const auto depth_target = allocator.create_image(depth_info, VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE);
    VkImageView target_view = VK_NULL_HANDLE;
    VkImageView depth_view = VK_NULL_HANDLE;
    const VkImageViewCreateInfo target_view_info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr,
        0, target.image, VK_IMAGE_VIEW_TYPE_2D, VK_FORMAT_R8G8B8A8_UNORM, {},
        {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    if (vkCreateImageView(context.device(), &target_view_info, nullptr, &target_view) != VK_SUCCESS)
        return 4;
    const VkImageViewCreateInfo depth_view_info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr,
        0, depth_target.image, VK_IMAGE_VIEW_TYPE_2D, VK_FORMAT_D32_SFLOAT, {},
        {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1}};
    if (vkCreateImageView(context.device(), &depth_view_info, nullptr, &depth_view) != VK_SUCCESS)
        return 4;
    platform::VulkanCommandList commands(context);
    const VkImageMemoryBarrier2 begin_depth{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, nullptr,
        VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
        VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_QUEUE_FAMILY_IGNORED,
        VK_QUEUE_FAMILY_IGNORED, depth_target.image, {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1}};
    const VkDependencyInfo depth_dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO, nullptr, 0,
        0, nullptr, 0, nullptr, 1, &begin_depth};
    vkCmdPipelineBarrier2(commands.get(), &depth_dependency);
    platform::record_indexed_depth_rendering(commands.get(), depth_pipeline.get(),
        pipeline_layout.get(), descriptors.sets(), upload->primitives().front(), depth_view,
        {64, 64});
    const VkImageMemoryBarrier2 begin_target{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, nullptr,
        VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, target.image,
        {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    const VkDependencyInfo begin_dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO, nullptr, 0,
        0, nullptr, 0, nullptr, 1, &begin_target};
    vkCmdPipelineBarrier2(commands.get(), &begin_dependency);
    platform::record_compute(commands.get(), compute.get(), pipeline_layout.get(), {}, 1);
    platform::record_indexed_rendering(commands.get(), graphics.get(), pipeline_layout.get(),
        descriptors.sets(), upload->primitives().front(), target_view, {64, 64});
    commands.finish();
    auto render_future = completion.submit([&] {
        const auto command = commands.get();
        return timeline.submit(std::span<const VkCommandBuffer>(&command, 1));
    }, [&](std::uint64_t completed) { timeline.wait(completed); });
    const auto [render_value] = stdexec::sync_wait(std::move(render_future)).value();
    platform::VulkanTimelineQueue compute_timeline(context, render::QueueCapability::compute);
    const std::array waits{platform::TimelineWait{timeline.semaphore(), render_value,
                                                   VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT}};
    auto cross_queue = completion.submit([&] {
        return compute_timeline.submit(std::span<const VkCommandBuffer>{}, waits);
    }, [&](std::uint64_t completed) { compute_timeline.wait(completed); });
    const auto [compute_value] = stdexec::sync_wait(std::move(cross_queue)).value();
    stdexec::sync_wait(completion.on_empty()).value();
    vkDestroyImageView(context.device(), depth_view, nullptr);
    vkDestroyImageView(context.device(), target_view, nullptr);
    allocator.destroy(depth_target);
    allocator.destroy(target);
    if (render_value != 2 || compute_value != 1) return 5;
    std::cout << "Vulkan upload/depth+render/compute timeline: " << value << '/' << render_value
              << '/' << compute_value << '\n';
    return 0;
}

int main() {
    try {
        graph_engine::platform::VulkanContext context({.enable_validation = true});
        const auto result = run(context);
        context.shutdown_and_validate();
        std::cout << "Vulkan validation errors: " << context.validation_error_count() << '\n';
        return result;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
