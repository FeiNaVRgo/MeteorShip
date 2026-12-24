# UI views

The game's UI works like JavaFX. Each screen is a **view**:

- **View file:** `assets/screens/<name>.xml`. Like an FXML file, it is a tree of nodes: panes that
  lay things out and controls you can use.
- **Controller:** `scripts/lua/ui/<name>.lua`. Lua code that gives the view its data and says what
  its controls do.
- **Stylesheet:** `assets/screens/style.css`. A small CSS that gives every view the pixel-holo
  look.

No screen draws anything itself. The game turns the view file into a scene graph once, then lays
it out, styles it and draws it every frame.

All of this is the UI library, `src/ui` (namespace `ms::ui`): the scene graph (`src/ui/Graph`),
the `ui.*` Lua that controllers use (`src/ui/Lua`), Nuklear, which draws it, and the F12
console. It knows nothing of MeteorShip: the game's fonts and colours are data, the look file
`assets/screens/look.json` (see The look). The game and the UI editor both use the library.

Views so far:

| View | What it is |
|---|---|
| `main_menu` | the title screen |
| `settings` | SETTINGS: tabs for GRAPHICS, WINDOW, AUDIO, KEYBINDS, GAMEPLAY and MAP |
| `save_files` | SAVE FILES |
| `run_slots` | a save file's run slots, and its name |
| `pilot_select` | choosing who flies |
| `collection` | COLLECTION, with a pilot's file over it |
| `record` | a save file's RECORD |
| `hud` | the HUD over a run |
| `minimap` | the minimap over the HUD, and the markers of waypoints in space |
| `map` | M: the map screen, with its waypoints and options (see The map) |
| `shop` | the shop between waves |
| `pause` | PAUSED |
| `pickup_prompt` | "Pick up ..." over the item in reach, with its card |
| `loadout` | TAB: every slot, drag and drop |
| `reactor` | the relics' board, over the loadout (its REACTOR button) |
| `debug` | F1: timings, counts, the chunk tags and the chunk map |
| `fps` | the frame rate in the corner, over every scene |
| `run_report` | the run report when the ship is lost |

Parts that views include (`<Include source="...">`): `pilot_portrait`, `pilot_ship`,
`pilot_record`, `pilot_stats` (a pilot's file, on the pilot screen and in the collection),
`item_card` and `option_rows` (a list of options, in SETTINGS and on the map screen).

Every screen is a view. Only the F12 console is still drawn in C++ (`src/ui/Console`): it is
a tool of the UI library, there before any view file can be read.

**Live editing:**
- Saving a view file or the stylesheet shows the change in the running game within half a
  second.
- Saving a controller needs **F5**, which runs every script again and makes every view anew.
- The **UI editor** (`MeteorShipUiEditor`, below) edits view files with a preview drawn by the
  game's own UI code.

**Problems** go to the log and the console (F12):
- A file that can't be read keeps the last version that worked, and the log names the line.
- Also logged: an unknown element, attribute or CSS property, and an `onAction="#name"` that the
  controller has no function for.

## View files

```xml
<StackPane>
  <VBox styleClass="panel" prefWidth="600">
    <Label text="SETTINGS" styleClass="title"/>
    <HBox styleClass="row">
      <Label text="VOLUME" styleClass="field-label" prefWidth="130"/>
      <Slider value="${volume}" min="0" max="1" blockIncrement="0.05" onAction="#volume" HBox.hgrow="ALWAYS"/>
      <Label text="${volume_percent}%" font="number" alignment="CENTER_RIGHT" prefWidth="56"/>
    </HBox>
    <Button text="BACK" onAction="#back"/>
  </VBox>
</StackPane>
```

The outermost node fills the window. Elements are kinds of node, and attributes set their
properties. Three attributes do more:
- `fx:id="name"` gives the controller the node as `self.name`.
- `fx:controller="name"` on the outermost node names the controller. Without it, the view's
  own name is used.
- `styleClass="a b"` adds style classes for the stylesheet.

FXML's `<children>` wrapper is accepted, and so is the text of a node written between its tags:
`<Label>WAVE</Label>`.

### Panes

Every node has a preferred size: its content plus padding, or `prefWidth` / `prefHeight`. That
size is kept between `minWidth` and `maxWidth` (and the height equivalents). The pane a node is
in decides where the node goes and how big it is.

| Pane | Lays out its children |
|---|---|
| `StackPane` | on top of each other, each at its preferred size. Placed by the pane's `alignment` (default `CENTER`) or the child's `StackPane.alignment`, inside the child's `StackPane.margin`. A child with `maxWidth="Infinity"` (or `maxHeight`) is stretched. |
| `VBox` | one under another, `spacing` apart. Each is stretched across unless its `maxWidth` stops it (`USE_PREF_SIZE` keeps its preferred width). Height left over goes to children with `VBox.vgrow="ALWAYS"`, or the pane's `alignment` places them. |
| `HBox` | side by side. Width left over goes to `HBox.hgrow="ALWAYS"`, and each child is stretched to the pane's height (`fillHeight`). `alignment="BASELINE_LEFT"` (or `_CENTER`, `_RIGHT`) lines up the children's text on one baseline, whatever their fonts. |
| `Pane` | where their `layoutX` / `layoutY` say, at their preferred size. |
| `AnchorPane` | at `AnchorPane.topAnchor` / `leftAnchor` / `rightAnchor` / `bottomAnchor` from its edges. Anchored on both sides, a child is stretched between them. |
| `TilePane` | in rows of equal tiles (`prefTileWidth` / `prefTileHeight`, else the biggest child's size), `hgap` / `vgap` apart, wrapping. `fillWidth="true"` stretches the tiles to fill each row, and each grows as much taller as it grows wider. `prefColumns` is how many tiles it asks room for in a row; with `maxWidth="USE_PREF_SIZE"` it wraps after that many. |
| `ScrollPane` | one child, scrolled with the mouse wheel. A bar on its right shows where, when there is more than fits. |
| `Include` | another view file's nodes, `source="pilot_stats"`, in its place. What the `<Include>` itself sets (`fx:id`, `prefWidth`, `HBox.hgrow`, bindings, handlers) goes onto the included file's outermost node. Its bindings read the including view's model, and its handlers call the including view's controller. Saving the included file remakes every view that includes it. |
| `Repeat` | its children once per item of a list, `items="${list}"`. In the pane around it, the copies are laid out as if written there one after another. Inside a copy, `${name}` is looked up in its item first, then in the model. |

`Region` is an empty box: a background, a rule, or a gap.

### Controls

| Control | What it is |
|---|---|
| `Label` | `text`. `wrapText="true"` breaks it into lines. |
| `Button` | `text`. Sends `onAction` when clicked. |
| `ToggleButton`, `CheckBox` | `selected`. Sends `onAction` with the new `event.value`. |
| `Slider` | `value` between `min` and `max`, snapped to `blockIncrement`. Sends `onAction` as it is dragged (drag the handle). |
| `ComboBox` | `items` (a list of texts, or `"A, B"`) and `value` (the picked item's number, from 1). Sends `onAction` when a new item is picked. |
| `ImageView` | `image`: a picture's number the game put in the model, or a sprite's name. Drawn as big as fits at a whole-number scale (`imageScale` sets the largest). |
| `TextField` | `text` to type into (click it first), at most `maxLength` letters. Enter sends `onAction` with the text as `event.value`; Escape or a click elsewhere stops typing. While it is typed into, the game gets no keys. |
| `Bar` | `value` from 0 to 1. `barStyle` is `ticks` (the default), `cells` (`cells` of them), `fill`, `blocks` (flat cells) or `blocks-left` (flat cells lit from the right end). `markColor` is the lit part, `offColor` the rest. |
| `KeyCap` | a key's name in a small filled box. |
| `Canvas` | drawn by its controller's `onDraw` function every frame (see Drawing on a canvas). |

Any node can have a `tooltip="..."`: it shows by the mouse once the mouse has rested on the node,
or on something inside it, for a moment.

### Properties

Any property can be set three ways:
- in the view file;
- in the stylesheet, under its CSS name;
- from Lua, under its Lua name (snake_case).

A value set in the view file, by a binding or from Lua beats the stylesheet.

| View file | Stylesheet | What it is |
|---|---|---|
| `visible`, `managed` | | Hidden; `managed="false"` also takes no space (a hidden node takes none either). |
| `disable` | | Greyed out, with everything in it (`:disabled`). |
| `mouseTransparent` | | It, and what is in it, lets the mouse through to the game. |
| `opacity` | `-fx-opacity` | 0 to 1, with everything in it. |
| `prefWidth`, `prefHeight`, `minWidth`, `minHeight`, `maxWidth`, `maxHeight` | `-fx-pref-width`... | Pixels. `Infinity` lets a parent stretch it; `USE_PREF_SIZE` keeps it at its preferred size. |
| `padding` | `-fx-padding` | `16`, `6 8` (top and bottom, then left and right) or `top right bottom left`. |
| `spacing`, `hgap`, `vgap` | `-fx-spacing`... | Room between children. |
| `alignment` | `-fx-alignment` | `TOP_LEFT`, `TOP_CENTER`, `CENTER`, `CENTER_LEFT`, `BOTTOM_RIGHT`, `BASELINE_LEFT`... (kebab case is fine in the stylesheet). For a pane, where its children go; for a label or button, where its text goes. |
| `translateX`, `translateY` | `-fx-translate-x`... | Moves it, and what is in it, after layout. |
| `StackPane.alignment`, `StackPane.margin`, `VBox.vgrow`, `HBox.hgrow`, `AnchorPane.*Anchor` | | Read by the pane it is in. `VBox.margin` / `HBox.margin` are the same as `margin`. |
| `background` | `-fx-background-color` | A colour. |
| `look` | `-ms-look` | `glass` (dithered, framed: the panels), `dashed` (an empty slot) or `none`. |
| `borderColor`, `borderWidth` | `-fx-border-color`, `-fx-border-width` | Its frame. |
| `cornerStep` | `-ms-corner-step` | Its top-left and bottom-right corners cut in two steps this big. |
| `font` | `-fx-font` | `body`, `small`, `label`, `label-bold`, `number`, `number-large`, `title`, `mono`. |
| `textFill` | `-fx-text-fill` | The text's colour. |
| `halo` | `-ms-halo` | `true` gives the text its glowing outline. |
| `wrapText` | `-fx-wrap-text` | |
| `edgeColor`, `pressOffset` | `-ms-edge-color`, `-ms-press-offset` | A button's lit bottom edge, and how far its text sinks while it is pressed. |
| `markColor`, `offColor`, `markSize` | `-ms-mark-color`... | A check box's tick, a slider's handle and fill, a combo box's arrow, a bar's lit and unlit parts. |
| `tint`, `imageScale`, `imageBottom` | `-ms-tint`... | An image's colour, its largest scale, and whether it stands on its box's bottom. |
| `clip` | `-ms-clip` | What is in it is cut at its edges. |

Colours are the names the look file gives them (The look), written in kebab case:
- `cyan`, `cyan-mid`, `cyan-deep`
- `text`, `text-dim`, `label`
- `panel-fill`, `panel-border`, `slot-fill`, `rule`
- `better`, `worse`, `warn`
- `backing`, `ink`, `white`, `transparent`
- how items look: `projectile`, `modifier`, `multicast`, `trigger`, `utility`, `turret`, the
  relics' origins (`fire`, `water`, `storm`, `holy`, `cosmic`, `machine`), and the same with `-fill` (`projectile-fill`); a new kind of item needs its two

`assets/screens/look.json` has the full list. You can also write `#rrggbb` or `#rrggbbaa`.

### Bindings

`${path}` in any attribute takes the value from the view's model, `self.model`:
- `text="WAVE ${wave}"` fills a number into a text.
- `visible="${!loadout_open}"` is true while `loadout_open` isn't.
- `textFill="${hull_color}"` takes a colour's name.
- `items="${options}"` takes a list.
- `styleClass="pilot-tile ${state}"` sets the node's classes (its kind's class stays).

**Paths:** `${hull.fraction}` is the key `fraction` of the table under `hull`, and
`${rows.1.name}` is the first row's.

Inside a `Repeat` in a `Repeat`, a name the inner item doesn't have is looked up in the outer
item, then the model. To say "none" in an item, write `false`, not nil.

**Numbers** show as Lua writes them, but whole numbers lose the `.0`. **nil** shows as nothing,
and makes a property fall back to the stylesheet.

Bindings are read every frame, with raw table reads only: no Lua call and no metatable. The model
must therefore be plain tables. A controller changes what is shown by changing its model, or by
setting a node's properties directly.

## Controllers

```lua
-- scripts/lua/ui/settings.lua
local function refresh(self)
    self.model.volume = settings.volume
    self.model.volume_percent = math.floor(settings.volume * 100 + 0.5)
end

ui.controller("settings", {
    initialize = refresh,                -- when the view is made
    update = function(self, dt) end,     -- every frame (leave it out when nothing moves)
    volume = function(self, event)       -- onAction="#volume"
        settings.volume = event.value
        refresh(self)
    end,
    back = function() game.scene_manager:change_scene("main_menu") end,
})
```

`self` is made new each time the view is made. It holds:
- the controller's functions;
- `self.model`, the table its bindings read;
- `self.view`, its outermost node;
- `self.name`;
- a node for every `fx:id`.

Keep the screen's own state in `self`.

An event handler gets `(self, event)`:
- `event.node`: the node it came from.
- `event.value`: a slider's number, a check box's true or false, or a combo box's item number.
- `event.item`: for a control inside a `Repeat`, the item of the list it was made for.
- `event.x`, `event.y`: where the mouse was.

Handlers run once the window's events are in: never while anything draws, and before the scene's
update.

Events a node can name a function for:
- `onAction`
- `onMouseEntered`, `onMouseExited`: as in JavaFX, the mouse is over a node while it is over
  anything inside it, so a row's `onMouseEntered` comes once, wherever in the row the mouse goes.
- `onMousePressed`, `onMouseReleased`, `onMouseClicked`, `onMouseMoved`: these bubble, as in
  JavaFX. One goes to the nearest of the node under the mouse and its parents that names a
  function for it, so `onMousePressed` on the outermost node hears every click in the view.
  `event.node` is the node that named the function.
- `onScroll`
- `onDraw` (a `Canvas`)
- `onDragDetected`, `onDragEntered`, `onDragOver`, `onDragExited`, `onDragDropped`, `onDragDone`:
  drag and drop, below.

**Drag and drop** works as in JavaFX:
1. Press on a node whose `onDragDetected` (or a parent's) names a function, and move the mouse a
   few pixels. That function is asked what is dragged. It returns the payload (any Lua value; nil
   means no drag), and optionally how it looks under the mouse: `{ image, border, fill }`.
2. Nodes with `onDragOver` are drop targets. As the drag comes over one, it gets
   `onDragEntered`, then `onDragOver` on every move (returning true means it would take the
   payload), and `onDragExited` when the drag leaves.
3. When the mouse is let go over a target, the target gets `onDragDropped`; returning true means
   it took it. Then the source gets `onDragDone`, with `event.value` true if the drop was taken
   and `event.x`, `event.y` where the mouse was let go.

Each of these events has `event.payload`. While something is dragged, the mouse is the UI's.

**Keys:** a controller's `key(self, name)` gets every key pressed while its view is shown
(`"Escape"`, `"Enter"`, `"A"`, `"F3"`), unless a text field is being typed into, and every mouse
button pressed (`"MouseLeft"`, `"MouseRight"`, `"MouseMiddle"`, `"MouseExtra1"`,
`"MouseExtra2"`), after the click has reached the views. The view on top is asked first;
returning `true` keeps the key from the views under it and from the game: the main scene's
keys (Escape pauses) and the scripts' `on_key_pressed` listeners don't hear it.

**The views and the game:** the views are an input layer over the game (CUSTOM_ENTITIES.md,
Input layers). A press on a node that takes the mouse (one with a handler, a button, a slider,
a text field) is the views', and stays theirs until it is let go: the turrets don't fire
through a click, even while it is held. So is everything while a text field is typed into.
Presses anywhere else, and keys no controller takes, go on to the game. Handlers run as each
event comes in, so the next event already finds what they did.

A node in Lua:

| Lua | What it does |
|---|---|
| `node.text = "READY"`, `node.visible = false`, `node.text_fill = "warn"` | Sets a property, by its Lua name. |
| `node.value`, `node.selected`, `node.items`, `node.image` | The node's own fields. |
| `node:add_class("lit")`, `node:remove_class(...)`, `node:toggle_class(name, on)`, `node:has_class(...)` | Style classes. |
| `node:lookup("hull")` | The node with that `fx:id` inside it. |
| `node.id`, `node.kind`, `node.x`, `node.y`, `node.width`, `node.height` | What it is and where it was laid out. |

A node from a view that has closed, or was made again, raises an error when it is used.

### Drawing on a canvas

```lua
draw_field = function(self, g, width, height)   -- onDraw="#draw_field"
    g:rect(0, 0, width, height, "background")
    g:text(10, height - 10, "NO ESCORT ASSIGNED", "label", "slot-border")
end,
```

`g` draws in the canvas's own pixels, (0, 0) its top-left corner; what falls outside it is cut
off. It is only good while `onDraw` runs. A canvas inside a `Repeat` also gets its item, as a
fifth argument: `draw_kind = function(self, g, w, h, card)`.

| Lua | What it draws |
|---|---|
| `g:rect(x, y, w, h, color)` | A filled box. |
| `g:frame(x, y, w, h, border, fill [, step [, thickness]])` | A frame with stepped corners. |
| `g:dashed(x, y, w, h, color [, thickness])` | A dashed outline. |
| `g:outline(x, y, w, h, color [, thickness])` | A box's edge. |
| `g:line(x0, y0, x1, y1, thickness, color)` | A line. |
| `g:disc(x, y, radius, color [, pixel])` | A filled circle around (x, y), in rows `pixel` tall (2 unless given), so it stays pixel art. |
| `g:ring(x, y, radius, color [, thickness [, pixel]])` | A circle's edge, `thickness` wide inwards from `radius`. |
| `g:triangle(x0, y0, x1, y1, x2, y2, color)` | A filled triangle. |
| `g:text(x, baseline, text, font, color [, halo])` | Text standing on `baseline`. `g:text_width(text, font)` and `g:cap(font)` measure. |
| `g:sprite(image, x, y, w, h, tint [, most [, bottom]])` | A picture (its number or a sprite's name) as big as fits at a whole-number scale, no bigger than `most`, standing on the box's bottom if `bottom`. |
| `g:push_clip(x, y, w, h)` / `g:pop_clip(old)` | Cuts what follows to a box; `push_clip` returns what `pop_clip` puts back. |

Colours are a name from the look file, `#rrggbbaa`, or a number `0xRRGGBBAA`, which is
cheapest. To make numbers: `ui.color("cyan")`, `ui.rgba(r, g, b [, a])`, `ui.scale(color, by)` (brighter or
darker), `ui.fade(color, by)` (alpha). `ui.hash(n)` is the same well-mixed number for the same
`n` every time: noise that doesn't flicker.

### Scenes

A scene shows its view with `game.getUi().show(name)` when it starts, and hides it when it ends.
A scene that is only a view is a `SceneScreen`, registered in `Game.cpp`; its name is the view's.
So `game.scene_manager:change_scene("settings")` opens it.

## Stylesheet

`assets/screens/style.css` is a small part of CSS as JavaFX uses it:

```css
.button { -fx-font: label-bold; -fx-background-color: cyan; -fx-text-fill: ink; }
.button.secondary:hover { -fx-background-color: cyan-deep; -fx-text-fill: text; }
.hud-box Label { -fx-font: label; }
```

**Selectors:**
- a node's kind (`Button`), `#id` and `.class`;
- the pseudo-classes `:hover`, `:pressed`, `:disabled`, `:selected`, `:focused` and `:showing`
  (a combo box whose list is open);
- joined by spaces, meaning "inside";
- a comma separates selectors that share a rule.

Every control has its kind's class, as in JavaFX: `.button`, `.label`, `.check-box`, `.slider`,
`.combo-box`, `.key-cap`, `.bar`.

**Precedence:** the more specific rule wins (ids, then classes and pseudo-classes, then kinds),
then the later one. A node's `style="..."` beats the stylesheet, and a value set in the view
file, by a binding or from Lua beats that.

## The look

`assets/screens/look.json` is the UI's look: the fonts and colours views are drawn in. The game
and the UI editor read it when they start, so a change shows after a restart.

- **`fonts`:** a font for each font name views use (`body`, `small`, `label`, `label-bold`,
  `number`, `number-large`, `title`, `mono`). Each has its `file`, its `size` as Nuklear counts
  it, and its `cap`, how tall a capital is in pixels (text is centred on it). A font without a
  file is Nuklear's own, which is monospaced. A name left out gets `body`'s font.
- **`glyphs`:** the letters baked into the fonts, as hex codes and ranges (`"0020-00FF"`).
- **`colors`:** the names views, the stylesheet and Lua may use, each `#rrggbb` or `#rrggbbaa`.
- **`roles`:** what a node is drawn in when nothing gives it a colour. Each is a colour's name or
  `#rrggbb`:
  - `text`, and `text-dim` for tooltips;
  - `halo`, around text with `halo`;
  - `accent`, `accent-mid`, `accent-deep`: checks, handles, lit bars, the caret, the row under
    the mouse;
  - `border`;
  - `panel`, behind lists and tooltips, and `field`, inside a check box;
  - `off`, the unlit part of a bar;
  - `empty`, a canvas's dashed lines;
  - `ink` (text on the accent) and `rule` (thin lines), for the console.
- **`dither`:** the colour of the glass look's checkerboard.

C++ asks the look for a colour by name (`look.color("warn")`). An item kind's colours are
`projectile` and `projectile-fill` and the like (`src/game/Screens/ItemLook`).

If the file can't be read, the log says why and the UI is drawn plain: Nuklear's font, greys.

## The HUD's readings

Every frame, before the HUD controller's `update` runs, the game writes these into its
`self.model` (`Ui::hudData`). `scripts/lua/ui/hud.lua` turns them into texts, colours and the
wave readout's place.

| Key | What it is |
|---|---|
| `screen_w`, `screen_h` | The window's size. |
| `hull` | `present` (false without a ship), `dead`, `current`, `max`, `fraction` (0 to 1). |
| `turrets` | One item per mount: `mounted`. A mounted one also has `manual` (aimed by hand), `icon` (its picture's number, for `<ImageView image>`), `mana` (0 to 1) and `recharge` (0 to 1 while it recharges, else 0). |
| `backpack` | `carried` and `slots`. |
| `abilities` | `name`, `key` (shortened, like `SHIFT`; nil without one), `readiness` (0 to 1), `remaining` (seconds until ready), `active` (seconds it still runs, 0 when it isn't running). |
| `wave` | The wave number, 0 before the first. |
| `wave_note` | `in 6s`, `shop open`, `no waves`; nil while a wave is on. |
| `time` | Seconds survived. |
| `news` | Items with `text` (`UNLOCKED spell: Arc Lance`), newest last. |
| `score`, `scrap`, `kills`, `best` | Numbers. |
| `loadout_open`, `loadout_right` | Whether TAB is open, and the loadout panel's right edge (0 while it isn't there). |
| `message` | The last message (`Picked up Spark.`) for four seconds; nil otherwise. |

## The menus' Lua

Save files and run slots count from 1.

| Lua | What it is |
|---|---|
| `saves.count`, `saves.slots` | How many save files there can be, and run slots in each. |
| `saves.reload()` | Reads the save files again. |
| `saves.file(i)` | nil, or `name`, `created`, `best_score`, `best_wave`, `runs_started`, `runs_lost`, `play_time` (seconds), `runs` (slots with a run). |
| `saves.create(i)`, `saves.erase(i)` | A new save file there (written at once), or it moved into the backups folder with its runs. |
| `saves.select(i)`, `saves.selected()` | The save file the menus are in (nil for none). |
| `saves.rename(i, name)` | |
| `saves.run(i, slot)` | nil, or `pilot` (its id), `pilot_name`, `saved_at`, `wave`, `score`, `time`. |
| `saves.abandon(i, slot)` | Gives the run up: counted as abandoned, its slot emptied. |
| `saves.record(i)` | nil, or the save file's record: `name`, `file_number`, `created`, `deaths`, `numbers`, `kills` (every enemy kind, the most killed first; never killed ones with `count` 0), `total_kills`, `causes` (what destroyed the ships), `pilots` (`name`, `picture`, `tint`, `locked`, `runs`, `deaths`, `best_wave`, `time`) and `runs` (the last ones, oldest first: `pilot_name`, `wave`, `score`, `kills`, `time`, `lost_to`, `ended_at`). A number is `name`, `value`, `format` (`plain`, `time`, `distance`) and maybe `note`; a kind or cause is `name`, `count` and `icon` (`shape`: `sprite` with its `image`, `rock`, `hole` or `unknown`; `tint`). |
| `game.run_setup` | `pilot`, `profile`, `slot`, `resume`: what the next run is. |
| `pilots.cards([i])` | Every pilot's card, locked or not in save file `i` (none: all unlocked). Its unlock rules run first. A card: `id`, `name`, `description`, `file_number`, `portrait` and `ship` (sprite names, or nil), `ship_tint`, `ship_name`, `ship_numbers` (`name`, `value`), `stats` (`name`, `percent`), `abilities` (`name`, `detail`, `key`), `kit`, `locked`, `locked_hint`. |
| `collection.list([i])` | `pilots` and a list for each kind of item (`turrets`, `spells`...), and `tabs`, the lists in the order they are shown (`key`, `name`: `TURRETS`). An entry has `name`, `state` (`locked`, `unlocked`, `found`) and `detail` (what unlocks it, or a pilot's description). A pilot also has `picture`, `tint` and `card`; an item `item`, for `item_card.xml`: `name`, `kind`, `line`, `fill`, `title_color`, `description`, `picture`, `stats` (`name`, `value`, `color` (`better` for one a link made better)), a relic's `quality` (`RARE`) and `pips` (an entry for each step of it), and a turret's `spells` (`empty`, `line`, `fill`, `picture`). |

`require("ui.parts.pilot_parts")` (`scripts/lua/ui/parts/pilot_parts.lua`) makes a card ready
for the `pilot_*` parts (`prepare`) and draws their two canvases. `require("ui.parts.stats")`
has what the record and the run report share: number formats, the ease numbers count up with,
tally marks in fives and the kinds' icons. Each script runs in an
environment of its own, so code that controllers share goes in a module like this one; files in
`scripts/lua/ui` itself are all run as controllers.

## A run's views

The run scene shows its views as it needs them: the HUD for the whole run, the shop between
waves, PAUSED, the pickup prompt while an item is in reach, and the run report once the ship is
lost. It writes what they show into their models; while a run is on, Lua's `run` carries out
what their buttons ask, at the start of the next frame:

| Lua | What it does |
|---|---|
| `run.buy(offer)` | Buys the shop's offer (from 1). |
| `run.repair()`, `run.reroll()`, `run.next_wave()` | The shop's other buttons; NEXT WAVE closes it. |
| `run.resume()`, `run.restart()`, `run.main_menu()` | Pause's and the run report's buttons. |
| `run.move(from, to)` | Moves an item between slots at once, swapping (onto a turret's mount: into its first free slot). Returns the status line (`Moved Spark.`, or why not) and whether it moved. |
| `run.can_move(from, to)` | Whether that move would do anything. |
| `run.toggle_aim(mount)` | Switches a turret between automatic and manual aim. |
| `run.card(slot)` | The card of the item in a slot, as `item_card.xml` reads it, or nil. |
| `run.throw(slot, x, y)` | Throws the item out towards that window point (next frame). |
| `run.reactor.show(shown)` | Opens the reactor board over the loadout, or closes it. |
| `run.reactor.place(relic, q, r)`, `take_out(relic)` | Puts a relic, by its id, into the socket there (swapping), or into the hold. These and the next three happen at once, and say whether they did anything. |
| `run.reactor.link(q, r, q2, r2)` | Puts a spare link between two neighbours, or takes the one there back. |
| `run.reactor.add_socket(q, r)`, `remove_socket(q, r)` | Puts a spare socket there, or takes back one the player added. |
| `run.reactor.buy_link()`, `buy_socket()` | Buys one, while the shop is open (next frame). |
| `run.reactor.card(relic)` | The relic's card, as strong as the board makes it, or nil. |
| `run.map.show(shown)` | Opens the map screen, or closes it. |
| `run.map.add({ x, y, name, color })` | Puts a waypoint there; its index, or nil when the map has no room for more (64). Without a name it is `Waypoint 3`, without a colour it gets the next one. |
| `run.map.set(index, { name, color, x, y, shown })` | Changes what is given of a waypoint. `shown`: on the minimap and in space. |
| `run.map.remove(index)` | Takes it off the map. |
| `run.map.colors` | The colours a waypoint can have (`"#rrggbb"`). |
| `run.map.seen(x, y)` | Whether that place was in sight yet. |
| `run.map.draw(g, view, style)` | Draws the ground, the grid and what lies in space onto a canvas (see The map). |

A slot is `{ collection = "backpack" | "mount" | "turret", index, turret }`, counting from 1;
`turret` is the mount of a turret's spell slot. An item of a kind the ship has no slots for is in
a list, named after its kind: `{ collection = "relics", index }`. The loadout's model's slots are
such tables.

What the run scene writes:

| View | Model |
|---|---|
| `shop` (every frame) | `wave`, `scrap`, `height`, `abilities` (how many the HUD shows above it), `offers` (`index`, `name`, `kind` (a relic's quality), `pips` (as many as that quality is high), `line`, `fill`, `picture`, `button` (`BUY 40` or why not: `SOLD`, `NO SLOT`, `NEED 40`), `blocked`), `repair`, `repair_button`, `repair_blocked`, `reroll_button`, `reroll_blocked`, `message`. |
| `loadout` (every frame) | `mounts` (each a slot with `collection = "mount"`: `full`, `empty`, `kind`, `picture`, `name`, `count`, `manual`, `aim`, `mana_text`, `mana`, `recharging`, `recharge` and `slots`), `backpack` (slots), `carried`, `lists` (the kinds it holds without slots for them: `title`, `slots`), `legend` (what the colours mean, for the kinds with slots: `look`, `name`), `shop_left`. A slot's `kind` is how its item looks, a colour of the look file with its `-fill` (`projectile`, `turret`...), or `empty`; a spell slot also has `full`, `picture`, `uses` and `used_up`. |
| `reactor` (every frame) | `scrap`, `shop_open`, `spare_links`, `spare_sockets`, `link_price`, `socket_price`, `sockets` (`q`, `r`, `full`, `relic` (its id), `kind`, `picture`, `strong`, `added` (by the player)), `links` (every place for one: `q`, `r`, `q2`, `r2`, `placed`, `look` (the origin it joins)), `spots` (where a socket could go: `q`, `r`), `hold` (relics in no socket: `relic`, `kind`, `picture`), `shapes` (those that are closed: `look`, `corners`), `powers` (what every shape does, from `assets/reactor`: `look` (its origin), `shape` (`TRIANGLE`), `name`, `text`, `active`, `stronger`, `strength` (`+50%`, or nothing)) and `origins` (`look`, how many `shapes` are closed and `relics` the ship has of it). Spots are on the board's grid: `src/game/Run/Reactor.h`. |
| `debug` (every frame) | `frame`, `step` (smoothed seconds), `systems` (the slowest: `name`, `seconds`), `reports` (what systems say of themselves: `label`, `value`), `entities`, `enemies`, `projectiles`, `active_chunks`, `loaded_chunks`, `queued_chunks`, `saved_chunks`, `stored_entities`, `stored_recipes`, `stored_kb`, `chunk_size`, `chunk_groups`, `sectors`, `structures`, `quadtree_nodes`, `errors`, `tags` (the chunks on screen: `x`, `y`, `text`) and `map` (`columns`, `rows`, `cells`: a letter a chunk, row by row, `a`ctive, `l`oaded, `q`ueued, `s`aved or `.`; `view` and `groups`: boxes `x`, `y`, `w`, `h` in cells; `origin`: `x`, `y`). |
| `pickup_prompt` (every frame) | `x`, `y` (the item, in window pixels), `label`, `room` (whether the ship takes it), `refusal` (why not: `No room for Repeater - throw something out`), `card` (as `item_card.xml` reads it), `shop_left` (while the shop is open). |
| `run_report` (once) | `pilot_name`, `file_number`, `portrait` (a sprite's name), `numbers`, `kills` (the most first) and `lost_to`, written as `saves.record` writes them. |

| `minimap`, `map` (every frame) | `ship` (`present`, `x`, `y`, `turn` in degrees, 0 nose up), `camera` and `start` (where the run started: `x`, `y`), `chunk_size`, `explored` (chunks seen), `enemies` (those awake: `x`, `y`, `hull`), `landmarks` (the structures found: `x`, `y`, `id`, `name`, `icon`, `color`), `waypoints` (`index`, `x`, `y`, `name`, `color`, `shown`), `covered` (the map screen is open, or the run over), `shop_left`, `loadout_right` (while they are open). Places are in world pixels. |

The run report's controller plays it out itself, and sounds its ticks and stamp with
`effects.trigger("report_tick")` and `effects.trigger("report_stamp")`.

## The map

A run keeps a map of where its ship has been (`src/game/Run/StarMap.h`), saved with it: which
parts of space were in sight, what was last seen lying there (rocks, scrap, items, black holes),
the structures it came across, and the player's waypoints. A few times a second the run looks
around for it (`src/game/Run/MapSurvey.h`). What moves too fast to be found again where it was,
such as rocks circling a black hole, is on it only while it is in sight.

The `minimap` view and the `map` screen show the same map. `scripts/lua/ui/parts/map_parts.lua`
draws both, and is the place to change how they look:
- **Colours:** each entry of `THEMES` is a set of colours to pick in the options. Add one, and it
  is in the list.
- **Icons:** `ICONS` has a function for each landmark icon, named by a structure's `map_icon`
  (CUSTOM_ENTITIES.md, Structures).
- **Zoom:** `RANGES` is how much of space each of the minimap's zoom steps shows.

What is shown, how big and where is in `settings.map`. `scripts/lua/ui/parts/map_options.lua`
has a row for each option; SETTINGS -> MAP and the map screen's OPTIONS both list them, so a new
option is a field in `SettingsData::Map`, what reads it, and a row there.

`run.map.draw(g, view, style)` draws what would be too much for Lua piece by piece:
- `view`: the box on the canvas (`x`, `y`, `w`, `h`), the place in its middle (`center_x`,
  `center_y`), `scale` (pixels a world pixel takes), `turn` (degrees; what is up, 0 for north),
  `round` (only the circle inside the box) and `pixel` (how big the steps of a round or turned
  map are).
- `style`: `seen` (the explored ground), `regions` (the ground a structure covers, by its id),
  `marks` (by a body's kind, `scrap` or `item`: `shape` (`dot`, `diamond`, `disc` or `hole`),
  `color` and `least`, its smallest radius; a kind left out isn't drawn), `pull` (how far black
  holes reach), `grid` and `sectors` (lines), and `mark_size`. Leave a colour out to leave out
  what it is for.

## What the settings screen uses

The settings screen (`scripts/lua/ui/settings.lua`) is a list of rows per tab;
`scripts/lua/ui/parts/option_rows.lua` says what a row can be, and `option_rows.xml` draws them. Each part of the settings is readable and writable from Lua by its names
in `settings.json`, and shown with that part's apply:

| Lua | What it is |
|---|---|
| `settings.graphics.<key>` | `bloom`, `bloom_intensity`, `vignette`, `screen_effects`, `lighting`, `ambient`, `normal_maps`, `normal_strength`, `brightness`, `saturation`. Change some, then call `settings:apply_graphics()`. |
| `settings.window.<key>` | `width`, `height` (the windowed size), `fullscreen`, `borderless`, `vsync`, `frame_limit` (0 = none). `settings:apply_window()` shows them: switching fullscreen makes the window anew. |
| `settings:window_sizes()` | Sizes the window can have, the biggest first: `{ width, height }`. |
| `settings.audio.<key>` | `master_volume`, `mute_unfocused`; then `settings:apply_audio()`. `settings.volume` sets the volume and applies it at once. |
| `settings.gameplay.<key>` | `seed` (0 = random), `pause_unfocused`, `health_bars`, `offscreen_markers`. Read when used: nothing to apply. |
| `settings.map.<key>` | The minimap and the map screen: `minimap`, `corner`, `offset_x`, `offset_y`, `size`, `shape`, `zoom`, `turn`, `opacity`, `compass`, `readout`, `theme`, `mark_size`, `grid`, `regions`, `enemies`, `rocks`, `loot`, `pull`, `landmarks`, `names`, `waypoints`, `beacons`, `distances`, `pause` (`src/game/Saves/SettingsData.h` says what each is). Read when used: nothing to apply. |
| `settings.display.show_fps` | The frame rate in the corner; then `settings:apply_display()`. |
| `settings:reset(part)` | `"graphics"` (the drawing GPU stays), `"window"`, `"audio"`, `"gameplay"`, `"map"`, `"display"` or `"controls"` back to its defaults, applied. |
| `settings:save()` | Writes `settings.json` now (it is written when the game closes too). |
| `settings:gpus()`, `settings.gpu` | The GPUs that can draw, fastest first, and which of them draws from the next start (1 = the fastest). |
| `settings.renderer`, `settings.restart_needed` | The GPU drawing now, and whether `settings.gpu` needs a restart. |
| `settings.opencl`, `settings:collision_gpus()`, `settings.collision` | Whether this build can run collision on a GPU, which GPUs it can, and which one it does (0 = the CPU). |
| `controls.list()`, `controls.input(action)` | The player's actions (`thrust`, `reverse`, `turn_left`, `turn_right`, `fire`, `interact`, `loadout`, `map`, `minimap`, `map_zoom_in`, `map_zoom_out`, `waypoint`, `ability_1` to `ability_4`; `src/game/Ship/Controls.h`) and the key or button each is on (`"W"`, `"MouseLeft"`). |
| `controls.label(name)` | That name as the HUD shows it (`"SHIFT"`, `"MOUSE L"`). |
| `controls.bind(action, name)` | Puts the action on that key or button. Returns `true` and the action that had it, which takes the old one in exchange (or nil); `false` if the name is no key or button. `controls.is_input(name)` checks a name first. |
| `controls.reset()`, `controls.is_down(action)` | Every action back on its default; whether an action's key is held now (for ship controllers). |
| `audio.play(name [, volume [, pitch_jitter]])` | A sound from `assets/sounds`. |

Escape, F1-F3, F5 and F12 aren't controls: they stay the game's own.

## The UI editor

`MeteorShipUiEditor` (built with the game; `tools/ui_editor`) edits the view files, after
JavaFX's Scene Builder. Start it from the build folder, optionally with a view's name:

```bash
./MeteorShipUiEditor shop
```

It always reads and writes the source folder's files (the ones in git), whatever folder it is
started in.

- **Left:** the views (pick one, or **New...**), the open view's tree of nodes, and the
  library of kinds. Click a kind to add one inside the selected pane (or after the selected
  control), or drag it into the tree. Drag a node in the tree to move it: onto the top or bottom
  of a row puts it before or after that node, onto its middle puts it inside. Right-click a node
  for more: add, wrap in a pane, change its kind, copy, paste, duplicate, delete.
- **Middle:** the view, as the game draws it: the ui library's stage, the look file's fonts and
  colours, the game's pictures and stylesheet, and the view's own controller. **Select** mode: a click picks the node under the mouse; the
  selected node has an orange box (every copy of it, inside a `Repeat`), the node under the
  mouse a cyan one. **Use** mode: clicks, drags, the wheel and keys go to the view, as in the
  game. The size box is the game window's size the view is laid out for (Fit or a zoom only
  scales the picture); **Boxes** outlines every node.
- **Right:** the **Inspector** lists the selected node's attributes by group. A dim name isn't
  set; its box then shows what it is now in grey (the stylesheet's, or the controller's). A
  `${binding}` shows what it reads now under it. The arrow next to a box lists what it can be:
  colours (with swatches), positions, fonts, the controller's functions for an event. **x**
  removes the attribute. **Every property** lists them all, not only those that matter for its
  kind. **Model** shows `self.model` as the bindings read it; **Log** what the view asked the
  game for (in Use mode) and the problems logged.

Every change shows at once, as typed. Undo (Ctrl+Z) and redo (Ctrl+Y) go back a step at a
time; Ctrl+S saves, and a running game picks the file up within half a second. Saving writes
only what changed: the file's comments, blank lines and wrapped attributes stay as they were.
A text that makes no view (while it is typed) is shown in red, and the preview keeps the last
one that did.

Keys (when no box is typed into): Delete, Ctrl+D duplicate, Ctrl+C / Ctrl+V copy and paste a
node (as XML, so it can go between views or into a text editor), Alt+Up / Alt+Down move it among
its siblings, Escape selects the parent, S / U switch Select and Use, B the boxes, F5 reads the
Lua again (it is also read again whenever a controller or sample is saved).

**Sample data.** The editor runs the controllers without a game: what they would ask the game
for (`saves`, `pilots`, `collection`, `settings`, `run`, `game`, `effects`, `audio`) comes from
stand-ins in `tools/ui_editor/samples/stubs.lua`, and what a scene would write into the view's
model from `tools/ui_editor/samples/<view>.lua`:

```lua
-- tools/ui_editor/samples/shop.lua
return {
    beneath = { "hud" },                     -- views shown under it, each with its own sample
    model = { wave = 4, scrap = 140, ... },  -- copied into self.model before the view is made
    update = function(model, dt, w, h) end,  -- every frame, as the run scene writes the HUD's readings
}
```

A sample may also change a stand-in for its view (`saves.record = function(i) ... end`) or lend
a part the controller of the views that include it (`pilot_portrait.lua`). A view without a
sample is shown with an empty model; the Inspector offers to make one, and a controller for a
view that has none. Pictures in samples are sprites' names (`Pilot-Vex`, `Missile-projectile`):
the turrets' pictures, drawn by look.lua at the game's start, aren't there.

