#include "engine/Input/LuaLayers.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>

#include <sol/sol.hpp>

#include "engine/Scripting/LuaCall.h"
#include "engine/Scripting/lua_event_bindings.h"

namespace ms::engine::input {
    // a Lua function as a layer: it takes the events it returns true for
    class LuaLayers::Layer final : public InputLayer {
    public:
        std::int64_t id;
        sol::protected_function function;

        Layer(const std::int64_t layerId, sol::protected_function layerFunction)
            : id(layerId), function(std::move(layerFunction)) {}

        Handled handle(const sf::Event& event) override {
            lua_State* L = function.lua_state();
            const auto name = scripting::push_window_event(L, event);
            if (name.empty()) return Handled::Passed;
            const sol::table table = sol::stack::pop<sol::table>(L);
            // a copy: the function may remove its own layer
            const auto call = function;
            const auto result = call(name, table);
            if (!scripting::checkLuaResult(result, "input layer")) return Handled::Passed;
            return result.get_type() == sol::type::boolean && result.get<bool>() ? Handled::Taken : Handled::Passed;
        }
    };

    namespace {
        LayerPlace placeNamed(const std::string& name) {
            if (name == "tools") return LayerPlace::Tools;
            if (name == "ui") return LayerPlace::Ui;
            if (name == "scripts") return LayerPlace::Scripts;
            if (name == "world") return LayerPlace::World;
            throw std::runtime_error("input.add_layer: no place '" + name + "' (tools, ui, scripts or world)");
        }
    }

    LuaLayers::LuaLayers(InputStack& inputStack) : stack(inputStack) {}

    LuaLayers::~LuaLayers() { clear(); }

    void LuaLayers::clear() {
        for (const auto& layer : layers) stack.remove(*layer);
        layers.clear();
    }

    void LuaLayers::bind(sol::state& lua) {
        auto table = lua.create_named_table("input");
        // input.add_layer(function(name, event) ... end [, place]) -> a number for remove_layer
        table.set_function("add_layer", [this](sol::protected_function function, const sol::optional<std::string>& place) {
            if (!function.valid()) throw std::runtime_error("input.add_layer: give it a function");
            const auto where = placeNamed(place.value_or("scripts"));
            auto& layer = *layers.emplace_back(std::make_unique<Layer>(nextId++, std::move(function)));
            stack.add(layer, where);
            return layer.id;
        });
        // input.remove_layer(number): nothing for one already gone
        table.set_function("remove_layer", [this](const std::int64_t id) {
            const auto found = std::ranges::find_if(layers, [id](const auto& layer) { return layer->id == id; });
            if (found == layers.end()) return;
            stack.remove(**found);
            // (also from inside its own function: handle uses nothing of the layer after the call)
            layers.erase(found);
        });
        // input.is_down("W" | "MouseLeft"...) -> held for the world under every layer
        table.set_function("is_down", [this](const std::string& name) {
            const auto input = parseInput(name);
            if (!input) throw std::runtime_error("input.is_down: no key or button '" + name + "'");
            return stack.isDown(*input);
        });
    }
}
