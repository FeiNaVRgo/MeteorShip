# UI screens

A screen can be made of two files and no C++:

- `assets/screens/<name>.xml`: the **layout**. It says what sits where, in which font and
  colour, which data each part shows and which action each control sends.
- `scripts/lua/ui/<name>.lua`: the **script**. It makes the data the layout shows and says what
  each action does.

The main menu (`main_menu`), SETTINGS (`settings`), GRAPHICS (`graphics_settings`) and the HUD
over a run (`hud`) are made this way. The other screens are still drawn by C++ in
`src/game/UI`. The TAB loadout and the item cards stay C++ for good: they are drag and drop.

Saving a layout shows the change in the running game within half a second. Saving a script
needs **F5**, which runs every script again and reopens the screen. Problems go to the log and
the console (F12):

- a file that can't be read: the last version that worked stays on screen
- an unknown attribute
- an action no function handles, or a function no control sends
- a binding the data doesn't have

A screen whose layout has never worked shows a red line in the middle of the window.

## Layout files

```xml
<screen name="settings">
  <panel anchor="center" w="600" h="300">
    <title>SETTINGS</title>
    <rule/>
    <row h="32" cols="130 * 56">
      <text font="label" color="label">VOLUME</text>
      <slider value="volume" min="0" max="1" step="0.05" action="volume"/>
      <text font="number" align="right">{volume_percent}%</text>
    </row>
    <row h="40">
      <button action="graphics" style="secondary">GRAPHICS</button>
      <button action="back">BACK</button>
    </row>
  </panel>
</screen>
```

A `<screen>` holds layers and panels. They are drawn in file order, so later ones are in
front.

- **`<layer>`**: the whole window, taking no input. Its elements are placed freely (see Placed
  elements). Set `background="true"` to put it behind every other window.
- **`<panel>`**: a box in the pixel-holo look. Its content is rows, from top to bottom.

What a panel holds, top to bottom:

| Element | What it is |
|---|---|
| `<row h="32" cols="130 * 56">` | One row of cells, filled from left to right by its children. In `cols`, a number is a fixed width and `*` takes an equal share of what is left. Without `cols`, the row has as many equal cells as children. |
| `<list bind="lines">` | Its rows, once for every item of a Lua list (see Lists). |
| `<rule/>` | A thin line across. |
| `<spacer h="12"/>` | Empty height. |
| any cell element | A row of its own, as wide as the panel. |

Cell elements:

| Element | What it shows | Its usual `h` |
|---|---|---|
| `<text>VOLUME</text>` | A line of text. | 20 |
| `<title>SETTINGS</title>` | A text in `font="number-large"`, `color="cyan"`, `halo="true"`. | 34 |
| `<button action="back">BACK</button>` | A button. | 40 |
| `<slider value="volume" min="0" max="1" step="0.05" action="volume"/>` | A slider. | 32 |
| `<checkbox value="on" action="toggle"/>` | A switch. | 32 |
| `<combo options="names" value="picked" action="pick"/>` | A drop-down list. `options` is a Lua list of texts and `value` is the picked option's number, counting from 1. | 32 |
| `<skip count="2"/>` | Empty cells (only in a row). | |

### Placed elements

A layer's elements are placed by `anchor`, `pivot`, `x` and `y` (see Placing) in the box they
are in: the window, a `<box>`, or a stack's slot.

| Element | What it is |
|---|---|
| `<box w="240" h="28" fill="backing">` | A rectangle, filled or not. Its elements are placed in it, so `anchor="top-right"` inside it means its top-right corner. |
| `<text>` | Without `w`, a point text: it sits at its point, `y` is its baseline, and `align` says which end of the text, or its middle, is there. With `w` and `h`, it is laid out in that box like a panel's text. `back="backing"` puts a strip behind it. |
| `<rect w="240" h="2" color="rule"/>` | A filled rectangle. |
| `<frame w="48" h="48" color="cyan" fill="slot-fill"/>` | A box in the look: stepped corners (`corner`, 2), a border (`thickness`, 2) in `color`, and `fill` inside. |
| `<dashed w="48" h="48"/>` | A dashed outline, the look of an empty slot. |
| `<sprite w="38" h="38" image="icon"/>` | A picture the game put in the data, as big as fits its box at a whole-number scale. `color` tints it. |
| `<bar w="240" h="4" value="mana"/>` | A fraction from 0 to 1. `style` is `ticks` (the default), `cells` (`count` of them, 10 by default) or `fill` (one strip). `color` is the lit part and `off` the rest. |
| `<keycap y="8">{key}</keycap>` | A key's name in a small filled box. `y` is its middle line. `fill` defaults to `panel-border`. |
| `<stack>` | Its elements one after another. `direction="row"` (the default) puts them across: each element's width is measured, and `align` says whether `x` is the row's start, middle or end. `direction="column"` puts them down: each element takes its `h`. The room after an element is its `gap`, else the stack's `spacing`. An element's own `x` and `y` move it within its slot. |
| `<list bind="turrets" dx="56">` | Its elements once for every item, each item moved by `dx` and `dy` from the one before, in the list's own box. In a stack, the items simply flow. |

### Attributes

| Attribute | On | Values |
|---|---|---|
| `if` | any element | A binding, such as `if="left"` or `if="!busy"`. While it is false or nil, the element is left out. In a row it takes no cell either, so leave a `<skip/>` where the space should stay. |
| `anchor`, `pivot` | panel, placed elements | `top-left`, `top`, `top-right`, `left`, `center`, `right`, `bottom-left`, `bottom`, `bottom-right` |
| `x`, `y` | panel, placed elements | Pixels from the anchor point, or a binding. For a point text, `y` is its baseline. |
| `w`, `h` | panel, placed elements | Pixels, or a binding. A panel needs `w`, and its `h` defaults to `auto`, the height of its rows (see Placing). |
| `h` | row, spacer, cell | Pixels. |
| `look` | panel | `glass` (dithered, the default), `solid`, `none` (no frame) |
| `font` | text, title | `body` (the default), `small`, `label`, `label-bold`, `number`, `number-large`, `title`, `mono` |
| `color`, `fill`, `off`, `back` | see each element | `text` (the default), `text-dim`, `label`, `cyan`, `cyan-mid`, `cyan-deep`, `ink`, `better`, `worse`, `warn`, `rule`, `backing`, `clear`, `white`... (the palette in `src/game/UI/UiDraw.h`, written in kebab-case), `#rrggbb` / `#rrggbbaa`, or a binding to one of those (`color="{hull_color}"`). |
| `halo` | text, title | `true` gives the glowing outline. It can be a binding. |
| `align` | text, title | `left`, `center`, `right` |
| `style` | button | `primary` (the default), `secondary`, `danger`, `tab`, `tab-active` |
| `enabled` | button | A binding. The button is greyed out while it is false. |
| `action` | button, slider, checkbox, combo | The name of the script's function that handles it. |
| `arg` | button, slider, checkbox, combo | Sent along with the action. If it is a single binding (`arg="{left.key}"`), the value itself is sent. Otherwise the text is sent with its bindings filled in. |
| `value`, `options` | slider, checkbox, combo | A binding. |
| `min`, `max`, `step` | slider | A number or a binding. |
| `popup-w`, `popup-h`, `item-h` | combo | The open list's size. The defaults are 400, 220 and 26. |
| `cols` | row | See above. |
| `bind` | list | A binding to a Lua list. |
| `count` | skip, bar | How many cells. |
| `style` | bar | `ticks`, `cells`, `fill` |
| `image` | sprite | A binding to the picture's number. |
| `direction`, `spacing` | stack | `row` or `column`, and the room between its elements. |
| `gap` | placed elements | The room after it in a stack. |
| `dx`, `dy` | list on a layer | How far each item is from the one before. |
| `corner`, `thickness` | frame, dashed | The corner steps and the border. |

### Bindings

`{name}` in a text, or `name` in an attribute that only takes data (`if`, `value`, `options`,
`enabled`, `bind`), reads the screen's data:

- **Paths:** `{left.label}` is the key `label` of the table under `left`, and `{lines.1.label}`
  is the first item's.
- **Numbers** show as Lua writes them, but whole numbers lose the `.0` (`80.0` shows as `80`).
- **nil** shows as nothing.
- **Braces:** write `{{` and `}}` for literal braces.

Only plain tables are read, without metatables or function calls. Reading data therefore costs
next to nothing and never raises a Lua error.

### Lists

```xml
<list bind="lines">
  <row h="32" cols="120 *">
    <text if="left" font="label" color="label">{left.label}</text>
    <slider if="left" value="left.value" action="set" arg="{left.key}"/>
    <skip if="!left" count="2"/>
  </row>
</list>
```

A list's rows are drawn once for every item of the Lua list that is a table. Inside the list, a
name is looked up in the item first, then in the data. A control in a list sends its item along
as `event.row`.

### Placing

A panel's `anchor` is the window's point it hangs from. Its `pivot`, which defaults to the
anchor, is the panel's own point that sits there. `x` and `y` then move it.

- `anchor="center"` alone centres the panel.
- `anchor="center" pivot="top" y="-56"` puts its top edge 56 pixels above the window's middle.
- `anchor="bottom-right" x="-16" y="-16"` keeps it 16 pixels from that corner.

A panel is never bigger than the window minus 16 pixels.

An `auto` height lays the rows out the way the game's panels always have: 16 pixels of padding
above and below, and 8 pixels after every row, the last one included.

A placed element works the same way in the box it is in: the window for a layer's own
elements, else the `<box>` around it. A point text sits at its `anchor` point plus (`x`, `y`).
`y` is the text's baseline, and `align` says which end of the text, or its middle, is at that
point.

## Scripts

```lua
-- scripts/lua/ui/settings.lua
ui.screen("settings", {
    -- each time the screen opens (optional)
    open = function(screen) screen.confirming = nil end,
    -- what the layout's bindings read (optional): a plain table of texts, numbers,
    -- booleans and lists
    data = function(screen)
        return { volume = settings.volume, volume_percent = math.floor(settings.volume * 100 + 0.5) }
    end,
    -- every frame (optional; leave it out when nothing moves)
    update = function(screen, dt) end,
    -- one function per action="..." in the layout
    actions = {
        volume = function(screen, event) settings.volume = event.value end,
        back = function(screen, event) game.scene_manager:change_scene("main_menu") end,
    },
})
```

- `screen` is a table made new each time the screen opens, with `screen.name`. Keep the
  screen's own state in it, such as a row waiting for "are you sure?".
- `data` runs when the screen opens, after every action, and after `screen:refresh()`. It does
  not run every frame, so menus cost nothing while they sit still. Call `screen:refresh()`
  from `update` when something else changed what the data should show.
- `event.action` is the action's name.
- `event.value` is a control's new value: a number for a slider, true or false for a checkbox,
  and the option's number for a combo.
- `event.row` is the list item the control was in.
- `event.arg` is its `arg`.
- Actions run at the start of the next update, never while the UI draws. After one changes
  the scene, the rest of that frame's presses are dropped.

`screen.data` is the table the layout reads. In `update`, a script can add what it works out
from what the game wrote there; the HUD does all of its work this way.

A scene for the screen is registered in `Game.cpp` (the list of `SceneScreen`s). The scene's
name is the screen's, so `game.scene_manager:change_scene("settings")` opens it.

### What the settings screens use

| Lua | What it is |
|---|---|
| `settings.volume` | 0 to 1. Setting it changes the sound at once. |
| `settings.graphics.<key>` | `bloom`, `bloom_intensity`, `vignette`, `screen_effects`, `lighting`, `ambient`, `normal_maps`, `normal_strength`. Change some, then call `settings:apply_graphics()`. |
| `settings:reset_graphics()` | The GRAPHICS page's defaults, applied. The drawing GPU stays. |
| `settings:gpus()`, `settings.gpu` | The GPUs that can draw, fastest first, and which of them draws from the next start (1 = the fastest). |
| `settings.renderer`, `settings.restart_needed` | The GPU drawing now, and whether `settings.gpu` needs a restart. |
| `settings.opencl`, `settings:collision_gpus()`, `settings.collision` | Whether this build can run collision on a GPU, which GPUs it can, and which one it does (0 = the CPU). |
| `audio.play(name [, volume [, pitch_jitter]])` | A sound from `assets/sounds`. |

Every change is saved to `settings.json` when the game closes.

## The HUD's readings

Every frame, before `update` runs, the game writes these into the HUD's `screen.data`
(`Ui::hudData`). `scripts/lua/ui/hud.lua` turns them into texts, colours and positions.

| Key | What it is |
|---|---|
| `screen_w`, `screen_h` | The window's size. |
| `hull` | `present` (false without a ship), `dead`, `current`, `max`, `fraction` (0 to 1). |
| `turrets` | One item per mount: `mounted`. A mounted one also has `manual` (aimed by hand), `icon` (its picture's number, for `<sprite image>`), `mana` (0 to 1) and `recharge` (0 to 1 while it recharges, else 0). |
| `backpack` | `carried` and `slots`. |
| `abilities` | `name`, `key` (shortened, like `SHIFT`; nil without one), `readiness` (0 to 1), `remaining` (seconds until ready), `active` (seconds it still runs, 0 when it isn't running). |
| `wave` | The wave number, 0 before the first. |
| `wave_note` | `in 6s`, `shop open`, `no waves`; nil while a wave is on. |
| `time` | Seconds survived. |
| `news` | Items with `text` (`UNLOCKED spell: Arc Lance`), newest last. |
| `score`, `scrap`, `kills`, `best` | Numbers. |
| `loadout_open`, `loadout_right` | Whether TAB is open, and the loadout panel's right edge (0 while it isn't there). |
| `message` | The last message (`Picked up Spark.`) for four seconds; nil otherwise. |

