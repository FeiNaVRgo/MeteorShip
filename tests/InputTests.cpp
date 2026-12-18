// The input stack (engine/Input/InputStack.h): layers top first, a press belongs to the
// layer that took it, blocking layers, and what the world under them reads as held.

#include "TestFramework.h"

#include <functional>

#include <SFML/Window/Event.hpp>

#include "engine/Input/InputStack.h"

using namespace ms;

namespace {
    using engine::input::Handled;
    using engine::input::InputStack;
    using engine::input::LayerPlace;
    using Key = sf::Keyboard::Key;
    using Button = sf::Mouse::Button;

    // a layer that takes what `takes` says, counting what reaches it
    struct Fake final : engine::input::InputLayer {
        std::function<bool(const sf::Event&)> takes = [](const sf::Event&) { return false; };
        std::function<void()> onHandle;
        bool blocking = false;
        int handled = 0;
        int seen = 0;

        void see(const sf::Event&) override { ++seen; }
        Handled handle(const sf::Event& event) override {
            ++handled;
            if (onHandle) onHandle();
            return takes(event) ? Handled::Taken : Handled::Passed;
        }
        [[nodiscard]] bool blocks() const override { return blocking; }
    };

    sf::Event press(const Key key) { return sf::Event::KeyPressed{.code = key}; }
    sf::Event release(const Key key) { return sf::Event::KeyReleased{.code = key}; }
    sf::Event press(const Button button) { return sf::Event::MouseButtonPressed{.button = button, .position = {5, 5}}; }
    sf::Event release(const Button button) { return sf::Event::MouseButtonReleased{.button = button, .position = {5, 5}}; }

    bool isKey(const sf::Event& event, const Key key) {
        const auto* pressed = event.getIf<sf::Event::KeyPressed>();
        return pressed && pressed->code == key;
    }
}

TEST(input_goes_down_the_layers_until_one_takes_it) {
    InputStack stack;
    Fake world;
    Fake ui;
    Fake tools;
    ui.takes = [](const sf::Event& event) { return isKey(event, Key::A); };
    // added out of order: their places decide
    stack.add(world, LayerPlace::World);
    stack.add(tools, LayerPlace::Tools);
    stack.add(ui, LayerPlace::Ui);

    CHECK(stack.handle(press(Key::A)) == Handled::Taken);
    CHECK(tools.handled == 1 && ui.handled == 1 && world.handled == 0);
    CHECK(stack.handle(press(Key::B)) == Handled::Passed); // the game's listeners hear it
    CHECK(tools.handled == 2 && ui.handled == 2 && world.handled == 1);
    // every layer sees every event, taken or not
    CHECK(tools.seen == 2 && ui.seen == 2 && world.seen == 2);

    // two in one place: the one added last is on top
    Fake later;
    later.takes = [](const sf::Event&) { return true; };
    stack.add(later, LayerPlace::Ui);
    (void)stack.handle(press(Key::C));
    CHECK(later.handled == 1 && ui.handled == 2);
}

TEST(a_press_belongs_to_the_layer_that_took_it_until_it_is_let_go) {
    InputStack stack;
    Fake ui;
    Fake keys;
    ui.takes = [](const sf::Event& event) { return event.is<sf::Event::MouseButtonPressed>(); };
    stack.add(ui, LayerPlace::Ui);
    stack.add(keys, LayerPlace::World);

    // a click on a button: the views', so the turrets don't fire while it is held
    CHECK(stack.handle(press(Button::Left)) == Handled::Taken);
    CHECK(!stack.isDown(Button::Left));
    // its release goes to the views only
    const int before = keys.handled;
    CHECK(stack.handle(release(Button::Left)) == Handled::Taken);
    CHECK(keys.handled == before);

    // a press no layer takes is the world's while it is held
    CHECK(stack.handle(press(Key::W)) == Handled::Passed);
    CHECK(stack.isDown(Key::W));
    CHECK(!stack.isDown(Key::S));
    // a key repeating doesn't change whose it is
    ui.takes = [](const sf::Event&) { return true; };
    (void)stack.handle(press(Key::W));
    CHECK(stack.isDown(Key::W));
    ui.takes = [](const sf::Event&) { return false; };
    (void)stack.handle(release(Key::W));
    CHECK(!stack.isDown(Key::W));
}

TEST(a_blocking_layer_lets_nothing_past_and_the_world_holds_nothing) {
    InputStack stack;
    Fake console;
    Fake world;
    stack.add(console, LayerPlace::Tools);
    stack.add(world, LayerPlace::World);
    (void)stack.handle(press(Key::W));
    CHECK(stack.isDown(Key::W));

    console.blocking = true; // opened
    CHECK(stack.blocked() && !stack.isDown(Key::W));
    CHECK(stack.handle(press(Key::D)) == Handled::Taken);
    CHECK(world.handled == 1); // only the W before
    (void)stack.handle(release(Key::D));

    console.blocking = false; // closed with W still held
    CHECK(stack.isDown(Key::W) && !stack.isDown(Key::D));
}

TEST(the_world_holds_nothing_while_the_window_is_behind) {
    InputStack stack;
    (void)stack.handle(press(Key::W));
    CHECK(stack.isDown(Key::W));
    // no release comes while another window has the keyboard
    CHECK(stack.handle(sf::Event::FocusLost{}) == Handled::Passed);
    CHECK(!stack.hasFocus() && !stack.isDown(Key::W));
    (void)stack.handle(sf::Event::FocusGained{});
    CHECK(stack.hasFocus() && !stack.isDown(Key::W)); // until it is pressed again
    (void)stack.handle(press(Key::W));
    CHECK(stack.isDown(Key::W));
}

TEST(layers_can_come_and_go_while_an_event_goes_down) {
    InputStack stack;
    Fake top;
    Fake below;
    stack.add(top, LayerPlace::Ui);
    stack.add(below, LayerPlace::World);
    // the top one takes a key and removes the one under it (a scene changes)
    top.takes = [](const sf::Event& event) { return isKey(event, Key::Escape); };
    top.onHandle = [&] { stack.remove(below); };
    CHECK(stack.handle(press(Key::Q)) == Handled::Passed);
    CHECK(below.handled == 0 && !stack.contains(below));

    // a press taken by a layer that is gone by its release: the release is nobody's
    top.onHandle = {};
    (void)stack.handle(press(Key::Escape));
    stack.remove(top);
    CHECK(stack.size() == 0);
    CHECK(stack.handle(release(Key::Escape)) == Handled::Taken);
    CHECK(!stack.isDown(Key::Escape));
    // the window's other events reach no handle(), and the listeners hear them
    CHECK(stack.handle(sf::Event::Resized{.size = {800, 600}}) == Handled::Passed);
}
