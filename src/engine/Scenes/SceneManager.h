#ifndef METEORSHIP_SCENEMANAGER_H
#define METEORSHIP_SCENEMANAGER_H

#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "engine/Scenes/Scene.h"

namespace ms::engine::scenes {
    // The scenes of a game by name, and the one that is current. Each scene's world also
    // goes into `worlds` (a WorldBox's) when the scene is added.
    class SceneManager {
        Scene* currentScene = nullptr;
        std::unordered_map<std::string, std::unique_ptr<Scene>> scenes;
        std::vector<std::shared_ptr<World>>& worlds;

    public:
        explicit SceneManager(std::vector<std::shared_ptr<World>>& worlds) : worlds(worlds) {}
        ~SceneManager();
        SceneManager(const SceneManager&) = delete;
        SceneManager& operator=(const SceneManager&) = delete;

        void updateCurrentScene(float elapsedTime) const;
        // the current scene's destroy(), then the named one's init(); throws for a name
        // no scene has
        void changeScene(const std::string& name);
        void addScene(std::unique_ptr<Scene> scene);
        // destroys the current scene (if any), leaving none current
        void shutdown();
        // shutdown(), then lets go of every scene and their worlds
        void clear();

        template<typename T, typename... Args>
        T& addScene(Args&&... args) {
            auto scene = std::make_unique<T>(std::forward<Args>(args)...);
            T& added = *scene;
            addScene(std::unique_ptr<Scene>(std::move(scene)));
            return added;
        }

        [[nodiscard]] Scene* getCurrentScene() const { return currentScene; }
    };
}

#endif //METEORSHIP_SCENEMANAGER_H
