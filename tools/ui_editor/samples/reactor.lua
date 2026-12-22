-- The reactor board, as the run scene writes it every frame (UI_SCREENS.md, A run's views), over
-- the HUD and the loadout: a water triangle that is closed, two fire relics linked, one in the hold.
local function socket(q, r, look, picture, strong, added)
    return { q = q, r = r, full = look ~= nil, relic = picture or "", kind = look or "empty", picture = picture or false,
             strong = strong or false, added = added or false }
end
local function link(q, r, q2, r2, look) return { q = q, r = r, q2 = q2, r2 = r2, placed = look ~= nil, look = look or false } end

return {
    beneath = { "hud", "loadout" },
    model = {
        scrap = 140, shop_open = true,
        spare_links = 1, spare_sockets = 1, link_price = 80, socket_price = 120,
        sockets = {
            socket(0, 0, "fire", "Relic-Ember-Core", true), socket(0, -1, "water", "Relic-Coolant-Loop", true),
            socket(0, -2, "water", "Relic-Tidal-Lens", true), socket(1, -1, "water", "Relic-Deep-Current", true),
            socket(1, 1, "fire", "Relic-Ash-Lung", true), socket(2, 2), socket(1, 2), socket(-1, 0, "cosmic", "Relic-Star-Chart"),
            socket(-2, 0), socket(-2, -1), socket(1, 0, nil, nil, false, true),
        },
        links = {
            link(0, -1, 0, -2, "water"), link(0, -2, 1, -1, "water"), link(0, -1, 1, -1, "water"), link(0, 0, 1, 1, "fire"),
            link(0, 0, 0, -1), link(-1, 0, 0, 0), link(1, 1, 2, 2), link(1, 1, 1, 2), link(1, 2, 2, 2),
            link(-2, 0, -1, 0), link(-2, -1, -1, 0), link(-2, -1, -2, 0), link(0, 0, 1, 0), link(0, -1, 1, 0), link(1, -1, 1, 0), link(1, 0, 1, 1),
        },
        spots = { { q = 2, r = 1 }, { q = 2, r = 0 }, { q = 0, r = 1 }, { q = -1, r = -1 }, { q = 0, r = -3 }, { q = -3, r = -1 } },
        hold = { { full = true, relic = "Relic-Halo-Plate", kind = "holy", picture = "Relic-Halo-Plate" } },
        shapes = { { name = "WATER TRIANGLE", look = "water", corners = { { q = 0, r = -1 }, { q = 0, r = -2 }, { q = 1, r = -1 } } } },
    },
}
