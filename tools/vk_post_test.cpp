// Tries the Vulkan renderer's picture passes (src/gfx/vulkan/vk_post.cpp) without the game:
// draws a test picture and a made-up depth buffer, runs plain stretching, FSR 1 with and
// without RCAS, the picture filters (ambient occlusion, looks, colour-blind correction) and the light shadows over them, and writes each
// result as a .ppm file into the folder given. Any Vulkan 1.3 driver will do, Mesa's software
// one (lavapipe) included, so it runs on a machine with no GPU:
//
//   c++ -std=c++17 -O1 -Isrc/gfx/vulkan tools/vk_post_test.cpp src/gfx/vulkan/vk_post.cpp -ldl -o vk_post_test
//   ./vk_post_test out/
#include "vk_post.h"

#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

namespace {

PFN_vkGetInstanceProcAddr gipa;
#define F(name) PFN_##name name
F(vkCreateInstance); F(vkEnumeratePhysicalDevices); F(vkGetPhysicalDeviceQueueFamilyProperties); F(vkCreateDevice);
F(vkGetDeviceProcAddr); F(vkGetDeviceQueue); F(vkCreateCommandPool); F(vkAllocateCommandBuffers); F(vkBeginCommandBuffer);
F(vkEndCommandBuffer); F(vkQueueSubmit); F(vkQueueWaitIdle); F(vkCreateImage); F(vkGetImageMemoryRequirements);
F(vkAllocateMemory); F(vkBindImageMemory); F(vkCreateImageView); F(vkCreateBuffer); F(vkGetBufferMemoryRequirements);
F(vkBindBufferMemory); F(vkMapMemory); F(vkCmdPipelineBarrier); F(vkCmdCopyBufferToImage); F(vkCmdCopyImageToBuffer);
F(vkCmdBlitImage); F(vkCmdClearColorImage); F(vkGetPhysicalDeviceMemoryProperties); F(vkGetPhysicalDeviceProperties);
F(vkResetCommandBuffer);
#undef F

VkInstance instance;
VkPhysicalDevice gpu;
VkDevice device;
VkQueue queue;
VkCommandBuffer cb;
VkPhysicalDeviceMemoryProperties memory;

uint32_t MemoryType(uint32_t bits, VkMemoryPropertyFlags want)
{
    for (uint32_t i = 0; i < memory.memoryTypeCount; i++)
        if ((bits & (1u << i)) && (memory.memoryTypes[i].propertyFlags & want) == want)
            return i;
    exit(2);
}

struct Img { VkImage image; VkImageView view; VkFormat format; int w, h; };

Img MakeImg(VkFormat format, int w, int h, VkImageUsageFlags usage, VkImageAspectFlags aspect)
{
    Img im = {VK_NULL_HANDLE, VK_NULL_HANDLE, format, w, h};
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = format;
    ci.extent = {(uint32_t)w, (uint32_t)h, 1};
    ci.mipLevels = ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.usage = usage;
    vkCreateImage(device, &ci, nullptr, &im.image);
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(device, im.image, &req);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = MemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VkDeviceMemory mem;
    vkAllocateMemory(device, &ai, nullptr, &mem);
    vkBindImageMemory(device, im.image, mem, 0);
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = im.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = format;
    vi.subresourceRange = {aspect, 0, 1, 0, 1};
    vkCreateImageView(device, &vi, nullptr, &im.view);
    return im;
}

struct Buf { VkBuffer buffer; uint8_t * mapped; };
Buf MakeBuf(size_t size)
{
    Buf b;
    VkBufferCreateInfo ci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    ci.size = size;
    ci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    vkCreateBuffer(device, &ci, nullptr, &b.buffer);
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(device, b.buffer, &req);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = MemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VkDeviceMemory mem;
    vkAllocateMemory(device, &ai, nullptr, &mem);
    vkBindBufferMemory(device, b.buffer, mem, 0);
    vkMapMemory(device, mem, 0, size, 0, reinterpret_cast<void **>(&b.mapped));
    return b;
}

void Layout(VkImage image, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to)
{
    VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {aspect, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}

void BeginCb()
{
    vkResetCommandBuffer(cb, 0);
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    vkBeginCommandBuffer(cb, &bi);
}

void SubmitCb()
{
    vkEndCommandBuffer(cb);
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cb;
    vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE);
    vkQueueWaitIdle(queue);
    d3post::FrameDone();
}

// Writes an RGBA8 or BGRA8 image (in `layout`) as a .ppm file.
void Save(const Img & im, VkImageLayout layout, const std::string & path)
{
    Buf b = MakeBuf((size_t)im.w * im.h * 4);
    BeginCb();
    VkBufferImageCopy c = {};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {(uint32_t)im.w, (uint32_t)im.h, 1};
    Layout(im.image, VK_IMAGE_ASPECT_COLOR_BIT, layout, VK_IMAGE_LAYOUT_GENERAL);
    vkCmdCopyImageToBuffer(cb, im.image, VK_IMAGE_LAYOUT_GENERAL, b.buffer, 1, &c);
    Layout(im.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, layout);
    SubmitCb();
    FILE * f = fopen(path.c_str(), "wb");
    fprintf(f, "P6\n%d %d\n255\n", im.w, im.h);
    const bool bgr = im.format == VK_FORMAT_B8G8R8A8_UNORM;
    for (int i = 0; i < im.w * im.h; i++)
    {
        const uint8_t * p = b.mapped + i * 4;
        uint8_t rgb[3] = {p[bgr ? 2 : 0], p[1], p[bgr ? 0 : 2]};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    printf("wrote %s\n", path.c_str());
}

// The mean of an RGBA8 image's red, green and blue (in the GENERAL layout), 0 to 1.
float Average(const Img & im)
{
    Buf b = MakeBuf((size_t)im.w * im.h * 4);
    BeginCb();
    VkBufferImageCopy c = {};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {(uint32_t)im.w, (uint32_t)im.h, 1};
    vkCmdCopyImageToBuffer(cb, im.image, VK_IMAGE_LAYOUT_GENERAL, b.buffer, 1, &c);
    SubmitCb();
    double sum = 0;
    for (int i = 0; i < im.w * im.h; i++)
    {
        const uint8_t * p = b.mapped + i * 4;
        sum += p[0] + p[1] + p[2];
    }
    return (float)(sum / (im.w * im.h * 3.0 * 255.0));
}

}  // namespace

int main(int argc, char ** argv)
{
    std::string out = argc > 1 ? argv[1] : ".";
    void * lib = dlopen("libvulkan.so.1", RTLD_NOW);
    if (!lib)
    {
        fprintf(stderr, "no libvulkan.so.1\n");
        return 1;
    }
    gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(lib, "vkGetInstanceProcAddr"));
    vkCreateInstance = reinterpret_cast<PFN_vkCreateInstance>(gipa(VK_NULL_HANDLE, "vkCreateInstance"));
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    const char * layers[] = {"VK_LAYER_KHRONOS_validation"};
    if (getenv("D3_VALIDATE"))
    {
        ici.enabledLayerCount = 1;
        ici.ppEnabledLayerNames = layers;
    }
    if (vkCreateInstance(&ici, nullptr, &instance) != VK_SUCCESS)
    {
        fprintf(stderr, "no Vulkan 1.3 instance\n");
        return 1;
    }
#define L(name) name = reinterpret_cast<PFN_##name>(gipa(instance, #name));
    L(vkEnumeratePhysicalDevices) L(vkGetPhysicalDeviceQueueFamilyProperties) L(vkCreateDevice) L(vkGetDeviceProcAddr)
    L(vkGetPhysicalDeviceMemoryProperties) L(vkGetPhysicalDeviceProperties)
    uint32_t n = 1;
    vkEnumeratePhysicalDevices(instance, &n, &gpu);
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(gpu, &props);
    printf("GPU: %s\n", props.deviceName);
    vkGetPhysicalDeviceMemoryProperties(gpu, &memory);
    float priority = 1;
    VkDeviceQueueCreateInfo qci = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueCount = 1;
    qci.pQueuePriorities = &priority;
    VkPhysicalDeviceVulkan13Features v13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    v13.dynamicRendering = VK_TRUE;
    VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.pNext = &v13;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    if (vkCreateDevice(gpu, &dci, nullptr, &device) != VK_SUCCESS)
    {
        fprintf(stderr, "no device\n");
        return 1;
    }
#define D(name) name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(device, #name));
    D(vkGetDeviceQueue) D(vkCreateCommandPool) D(vkAllocateCommandBuffers) D(vkBeginCommandBuffer) D(vkEndCommandBuffer)
    D(vkQueueSubmit) D(vkQueueWaitIdle) D(vkCreateImage) D(vkGetImageMemoryRequirements) D(vkAllocateMemory)
    D(vkBindImageMemory) D(vkCreateImageView) D(vkCreateBuffer) D(vkGetBufferMemoryRequirements) D(vkBindBufferMemory)
    D(vkMapMemory) D(vkCmdPipelineBarrier) D(vkCmdCopyBufferToImage) D(vkCmdCopyImageToBuffer) D(vkCmdBlitImage)
    D(vkCmdClearColorImage) D(vkResetCommandBuffer)
    vkGetDeviceQueue(device, 0, 0, &queue);
    VkCommandPoolCreateInfo pci = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    VkCommandPool pool;
    vkCreateCommandPool(device, &pci, nullptr, &pool);
    VkCommandBufferAllocateInfo cai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool = pool;
    cai.commandBufferCount = 1;
    vkAllocateCommandBuffers(device, &cai, &cb);
    if (!d3post::Start(gipa, instance, gpu, device))
    {
        fprintf(stderr, "post passes did not start\n");
        return 1;
    }

    // A small picture with hard edges, thin lines and a gradient, as a game frame has; and a
    // depth buffer of a floor seen from above at a slant with boxes standing on it.
    const int sw = 1920, sh = 1080;
    const float n_ = 1.0f, f_ = 1000.0f;
    // As the game's camera reports it (filters: projection ... in d3.log): _33 and _43 of
    // -1.00025 with _34 -1, which filters.cpp passes on as _33 1.00025 and _43 -1.00025.
    const float p11 = 2.09928f, p22 = 3.73205f, p33 = 1.00025f, p43 = -1.00025f;
    (void)n_;
    (void)f_;
    Buf pixels = MakeBuf((size_t)sw * sh * 4);
    Buf depths = MakeBuf((size_t)sw * sh * 4);
    for (int y = 0; y < sh; y++)
    {
        for (int x = 0; x < sw; x++)
        {
            uint8_t * p = pixels.mapped + (y * sw + x) * 4;
            float u = (x + 0.5f) / sw, v = (y + 0.5f) / sh;
            // Distance along the view to a floor tilted away from the camera.
            float dist = 30.0f / (0.35f + (1.0f - v) * 0.9f);
            bool box = false;
            for (int b = 0; b < 4; b++)
            {
                float bx = 0.15f + b * 0.22f, by = 0.45f + (b % 2) * 0.2f;
                if (fabsf(u - bx) < 0.06f && v > by - 0.12f && v < by)
                {
                    box = true;
                    dist = 30.0f / (0.35f + (1.0f - by) * 0.9f) - 4.0f;
                }
            }
            // Kept to 24 bits, as the game's depth buffer is on most GPUs.
            float d = floorf((p33 + p43 / dist) * 16777215.0f + 0.5f) / 16777215.0f;
            memcpy(depths.mapped + (y * sw + x) * 4, &d, 4);
            float check = ((int)(u * 24) + (int)(v * 14)) % 2 ? 0.55f : 0.4f;
            float r = box ? 0.75f : check * 0.9f, g = box ? 0.45f : check * 0.8f, bl = box ? 0.3f : check * 0.6f;
            float cx = u - 0.5f, cy = (v - 0.25f) * sh / sw;
            if (fabsf(sqrtf(cx * cx + cy * cy) - 0.08f) < 0.004f) r = g = bl = 1.0f;     // a thin ring
            if (y % 37 == 5 && x > sw * 3 / 4) r = g = bl = 0.95f;                     // thin lines, like text
            p[0] = (uint8_t)(r * 255);
            p[1] = (uint8_t)(g * 255);
            p[2] = (uint8_t)(bl * 255);
            p[3] = 255;
        }
    }
    const VkImageUsageFlags colorUse = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                                       VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    Img src = MakeImg(VK_FORMAT_R8G8B8A8_UNORM, sw, sh, colorUse, VK_IMAGE_ASPECT_COLOR_BIT);
    Img depth = MakeImg(VK_FORMAT_D32_SFLOAT, sw, sh, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                        VK_IMAGE_ASPECT_DEPTH_BIT);
    auto upload = [&]() {
        BeginCb();
        Layout(src.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
        Layout(depth.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
        VkBufferImageCopy c = {};
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        c.imageExtent = {(uint32_t)sw, (uint32_t)sh, 1};
        vkCmdCopyBufferToImage(cb, pixels.buffer, src.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
        c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        vkCmdCopyBufferToImage(cb, depths.buffer, depth.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
        SubmitCb();
    };
    upload();
    Save(src, VK_IMAGE_LAYOUT_GENERAL, out + "/0-source.ppm");

    // The window: bigger than the picture, the picture letterboxed into it.
    const int tw = 2560, th = 1600, x = 0, y = 80, w = 2560, h = 1440;
    Img target = MakeImg(VK_FORMAT_B8G8R8A8_UNORM, tw, th, colorUse, VK_IMAGE_ASPECT_COLOR_BIT);
    d3post::Source source = {src.image, src.view, src.format, sw, sh};
    struct Case { const char * name; int mode; bool fsr; float sharpen; };
    const Case cases[] = {{"1-stretch", 0, false, 0}, {"2-fsr", 1, true, 0}, {"3-fsr-rcas", 1, true, 0.5f},
                          {"4-stretch-rcas", 1, false, 1.0f}};
    for (const Case & k : cases)
    {
        BeginCb();
        Layout(target.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkClearColorValue black = {};
        VkImageSubresourceRange all = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cb, target.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &all);
        Layout(target.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        bool done = k.mode && d3post::Present(cb, source, target.image, target.format, x, y, w, h, k.fsr, k.sharpen);
        if (!done)
        {
            VkImageBlit blit = {};
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            blit.srcOffsets[1] = {sw, sh, 1};
            blit.dstSubresource = blit.srcSubresource;
            blit.dstOffsets[0] = {x, y, 0};
            blit.dstOffsets[1] = {x + w, y + h, 1};
            vkCmdBlitImage(cb, src.image, VK_IMAGE_LAYOUT_GENERAL, target.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                           VK_FILTER_LINEAR);
        }
        SubmitCb();
        printf("%s: %s\n", k.name, done ? "post pass" : "plain stretch");
        Save(target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, out + "/" + k.name + ".ppm");
    }

    // The filters, drawn over the picture itself as the game's would be.
    struct FilterCase { const char * name; d3post::Filters f; int debug; };
    d3post::Filters base = {};
    base.strength = 1;
    base.proj[0] = p11;
    base.proj[1] = p22;
    base.proj[2] = p33;
    base.proj[3] = p43;
    base.width = sw;
    base.height = sh;
    FilterCase fcases[6] = {{"5-ao-only", base, 1}, {"6-ao", base, 0}, {"7-noir-vignette", base, 0}, {"8-fog-outline", base, 0},
                            {"9-colorblind-deuteranopia", base, 0}, {"10-colorblind-sim-deuteranopia", base, 0}};
    fcases[0].f.ao = fcases[1].f.ao = 1;
    fcases[2].f.look = 3;
    fcases[2].f.vignette = 1;
    fcases[3].f.fog = 1;
    fcases[3].f.outline = 1;
    fcases[4].f.colorblind = 2;     // correction (src/mods/filters.cpp, kColorblind)
    fcases[5].f.colorblind = 13;    // what a deuteranope sees
    for (const FilterCase & k : fcases)
    {
        upload();
        BeginCb();
        d3post::Source d = {depth.image, depth.view, depth.format, sw, sh};
        bool done = d3post::SceneFilters(cb, source, src.view, &d, k.f, 1.0f, k.debug);
        SubmitCb();
        printf("%s: %s\n", k.name, done ? "drawn" : "not drawn");
        Save(src, VK_IMAGE_LAYOUT_GENERAL, out + "/" + k.name + ".ppm");
    }

    // The light shadows: a warm light low over the floor, in front of the boxes, and a cooler one
    // to the left (src/mods/light_shadows.cpp passes view positions: x right, y up, z ahead).
    {
        d3post::LightShadows ls = {};
        memcpy(ls.proj, base.proj, sizeof ls.proj);
        ls.width = sw;
        ls.height = sh;
        ls.strength = 1;
        ls.length = 12;
        ls.thickness = 2.5f;
        ls.count = 2;
        const float lights[2][4] = {{-4.75f, -8.58f, 48.54f, 30.0f}, {4.39f, -3.12f, 37.07f, 24.0f}};
        const float colors[2][3] = {{2.0f, 1.5f, 0.8f}, {0.8f, 1.0f, 1.6f}};
        memcpy(ls.light, lights, sizeof lights);
        memcpy(ls.color, colors, sizeof colors);
        upload();
        BeginCb();
        d3post::Source d = {depth.image, depth.view, depth.format, sw, sh};
        bool done = d3post::DrawLightShadows(cb, source, src.view, d, ls);
        SubmitCb();
        printf("11-light-shadows: %s\n", done ? "drawn" : "not drawn");
        Save(src, VK_IMAGE_LAYOUT_GENERAL, out + "/11-light-shadows.ppm");
    }

    // The light fog: the same two lights, torch-sized, glow in the air round them.
    {
        d3post::LightShadows lf = {};
        memcpy(lf.proj, base.proj, sizeof lf.proj);
        lf.width = sw;
        lf.height = sh;
        lf.strength = 1;
        lf.count = 2;
        const float lights[2][4] = {{-4.75f, -8.58f, 48.54f, 12.0f}, {4.39f, -3.12f, 37.07f, 9.0f}};
        const float colors[2][3] = {{2.0f, 1.2f, 0.5f}, {0.6f, 0.9f, 1.8f}};
        memcpy(lf.light, lights, sizeof lights);
        memcpy(lf.color, colors, sizeof colors);
        upload();
        BeginCb();
        d3post::Source d = {depth.image, depth.view, depth.format, sw, sh};
        bool done = d3post::DrawLightFog(cb, source, src.view, d, lf);
        SubmitCb();
        printf("13-light-fog: %s\n", done ? "drawn" : "not drawn");
        Save(src, VK_IMAGE_LAYOUT_GENERAL, out + "/13-light-fog.ppm");
    }

    // The spell glow: an orange blob is "drawn" between the copy and the capture (the see-through
    // layers), and the next frame's apply lights the floor round it.
    {
        d3post::SpellGlow g = {};
        memcpy(g.proj, base.proj, sizeof g.proj);
        g.width = sw;
        g.height = sh;
        g.strength = 1;
        d3post::Source d = {depth.image, depth.view, depth.format, sw, sh};
        upload();
        BeginCb();
        d3post::SpellGlowApply(cb, source, src.view, d, g);
        SubmitCb();
        for (int y = 0; y < sh; y++)
            for (int x = 0; x < sw; x++)
            {
                float dx = (x - sw * 0.62f) / 40.0f, dy = (y - sh * 0.72f) / 40.0f;
                float k = expf(-(dx * dx + dy * dy));
                uint8_t * px = pixels.mapped + (y * sw + x) * 4;
                int add[3] = {(int)(255 * k), (int)(140 * k), (int)(40 * k)};
                for (int c = 0; c < 3; c++) px[c] = (uint8_t)(px[c] + add[c] > 255 ? 255 : px[c] + add[c]);
            }
        BeginCb();
        Layout(src.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
        VkBufferImageCopy c = {};
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        c.imageExtent = {(uint32_t)sw, (uint32_t)sh, 1};
        vkCmdCopyBufferToImage(cb, pixels.buffer, src.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
        SubmitCb();
        BeginCb();
        bool captured = d3post::SpellGlowCapture(cb, source, d, g);
        SubmitCb();
        upload();       // the next frame's solid world: the plain picture again
        BeginCb();
        bool lit = d3post::SpellGlowApply(cb, source, src.view, d, g);
        SubmitCb();
        printf("12-spell-glow: %s, %s\n", captured ? "captured" : "not captured", lit ? "drawn" : "not drawn");
        Save(src, VK_IMAGE_LAYOUT_GENERAL, out + "/12-spell-glow.ppm");
    }

    // The bounce light: the orange boxes and the floor light what is round them.
    {
        d3post::SpellGlow g = {};
        memcpy(g.proj, base.proj, sizeof g.proj);
        g.width = sw;
        g.height = sh;
        g.strength = 1;
        upload();
        BeginCb();
        d3post::Source d = {depth.image, depth.view, depth.format, sw, sh};
        bool done = d3post::DrawBounceLight(cb, source, src.view, d, g);
        SubmitCb();
        printf("14-bounce-light: %s\n", done ? "drawn" : "not drawn");
        Save(src, VK_IMAGE_LAYOUT_GENERAL, out + "/14-bounce-light.ppm");

        // Last frame's picture with its see-through layers drawn black over everything: then every
        // point is taken in that colour and the bounce adds nothing (15 = the plain picture).
        BeginCb();
        VkClearColorValue black = {};
        VkImageSubresourceRange all = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cb, src.image, VK_IMAGE_LAYOUT_GENERAL, &black, 1, &all);
        SubmitCb();
        BeginCb();
        bool kept = d3post::BounceLightDrawn(cb, source, g);
        SubmitCb();
        upload();
        BeginCb();
        done = d3post::DrawBounceLight(cb, source, src.view, d, g);
        SubmitCb();
        printf("15-bounce-light-drawn: %s, %s\n", kept ? "kept" : "not kept", done ? "drawn" : "not drawn");
        Save(src, VK_IMAGE_LAYOUT_GENERAL, out + "/15-bounce-light-drawn.ppm");
        upload();
        Save(src, VK_IMAGE_LAYOUT_GENERAL, out + "/15-plain.ppm");
    }

    // Reduce strobing: a steady picture, then a white flash. The first white frame is held to
    // about a quarter above the picture's brightness; after three seconds of white it is white.
    {
        d3post::Filters sf = {};
        sf.strobe = 1;
        auto white = [&]() {
            BeginCb();
            VkClearColorValue v = {{1.0f, 1.0f, 1.0f, 1.0f}};
            VkImageSubresourceRange r = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(cb, src.image, VK_IMAGE_LAYOUT_GENERAL, &v, 1, &r);
            SubmitCb();
        };
        auto frame = [&](float t) {
            BeginCb();
            bool done = d3post::SceneFilters(cb, source, src.view, nullptr, sf, t, 0);
            SubmitCb();
            return done;
        };
        float t = 10.0f;
        upload();
        bool done = frame(t);
        const float steady = Average(src);
        white();
        t += 1.0f / 60.0f;
        done = frame(t) && done;
        const float flash = Average(src);
        Save(src, VK_IMAGE_LAYOUT_GENERAL, out + "/14-strobe-flash.ppm");
        for (int i = 0; i < 180; i++)
        {
            white();
            t += 1.0f / 60.0f;
            frame(t);
        }
        const float later = Average(src);
        printf("14-strobe: %s; steady %.3f, first white frame %.3f, after 3 s of white %.3f\n", done ? "drawn" : "not drawn",
               steady, flash, later);
    }
    // A pixel that is not a number, or is brighter than the HDR scene can hold, drawn in one frame
    // only: the frames after it are clean, so nothing the bounce light and the spell glow keep from
    // frame to frame may carry it on (issue #620: it grew over the screen in black).
    int failed = 0;
    {
        Buf halves = MakeBuf((size_t)sw * sh * 8), dot = MakeBuf(8);
        Img hdr = MakeImg(VK_FORMAT_R16G16B16A16_SFLOAT, sw, sh, colorUse, VK_IMAGE_ASPECT_COLOR_BIT);
        const d3post::Source scene = {hdr.image, hdr.view, hdr.format, sw, sh};
        const d3post::Source d = {depth.image, depth.view, depth.format, sw, sh};
        VkBufferImageCopy c = {};
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        c.imageExtent = {(uint32_t)sw, (uint32_t)sh, 1};
        auto fill = [&]() {         // the plain picture: 0.25, 0.5 or 1 (exact in 16 bits)
            uint16_t * h = reinterpret_cast<uint16_t *>(halves.mapped);
            for (int i = 0; i < sw * sh * 4; i++) h[i] = i % 4 == 3 ? 0x3c00 : pixels.mapped[i] > 120 ? 0x3800 : 0x3400;
        };
        auto put = [&]() {
            vkCmdCopyBufferToImage(cb, halves.buffer, hdr.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
            Layout(hdr.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
        };
        upload();
        BeginCb();
        Layout(hdr.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
        SubmitCb();
        struct Case { const char * name; uint16_t value; float bounce, glow; };
        const Case cases[] = {{"NaN, bounce light", 0x7e00, 2.5f, 0}, {"infinity, bounce light", 0x7c00, 2.5f, 0},
                              {"NaN, spell glow", 0x7e00, 0, 0.5f}, {"infinity, spell glow", 0x7c00, 0, 0.5f},
                              {"NaN, both", 0x7e00, 2.5f, 0.5f}};
        for (const Case & k : cases)
        {
            printf("16-bad-pixel: %s: bad pixels after each frame:", k.name);
            int bad = 0;
            fill();                 // drops what the case before it kept: that is used only once
            BeginCb();
            put();
            d3post::SpellGlow none = {};
            memcpy(none.proj, base.proj, sizeof none.proj);
            none.width = sw;
            none.height = sh;
            none.strength = 1;
            d3post::DrawBounceLight(cb, scene, hdr.view, d, none);
            d3post::SpellGlowApply(cb, scene, hdr.view, d, none);
            SubmitCb();
            for (int f = 0; f < 12; f++)
            {
                d3post::SpellGlow gi = {}, gl = {};
                memcpy(gi.proj, base.proj, sizeof gi.proj);
                gi.width = sw;
                gi.height = sh;
                gl = gi;
                gi.strength = k.bounce;
                gl.strength = k.glow;
                fill();
                BeginCb();
                put();              // the solid world
                if (k.bounce > 0) d3post::DrawBounceLight(cb, scene, hdr.view, d, gi);
                if (k.glow > 0) d3post::SpellGlowApply(cb, scene, hdr.view, d, gl);
                if (f == 1)         // the see-through layers: one bad pixel, near the foot of a box
                {
                    VkBufferImageCopy one = c;
                    const uint16_t value[4] = {k.value, k.value, k.value, 0x3c00};
                    memcpy(dot.mapped, value, sizeof value);
                    one.imageOffset = {sw * 37 / 100 / 2 * 2, sh * 63 / 100 / 2 * 2, 0};
                    one.imageExtent = {1, 1, 1};
                    vkCmdCopyBufferToImage(cb, dot.buffer, hdr.image, VK_IMAGE_LAYOUT_GENERAL, 1, &one);
                    Layout(hdr.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
                }
                if (k.glow > 0) d3post::SpellGlowCapture(cb, scene, d, gl);
                if (k.bounce > 0) d3post::BounceLightDrawn(cb, scene, gi);
                SubmitCb();
                BeginCb();
                vkCmdCopyImageToBuffer(cb, hdr.image, VK_IMAGE_LAYOUT_GENERAL, halves.buffer, 1, &c);
                SubmitCb();
                const uint16_t * h = reinterpret_cast<const uint16_t *>(halves.mapped);
                bad = 0;
                for (int i = 0; i < sw * sh; i++)
                    bad += (h[i * 4] & 0x7c00) == 0x7c00 || (h[i * 4 + 1] & 0x7c00) == 0x7c00 || (h[i * 4 + 2] & 0x7c00) == 0x7c00;
                printf(" %d", bad);
            }
            printf(bad ? " FAILED\n" : " ok\n");
            failed += bad != 0;
        }
    }
    return failed ? 1 : 0;
}
