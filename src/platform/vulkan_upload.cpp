#include "graph_engine/platform/vulkan_upload.hpp"

#include <algorithm>
#include <stdexcept>
#include <vector>

namespace graph_engine::platform {
namespace {

void check(VkResult result, const char* operation) {
    if (result != VK_SUCCESS) throw std::runtime_error(operation);
}

std::size_t target_count(const asset::UploadBatch& batch, asset::UploadTarget target) {
    std::size_t result = 0;
    for (const auto& command : batch.commands)
        if (command.target == target) result = std::max(result, std::size_t{command.target_index} + 1);
    return result;
}

} // namespace

VulkanUpload::VulkanUpload(const VulkanContext& context, const VmaAllocatorOwner& allocator,
                           const asset::UploadBatch& batch)
    : device_(context.device()), allocator_(&allocator) {
    if (batch.staging.empty() || batch.commands.empty())
        throw std::invalid_argument("Vulkan upload batch cannot be empty");
    primitives_.resize(std::max(target_count(batch, asset::UploadTarget::vertex_buffer),
                                target_count(batch, asset::UploadTarget::index_buffer)));
    textures_.resize(target_count(batch, asset::UploadTarget::image));
    try {
        staging_ = allocator.create_buffer(batch.staging.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VMA_MEMORY_USAGE_AUTO,
            static_cast<VmaAllocationCreateFlags>(VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT));
        allocator.copy_to(staging_, batch.staging);

        for (const auto& command : batch.commands) {
            if (command.source_offset + command.size > batch.staging.size() || command.size == 0)
                throw std::out_of_range("upload command source is invalid");
            if (command.target == asset::UploadTarget::vertex_buffer) {
                auto& destination = primitives_.at(command.target_index).vertices;
                if (destination.buffer) throw std::invalid_argument("duplicate vertex upload target");
                destination = allocator.create_buffer(command.size,
                    VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                    VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE);
            } else if (command.target == asset::UploadTarget::index_buffer) {
                auto& destination = primitives_.at(command.target_index).indices;
                if (destination.buffer) throw std::invalid_argument("duplicate index upload target");
                destination = allocator.create_buffer(command.size,
                    VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                    VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE);
            } else {
                auto& texture = textures_.at(command.target_index);
                if (texture.image.image || command.width == 0 || command.height == 0)
                    throw std::invalid_argument("invalid image upload target");
                const VkImageCreateInfo image_info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, nullptr, 0,
                    VK_IMAGE_TYPE_2D, VK_FORMAT_R8G8B8A8_SRGB, {command.width, command.height, 1},
                    1, 1, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                    VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                    VK_SHARING_MODE_EXCLUSIVE, 0, nullptr, VK_IMAGE_LAYOUT_UNDEFINED};
                texture.image = allocator.create_image(image_info, VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE);
                texture.width = command.width;
                texture.height = command.height;
                const VkImageViewCreateInfo view_info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0,
                    texture.image.image, VK_IMAGE_VIEW_TYPE_2D, VK_FORMAT_R8G8B8A8_SRGB,
                    {}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
                check(vkCreateImageView(device_, &view_info, nullptr, &texture.view),
                      "create uploaded image view");
            }
        }

        const VkCommandPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
            VK_COMMAND_POOL_CREATE_TRANSIENT_BIT, context.graphics_queue_family()};
        check(vkCreateCommandPool(device_, &pool_info, nullptr, &command_pool_),
              "create upload command pool");
        const VkCommandBufferAllocateInfo allocate_info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            nullptr, command_pool_, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        check(vkAllocateCommandBuffers(device_, &allocate_info, &command_buffer_),
              "allocate upload command buffer");
        const VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
            VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
        check(vkBeginCommandBuffer(command_buffer_, &begin), "begin upload command buffer");

        std::vector<VkImageMemoryBarrier2> image_starts;
        for (const auto& texture : textures_) if (texture.image.image) {
            image_starts.push_back({VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, nullptr,
                VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_COPY_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_QUEUE_FAMILY_IGNORED,
                VK_QUEUE_FAMILY_IGNORED, texture.image.image,
                {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}});
        }
        if (!image_starts.empty()) {
            const VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO, nullptr, 0, 0, nullptr,
                0, nullptr, static_cast<std::uint32_t>(image_starts.size()), image_starts.data()};
            vkCmdPipelineBarrier2(command_buffer_, &dependency);
        }

        for (const auto& command : batch.commands) {
            if (command.target == asset::UploadTarget::image) {
                const VkBufferImageCopy copy{command.source_offset, 0, 0,
                    {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0},
                    {command.width, command.height, 1}};
                vkCmdCopyBufferToImage(command_buffer_, staging_.buffer,
                    textures_[command.target_index].image.image,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
            } else {
                const auto destination = command.target == asset::UploadTarget::vertex_buffer
                    ? primitives_[command.target_index].vertices.buffer
                    : primitives_[command.target_index].indices.buffer;
                const VkBufferCopy copy{command.source_offset, 0, command.size};
                vkCmdCopyBuffer(command_buffer_, staging_.buffer, destination, 1, &copy);
            }
        }

        std::vector<VkBufferMemoryBarrier2> buffer_ends;
        for (const auto& primitive : primitives_) {
            if (primitive.vertices.buffer)
                buffer_ends.push_back({VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2, nullptr,
                    VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT, VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT,
                    VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
                    primitive.vertices.buffer, 0, VK_WHOLE_SIZE});
            if (primitive.indices.buffer)
                buffer_ends.push_back({VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2, nullptr,
                    VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT, VK_ACCESS_2_INDEX_READ_BIT,
                    VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
                    primitive.indices.buffer, 0, VK_WHOLE_SIZE});
        }
        std::vector<VkImageMemoryBarrier2> image_ends;
        for (const auto& texture : textures_) if (texture.image.image) {
            image_ends.push_back({VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, nullptr,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, texture.image.image,
                {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}});
        }
        const VkDependencyInfo finish{VK_STRUCTURE_TYPE_DEPENDENCY_INFO, nullptr, 0, 0, nullptr,
            static_cast<std::uint32_t>(buffer_ends.size()), buffer_ends.data(),
            static_cast<std::uint32_t>(image_ends.size()), image_ends.data()};
        vkCmdPipelineBarrier2(command_buffer_, &finish);
        check(vkEndCommandBuffer(command_buffer_), "end upload command buffer");
    } catch (...) {
        release();
        throw;
    }
}

VulkanUpload::~VulkanUpload() { release(); }

void VulkanUpload::release_staging() noexcept {
    if (staging_.buffer) allocator_->destroy(staging_);
    staging_ = {};
}

void VulkanUpload::release() noexcept {
    release_staging();
    if (command_pool_) vkDestroyCommandPool(device_, command_pool_, nullptr);
    command_pool_ = VK_NULL_HANDLE;
    command_buffer_ = VK_NULL_HANDLE;
    for (auto& texture : textures_) {
        if (texture.view) vkDestroyImageView(device_, texture.view, nullptr);
        allocator_->destroy(texture.image);
    }
    textures_.clear();
    for (auto& primitive : primitives_) {
        allocator_->destroy(primitive.vertices);
        allocator_->destroy(primitive.indices);
    }
    primitives_.clear();
}

std::shared_ptr<VulkanUpload> prepare_upload(const VulkanContext& context,
                                             const VmaAllocatorOwner& allocator,
                                             const asset::UploadBatch& batch) {
    return std::make_shared<VulkanUpload>(context, allocator, batch);
}

} // namespace graph_engine::platform
