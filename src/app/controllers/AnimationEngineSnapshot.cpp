#include "src/app/controllers/AnimationEngineSnapshot.hpp"

#include <sstream>
#include <vector>

#include "src/app/MyApp.hpp"
#include "src/render/gpu/resources/procedural/ProceduralMaterialGenerator.hpp"
#include "src/render/passes/vegetation/VegetationRenderer.hpp"
#include "src/render/passes/water/WaterRenderer.hpp"
#include "src/render/scene/SceneRenderer.hpp"
#include "src/world/scenes/Scene.hpp"
#include "src/world/weather/WeatherSystem.hpp"

void AnimationEngineSnapshot::capture(MyApp& app) {
    valid_ = false;
    settings_ = app.settings;
    cameraPosition_ = app.camera.getPosition();
    cameraOrientation_ = app.camera.getOrientation();
    cameraSpeed_ = app.camera.speed;
    cameraAngularSpeed_ = app.camera.angularSpeedRad;
    cloudWindDrift_ = app.cloudWindDrift_;
    dustWindDrift_ = app.dustWindDrift_;
    if (app.sceneRenderer) {
        sky_ = app.sceneRenderer->getSkySettings();
        clouds_ = app.sceneRenderer->getCloudSettings();
        atmosphere_ = app.sceneRenderer->getAtmosphereSettings();
        if (app.sceneRenderer->vegetationRenderer)
            wind_ = app.sceneRenderer->vegetationRenderer->getWindSettings();
        if (app.sceneRenderer->sdfRenderer) {
            smokeEffects_ = app.sceneRenderer->sdfRenderer->config().smoke;
            bulletEffects_ = app.sceneRenderer->sdfRenderer->config().bullet;
        }
    }
    water_ = app.waterParams;

    if (lighting::LightCollection* lights = app.activeLightCollection()) {
        std::ostringstream oss(std::ios::binary);
        lights->save(oss);
        lightsBlob_ = oss.str();
    }
    if (app.activeWeather_) {
        std::ostringstream oss(std::ios::binary);
        app.activeWeather_->save(oss);
        weatherBlob_ = oss.str();
    }
    layerEnabled_.clear();
    layerImpostor_.clear();
    if (app.world) {
        Scene& scene = app.world->activeScene();
        for (size_t i = 0; i < scene.layerCount(); ++i) {
            if (Layer* layer = scene.layerAt(i)) {
                layerEnabled_.emplace_back(layer->id(), layer->enabled());
                layerImpostor_.emplace_back(layer->id(), layer->impostorEnabled());
            }
        }
    }
    procedural_.clear();
    if (app.proceduralMaterials_ && app.proceduralMaterials_->ready()) {
        const uint32_t count = app.proceduralMaterials_->baseCount();
        procedural_.reserve(count);
        for (uint32_t b = 0; b < count; ++b)
            procedural_.push_back(app.proceduralMaterials_->settings(b));
    }
    valid_ = true;
}

void AnimationEngineSnapshot::restore(MyApp& app) const {
    if (!valid_) return;
    app.settings = settings_;
    app.camera.setPose(cameraPosition_, cameraOrientation_);
    app.camera.speed = cameraSpeed_;
    app.camera.angularSpeedRad = cameraAngularSpeed_;
    app.cloudWindDrift_ = cloudWindDrift_;
    app.dustWindDrift_ = dustWindDrift_;
    if (app.sceneRenderer && app.sceneRenderer->skyRenderer) {
        app.sceneRenderer->skyRenderer->setCloudWindDrift(cloudWindDrift_);
        app.sceneRenderer->skyRenderer->setDustWindDrift(dustWindDrift_);
    }
    if (app.sceneRenderer) {
        app.sceneRenderer->getSkySettings() = sky_;
        app.sceneRenderer->getCloudSettings() = clouds_;
        app.sceneRenderer->getAtmosphereSettings() = atmosphere_;
        if (app.sceneRenderer->vegetationRenderer)
            app.sceneRenderer->vegetationRenderer->getWindSettings() = wind_;
        if (app.sceneRenderer->sdfRenderer)
            app.sceneRenderer->sdfRenderer->applySmokeEffectConfig(smokeEffects_,
                                                                   bulletEffects_);
        if (app.sceneRenderer->waterRenderer) {
            for (size_t i = 0; i < app.waterParams.size() && i < water_.size(); ++i)
                app.sceneRenderer->waterRenderer->updateGPUParamsForLayer(
                    static_cast<uint32_t>(i), water_[i]);
        }
    }
    app.waterParams = water_;
    if (!lightsBlob_.empty()) {
        if (lighting::LightCollection* lights = app.activeLightCollection()) {
            std::istringstream iss(lightsBlob_, std::ios::binary);
            lights->load(iss);
        }
    }
    if (!weatherBlob_.empty() && app.activeWeather_) {
        std::istringstream iss(weatherBlob_, std::ios::binary);
        app.activeWeather_->load(iss);
    }
    if (app.world) {
        Scene& scene = app.world->activeScene();
        for (const auto& [id, enabled] : layerEnabled_) {
            if (Layer* layer = scene.findLayer(id)) layer->setEnabled(enabled);
        }
        for (const auto& [id, enabled] : layerImpostor_) {
            if (Layer* layer = scene.findLayer(id)) layer->setImpostorEnabled(enabled);
        }
    }
    if (app.proceduralMaterials_ && app.proceduralMaterials_->ready() &&
        !procedural_.empty()) {
        const uint32_t count = static_cast<uint32_t>(procedural_.size());
        for (uint32_t b = 0; b < count; ++b) {
            ProceduralTextureSettings& live = app.proceduralMaterials_->settings(b);
            if (!proceduralTextureSettingsEqual(live, procedural_[b])) {
                live = procedural_[b];
                app.proceduralMaterials_->notifyEdited(b);
            }
        }
    }
    app.deterministicAnimationActive_ = false;
    app.animationFovOverride_ = -1.0f;
}
