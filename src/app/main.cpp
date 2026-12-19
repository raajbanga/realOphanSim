// Ophan viewer: real-time ice halo simulator (PRD §4).
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_vulkan.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "app/presets.hpp"
#include "core/optics.hpp"
#include "core/path_class.hpp"
#include "gfx/vk_context.hpp"
#include "io/image_io.hpp"
#include "render/renderer.hpp"
#include "render/snowfield.hpp"
#include "sim/gpu_sim.hpp"

using namespace ophan;
using namespace ophan::gfx;

namespace {

struct Swapchain {
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_B8G8R8A8_UNORM;
    VkExtent2D extent{};
    std::vector<VkImage> images;
    std::vector<VkImageView> views;
    std::vector<VkSemaphore> renderDone;  // one per image
};

void createSwapchain(VkContext& ctx, Swapchain& sc, uint32_t w, uint32_t h) {
    VkSurfaceCapabilitiesKHR caps;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(ctx.physicalDevice(), ctx.surface(), &caps);
    uint32_t n = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(ctx.physicalDevice(), ctx.surface(), &n, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(n);
    vkGetPhysicalDeviceSurfaceFormatsKHR(ctx.physicalDevice(), ctx.surface(), &n, formats.data());
    VkSurfaceFormatKHR chosen = formats[0];
    for (auto f : formats)
        if ((f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) &&
            f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
            chosen = f;
    sc.format = chosen.format;
    sc.extent = caps.currentExtent.width != 0xffffffffu ? caps.currentExtent : VkExtent2D{w, h};
    VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    ci.surface = ctx.surface();
    ci.minImageCount = std::max(caps.minImageCount, 2u);
    if (caps.maxImageCount) ci.minImageCount = std::min(ci.minImageCount + 1, caps.maxImageCount);
    ci.imageFormat = chosen.format;
    ci.imageColorSpace = chosen.colorSpace;
    ci.imageExtent = sc.extent;
    ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.preTransform = caps.currentTransform;
    ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    ci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    ci.clipped = VK_TRUE;
    ci.oldSwapchain = sc.swapchain;
    VkSwapchainKHR newSc;
    VK_CHECK(vkCreateSwapchainKHR(ctx.device(), &ci, nullptr, &newSc));
    if (sc.swapchain) {
        for (auto v : sc.views) vkDestroyImageView(ctx.device(), v, nullptr);
        for (auto s : sc.renderDone) vkDestroySemaphore(ctx.device(), s, nullptr);
        vkDestroySwapchainKHR(ctx.device(), sc.swapchain, nullptr);
    }
    sc.swapchain = newSc;
    vkGetSwapchainImagesKHR(ctx.device(), sc.swapchain, &n, nullptr);
    sc.images.resize(n);
    vkGetSwapchainImagesKHR(ctx.device(), sc.swapchain, &n, sc.images.data());
    sc.views.resize(n);
    sc.renderDone.resize(n);
    for (uint32_t i = 0; i < n; ++i) {
        VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vci.image = sc.images[i];
        vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vci.format = sc.format;
        vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VK_CHECK(vkCreateImageView(ctx.device(), &vci, nullptr, &sc.views[i]));
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VK_CHECK(vkCreateSemaphore(ctx.device(), &si, nullptr, &sc.renderDone[i]));
    }
}

VkSurfaceKHR makeSurface(VkInstance inst, void* user) {
    VkSurfaceKHR s;
    VK_CHECK(glfwCreateWindowSurface(inst, static_cast<GLFWwindow*>(user), nullptr, &s));
    return s;
}

struct App {
    ViewSettings view;
    PopulationUi pops[kMaxUiPopulations];
    int presetIndex = 0;
    bool ophan = false;
    bool classEnabled[static_cast<int>(PathClass::Count)];
    bool jobDirty = true;
    bool showUi = true;
    bool showInset = true;
    std::vector<std::string> objFiles;  // assets/crystals/*.obj, for the custom shape
    // Time-lapse: the sun steps by 0.25 deg once each step has converged to tlRaysPerStepM.
    bool playing = false;
    float tlMin = 0.0f, tlMax = 70.0f;
    float tlRaysPerStepM = 128.0f;
    int tlDir = 1;
    bool screenshotRequested = false;
    std::string screenshotPath;
    double lastJobSunElev = -1000, lastJobSunAz = -1000;
    // Mouse.
    bool dragging = false;
    double lastX = 0, lastY = 0;
};

void applyPreset(App& a, int i) {
    const Preset& p = presets()[static_cast<size_t>(i)];
    for (int k = 0; k < kMaxUiPopulations; ++k) a.pops[k] = p.pops[k];
    if (p.sunElevation > -90.0f) a.view.sunElevationDeg = p.sunElevation;
    a.presetIndex = i;
    a.jobDirty = true;
}

const char* kModes[] = {"Random", "Plate", "Column", "Parry", "Lowitz"};
const char* kShapes[] = {"Hexagonal prism", "Pyramidal", "Custom (OBJ)"};

std::vector<std::string> findObjCrystals() {
    std::vector<std::string> out;
    std::error_code ec;
    std::string dir = assetPath("assets/crystals");
    for (const auto& e : std::filesystem::directory_iterator(dir, ec))
        if (e.path().extension() == ".obj") out.push_back("assets/crystals/" + e.path().filename().string());
    std::sort(out.begin(), out.end());
    return out;
}

// Crystal inset (PRD §2.3): the first population's crystal, turning slowly, with a handful of rays traced
// through it and colored like Ophan mode, so the path families on the sky can be matched to the crystal.
struct Inset {
    std::vector<std::vector<Vec3>> paths;  // per ray: outside start, hit points, outside end (crystal frame)
    std::vector<ImU32> colors;
    double lastSample = -1;
    double angle = 0;
};

void drawCrystalInset(App& a, Inset& inset, double now) {
    const PopulationUi* pop = nullptr;
    for (const PopulationUi& p : a.pops)
        if (p.enabled && p.weight > 0) { pop = &p; break; }
    if (!pop) return;
    Crystal c = makeHexPrism(1.0);
    try { c = populationCrystal(*pop); } catch (const std::exception&) { return; }

    ImGuiIO& io = ImGui::GetIO();
    const float side = 240.0f;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - side - 12, io.DisplaySize.y - side - 40), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(side, side + 24), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Crystal", &a.showInset, ImGuiWindowFlags_NoScrollbar)) { ImGui::End(); return; }

    // View: spin about the c-axis, then tilt it 20 deg toward the viewer. Screen x = view x, screen up = view z;
    // the viewer looks along +y.
    inset.angle += io.DeltaTime * 0.35;
    const double sa = std::sin(inset.angle), ca = std::cos(inset.angle);
    const double st = std::sin(deg2rad(20.0)), ct = std::cos(deg2rad(20.0));
    auto toView = [&](const Vec3& p) {
        Vec3 r{ca * p.x - sa * p.y, sa * p.x + ca * p.y, p.z};
        return Vec3{r.x, ct * r.y - st * r.z, st * r.y + ct * r.z};
    };
    auto fromView = [&](const Vec3& v) {
        Vec3 r{v.x, ct * v.y + st * v.z, -st * v.y + ct * v.z};
        return Vec3{ca * r.x + sa * r.y, -sa * r.x + ca * r.y, r.z};
    };
    double radius = 0;
    for (const Face& f : c.faces())
        for (const Vec3& p : f.polygon) radius = std::max(radius, length(p));

    // Light enters from the left. A fresh set of rays twice a second.
    if (now - inset.lastSample > 0.5) {
        inset.lastSample = now;
        inset.paths.clear();
        inset.colors.clear();
        static Rng rng(7);
        const Vec3 d = normalize(fromView(Vec3{1.0, 0.25, -0.2}));
        const double n = iceRefractiveIndex(550.0);
        for (int tries = 0; tries < 200 && inset.paths.size() < 10; ++tries) {
            std::vector<Vec3> pts;
            TraceResult r = traceRay(c, d, n, 8, rng, &pts);
            if (!r.exited || pts.empty()) continue;
            PathClass k = classifyPath(c, r.path);
            if (!a.classEnabled[static_cast<int>(k)]) continue;
            pts.insert(pts.begin(), pts.front() - d * (1.6 * radius));
            pts.push_back(pts.back() + r.dir * (1.6 * radius));
            Vec3 col = pathClassColor(k);
            inset.paths.push_back(std::move(pts));
            inset.colors.push_back(IM_COL32(int(col.x * 255), int(col.y * 255), int(col.z * 255), 220));
        }
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetCursorScreenPos();
    ImVec2 avail = ImGui::GetContentRegionAvail();
    ImVec2 center(o.x + avail.x * 0.5f, o.y + avail.y * 0.5f);
    const float scale = 0.3f * std::min(avail.x, avail.y) / static_cast<float>(radius);
    auto screen = [&](const Vec3& p) {
        Vec3 v = toView(p);
        return ImVec2(center.x + scale * static_cast<float>(v.x), center.y - scale * static_cast<float>(v.z));
    };
    dl->PushClipRect(o, ImVec2(o.x + avail.x, o.y + avail.y), true);
    // Back edges faint, then the rays, then front faces translucent with bright edges.
    auto drawFaces = [&](bool front) {
        for (const Face& f : c.faces()) {
            if ((toView(f.plane.normal).y < 0) != front) continue;
            std::vector<ImVec2> poly;
            for (const Vec3& p : f.polygon) poly.push_back(screen(p));
            if (front) dl->AddConvexPolyFilled(poly.data(), static_cast<int>(poly.size()), IM_COL32(170, 210, 255, 28));
            dl->AddPolyline(poly.data(), static_cast<int>(poly.size()),
                            front ? IM_COL32(230, 240, 255, 230) : IM_COL32(230, 240, 255, 70), ImDrawFlags_Closed,
                            front ? 1.5f : 1.0f);
        }
    };
    drawFaces(false);
    for (size_t i = 0; i < inset.paths.size(); ++i) {
        std::vector<ImVec2> line;
        for (const Vec3& p : inset.paths[i]) line.push_back(screen(p));
        dl->AddPolyline(line.data(), static_cast<int>(line.size()), inset.colors[i], 0, 1.6f);
    }
    drawFaces(true);
    dl->PopClipRect();
    ImGui::End();
}

void drawUi(App& a, GpuHaloSim& sim, double fps, double raysPerSec, bool hasLandscape, Inset& inset, double now) {
    if (a.showInset) drawCrystalInset(a, inset, now);
    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(380, 0), ImGuiCond_FirstUseEver);
    ImGui::Begin("Ophan", nullptr);
    ImGui::Text("%.0f fps   %.0f M rays/s   %.2f G rays", fps, raysPerSec * 1e-6, sim.launchedRays() * 1e-9);
    ImGui::TextDisabled("Drag to look, scroll to zoom. H hides this panel, Space plays the time-lapse.");

    if (ImGui::CollapsingHeader("Sun", ImGuiTreeNodeFlags_DefaultOpen)) {
        float e = static_cast<float>(a.view.sunElevationDeg), az = static_cast<float>(a.view.sunAzimuthDeg);
        if (ImGui::SliderFloat("Elevation", &e, -2.0f, 90.0f, "%.1f deg")) a.view.sunElevationDeg = e;
        if (ImGui::SliderFloat("Azimuth", &az, 0.0f, 360.0f, "%.1f deg")) a.view.sunAzimuthDeg = az;
        if (ImGui::Button("Face the sun")) {
            a.view.yawDeg = a.view.sunAzimuthDeg;
            a.view.pitchDeg = std::clamp(a.view.sunElevationDeg, -5.0, 80.0);
        }
    }
    if (ImGui::CollapsingHeader("Time-lapse", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Play", &a.playing);
        ImGui::DragFloatRange2("Sun range", &a.tlMin, &a.tlMax, 0.5f, -2.0f, 90.0f, "%.0f deg", "%.0f deg");
        ImGui::SliderFloat("Rays per 0.25 deg step", &a.tlRaysPerStepM, 16.0f, 1024.0f, "%.0f M",
                           ImGuiSliderFlags_Logarithmic);
    }
    if (ImGui::CollapsingHeader("Crystals", ImGuiTreeNodeFlags_DefaultOpen)) {
        const auto& ps = presets();
        if (ImGui::BeginCombo("Preset", ps[static_cast<size_t>(a.presetIndex)].name)) {
            for (int i = 0; i < static_cast<int>(ps.size()); ++i)
                if (ImGui::Selectable(ps[static_cast<size_t>(i)].name, i == a.presetIndex)) applyPreset(a, i);
            ImGui::EndCombo();
        }
        ImGui::TextWrapped("%s", ps[static_cast<size_t>(a.presetIndex)].description);
        for (int i = 0; i < kMaxUiPopulations; ++i) {
            PopulationUi& p = a.pops[i];
            ImGui::PushID(i);
            char title[64];
            std::snprintf(title, sizeof title, "Population %d%s###pop", i + 1, p.enabled ? "" : " (off)");
            if (ImGui::TreeNode(title)) {
                bool ch = false;
                ch |= ImGui::Checkbox("Enabled", &p.enabled);
                ch |= ImGui::Combo("Shape", &p.shape, kShapes, 3);
                if (p.shape == 2) {
                    if (p.obj.empty() && !a.objFiles.empty()) { p.obj = a.objFiles.front(); ch = true; }
                    if (ImGui::BeginCombo("OBJ file", p.obj.empty() ? "(none in assets/crystals)" : p.obj.c_str())) {
                        for (const std::string& f : a.objFiles)
                            if (ImGui::Selectable(f.c_str(), f == p.obj)) { p.obj = f; ch = true; }
                        ImGui::EndCombo();
                    }
                } else {
                    ch |= ImGui::SliderFloat("c/a", &p.cOverA, 0.05f, 10.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
                }
                if (p.shape == 1) ch |= ImGui::SliderFloat("Pyramid kept", &p.pyramid, 0.0f, 0.95f, "%.2f");
                ch |= ImGui::Combo("Orientation", &p.mode, kModes, 5);
                if (p.mode >= 1 && p.mode <= 3) ch |= ImGui::SliderFloat("Tilt sigma", &p.tiltDeg, 0.0f, 30.0f, "%.1f deg");
                if (p.mode == 3) ch |= ImGui::SliderFloat("Roll sigma", &p.rollDeg, 0.0f, 30.0f, "%.1f deg");
                if (p.mode == 4) ch |= ImGui::SliderFloat("Spin sigma", &p.spinDeg, 1.0f, 180.0f, "%.0f deg");
                ch |= ImGui::SliderFloat("Weight", &p.weight, 0.0f, 1.0f, "%.2f");
                if (ch) a.jobDirty = true;
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }
    if (ImGui::CollapsingHeader("Ophan mode", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::Checkbox("Color by ray path", &a.ophan)) sim.setOphan(a.ophan);
        uint32_t mask = 0;
        for (int k = 0; k < static_cast<int>(PathClass::Count); ++k) {
            Vec3 c = pathClassColor(static_cast<PathClass>(k));
            ImGui::PushID(k);
            ImGui::ColorButton("##c", ImVec4(static_cast<float>(c.x), static_cast<float>(c.y), static_cast<float>(c.z), 1.0f),
                               ImGuiColorEditFlags_NoTooltip, ImVec2(14, 14));
            ImGui::SameLine();
            ImGui::Checkbox(pathClassName(static_cast<PathClass>(k)), &a.classEnabled[k]);
            ImGui::PopID();
            if (a.classEnabled[k]) mask |= 1u << k;
        }
        if (ImGui::Button("All")) std::fill(std::begin(a.classEnabled), std::end(a.classEnabled), true);
        ImGui::SameLine();
        ImGui::Checkbox("Crystal inset", &a.showInset);
        sim.setClassMask(mask);
    }
    if (ImGui::CollapsingHeader("Sky and camera")) {
        float tau = static_cast<float>(a.view.cloudTau), tex = static_cast<float>(a.view.cloudTexture);
        float fov = static_cast<float>(a.view.fovDeg), ev = static_cast<float>(a.view.exposureEv);
        if (ImGui::SliderFloat("Veil thickness", &tau, 0.0f, 1.0f, "tau %.2f")) a.view.cloudTau = tau;
        if (ImGui::SliderFloat("Veil texture", &tex, 0.0f, 0.8f, "%.2f")) a.view.cloudTexture = tex;
        ImGui::Checkbox("Show halo", &a.view.haloEnabled);
        if (ImGui::SliderFloat("Field of view", &fov, 10.0f, 120.0f, "%.0f deg")) a.view.fovDeg = fov;
        if (ImGui::SliderFloat("Exposure", &ev, -4.0f, 4.0f, "%+.1f EV")) a.view.exposureEv = ev;
        if (!hasLandscape) ImGui::TextDisabled("No landscape loaded: showing a flat snow plane.");
    }
    if (ImGui::Button("Screenshot (PNG 16-bit + EXR)")) a.screenshotRequested = true;
    ImGui::End();
}

std::string timestampName() {
    std::time_t t = std::time(nullptr);
    char buf[64];
    std::strftime(buf, sizeof buf, "out/screenshots/ophan_%Y%m%d_%H%M%S", std::localtime(&t));
    return buf;
}

}  // namespace

int main(int argc, char** argv) {
    App app;
    std::fill(std::begin(app.classEnabled), std::end(app.classEnabled), true);
    applyPreset(app, 0);
    int winW = 1600, winH = 900;
    uint32_t supersample = 1;
    double screenshotRaysG = 2.0;
    bool screenshotUi = false;  // headless screenshot of the whole window, panel and inset included  // a headless screenshot is taken once this many rays have accumulated
    // Recorded time-lapse: sun elevation from sweepA to sweepB in sweepN frames, sweepRays per frame.
    double sweepA = 0, sweepB = 0, sweepRaysM = 256, sweepFps = 20;
    int sweepN = 0, sweepIndex = 0;
    app.objFiles = findObjCrystals();
    std::string scenePath = assetPath("assets/locations/snowfield.glb");
    for (int i = 1; i < argc; ++i) {
        std::string s = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
        if (s == "--screenshot") app.screenshotPath = next();
        else if (s == "--rays") screenshotRaysG = std::atof(next());
        else if (s == "--ssaa") supersample = static_cast<uint32_t>(std::max(1, std::atoi(next())));
        else if (s == "--width") winW = std::atoi(next());
        else if (s == "--height") winH = std::atoi(next());
        else if (s == "--sun-elev") app.view.sunElevationDeg = std::atof(next());
        else if (s == "--sun-az") app.view.sunAzimuthDeg = std::atof(next());
        else if (s == "--yaw") app.view.yawDeg = std::atof(next());
        else if (s == "--pitch") app.view.pitchDeg = std::atof(next());
        else if (s == "--fov") app.view.fovDeg = std::atof(next());
        else if (s == "--tau") app.view.cloudTau = std::atof(next());
        else if (s == "--ev") app.view.exposureEv = std::atof(next());
        else if (s == "--tex") app.view.cloudTexture = std::atof(next());
        else if (s == "--sweep-elev") { sweepA = std::atof(next()); sweepB = std::atof(next()); sweepN = std::atoi(next()); }
        else if (s == "--sweep-rays") sweepRaysM = std::atof(next());
        else if (s == "--fps") sweepFps = std::atof(next());
        else if (s == "--ophan") app.ophan = true;
        else if (s == "--no-halo") app.view.haloEnabled = false;
        else if (s == "--ui") screenshotUi = true;
        else if (s == "--scene") scenePath = next();
        else if (s == "--no-scene") scenePath.clear();
        else if (s == "--obj") {  // population 1 becomes this custom crystal
            app.pops[0].enabled = true;
            app.pops[0].shape = 2;
            app.pops[0].obj = next();
        }
        else if (s == "--preset") {
            std::string name = next();
            for (size_t k = 0; k < presets().size(); ++k)
                if (name == presets()[k].name) applyPreset(app, static_cast<int>(k));
        }
        else { std::fprintf(stderr, "unknown option %s\n", s.c_str()); return 2; }
    }
    const bool sweeping = sweepN > 1;
    if (sweeping && app.screenshotPath.empty()) app.screenshotPath = "out/viewer/sweep";
    if (sweeping) app.view.sunElevationDeg = sweepA;
    const bool batchScreenshot = !app.screenshotPath.empty() && !sweeping;
    const bool offline = batchScreenshot || sweeping;
    // Interactive: 32 M rays per frame until 4 G. Offline: as fast as the GPU allows, to the target.
    const uint32_t raysPerFrame = offline ? 128u << 20 : 32u << 20;
    const double rayTarget = sweeping ? sweepRaysM * 1e6 : batchScreenshot ? screenshotRaysG * 1e9 : 4e9;
    if (sweeping || (batchScreenshot && !screenshotUi)) app.showUi = false;

    if (!glfwInit()) { std::fprintf(stderr, "glfwInit failed\n"); return 1; }
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    // Offline output is sized in pixels: no 2x Retina framebuffer (use --ssaa for extra resolution). A --ui
    // screenshot shows the window exactly as on screen, so it keeps the Retina framebuffer.
    if (offline && !screenshotUi) glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(winW, winH, "Ophan - ice halo simulator", nullptr, nullptr);
    if (!window) { std::fprintf(stderr, "window creation failed\n"); return 1; }

    VkContext ctx;
    uint32_t extCount = 0;
    const char** exts = glfwGetRequiredInstanceExtensions(&extCount);
    try {
        ctx.init(std::vector<const char*>(exts, exts + extCount), std::getenv("OPHAN_VALIDATION") != nullptr, makeSurface, window);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Vulkan init failed: %s\n", e.what());
        return 1;
    }
    std::printf("Ophan viewer on %s\n", ctx.deviceName().c_str());

    int fbw, fbh;
    glfwGetFramebufferSize(window, &fbw, &fbh);
    Swapchain sc;
    createSwapchain(ctx, sc, static_cast<uint32_t>(fbw), static_cast<uint32_t>(fbh));

    GpuHaloSim sim;
    sim.init(ctx, 2048, 1024);
    Renderer renderer;
    Inset inset;
    renderer.init(ctx, sim, sc.extent.width, sc.extent.height, supersample);

    std::unique_ptr<Snowfield> snowfield;
    if (!scenePath.empty()) {
        try {
            snowfield = std::make_unique<Snowfield>();
            snowfield->init(ctx, renderer, scenePath);
            renderer.setLandscape(snowfield.get());
            std::printf("loaded landscape %s\n", scenePath.c_str());
        } catch (const std::exception& e) {
            std::fprintf(stderr, "landscape not loaded (%s); using flat snow plane\n", e.what());
            snowfield.reset();
        }
    }

    // ImGui.
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    float xs = 1, ys = 1;
    glfwGetWindowContentScale(window, &xs, &ys);
    io.FontGlobalScale = 1.0f;
    ImGui::StyleColorsDark();
    ImGui::GetStyle().WindowRounding = 6.0f;
    ImGui::GetStyle().Colors[ImGuiCol_WindowBg].w = 0.82f;
    ImFontConfig fc;
    fc.SizePixels = 14.0f * xs;
    io.Fonts->AddFontDefault(&fc);
    io.FontGlobalScale = 1.0f / xs;
    ImGui_ImplGlfw_InitForVulkan(window, true);
    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 16};
    VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpci.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    dpci.maxSets = 16;
    dpci.poolSizeCount = 1;
    dpci.pPoolSizes = &ps;
    VkDescriptorPool imguiPool;
    VK_CHECK(vkCreateDescriptorPool(ctx.device(), &dpci, nullptr, &imguiPool));
    ImGui_ImplVulkan_InitInfo ii{};
    ii.Instance = ctx.instance();
    ii.PhysicalDevice = ctx.physicalDevice();
    ii.Device = ctx.device();
    ii.QueueFamily = ctx.queueFamily();
    ii.Queue = ctx.queue();
    ii.DescriptorPool = imguiPool;
    ii.MinImageCount = 2;
    ii.ImageCount = static_cast<uint32_t>(sc.images.size());
    ii.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    ii.UseDynamicRendering = true;
    ii.PipelineRenderingCreateInfo = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ii.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
    ii.PipelineRenderingCreateInfo.pColorAttachmentFormats = &sc.format;
    ImGui_ImplVulkan_Init(&ii);

    // Per-frame sync (one frame in flight keeps host-visible uniforms simple).
    VkCommandBuffer cmd;
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool = ctx.commandPool();
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1;
    VK_CHECK(vkAllocateCommandBuffers(ctx.device(), &cai, &cmd));
    VkFence fence;
    VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    VK_CHECK(vkCreateFence(ctx.device(), &fci, nullptr, &fence));
    VkSemaphore imageReady;
    VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VK_CHECK(vkCreateSemaphore(ctx.device(), &sci, nullptr, &imageReady));

    glfwSetWindowUserPointer(window, &app);
    glfwSetScrollCallback(window, [](GLFWwindow* w, double, double dy) {
        ImGui_ImplGlfw_ScrollCallback(w, 0, dy);
        if (ImGui::GetIO().WantCaptureMouse) return;
        auto* a = static_cast<App*>(glfwGetWindowUserPointer(w));
        a->view.fovDeg = std::clamp(a->view.fovDeg * std::exp(-0.08 * dy), 10.0, 120.0);
    });
    glfwSetKeyCallback(window, [](GLFWwindow* w, int key, int sc_, int action, int mods) {
        ImGui_ImplGlfw_KeyCallback(w, key, sc_, action, mods);
        if (action != GLFW_PRESS || ImGui::GetIO().WantCaptureKeyboard) return;
        auto* a = static_cast<App*>(glfwGetWindowUserPointer(w));
        if (key == GLFW_KEY_H) a->showUi = !a->showUi;
        if (key == GLFW_KEY_SPACE) a->playing = !a->playing;
        if (key == GLFW_KEY_P) a->screenshotRequested = true;
        if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(w, 1);
    });

    if (app.ophan) sim.setOphan(true);
    auto t0 = std::chrono::steady_clock::now();
    auto tPrev = t0;
    double fps = 0, raysPerSec = 0;
    bool swapDirty = false;

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        auto now = std::chrono::steady_clock::now();
        double dt = std::chrono::duration<double>(now - tPrev).count();
        tPrev = now;
        fps = fps * 0.95 + 0.05 / std::max(dt, 1e-4);

        glfwGetFramebufferSize(window, &fbw, &fbh);
        if (fbw == 0 || fbh == 0) { glfwWaitEvents(); continue; }
        if (swapDirty || static_cast<uint32_t>(fbw) != sc.extent.width || static_cast<uint32_t>(fbh) != sc.extent.height) {
            vkDeviceWaitIdle(ctx.device());
            createSwapchain(ctx, sc, static_cast<uint32_t>(fbw), static_cast<uint32_t>(fbh));
            renderer.resize(sc.extent.width, sc.extent.height);
            swapDirty = false;
        }

        // Mouse look (drag).
        double mx, my;
        glfwGetCursorPos(window, &mx, &my);
        bool down = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
        if (down && !app.dragging && !ImGui::GetIO().WantCaptureMouse) app.dragging = true;
        if (!down) app.dragging = false;
        if (app.dragging) {
            int ww, wh;
            glfwGetWindowSize(window, &ww, &wh);
            double degPerPx = app.view.fovDeg / std::max(wh, 1);
            app.view.yawDeg = std::fmod(app.view.yawDeg - (mx - app.lastX) * degPerPx + 360.0, 360.0);
            app.view.pitchDeg = std::clamp(app.view.pitchDeg + (my - app.lastY) * degPerPx, -89.0, 89.0);
        }
        app.lastX = mx;
        app.lastY = my;

        // UI.
        ImGui_ImplVulkan_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        if (app.showUi) drawUi(app, sim, fps, raysPerSec, snowfield != nullptr, inset, glfwGetTime());
        ImGui::Render();

        // Time-lapse: step the sun once the current step has converged.
        if (app.playing && sim.launchedRays() >= app.tlRaysPerStepM * 1e6) {
            {
                double e = app.view.sunElevationDeg + app.tlDir * 0.25;
                if (e > app.tlMax) { e = app.tlMax; app.tlDir = -1; }
                if (e < app.tlMin) { e = app.tlMin; app.tlDir = 1; }
                app.view.sunElevationDeg = e;
            }
        }
        if (app.view.sunElevationDeg != app.lastJobSunElev || app.view.sunAzimuthDeg != app.lastJobSunAz) app.jobDirty = true;
        if (app.jobDirty) {
            try {
                sim.setJob(buildJob(app.pops, app.view.sunElevationDeg, app.view.sunAzimuthDeg), app.ophan);
            } catch (const std::exception& e) {
                std::fprintf(stderr, "job error: %s\n", e.what());
            }
            app.lastJobSunElev = app.view.sunElevationDeg;
            app.lastJobSunAz = app.view.sunAzimuthDeg;
            app.jobDirty = false;
        }

        VK_CHECK(vkWaitForFences(ctx.device(), 1, &fence, VK_TRUE, UINT64_MAX));
        uint32_t imageIndex;
        VkResult ar = vkAcquireNextImageKHR(ctx.device(), sc.swapchain, UINT64_MAX, imageReady, VK_NULL_HANDLE, &imageIndex);
        if (ar == VK_ERROR_OUT_OF_DATE_KHR) { swapDirty = true; continue; }
        VK_CHECK(vkResetFences(ctx.device(), 1, &fence));
        VK_CHECK(vkResetCommandBuffer(cmd, 0));
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        VK_CHECK(vkBeginCommandBuffer(cmd, &bi));

        double before = sim.launchedRays();
        // Halo rays in batches of <= 8 M (keeps the float accumulation precise), then the frame.
        double budget = std::min<double>(raysPerFrame, std::max(0.0, rayTarget - sim.launchedRays()));
        for (uint32_t remaining = static_cast<uint32_t>(budget); remaining > 0;) {
            uint32_t n = std::min<uint32_t>(remaining, 8u << 20);
            sim.recordBatch(cmd, n);
            remaining -= n;
        }
        renderer.record(cmd, app.view);
        raysPerSec = raysPerSec * 0.9 + 0.1 * (sim.launchedRays() - before) / std::max(dt, 1e-4);

        const bool grabWindow = screenshotUi && batchScreenshot && sim.launchedRays() >= rayTarget;
        renderer.blitToSwapchain(cmd, sc.images[imageIndex], sc.extent.width, sc.extent.height);
        {
            VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
            color.imageView = sc.views[imageIndex];
            color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
            ri.renderArea = {{0, 0}, sc.extent};
            ri.layerCount = 1;
            ri.colorAttachmentCount = 1;
            ri.pColorAttachments = &color;
            vkCmdBeginRendering(cmd, &ri);
            ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
            vkCmdEndRendering(cmd);
        }
        Buffer windowPixels{};
        if (grabWindow) {
            windowPixels = ctx.createBuffer(static_cast<VkDeviceSize>(sc.extent.width) * sc.extent.height * 4,
                                            VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
            imageBarrier(cmd, sc.images[imageIndex], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                         VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
            VkBufferImageCopy r{};
            r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            r.imageExtent = {sc.extent.width, sc.extent.height, 1};
            vkCmdCopyImageToBuffer(cmd, sc.images[imageIndex], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, windowPixels.buffer, 1, &r);
            imageBarrier(cmd, sc.images[imageIndex], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                         VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, 0);
        } else {
            imageBarrier(cmd, sc.images[imageIndex], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                         VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                         VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, 0);
        }
        VK_CHECK(vkEndCommandBuffer(cmd));

        VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.waitSemaphoreCount = 1;
        si.pWaitSemaphores = &imageReady;
        si.pWaitDstStageMask = &waitStage;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        si.signalSemaphoreCount = 1;
        si.pSignalSemaphores = &sc.renderDone[imageIndex];
        VK_CHECK(vkQueueSubmit(ctx.queue(), 1, &si, fence));
        VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        pi.waitSemaphoreCount = 1;
        pi.pWaitSemaphores = &sc.renderDone[imageIndex];
        pi.swapchainCount = 1;
        pi.pSwapchains = &sc.swapchain;
        pi.pImageIndices = &imageIndex;
        VkResult pr = vkQueuePresentKHR(ctx.queue(), &pi);
        if (pr == VK_ERROR_OUT_OF_DATE_KHR || pr == VK_SUBOPTIMAL_KHR) swapDirty = true;
        if (sweeping && sim.launchedRays() >= rayTarget) {
            vkDeviceWaitIdle(ctx.device());
            char name[64];
            std::snprintf(name, sizeof name, "_f%04d.png", sweepIndex);
            std::string base = app.screenshotPath;
            if (auto slash = base.find_last_of('/'); slash != std::string::npos) {
                std::string mk = "mkdir -p '" + base.substr(0, slash) + "'";
                if (std::system(mk.c_str()) != 0) std::fprintf(stderr, "could not create output folder\n");
            }
            std::vector<float> ldr = renderer.readLdr();
            writePng16Rgb(base + name, static_cast<int>(renderer.width()), static_cast<int>(renderer.height()), ldr);
            std::printf("frame %d/%d  sun %.2f deg\n", sweepIndex + 1, sweepN, app.view.sunElevationDeg);
            std::fflush(stdout);
            if (++sweepIndex == sweepN) {
                char cmdline[1024];
                std::snprintf(cmdline, sizeof cmdline,
                              "ffmpeg -loglevel error -y -framerate %g -i '%s_f%%04d.png' -c:v libx264 -crf 16 -pix_fmt yuv420p "
                              "-vf 'scale=trunc(iw/2)*2:trunc(ih/2)*2' '%s.mp4'",
                              sweepFps, base.c_str(), base.c_str());
                int rc = std::system(cmdline);
                std::printf("%s %s.mp4\n", rc == 0 ? "wrote" : "ffmpeg failed for", base.c_str());
                break;
            }
            app.view.sunElevationDeg = sweepA + (sweepB - sweepA) * sweepIndex / (sweepN - 1);
        }

        bool shoot = app.screenshotRequested || (batchScreenshot && sim.launchedRays() >= rayTarget);
        if (shoot) {
            vkDeviceWaitIdle(ctx.device());
            std::string base = batchScreenshot ? app.screenshotPath : timestampName();
            if (auto slash = base.find_last_of('/'); slash != std::string::npos) {
                std::string mk = "mkdir -p '" + base.substr(0, slash) + "'";
                if (std::system(mk.c_str()) != 0) std::fprintf(stderr, "could not create screenshot folder\n");
            }
            if (windowPixels.buffer) {  // --ui: the window as shown, 8-bit display values
                const uint32_t ww = sc.extent.width, wh = sc.extent.height;
                const bool bgr = sc.format == VK_FORMAT_B8G8R8A8_UNORM;
                const auto* px = static_cast<const uint8_t*>(windowPixels.mapped);
                std::vector<float> rgb(static_cast<size_t>(ww) * wh * 3);
                for (size_t i = 0; i < static_cast<size_t>(ww) * wh; ++i)
                    for (int c = 0; c < 3; ++c) rgb[i * 3 + c] = px[i * 4 + (bgr ? 2 - c : c)] / 255.0f;
                bool ok = writePng16Rgb(base + ".png", static_cast<int>(ww), static_cast<int>(wh), rgb);
                ctx.destroyBuffer(windowPixels);
                std::printf("window screenshot %s.png %s\n", base.c_str(), ok ? "written" : "FAILED");
                break;
            }
            std::vector<float> ldr = renderer.readLdr();
            std::vector<float> hdr = renderer.readHdr();
            bool ok = writePng16Rgb(base + ".png", static_cast<int>(renderer.width()), static_cast<int>(renderer.height()), ldr);
            ok &= writeExrRgb(base + ".exr", static_cast<int>(renderer.hdrWidth()), static_cast<int>(renderer.hdrHeight()), hdr);
            std::printf("screenshot %s.{png,exr} %s (%.2f G rays)\n", base.c_str(), ok ? "written" : "FAILED",
                        sim.launchedRays() * 1e-9);
            app.screenshotRequested = false;
            if (batchScreenshot) break;
        }
    }

    vkDeviceWaitIdle(ctx.device());
    ImGui_ImplVulkan_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    vkDestroyDescriptorPool(ctx.device(), imguiPool, nullptr);
    vkDestroyFence(ctx.device(), fence, nullptr);
    vkDestroySemaphore(ctx.device(), imageReady, nullptr);
    if (snowfield) snowfield->destroy();
    renderer.destroy();
    sim.destroy();
    for (auto v : sc.views) vkDestroyImageView(ctx.device(), v, nullptr);
    for (auto s : sc.renderDone) vkDestroySemaphore(ctx.device(), s, nullptr);
    vkDestroySwapchainKHR(ctx.device(), sc.swapchain, nullptr);
    ctx.destroy();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
