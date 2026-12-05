#include "game/SceneLogic/Scenes/SceneGraphicsSettings.h"

#include <utility>

#include "game/Game.h"

namespace ms::scene_logic::scenes {
    namespace {
        constexpr sf::Vector2f LabelSize{120.f, 28.f};
        constexpr sf::Vector2f ControlSize{170.f, 28.f};
        constexpr float RowGap = 12.f;
        // horizontal shift of each column's labels from the title's centre
        constexpr float LeftColumn = -249.f;
        constexpr float RightColumn = 71.f;
    }

    SceneGraphicsSettings::Graphics& SceneGraphicsSettings::graphics() const {
        return game.getSettings()->graphics;
    }

    engine::ui::UINode& SceneGraphicsSettings::addCheckbox(const engine::ui::UINode& above, const std::string& text,
                                                   bool Graphics::* field) {
        auto& label = ui.root->add(engine::ui::widgets::LabelWidget{.text = text, .align = NK_TEXT_LEFT}, LabelSize);
        label.belowLeft(above, RowGap);
        auto& box = ui.root->add(engine::ui::widgets::CheckboxWidget{
                                     .text = "",
                                     .checked = graphics().*field,
                                     .onChanged = [this, field](const bool on) {
                                         graphics().*field = on;
                                         game.applyGraphicsSettings();
                                     }
                                 }, ControlSize);
        box.rightOf(label, 8.f);
        refreshers.emplace_back([this, &box, field] {
            if (auto* widget = box.getWidget<engine::ui::widgets::CheckboxWidget>()) widget->checked = graphics().*field;
        });
        return label;
    }

    engine::ui::UINode& SceneGraphicsSettings::addSlider(const engine::ui::UINode& above, const std::string& text,
                                                 double Graphics::* field, const float min, const float max,
                                                 const float step) {
        auto& label = ui.root->add(engine::ui::widgets::LabelWidget{.text = text, .align = NK_TEXT_LEFT}, LabelSize);
        label.belowLeft(above, RowGap);
        auto& slider = ui.root->add(engine::ui::widgets::SliderWidget{
                                        .value = static_cast<float>(graphics().*field),
                                        .min = min,
                                        .max = max,
                                        .step = step,
                                        .onChanged = [this, field](const float value) {
                                            graphics().*field = value;
                                            game.applyGraphicsSettings();
                                        }
                                    }, ControlSize);
        slider.rightOf(label, 8.f);
        refreshers.emplace_back([this, &slider, field] {
            if (auto* widget = slider.getWidget<engine::ui::widgets::SliderWidget>()) {
                widget->value = static_cast<float>(graphics().*field);
            }
        });
        return label;
    }

    SceneGraphicsSettings::SceneGraphicsSettings(Game& game, std::string name)
        : SceneBase(game, std::move(name)) {
        const auto buttonStyle = menuButtonSkin();
        ui.root = std::make_unique<engine::ui::UINode>();

        auto& title = ui.root->add(engine::ui::widgets::LabelWidget{.text = "GRAPHICS", .align = NK_TEXT_CENTERED},
                                   {400.f, 40.f});
        title.alignToParent(engine::ui::Alignment::Center, {0.f, -170.f});

        auto& effects = ui.root->add(engine::ui::widgets::LabelWidget{.text = "- EFFECTS -", .align = NK_TEXT_LEFT}, LabelSize);
        effects.below(title, 16.f, LeftColumn);
        const engine::ui::UINode* row = &effects;
        row = &addCheckbox(*row, "BLOOM", &Graphics::bloom);
        row = &addSlider(*row, "GLOW", &Graphics::bloom_intensity, 0.f, 2.f, 0.05f);
        row = &addSlider(*row, "VIGNETTE", &Graphics::vignette, 0.f, 0.6f, 0.05f);
        row = &addCheckbox(*row, "SCREEN FX", &Graphics::screen_effects);

        auto& lighting = ui.root->add(engine::ui::widgets::LabelWidget{.text = "- LIGHTING -", .align = NK_TEXT_LEFT},
                                      LabelSize);
        lighting.below(title, 16.f, RightColumn);
        row = &lighting;
        row = &addCheckbox(*row, "LIGHTS", &Graphics::lighting);
        row = &addSlider(*row, "AMBIENT", &Graphics::ambient, 0.4f, 1.2f, 0.05f);
        row = &addCheckbox(*row, "NORMAL MAPS", &Graphics::normal_maps);
        row = &addSlider(*row, "SURFACE", &Graphics::normal_strength, 0.f, 2.f, 0.05f);

        ui.root->add(engine::ui::widgets::ButtonWidget{
                         .text = "DEFAULTS",
                         .onClick = [this] {
                             graphics() = Graphics{};
                             this->game.applyGraphicsSettings();
                             refresh();
                         },
                         .style = buttonStyle
                     }, {180.f, 48.f}).alignToParent(engine::ui::Alignment::Center, {-100.f, 130.f});
        ui.root->add(engine::ui::widgets::ButtonWidget{
                         .text = "BACK",
                         .onClick = goTo("settings"),
                         .style = buttonStyle
                     }, {180.f, 48.f}).alignToParent(engine::ui::Alignment::Center, {100.f, 130.f});
    }

    void SceneGraphicsSettings::init() {
        refresh();
    }

    void SceneGraphicsSettings::refresh() {
        for (const auto& refresher : refreshers) refresher();
    }
}
