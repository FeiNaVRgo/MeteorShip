#ifndef METEORSHIP_SCREENEVENT_H
#define METEORSHIP_SCREENEVENT_H

#include <string>

#include <sol/sol.hpp>

namespace ms::ui {
    // What a control of a screen sent while it was drawn (Ui::screen). The screen's
    // scene hands it to the script's actions[action](screen, event) in its next update.
    struct ScreenEvent {
        std::string action;
        // the control's new value: a number (slider), true or false (checkbox), the
        // option's number from 1 (combo); nil for a button
        sol::object value;
        sol::object row; // the list item the control was drawn for; nil outside lists
        sol::object arg; // its arg="...": the value itself when it is one {binding}, else the text
    };
}

#endif //METEORSHIP_SCREENEVENT_H
