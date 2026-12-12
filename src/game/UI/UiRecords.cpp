#include "game/UI/Ui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <ranges>
#include <string>
#include <vector>

#include "engine/UI/Nk.h"

// The stats screens: the run report when the ship is lost, and a save file's record.
//
// Both should read like a file kept on a prisoner rather than a scoreboard: a mugshot, a
// stamp, kills and losses scratched into the wall in fives, numbers that tick up one line
// at a time in the dark.

namespace ms::ui {
    using namespace draw;

    namespace {
        constexpr nk_color Silhouette{58, 76, 88, 255}; // an unknown kind: a dim shape in the dark
        constexpr nk_color Chalk{150, 172, 180, 255};   // marks scratched into the wall
        constexpr nk_color Blood{200, 70, 92, 255};     // the stamp, once it has settled
        constexpr float SectionGap = 12.f;
        constexpr float SectionTitle = 34.f;
        constexpr float ButtonHeight = 40.f;

        // the stroke pattern of tally marks: four upright, the fifth across them
        constexpr float MarkPitch = 5.f;   // from one upright to the next
        constexpr float GroupPitch = 26.f; // from one group of five to the next

        float ease(const float t) {
            const float clamped = std::clamp(t, 0.f, 1.f);
            return 1.f - (1.f - clamped) * (1.f - clamped) * (1.f - clamped);
        }

        struct nk_rect centered(const sf::Vector2f window, const sf::Vector2f size) {
            const float w = std::min(size.x, window.x - 16.f);
            const float h = std::min(size.y, window.y - 16.f);
            return nk_rect(std::round((window.x - w) / 2.f), std::round((window.y - h) / 2.f), w, h);
        }

        // 12345 -> "12,345"
        std::string thousands(const long long value) {
            auto digits = std::to_string(value < 0 ? -value : value);
            for (auto at = static_cast<std::ptrdiff_t>(digits.size()) - 3; at > 0; at -= 3) digits.insert(static_cast<std::size_t>(at), ",");
            return value < 0 ? "-" + digits : digits;
        }

        // "12:34" under an hour, "3h 05m" from there
        std::string longTime(const double seconds) {
            const auto total = static_cast<long long>(std::max(0.0, seconds));
            if (total < 3600) return std::format("{}:{:02}", total / 60, total % 60);
            return std::format("{}h {:02}m", total / 3600, (total / 60) % 60);
        }

        std::string formatted(const double value, const StatNumber::Format format) {
            switch (format) {
                case StatNumber::Format::Time: return longTime(value);
                // a world pixel is taken for a metre
                case StatNumber::Format::Distance:
                    if (value < 1000.0) return thousands(std::llround(value)) + " M";
                    if (value < 100000.0) return std::format("{:.1f} KM", value / 1000.0);
                    return thousands(std::llround(value / 1000.0)) + " KM";
                case StatNumber::Format::Plain: break;
            }
            return thousands(std::llround(value));
        }

        // the parts joined by " · ", leaving out the last ones until the line fits `width`
        std::string fitting(const Font& font, const std::vector<std::string>& parts, const float width) {
            for (auto count = parts.size(); count > 0; --count) {
                std::string line;
                for (std::size_t i = 0; i < count; ++i) line += (i == 0 ? "" : "  ·  ") + parts[i];
                if (font.width(line) <= width || count == 1) return line;
            }
            return {};
        }

        std::string upper(std::string text) {
            for (auto& letter : text) letter = static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
            return text;
        }
    }

    // ---- parts ----------------------------------------------------------------------

    void Ui::section(const struct nk_rect area, const std::string_view title, const std::string_view note) {
        auto* paint = canvas();
        frame(paint, area, Rule, SlotFill, 4.f);
        // a small lit notch before the title, the way the HUD marks its parts
        rect(paint, nk_rect(area.x + 12.f, area.y + 12.f, 4.f, 10.f), CyanMid);
        text(paint, fonts.label, area.x + 22.f, area.y + 22.f, title, Label);
        if (!note.empty()) text(paint, fonts.label, area.x + area.w - 12.f - fonts.label.width(note), area.y + 22.f, note, SlotBorder);
        rect(paint, nk_rect(area.x + 8.f, area.y + SectionTitle - 6.f, area.w - 16.f, 2.f), Rule);
    }


    void Ui::statIcon(const StatIcon& icon, const struct nk_rect box, const bool dark) {
        auto* paint = canvas();
        const nk_color tint = dark ? Silhouette : rgba(icon.tint);
        const float cx = std::round(box.x + box.w / 2.f);
        const float cy = std::round(box.y + box.h / 2.f);
        const float radius = std::max(4.f, std::floor(std::min(box.w, box.h) * 0.34f / 2.f) * 2.f);
        switch (icon.shape) {
            case StatIcon::Shape::Sprite:
                if (icon.sprite) {
                    sprite(paint, box, *icon.sprite, tint);
                    return;
                }
                break;
            case StatIcon::Shape::Rock: {
                // a lumpy disc in rows of two pixels, lit from the top left
                for (float y = -radius; y < radius; y += 2.f) {
                    const float across = std::sqrt(std::max(0.f, radius * radius - (y + 1.f) * (y + 1.f)));
                    const auto row = static_cast<std::uint32_t>(y + radius);
                    const float bite = 0.22f * static_cast<float>(hash32(row / 4u + 3u) % 100u) / 100.f;
                    const float half = std::round(across * (1.f - bite) / 2.f) * 2.f;
                    if (half <= 0.f) continue;
                    const float light = y < 0.f ? 1.f : 0.72f;
                    rect(paint, nk_rect(cx - half, cy + y, half, 2.f), scaled(tint, light));
                    rect(paint, nk_rect(cx, cy + y, half, 2.f), scaled(tint, light * 0.85f));
                }
                return;
            }
            case StatIcon::Shape::Hole: {
                // a flattened ring of light round a black middle
                for (float y = -radius * 0.55f; y < radius * 0.55f; y += 2.f) {
                    const float t = (y + 1.f) / (radius * 0.55f);
                    const float half = std::round(radius * std::sqrt(std::max(0.f, 1.f - t * t)) / 2.f) * 2.f;
                    rect(paint, nk_rect(cx - half, cy + y, 2.f * half, 2.f), scaled(tint, 0.55f + 0.45f * (1.f - std::abs(t))));
                }
                const float core = std::round(radius * 0.5f / 2.f) * 2.f;
                for (float y = -core; y < core; y += 2.f) {
                    const float t = (y + 1.f) / core;
                    const float half = std::round(core * std::sqrt(std::max(0.f, 1.f - t * t)) / 2.f) * 2.f;
                    rect(paint, nk_rect(cx - half, cy + y, 2.f * half, 2.f), Background);
                }
                return;
            }
            case StatIcon::Shape::Unknown:
                break;
        }
        // nothing to show: a dashed box with a question mark
        const float side = std::min(box.w, box.h) * 0.7f;
        const auto mark = nk_rect(std::round(cx - side / 2.f), std::round(cy - side / 2.f), std::round(side), std::round(side));
        dashed(paint, mark, dark ? Rule : SlotBorder);
        textIn(paint, fonts.labelBold, mark, "?", dark ? SlotBorder : Label, Align::Center);
    }

    int Ui::tallyCapacity(const float width, const float height, const float markHeight, const float lineGap) {
        const int groups = std::max(0, static_cast<int>((width + GroupPitch - 4.f * MarkPitch) / GroupPitch));
        const int lines = std::max(0, static_cast<int>((height + lineGap) / (markHeight + lineGap)));
        return groups * 5 * lines;
    }

    int Ui::tallyMarks(const float x, const float top, const float right, const float bottom, const float height,
                       const float lineGap, const int count, const nk_color color) {
        auto* paint = canvas();
        const int perLine = tallyCapacity(right - x, height, height, lineGap);
        if (perLine <= 0) return 0;
        int drawn = 0;
        for (int mark = 0; mark < count; ++mark) {
            const int line = mark / perLine;
            const float lineTop = top + static_cast<float>(line) * (height + lineGap);
            if (lineTop + height > bottom + 0.5f) break;
            const int inLine = mark % perLine;
            const float groupX = x + static_cast<float>(inLine / 5) * GroupPitch;
            const int stroke = inLine % 5;
            // scratched by hand: no two the same length
            const auto noise = hash32(static_cast<std::uint32_t>(mark) * 7u + 11u);
            const float shorter = static_cast<float>(noise % 3u) * 2.f;
            const float lower = static_cast<float>((noise >> 4) % 2u) * 2.f;
            if (stroke < 4) {
                rect(paint, nk_rect(groupX + static_cast<float>(stroke) * MarkPitch, lineTop + lower, 2.f, height - shorter), color);
            } else {
                nk_stroke_line(paint, groupX - 3.f, lineTop + height - 3.f, groupX + 3.f * MarkPitch + 5.f, lineTop + 3.f, 2.f, color);
            }
            ++drawn;
        }
        return drawn;
    }

    // ---- the run report -------------------------------------------------------------

    RunReportResult Ui::runReport(const RunReportView& view) {
        RunReportResult result;
        const auto size = windowSize();

        // when what shows (seconds since the report opened)
        constexpr float Intro = 0.7f;      // the dark comes down, the title and the mugshot
        constexpr float LineGap = 0.3f;    // between two numbers
        constexpr float CountUp = 0.45f;   // a number counting up
        constexpr float AfterLines = 0.35f;
        constexpr float MarksFor = 3.2f;   // all the kills' marks together, at most about
        constexpr float StampWait = 0.6f;
        constexpr float AfterStamp = 0.45f;
        constexpr float RowHeight = 34.f;
        constexpr float MarkHeight = 16.f;

        const float width = std::min(880.f, size.x - 32.f);
        const float numbersHeight = std::max(150.f, static_cast<float>(view.numbers.size()) * 26.f);
        const float fixedHeight = 32.f + 44.f + 14.f + numbersHeight + 18.f + 30.f + 14.f + 64.f + 14.f + ButtonHeight;
        const int fitRows = std::max(1, static_cast<int>((size.y - 32.f - fixedHeight) / RowHeight));
        const int kindCount = static_cast<int>(view.kills.size());
        // a last row tells of the kinds that didn't fit
        const int rows = kindCount <= fitRows ? std::max(1, kindCount) : fitRows;
        const int shownKinds = kindCount <= fitRows ? kindCount : fitRows - 1;
        const float height = std::min(size.y - 16.f, fixedHeight + static_cast<float>(rows) * RowHeight);
        const auto bounds = nk_rect(std::round((size.x - width) / 2.f), std::round((size.y - height) / 2.f), width, height);

        const auto& pad = ctx->style.window.padding;
        const auto inner = nk_rect(bounds.x + 2.f * pad.x, bounds.y + pad.y, bounds.w - 4.f * pad.x, bounds.h - 2.f * pad.y);
        // the kills' rows: icon, name, marks, count
        const float iconWidth = 40.f;
        const float nameWidth = 150.f;
        const float countWidth = 64.f;
        const float marksX = inner.x + iconWidth + 10.f + nameWidth;
        const float marksRight = inner.x + inner.w - countWidth;
        const int perRow = tallyCapacity(marksRight - marksX, MarkHeight, MarkHeight, 0.f);
        std::vector<int> rowMarks;
        int totalMarks = 0;
        for (int kind = 0; kind < shownKinds; ++kind) {
            rowMarks.push_back(std::min(view.kills[static_cast<std::size_t>(kind)].count, perRow));
            totalMarks += rowMarks.back();
        }
        const auto lineAt = [&](const std::size_t index) { return Intro + static_cast<float>(index) * LineGap; };
        const float killsStart = lineAt(view.numbers.size()) + AfterLines;
        const float markInterval = std::clamp(MarksFor / static_cast<float>(std::max(1, totalMarks)), 0.02f, 0.085f);
        const auto markAt = [&](const int index) { return killsStart + static_cast<float>(index) * markInterval; };
        const float stampAt = markAt(totalMarks) + StampWait;
        const float doneAt = stampAt + AfterStamp;
        const float t = view.showAll ? doneAt + 60.f : view.seconds;
        const bool done = t >= doneAt;
        const auto appeared = [&](const float at) { return !view.showAll && at > view.previous && at <= view.seconds; };

        if (beginPanel("RunReport", bounds, Look::None)) {
            auto* paint = canvas();
            const auto inside = paint->clip;
            // the world goes dark behind the file, then the file itself
            nk_push_scissor(paint, nk_rect(0.f, 0.f, size.x, size.y));
            rect(paint, nk_rect(0.f, 0.f, size.x, size.y), nk_color{2, 4, 8, static_cast<nk_byte>(std::lround(228.f * ease(t / 0.6f)))});
            const auto glass = dither();
            frame(paint, bounds, PanelBorder, PanelFill, 4.f, 2.f, &glass);
            nk_push_scissor(paint, bounds);

            // ---- title: SHIP LOST, and whose file this is
            float y = inner.y;
            haloText(paint, fonts.numberLarge, inner.x, y + 32.f, "SHIP LOST", Worse);
            const auto file = std::format("FILE {:04}  ·  {}", fileNumber(view.pilotId), upper(view.pilotName));
            text(paint, fonts.label, inner.x + inner.w - fonts.label.width(file), y + 28.f, file, Label);
            y += 44.f;
            rect(paint, nk_rect(inner.x, y, inner.w, 2.f), Rule);
            y += 14.f;

            // ---- the mugshot, and the numbers beside it, one line at a time
            const auto mug = nk_rect(inner.x, y, 132.f, numbersHeight);
            frame(paint, mug, Rule, Background, 4.f);
            {
                const auto wall = inset(mug, 4.f);
                const auto clip = paint->clip;
                nk_push_scissor(paint, wall);
                for (float line = wall.y + wall.h - 8.f; line > wall.y; line -= 8.f) {
                    const bool major = std::lround((wall.y + wall.h - line) / 8.f) % 3 == 0;
                    rect(paint, nk_rect(wall.x, line, wall.w, 1.f), major ? SlotBorder : Rule);
                }
                const float light = ease((t - 0.2f) / 0.5f);
                if (view.portrait) {
                    sprite(paint, wall, *view.portrait, scaled(nk_color{200, 208, 212, 255}, 0.35f + 0.65f * light), {.most = 2.f, .bottom = true});
                }
                nk_push_scissor(paint, clip);
            }
            const float numbersX = mug.x + mug.w + 24.f;
            for (const auto [index, number] : std::views::enumerate(view.numbers)) {
                const float at = lineAt(static_cast<std::size_t>(index));
                if (appeared(at)) ++result.marks;
                if (t < at) break;
                const float rowY = y + static_cast<float>(index) * 26.f;
                const float shown = ease((t - at) / CountUp);
                text(paint, fonts.label, numbersX, rowY + 18.f, number.name, Label);
                // dots lead the eye across to the number
                const float dotsFrom = numbersX + fonts.label.width(number.name) + 10.f;
                const auto value = formatted(number.value * shown, number.format);
                const float valueX = inner.x + inner.w - fonts.number.width(value) -
                                     (number.note.empty() ? 0.f : fonts.labelBold.width(number.note) + 12.f);
                for (float dot = dotsFrom; dot < valueX - 12.f; dot += 8.f) rect(paint, nk_rect(dot, rowY + 16.f, 2.f, 2.f), Rule);
                text(paint, fonts.number, valueX, rowY + 19.f, value, Text);
                if (!number.note.empty() && shown >= 1.f) {
                    text(paint, fonts.labelBold, inner.x + inner.w - fonts.labelBold.width(number.note), rowY + 18.f, number.note, Cyan);
                }
            }
            y += numbersHeight + 18.f;

            // ---- the kills: a mark for each, by kind
            int markIndex = 0;
            int marksShown = 0;
            for (int index = 0; index < totalMarks; ++index) {
                if (appeared(markAt(index))) ++result.marks;
                if (t >= markAt(index)) ++marksShown;
            }
            int killsShown = 0;
            {
                int left = marksShown;
                for (int kind = 0; kind < shownKinds; ++kind) {
                    const int shownHere = std::min(left, rowMarks[static_cast<std::size_t>(kind)]);
                    left -= shownHere;
                    const int count = view.kills[static_cast<std::size_t>(kind)].count;
                    killsShown += shownHere >= rowMarks[static_cast<std::size_t>(kind)] ? count : shownHere;
                }
                for (int kind = shownKinds; kind < kindCount && marksShown >= totalMarks; ++kind) {
                    killsShown += view.kills[static_cast<std::size_t>(kind)].count;
                }
            }
            if (t >= killsStart - 0.2f) {
                text(paint, fonts.label, inner.x, y + 18.f, "KILLS", Label);
                const auto total = thousands(killsShown);
                text(paint, fonts.numberLarge, inner.x + inner.w - fonts.numberLarge.width(total), y + 24.f, total, killsShown > 0 ? Text : Label);
            }
            y += 30.f;
            rect(paint, nk_rect(inner.x, y, inner.w, 2.f), Rule);
            y += 6.f;
            if (kindCount == 0 && t >= killsStart) {
                text(paint, fonts.body, inner.x + iconWidth + 10.f, y + RowHeight / 2.f + 6.f, "None. Nothing out there fell to this ship.", Label);
            }
            for (int kind = 0; kind < shownKinds; ++kind) {
                const auto& tally = view.kills[static_cast<std::size_t>(kind)];
                const int marks = rowMarks[static_cast<std::size_t>(kind)];
                if (t < markAt(markIndex)) break;
                const int shownHere = std::clamp(marksShown - markIndex, 0, marks);
                const float rowY = y + static_cast<float>(kind) * RowHeight;
                statIcon(tally.icon, nk_rect(inner.x, rowY + 1.f, iconWidth, RowHeight - 2.f));
                text(paint, fonts.body, inner.x + iconWidth + 10.f, rowY + RowHeight / 2.f + 6.f, upper(tally.name), TextDim);
                (void)tallyMarks(marksX, rowY + (RowHeight - MarkHeight) / 2.f, marksRight, rowY + RowHeight, MarkHeight, 0.f,
                                 shownHere, Chalk);
                const int count = shownHere >= marks ? tally.count : shownHere;
                const auto number = thousands(count);
                text(paint, fonts.number, inner.x + inner.w - fonts.number.width(number), rowY + RowHeight / 2.f + 7.f, number, Text);
                markIndex += marks;
            }
            if (shownKinds < kindCount && marksShown >= totalMarks) {
                int more = 0;
                for (int kind = shownKinds; kind < kindCount; ++kind) more += view.kills[static_cast<std::size_t>(kind)].count;
                const float rowY = y + static_cast<float>(shownKinds) * RowHeight;
                text(paint, fonts.small, inner.x + iconWidth + 10.f, rowY + RowHeight / 2.f + 5.f,
                     std::format("and {} more kinds, {} kills between them", kindCount - shownKinds, thousands(more)), Label);
            }
            y += static_cast<float>(rows) * RowHeight + 14.f;

            // ---- LOST TO, stamped on
            if (appeared(stampAt)) result.stamped = true;
            if (t >= stampAt) {
                const float since = t - stampAt;
                const bool impact = since < 0.12f;
                const auto name = upper(view.lostTo.name);
                const float boxWidth = std::min(inner.w, 24.f + fonts.labelBold.width("LOST TO") + 16.f + 48.f + 12.f +
                                                             fonts.numberLarge.width(name) + 24.f);
                const float shake = impact ? 2.f : 0.f;
                const auto stamp = nk_rect(std::round(inner.x + (inner.w - boxWidth) / 2.f) + shake, y + shake, boxWidth, 56.f);
                const nk_color ink = impact ? White : Blood;
                outline(paint, stamp, ink, 3.f);
                outline(paint, inset(stamp, 5.f), faded(ink, 0.5f), 1.f);
                float x = stamp.x + 24.f;
                text(paint, fonts.labelBold, x, stamp.y + 34.f, "LOST TO", ink);
                x += fonts.labelBold.width("LOST TO") + 16.f;
                statIcon(view.lostTo.icon, nk_rect(x, stamp.y + 6.f, 48.f, 44.f));
                x += 48.f + 12.f;
                text(paint, fonts.numberLarge, x, stamp.y + 40.f, name, impact ? White : Worse);
            }
            y += 64.f + 14.f;

            // ---- then the way out (until then, a click shows it all)
            const auto buttons = nk_rect(inner.x + (inner.w - 2.f * 200.f - 16.f) / 2.f, std::min(y, inner.y + inner.h - ButtonHeight), 200.f, ButtonHeight);
            if (done) {
                if (drawButton(buttons, "RESTART", ButtonStyle::Primary, true, true)) result.choice = RunMenuChoice::Restart;
                if (drawButton(nk_rect(buttons.x + 216.f, buttons.y, 200.f, ButtonHeight), "MAIN MENU", ButtonStyle::Secondary, true, true)) {
                    result.choice = RunMenuChoice::MainMenu;
                }
            } else {
                const auto hint = "CLICK TO SKIP";
                const float blink = 0.5f + 0.5f * std::sin(time * 3.f);
                text(paint, fonts.label, std::round(inner.x + (inner.w - fonts.label.width(hint)) / 2.f), buttons.y + 26.f, hint,
                     scaled(Label, 0.6f + 0.4f * blink));
                if (nk_input_is_mouse_pressed(&ctx->input, NK_BUTTON_LEFT)) result.skip = true;
            }
            nk_push_scissor(paint, inside);
        }
        endPanel();
        nk_window_set_focus(ctx, "RunReport");
        return result;
    }

    // ---- a save file's record -------------------------------------------------------

    RecordChoice Ui::record(const RecordView& view) {
        RecordChoice choice = RecordChoice::None;
        const auto size = windowSize();
        const auto bounds = centered(size, {1480.f, 860.f});
        const float t = view.seconds;
        // how far a number has counted up, `delay` seconds after the screen opened
        const auto counted = [t](const float delay) { return ease((t - delay) / 0.9f); };

        if (beginPanel("Record", bounds, Look::Glass)) {
            auto* paint = canvas();
            const auto& pad = ctx->style.window.padding;
            const auto inner = nk_rect(bounds.x + pad.x, bounds.y + pad.y, bounds.w - 2.f * pad.x, bounds.h - 2.f * pad.y);

            // ---- the header: whose record, and BACK
            constexpr float HeaderHeight = 48.f;
            haloText(paint, fonts.numberLarge, inner.x + 4.f, inner.y + 34.f, "RECORD", Cyan);
            float x = inner.x + 4.f + fonts.numberLarge.width("RECORD") + 18.f;
            text(paint, fonts.numberLarge, x, inner.y + 34.f, upper(view.name), Text);
            x += fonts.numberLarge.width(upper(view.name)) + 18.f;
            const auto note = std::format("FILE {:04}  ·  OPENED {}", fileNumber(view.fileId), view.created.empty() ? "-" : view.created);
            text(paint, fonts.label, x, inner.y + 30.f, note, Label);
            constexpr float BackWidth = 120.f;
            if (drawButton(nk_rect(inner.x + inner.w - BackWidth, inner.y + 4.f, BackWidth, ButtonHeight), "BACK", ButtonStyle::Secondary,
                           true, true)) {
                choice = RecordChoice::Back;
            }

            const float top = inner.y + HeaderHeight + 8.f;
            const float bodyHeight = inner.y + inner.h - top;
            const float leftWidth = std::round(std::clamp(inner.w * 0.27f, 300.f, 400.f));
            const float rest = inner.w - leftWidth - 2.f * SectionGap;
            const float middleWidth = std::round(rest * 0.54f);
            const float rightWidth = rest - middleWidth;
            const float upperHeight = std::round((bodyHeight - SectionGap) * 0.56f);
            const float lowerHeight = bodyHeight - SectionGap - upperHeight;
            const auto service = nk_rect(inner.x, top, leftWidth, bodyHeight);
            const auto kills = nk_rect(service.x + leftWidth + SectionGap, top, middleWidth, upperHeight);
            const auto causes = nk_rect(kills.x, top + upperHeight + SectionGap, middleWidth, lowerHeight);
            const auto pilots = nk_rect(kills.x + middleWidth + SectionGap, top, rightWidth, upperHeight);
            const auto runs = nk_rect(pilots.x, causes.y, rightWidth, lowerHeight);

            // ---- SERVICE: the numbers, then a mark on the wall for every ship lost
            section(service, "SERVICE");
            {
                const float left = service.x + 14.f;
                const float right = service.x + service.w - 14.f;
                float y = service.y + SectionTitle + 4.f;
                for (const auto [index, number] : std::views::enumerate(view.numbers)) {
                    const float shown = counted(0.1f + 0.05f * static_cast<float>(index));
                    text(paint, fonts.label, left, y + 18.f, number.name, Label);
                    const auto value = formatted(number.value * shown, number.format);
                    float valueX = right - fonts.number.width(value);
                    if (!number.note.empty() && shown >= 1.f) {
                        valueX -= fonts.labelBold.width(number.note) + 10.f;
                        text(paint, fonts.labelBold, right - fonts.labelBold.width(number.note), y + 18.f, number.note, Better);
                    }
                    text(paint, fonts.number, valueX, y + 19.f, value, number.value > 0.0 ? Text : Label);
                    y += 26.f;
                    if (y > service.y + service.h * 0.62f) break;
                }
                y += 10.f;
                rect(paint, nk_rect(service.x + 8.f, y, service.w - 16.f, 2.f), Rule);
                y += 10.f;
                text(paint, fonts.label, left, y + 14.f, "SHIPS LOST", Label);
                const auto lost = thousands(view.deaths);
                text(paint, fonts.numberLarge, right - fonts.numberLarge.width(lost), y + 22.f, lost, view.deaths > 0 ? Worse : Label);
                y += 32.f;
                // the wall: rows of bricks, faint, and the marks scratched over them
                const auto wall = nk_rect(service.x + 8.f, y, service.w - 16.f, service.y + service.h - 8.f - y);
                if (wall.h > 24.f) {
                    rect(paint, wall, PanelFill);
                    const auto clip = paint->clip;
                    nk_push_scissor(paint, wall);
                    for (float row = 0.f; wall.y + row < wall.y + wall.h; row += 22.f) {
                        rect(paint, nk_rect(wall.x, wall.y + row, wall.w, 1.f), Rule);
                        const float offset = std::fmod(row / 22.f, 2.f) < 1.f ? 0.f : 32.f;
                        for (float joint = wall.x + offset; joint < wall.x + wall.w; joint += 64.f) {
                            rect(paint, nk_rect(joint, wall.y + row, 1.f, 22.f), Rule);
                        }
                    }
                    const int capacity = tallyCapacity(wall.w - 28.f, wall.h - 24.f, 22.f, 12.f);
                    const int marks = std::min(view.deaths, capacity);
                    const int shown = static_cast<int>(std::floor(static_cast<float>(marks) * counted(0.5f)));
                    (void)tallyMarks(wall.x + 14.f, wall.y + 12.f, wall.x + wall.w - 14.f, wall.y + wall.h - 12.f, 22.f, 12.f, shown, Chalk);
                    if (view.deaths == 0) {
                        textIn(paint, fonts.small, wall, "Nothing scratched here yet.", Label, Align::Center);
                    } else if (view.deaths > capacity && shown >= marks) {
                        const auto more = std::format("+{} MORE", thousands(view.deaths - capacity));
                        text(paint, fonts.label, wall.x + wall.w - 10.f - fonts.label.width(more), wall.y + wall.h - 10.f, more, Chalk);
                    }
                    nk_push_scissor(paint, clip);
                }
            }

            // ---- KILLS: every kind, the unknown ones dark
            section(kills, "KILLS", thousands(std::lround(static_cast<double>(view.totalKills) * counted(0.2f))) + " IN ALL");
            {
                const auto area = nk_rect(kills.x + 10.f, kills.y + SectionTitle + 4.f, kills.w - 20.f, kills.h - SectionTitle - 14.f);
                const int count = static_cast<int>(view.kills.size());
                if (count == 0) {
                    textIn(paint, fonts.small, area, "No enemies are defined.", Label, Align::Center);
                } else {
                    constexpr float Gap = 8.f;
                    int columns = std::max(1, static_cast<int>((area.w + Gap) / (128.f + Gap)));
                    columns = std::min(columns, count);
                    int lines = (count + columns - 1) / columns;
                    // shrink the cells before leaving kinds out
                    float cellHeight = std::floor((area.h - static_cast<float>(lines - 1) * Gap) / static_cast<float>(lines));
                    while (cellHeight < 88.f && columns < count) {
                        ++columns;
                        lines = (count + columns - 1) / columns;
                        cellHeight = std::floor((area.h - static_cast<float>(lines - 1) * Gap) / static_cast<float>(lines));
                    }
                    cellHeight = std::min(cellHeight, 150.f);
                    const float cellWidth = std::floor((area.w - static_cast<float>(columns - 1) * Gap) / static_cast<float>(columns));
                    for (const auto [index, tally] : std::views::enumerate(view.kills)) {
                        const int column = static_cast<int>(index) % columns;
                        const int line = static_cast<int>(index) / columns;
                        const auto card = nk_rect(area.x + static_cast<float>(column) * (cellWidth + Gap),
                                                  area.y + static_cast<float>(line) * (cellHeight + Gap), cellWidth, cellHeight);
                        if (card.y + card.h > area.y + area.h + 1.f) break;
                        const bool known = tally.count > 0;
                        frame(paint, card, known ? SlotBorder : Rule, known ? SlotFill : PanelFill, 2.f);
                        const auto box = nk_rect(card.x + 8.f, card.y + 8.f, card.w - 16.f, card.h - 8.f - 44.f);
                        statIcon(tally.icon, box, !known);
                        textIn(paint, fonts.label, nk_rect(card.x, card.y + card.h - 42.f, card.w, 16.f), known ? upper(tally.name) : "???",
                               known ? Label : SlotBorder, Align::Center);
                        const auto number = known ? thousands(std::lround(static_cast<double>(tally.count) *
                                                                         counted(0.25f + 0.04f * static_cast<float>(index))))
                                                  : std::string("-");
                        textIn(paint, fonts.numberLarge, nk_rect(card.x, card.y + card.h - 26.f, card.w, 22.f), number,
                               known ? Text : SlotBorder, Align::Center);
                    }
                }
            }

            // ---- CAUSE OF DEATH: a row for each, its marks, the most first
            section(causes, "CAUSE OF DEATH");
            {
                constexpr float RowHeight = 36.f;
                const float left = causes.x + 12.f;
                const float right = causes.x + causes.w - 12.f;
                float y = causes.y + SectionTitle + 2.f;
                if (view.causes.empty()) {
                    textIn(paint, fonts.small, nk_rect(causes.x, y, causes.w, causes.h - SectionTitle - 8.f), "No ship lost yet.", Label,
                           Align::Center);
                }
                const float nameWidth = std::min(170.f, causes.w * 0.32f);
                for (const auto [index, cause] : std::views::enumerate(view.causes)) {
                    if (y + RowHeight > causes.y + causes.h - 6.f) {
                        const int others = static_cast<int>(view.causes.size()) - static_cast<int>(index);
                        text(paint, fonts.small, left, y + 12.f, std::format("and {} more", others), Label);
                        break;
                    }
                    statIcon(cause.icon, nk_rect(left, y + 2.f, 36.f, RowHeight - 4.f));
                    text(paint, fonts.body, left + 44.f, y + RowHeight / 2.f + 6.f, upper(cause.name), TextDim);
                    const auto number = thousands(cause.count);
                    text(paint, fonts.number, right - fonts.number.width(number), y + RowHeight / 2.f + 7.f, number, Worse);
                    const float marksX = left + 44.f + nameWidth;
                    const float marksRight = right - 48.f;
                    const int capacity = tallyCapacity(marksRight - marksX, 16.f, 16.f, 0.f);
                    const int marks = std::min(cause.count, capacity);
                    (void)tallyMarks(marksX, y + (RowHeight - 16.f) / 2.f, marksRight, y + RowHeight, 16.f, 0.f,
                                     static_cast<int>(std::floor(static_cast<float>(marks) * counted(0.4f + 0.08f * static_cast<float>(index)))),
                                     scaled(Worse, 0.85f));
                    y += RowHeight;
                }
            }

            // ---- PILOTS: who flew, how often, how it went
            section(pilots, "PILOTS");
            {
                constexpr float RowHeight = 74.f;
                float y = pilots.y + SectionTitle + 2.f;
                for (const auto& pilot : view.pilots) {
                    if (y + RowHeight > pilots.y + pilots.h - 4.f) break;
                    const auto box = nk_rect(pilots.x + 12.f, y + 4.f, 58.f, 58.f);
                    frame(paint, box, pilot.locked ? Rule : SlotBorder, Background, 2.f);
                    if (pilot.portrait) {
                        sprite(paint, inset(box, 4.f), *pilot.portrait, pilot.locked ? Silhouette : rgba(pilot.tint), {.bottom = true});
                    }
                    const float textX = box.x + box.w + 12.f;
                    const float textWidth = pilots.x + pilots.w - 12.f - textX;
                    text(paint, fonts.number, textX, y + 22.f, pilot.locked ? "???" : upper(pilot.name), pilot.locked ? SlotBorder : Text);
                    if (pilot.locked) {
                        text(paint, fonts.small, textX, y + 44.f, "Not cleared to fly.", Label);
                    } else if (pilot.runs == 0) {
                        text(paint, fonts.small, textX, y + 44.f, "Never flown.", Label);
                    } else {
                        text(paint, fonts.label, textX, y + 42.f,
                             fitting(fonts.label, {std::format("{} RUNS", pilot.runs), std::format("{} LOST", pilot.deaths)}, textWidth), Label);
                        text(paint, fonts.label, textX, y + 60.f,
                             fitting(fonts.label, {std::format("BEST WAVE {}", pilot.bestWave), longTime(pilot.time) + " FLOWN"}, textWidth),
                             SlotBorder);
                    }
                    y += RowHeight;
                    rect(paint, nk_rect(pilots.x + 12.f, y - 1.f, pilots.w - 24.f, 1.f), Rule);
                }
            }

            // ---- LAST RUNS: how far each got, as bars; the hovered one's file below
            section(runs, "LAST RUNS", view.runs.empty() ? std::string() : std::format("{}", view.runs.size()));
            {
                constexpr float DetailHeight = 62.f;
                const auto chart = nk_rect(runs.x + 40.f, runs.y + SectionTitle + 10.f, runs.w - 52.f,
                                           runs.h - SectionTitle - 20.f - DetailHeight);
                if (view.runs.empty()) {
                    textIn(paint, fonts.small, nk_rect(runs.x, runs.y + SectionTitle, runs.w, runs.h - SectionTitle), "No run has ended yet.",
                           Label, Align::Center);
                } else if (chart.h > 20.f) {
                    int most = 1;
                    std::size_t best = 0;
                    for (const auto [index, run] : std::views::enumerate(view.runs)) {
                        if (run.wave >= most) {
                            most = std::max(most, run.wave);
                            best = static_cast<std::size_t>(index);
                        }
                    }
                    // a faint line every five waves (every one when there are few)
                    const int step = most <= 6 ? 1 : most <= 30 ? 5 : 10;
                    for (int wave = step; wave <= most; wave += step) {
                        const float lineY = std::round(chart.y + chart.h - chart.h * static_cast<float>(wave) / static_cast<float>(most));
                        rect(paint, nk_rect(chart.x, lineY, chart.w, 1.f), Rule);
                        const auto mark = std::to_string(wave);
                        text(paint, fonts.label, chart.x - 8.f - fonts.label.width(mark), lineY + 5.f, mark, SlotBorder);
                    }
                    rect(paint, nk_rect(chart.x, chart.y + chart.h, chart.w, 2.f), SlotBorder);
                    const float slot = std::floor(chart.w / static_cast<float>(std::max<std::size_t>(view.runs.size(), 12)));
                    const float barWidth = std::max(2.f, slot - 4.f);
                    std::optional<std::size_t> hovered;
                    for (const auto [index, run] : std::views::enumerate(view.runs)) {
                        const auto i = static_cast<std::size_t>(index);
                        const float grown = counted(0.3f + 0.02f * static_cast<float>(index));
                        const float barHeight = std::max(2.f, std::round(chart.h * static_cast<float>(run.wave) / static_cast<float>(most) * grown));
                        const auto bar = nk_rect(chart.x + static_cast<float>(i) * slot + 2.f, chart.y + chart.h - barHeight, barWidth, barHeight);
                        const auto hit = nk_rect(chart.x + static_cast<float>(i) * slot, chart.y, slot, chart.h + 2.f);
                        const bool over = hovering(hit);
                        if (over) hovered = i;
                        const bool latest = i + 1 == view.runs.size();
                        rect(paint, bar, over ? Text : latest ? Cyan : CyanMid);
                        if (i == best) rect(paint, nk_rect(bar.x, bar.y - 4.f, bar.w, 2.f), Warn);
                    }
                    const auto& shown = view.runs[hovered.value_or(view.runs.size() - 1)];
                    const float detailY = chart.y + chart.h + 12.f;
                    const float detailWidth = runs.w - 28.f;
                    const auto first = fitting(fonts.label,
                                               {(hovered ? "" : "LAST  ") + upper(shown.pilotName), std::format("WAVE {}", shown.wave),
                                                thousands(shown.score) + " PTS", thousands(shown.kills) + " KILLS", longTime(shown.time)},
                                               detailWidth);
                    text(paint, fonts.label, runs.x + 14.f, detailY + 14.f, first, hovered ? Text : Label);
                    text(paint, fonts.label, runs.x + 14.f, detailY + 33.f, fitting(fonts.label, {"LOST TO " + upper(shown.lostTo)}, detailWidth),
                         hovered ? Worse : scaled(Worse, 0.7f));
                    text(paint, fonts.label, runs.x + 14.f, detailY + 52.f, shown.endedAt, SlotBorder);
                }
            }
        }
        endPanel();
        return choice;
    }
}
