#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

#include "src/server/AnimationEditorApi.hpp"
#include "src/server/ChunkIdRegistry.hpp"
#include "src/server/ChunkMesh.hpp"
#include "src/server/ChunkSnapshot.hpp"
#include "src/server/SceneServer.hpp"
#include "src/world/scenes/export/BlenderExport.hpp"
#include "src/world/scenes/LocalScene.hpp"
#include "src/world/scenes/LoadOptions.hpp"
#include "src/world/scenes/MainSceneLoader.hpp"
#include "src/world/scenes/SceneLightPresets.hpp"
#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/SceneLoaderFactory.hpp"
#include "src/world/scenes/SceneType.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentLayer.hpp"
#include "src/world/scenes/document/SceneJson.hpp"

namespace {
std::atomic<bool> g_run{true};
void onSignal(int) { g_run = false; }

uint16_t parsePort(int argc, char** argv) {
    uint16_t port = 8080;
    const char* env = std::getenv("CHUNK_PORT");
    if (env && *env) {
        try { port = static_cast<uint16_t>(std::stoi(env)); } catch (...) {}
    }
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if ((a == "--port" || a == "-p") && i + 1 < argc) {
            try { port = static_cast<uint16_t>(std::stoi(argv[++i])); } catch (...) {}
        } else if (a.rfind("--port=", 0) == 0) {
            try { port = static_cast<uint16_t>(std::stoi(a.substr(7))); } catch (...) {}
        }
    }
    return port;
}

// --generate forces the procedural MainSceneLoader scene even when a saved
// scene bundle exists (headless scene/brush testing).
bool parseGenerateArg(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--generate") return true;
    }
    return false;
}

// --vulkan: delegate to the full Vulkan engine (bin/app) in agent-server mode.
// The CPU-only server keeps working for export/chunk streaming; this mode is
// for when the server must also render frames (GET /render) and drive the
// camera/brush/layers. The app owns the GPU and the render thread, so it is
// the only process that can provide those endpoints.
bool parseVulkanArg(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--vulkan" || a == "--render" || a == "--gpu") return true;
    }
    return false;
}

int runVulkanServer(uint16_t port, const std::string& scenePath, bool forceGenerate) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path self = fs::read_symlink("/proc/self/exe", ec);
    fs::path app = ec ? fs::path() : self.parent_path() / "app";
    if (app.empty() || !fs::exists(app, ec)) {
        std::cerr << "server: --vulkan requires the Vulkan app next to this binary ("
                  << app.string() << "); build it with `make` or `make debug` first\n";
        return 1;
    }
    // --generate maps to the app's procedural Main scene; an explicit --scene
    // takes precedence (the app applies VULKAN_SCENE before its env defaults).
    if (forceGenerate && scenePath.empty() && !std::getenv("VULKAN_MAIN_SCENE"))
        setenv("VULKAN_MAIN_SCENE", "1", 0);

    std::vector<std::string> args;
    args.push_back(app.string());
    args.push_back("--serve=" + std::to_string(port));
    args.push_back("--headless");
    args.push_back("--local");
    if (!scenePath.empty()) {
        args.push_back("--scene");
        args.push_back(scenePath);
    }
    std::vector<char*> execArgs;
    execArgs.reserve(args.size() + 1);
    for (std::string& arg : args) execArgs.push_back(arg.data());
    execArgs.push_back(nullptr);

    std::cout << "server: --vulkan: handing over to " << app.string()
              << " (agent API on http://localhost:" << port << "/, /render)" << std::endl;
    execv(app.c_str(), execArgs.data());
    std::cerr << "server: execv failed: " << std::strerror(errno) << "\n";
    return 1;
}

// --export-glb <path> / --export-blend <path>: same exporter, the extension
// selects the output (.glb writes the interchange file, .blend additionally
// runs Blender headlessly to save the scene).
std::string parseExportArg(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if ((a == "--export-glb" || a == "--export-blend") && i + 1 < argc) return argv[++i];
        if (a.rfind("--export-glb=", 0) == 0) return a.substr(13);
        if (a.rfind("--export-blend=", 0) == 0) return a.substr(15);
    }
    return {};
}

std::string parseSceneArg(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--scene" && i + 1 < argc) return argv[++i];
        if (a.rfind("--scene=", 0) == 0) return a.substr(8);
    }
    return {};
}

std::string findDefaultScene(const std::string& overridePath) {
    if (!overridePath.empty()) return overridePath;
    static const char* kCandidates[] = {
        "default.scene",       // CWD = bin/
        "../default.scene",    // CWD = bin/, source tree scenes
        "bin/default.scene"    // CWD = repo root
    };
    for (const char* p : kCandidates) {
        std::error_code ec;
        if (std::filesystem::exists(p, ec)) return p;
    }
    return {};
}

bool looksLikeSceneDocument(const std::string& path) {
    if (std::filesystem::path(path).extension() == ".vkscene") return true;
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    char ch = 0;
    while (in.get(ch)) {
        if (!std::isspace(static_cast<unsigned char>(ch))) return ch == '{';
    }
    return false;
}
} // namespace

int main(int argc, char** argv) {
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    const uint16_t port = parsePort(argc, argv);
    const std::string sceneArg = parseSceneArg(argc, argv);
    const std::string exportGlb = parseExportArg(argc, argv);
    const bool exportMode = !exportGlb.empty();
    const bool forceGenerate = parseGenerateArg(argc, argv);
    const bool vulkanMode = parseVulkanArg(argc, argv);

    if (vulkanMode) {
        if (exportMode) {
            std::cerr << "server: --vulkan cannot be combined with --export-glb/--export-blend\n";
            return 1;
        }
        return runVulkanServer(port, sceneArg, forceGenerate);
    }

    const std::string scenePath = forceGenerate ? std::string() : findDefaultScene(sceneArg);
    std::shared_ptr<SceneDocument> sceneDocument;
    if (!scenePath.empty() && looksLikeSceneDocument(scenePath)) {
        sceneDocument = std::make_shared<SceneDocument>();
        std::string loadError;
        if (!sceneDocument->loadFromFile(scenePath, &loadError)) {
            std::cerr << "server: invalid scene document '" << scenePath
                      << "': " << loadError << "\n";
            return 1;
        }
        if (!SceneLoaderFactory::isKnownType(sceneDocument->sceneType)) {
            std::cerr << "server: unknown scene builder '"
                      << sceneDocument->sceneType << "' in " << scenePath
                      << "\n";
            return 1;
        }
    }

    LocalScene mainScene;
    if (sceneDocument) {
        scene::applySceneLightPreset(mainScene.lights(), *sceneDocument);
        auto declaredEnabled = [&](const SceneDocumentLayer& declaration) {
            if (!declaration.enabled) return false;
            if (declaration.role == "scene-forest") {
                if (std::getenv("VULKAN_NO_TREES") != nullptr) return false;
                if (const char* env = std::getenv("VULKAN_TREES_PER_FAMILY");
                    env != nullptr && std::atol(env) == 0) {
                    return false;
                }
                if (const geojson::Value* forest =
                        sceneDocument->configMember("forest");
                    forest && forest->isObject()) {
                    bool enabled = true;
                    if (sceneJsonReadBool(*forest, "enabled", enabled) && !enabled)
                        return false;
                }
            } else if (declaration.role == "plant") {
                if (std::getenv("VULKAN_NO_PLANTS") != nullptr) return false;
                if (const char* env = std::getenv("VULKAN_PLANTS_PER_LAYER");
                    env != nullptr && std::atoi(env) <= 0) {
                    return false;
                }
                if (const geojson::Value* plants =
                        sceneDocument->configMember("plants");
                    plants && plants->isObject()) {
                    bool enabled = true;
                    if (sceneJsonReadBool(*plants, "enabled", enabled) && !enabled)
                        return false;
                    double number = 0.0;
                    if (sceneJsonReadNumber(*plants, "perLayer", number) &&
                        number <= 0.0) {
                        return false;
                    }
                }
            }
            return true;
        };
        for (const SceneDocumentLayer& declaration : sceneDocument->dynamicLayers) {
            if (declaration.global) continue;
            if (!declaredEnabled(declaration)) continue;
            bool present = false;
            for (size_t i = 0; i < mainScene.layerCount(); ++i) {
                const Layer* layer = mainScene.layerAt(i);
                if (layer && layer->name() == declaration.name) {
                    present = true;
                    break;
                }
            }
            if (present) continue;
            LayerRendererType renderer = LayerRendererType::Solid;
            if (declaration.renderer == "water") renderer = LayerRendererType::Water;
            else if (declaration.renderer == "video") renderer = LayerRendererType::Video;
            Layer* added = declaration.id >= 0
                ? mainScene.addLayerWithId(declaration.id, declaration.name, renderer)
                : mainScene.addLayer(declaration.name, renderer);
            if (added && !declaration.enabled) added->setEnabled(false);
        }
    }
    // The server class owns the transport + providers; the handlers below feed
    // it live octree edits while the scene is built or edited.
    SceneServer server(mainScene, port, /*verbose=*/true);
    // Animation Graph Editor transport bridge: project editing/validation is
    // CPU-only and works here; rendering requires bin/app --serve (the API
    // reports that clearly). The video route is harmless when no job exists.
    AnimationEditorApi animationEditor;
    if (!exportMode) {
        server.setAnimationTextHandler([&animationEditor](const std::string& payload) {
            return animationEditor.handleText(payload);
        });
        server.setAnimationVideoHandler(
            [&animationEditor](const std::string& query, std::string& filePath,
                               std::string& contentType, std::string& error, int& status) {
                return animationEditor.resolveVideo(query, filePath, contentType, error, status);
            });
    }

    std::atomic<uint64_t> nSolid{0}, nSolidDel{0}, nLiquid{0}, nLiquidDel{0};
    auto makeUpsert = [&](Layer::Id layer) -> Octree::OctreeNodeDataHandler {
        return [&, layer](const OctreeNodeData& nd) {
            if (exportMode) return;
            server.pushUpsert(nd, layer);
            if (layer == LAYER_OPAQUE) ++nSolid;
            else if (layer == LAYER_TRANSPARENT) ++nLiquid;
        };
    };
    auto makeErase = [&](Layer::Id layer) -> Octree::OctreeNodeDataHandler {
        return [&, layer](const OctreeNodeData& nd) {
            if (exportMode) return;
            server.pushDelete(nd, layer);
            if (layer == LAYER_OPAQUE) ++nSolidDel;
            else if (layer == LAYER_TRANSPARENT) ++nLiquidDel;
        };
    };
    const size_t nLayers = mainScene.layerCount();
    std::vector<Octree::OctreeNodeDataHandler> upserts;
    std::vector<Octree::OctreeNodeDataHandler> erases;
    upserts.reserve(nLayers);
    erases.reserve(nLayers);
    for (size_t i = 0; i < nLayers; ++i) {
        const Layer* l = mainScene.layerAt(i);
        if (!l) continue;
        upserts.push_back(makeUpsert(l->id()));
        erases.push_back(makeErase(l->id()));
    }

    if (!exportMode) {
        try {
            server.start();
        } catch (const std::exception& e) {
            std::cerr << "server: web start failed: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "server: viewer at http://localhost:" << port << "/  (ws /ws, health /health)\n"
                  << "server: open the page from the URL above so its WebSocket reaches /ws on the same host:port\n"
                  << "server: (use ?port=<p> or ?ws=ws://host:port/ws to point the page elsewhere)\n";
    }

    // Load AFTER the web server is up so live octree updates stream to
    // browsers that are already connected.
    if (forceGenerate) {
        std::cout << "server: --generate: building the procedural MainSceneLoader scene\n";
    }
    auto t0 = std::chrono::steady_clock::now();
    if (!scenePath.empty()) {
        std::cout << "server: loading scene file '" << scenePath << "'\n";
        if (sceneDocument) {
            scene::LoadOptions options;
            options.document = sceneDocument;
            if (sceneDocument->sceneType == scene::kOpenWorldType) {
                options.openWorldTerrain.readConfiguration(
                    sceneDocument->terrainConfiguration);
            }
            std::unique_ptr<SceneLoaderCallback> loader =
                SceneLoaderFactory::create(sceneDocument->sceneType, options);
            if (!loader && sceneDocument->sceneType != scene::kEmptyType) {
                std::cerr << "server: scene builder produced no loader: "
                          << sceneDocument->sceneType << "\n";
                mainScene.stopPools();
                return 1;
            }
            if (loader) mainScene.loadScene(*loader, upserts, erases);
        } else {
            mainScene.load(scenePath, upserts, erases, nullptr);
        }
    } else {
        std::cout << "server: no scene file found, generating procedural map\n";
        MainSceneLoader mainSceneLoader;
        mainScene.loadScene(mainSceneLoader, upserts, erases);
    }
    auto t1 = std::chrono::steady_clock::now();
    double secs = std::chrono::duration<double>(t1 - t0).count();
    auto snap = chunksnap::collectAll(server.ids(), mainScene);
    size_t nOpq = 0, nTrn = 0;
    for (auto& r : snap) (r.layer == 0 ? nOpq : nTrn)++;
    std::cout << "server: ready in " << secs << "s"
              << " (chunks=" << snap.size() << " opaque=" << nOpq
              << " transparent=" << nTrn << ")"
              << " upserts(opaque=" << nSolid.load() << " transparent=" << nLiquid.load() << ")"
              << " deletes(opaque=" << nSolidDel.load() << " transparent=" << nLiquidDel.load() << ")\n";

    if (exportMode) {
        blender_export::Options options;
        options.outputPath = exportGlb;
        const blender_export::Stats stats =
            blender_export::exportSceneToBlender(mainScene, options, {},
                [](float f, const std::string& phase) {
                    std::cout << "[server] export " << int(f * 100.0f) << "% " << phase << "\n";
                });
        if (!stats.ok) {
            std::cerr << "server: Blender export failed: " << stats.error << std::endl;
        } else {
            if (stats.blendWritten) {
                std::cout << "server: Blender scene saved: " << stats.blendPath << std::endl;
            }
            if (!stats.warning.empty()) {
                std::cerr << "server: warning: " << stats.warning << std::endl;
            }
            std::cout << "server: Blender export ok: " << stats.outputPath
                      << " script=" << stats.scriptPath
                      << " config=" << stats.configPath << std::endl;
        }
        mainScene.stopPools();
        return stats.ok ? 0 : 1;
    }

    while (g_run) std::this_thread::sleep_for(std::chrono::milliseconds(200));

    std::cout << "\nserver: shutting down\n";
    server.stop();
    mainScene.stopPools();
    return 0;
}
