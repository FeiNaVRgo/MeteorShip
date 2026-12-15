#include "engine/Scenes/SceneManager.h"

#include <algorithm>
#include <stdexcept>

namespace ms::engine::scenes {
    SceneManager::~SceneManager() = default;

    void SceneManager::updateCurrentScene(const float elapsedTime) const {
        if (currentScene != nullptr) currentScene->update(elapsedTime);
    }

    void SceneManager::changeScene(const std::string& name) {
        const auto found = scenes.find(name);
        if (found == scenes.end()) throw std::out_of_range("no scene named '" + name + "'");
        if (currentScene != nullptr) currentScene->destroy();
        currentScene = found->second.get();
        currentScene->init();
    }

    void SceneManager::shutdown() {
        if (currentScene != nullptr) currentScene->destroy();
        currentScene = nullptr;
    }

    void SceneManager::clear() {
        shutdown();
        for (const auto& [name, scene] : scenes) std::erase(worlds, scene->getWorld());
        scenes.clear();
    }

    void SceneManager::addScene(std::unique_ptr<Scene> scene) {
        if (!scene) throw std::invalid_argument("Cannot register a null scene.");
        const auto name = scene->getName();
        const auto [iterator, inserted] = scenes.try_emplace(name, std::move(scene));
        if (!inserted) {
            throw std::logic_error("A scene named '" + name + "' is already registered.");
        }
        worlds.push_back(iterator->second->getWorld());
    }
}
