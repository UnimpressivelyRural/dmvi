--!strict
-- DMVI: custom plates (GTA VI 1.0.2.1, VISE Luau script)
--
-- In a mod shop, open the license plate styles and press Y / Triangle: a full screen with
-- every plate style of the game, and your own text on it. The text is free. Another style is
-- bought from the shop, at its price. Needs dmvi.asi in VISE's plugins folder: it finds the
-- page and the plates' pictures, buys and changes the plate; this draws the rest.

local UI = require("ui_kit")

local MAX_LEN = 8
-- Button shown: "auto", "playstation", "xbox" or "keyboard"
local BUTTONS = "auto"
-- The keyboard key that opens the plate text (shown when there is no controller)
local EDIT_KEY = "T"
-- The language: "auto", or one from TEXT below, such as "en" or "de"
local LANGUAGE = "auto"

-- The same number as in the plugin. When they differ, one of the two files is old.
local PAIR = 14
local pair = 0 -- what the plugin says; test 1 and 2 said nothing

local page_open = false
local plugged = "none" -- what Windows has: "playstation", "other" or "none"
local shown = "" -- the button shown: "playstation", "xbox" or "keyboard"
local sony = false
local keyboard: any = nil
local want_open: string? = nil -- opened on the tick, not inside an event
local want_style = 0
local mine = 0 -- the style that is on the car for good, 0 when it isn't on the list
-- After SAVE, until the plugin says how it went: the plate stays on the screen.
type Buying = { text: string, style: number, t: number, sure: boolean, first: number?, down: boolean, side: number?, mount: boolean? }
local buying: Buying? = nil
local pad_buttons = 0 -- the controller while typing, as the plugin reads it

-- Words ---------------------------------------------------------------------------
-- Everything DMVI shows, by language. To add one, copy `en`, name it after VISE's code for it
-- ("es", "pt-BR") and translate it. What it leaves out is shown in English. Capitals are drawn
-- from DMVI's own picture of letters, so a new letter goes into make_assets.py and FONT first.
-- The names of the plates stay as they are, after what is printed on them.
local TEXT: { [string]: { [string]: string } } = {
    en = {
        -- the screen
        title = "CUSTOM PLATE", space = "SPACE", done = "DONE",
        back = "BACK", save = "SAVE", buy = "BUY", type = "TYPE", cancel = "CANCEL", category = "CATEGORY",
        shop = "SHOP", extra = "EXTRA", count = "%d OF %d",
        placement = "PLATE PLACEMENT", front = "FRONT", rear = "BACK", both = "BOTH",
        mount = "PLATE MOUNT", on = "ON", off = "OFF", ctrl = "CTRL",
        free = "FREE, NOT SOLD IN SHOPS", no_text = "SHOWS NO TEXT", no_picture = "NO PICTURE YET",
        buying = "BUYING THIS PLATE FROM THE SHOP", price = "YOU PAY THE SHOP'S PRICE FOR IT",
        -- the shop's page, in the kit's lettering
        enter = "ENTER DMVI",
        knows_all = "DMVI KNOWS ALL %d PLATES", knows = "DMVI KNOWS %d OF %d PLATES: %s",
        got_it = "GOT THIS ONE", looking = "LOOKING...",
        -- messages, in the kit's lettering too
        empty = "Use letters, numbers or spaces.",
        old_asi = "DMVI: dmvi.asi is an older version. Replace it and restart the game.",
        old_luau = "DMVI: dmvi.luau is an older version. Replace it with the new one.",
        stolen = "You can't change the plate on a stolen vehicle.",
        cancelled = "Cancelled. Nothing was bought.",
        not_found = "DMVI couldn't get to that plate in the shop. Nothing was bought.",
        not_sold = "The shop didn't sell that plate. Do you have enough money?",
        not_fitted = "The game didn't take that plate. Your old one is still on.",
        no_controller = "DMVI couldn't use the shop's menu. Pick the plate there to buy it.",
        refused = "The game didn't accept that plate.",
        plate = "Plate", mount_on = "Plate mount on", mount_off = "Plate mount off",
        bought = "%s bought for $%d", on_car = "%s is on your car",
        set_to = "Plate set to %s", blank = "It shows no text.",
    },
    de = {
        title = "WUNSCHKENNZEICHEN", space = "LEER", done = "FERTIG",
        back = "ZURÜCK", save = "SPEICHERN", buy = "KAUFEN", type = "TIPPEN", cancel = "ABBRECHEN", category = "KATEGORIE",
        shop = "SHOP", extra = "EXTRA", count = "%d VON %d",
        placement = "KENNZEICHENPOSITION", front = "VORN", rear = "HINTEN", both = "BEIDES",
        mount = "KENNZEICHENHALTER", on = "AN", off = "AUS", ctrl = "STRG",
        free = "GRATIS, NICHT IM SHOP ERHÄLTLICH", no_text = "ZEIGT KEINEN TEXT", no_picture = "NOCH KEIN BILD",
        buying = "KENNZEICHEN WIRD IM SHOP GEKAUFT", price = "DU ZAHLST DEN PREIS DES SHOPS",
        -- the kit's own letters have ä, ö and ü, but no Ä, Ö, Ü or ß
        enter = "ZU DMVI",
        knows_all = "DMVI KENNT ALLE %d KENNZEICHEN", knows = "DMVI KENNT %d VON %d KENNZEICHEN: %s",
        got_it = "DIESES IST DABEI", looking = "SUCHE...",
        empty = "Gib Buchstaben, Ziffern oder Leerzeichen ein.",
        old_asi = "DMVI: dmvi.asi ist veraltet. Ersetze die Datei und starte das Spiel neu.",
        old_luau = "DMVI: dmvi.luau ist veraltet. Ersetze die Datei durch die neue.",
        stolen = "Bei gestohlenen Fahrzeugen kannst du das Kennzeichen nicht ändern.",
        cancelled = "Abgebrochen. Es wurde nichts gekauft.",
        not_found = "DMVI hat dieses Kennzeichen im Shop nicht gefunden. Es wurde nichts gekauft.",
        not_sold = "Der Shop hat dieses Kennzeichen nicht verkauft. Hast du genug Geld?",
        not_fitted = "Das Spiel hat dieses Kennzeichen nicht übernommen. Dein altes ist noch dran.",
        no_controller = "DMVI konnte das Shop-Menü nicht bedienen. Kauf das Kennzeichen direkt dort.",
        refused = "Das Spiel hat dieses Kennzeichen nicht angenommen.",
        plate = "Kennzeichen", mount_on = "Kennzeichenhalter an", mount_off = "Kennzeichenhalter aus",
        bought = "%s: für %d $ gekauft", on_car = "%s ist am Fahrzeug",
        set_to = "Aufschrift: %s", blank = "Es zeigt keinen Text.",
        -- the categories, by the names the plugin gives them
        SCHOOL = "SCHULE", WILDLIFE = "WILDTIERE", SPECIAL = "SPEZIAL",
        TRAFFIC = "VERKEHR", OFFICIAL = "BEHÖRDEN", SERVICE = "EINSATZKRÄFTE", CAUSES = "ANLIEGEN", BRANDS = "MARKEN", DEALER = "HÄNDLER",
    },
}
local language = "en"
-- VISE 1.2.5 and newer know the language: the one set in VISE, else the game's, else the one of
-- Windows. It can change after the start, so this looks again each time the page opens.
local function pick_language()
    local want: any = LANGUAGE
    if want == "auto" then
        local ok, code = pcall(function()
            return (vise :: any).language()
        end)
        want = if ok then code else "en"
    end
    want = tostring(want)
    local pick = if TEXT[want] ~= nil then want else string.match(want, "^%a+") or "en"
    if TEXT[pick] == nil then
        pick = "en"
    end
    if pick ~= language then
        language = pick
        vise.log("dmvi: language " .. pick .. " (wanted: " .. want .. ")")
    end
end
local function tr(key: string, ...: any): string
    local text = TEXT[language][key] or TEXT.en[key] or key
    return if select("#", ...) > 0 then string.format(text, ...) else text
end

local function clean(text: string): string
    local out = string.gsub(string.upper(text), "[^A-Z0-9 ]", "")
    out = string.gsub(out, "^%s+", "")
    out = string.sub(out, 1, MAX_LEN)
    out = string.gsub(out, "%s+$", "")
    return out
end

-- Controls ------------------------------------------------------------------------
-- While the keyboard is open the game's own controls are off, so the shop doesn't
-- move, buy or go back, and P doesn't pause.
local BLOCK: { number } = {}
for _, name in ipairs({
    "INPUT_GAME_MENU_UP", "INPUT_GAME_MENU_DOWN", "INPUT_GAME_MENU_LEFT", "INPUT_GAME_MENU_RIGHT",
    "INPUT_GAME_MENU_ACCEPT", "INPUT_GAME_MENU_CANCEL", "INPUT_GAME_MENU_OPTION",
    "INPUT_GAME_MENU_TAB_LEFT", "INPUT_GAME_MENU_TAB_RIGHT",
    "INPUT_FRONTEND_UP", "INPUT_FRONTEND_DOWN", "INPUT_FRONTEND_LEFT", "INPUT_FRONTEND_RIGHT",
    "INPUT_FRONTEND_ACCEPT", "INPUT_FRONTEND_CANCEL", "INPUT_FRONTEND_X", "INPUT_FRONTEND_Y",
    "INPUT_FRONTEND_PAUSE", "INPUT_FRONTEND_PAUSE_ALTERNATE",
    "INPUT_PHONE", "INPUT_CELLPHONE_CANCEL", "INPUT_CONTEXT", "INPUT_CONTEXT_Y", "INPUT_CONTEXT_SECONDARY",
    "INPUT_ENTER", "INPUT_VEH_EXIT", "INPUT_VEH_ACCELERATE", "INPUT_VEH_BRAKE", "INPUT_VEH_HORN",
    "INPUT_VEH_HANDBRAKE", "INPUT_VEH_HEADLIGHT", "INPUT_VEH_MOVE_LR", "INPUT_VEH_MOVE_UD",
    "INPUT_NEXT_CAMERA", "INPUT_LOOK_LR", "INPUT_LOOK_UD", "INPUT_LOOK_BEHIND",
}) do
    table.insert(BLOCK, vise.joaat(name))
end

local let_through = false -- the plugin works the shop's menu, and keeps your buttons away from it itself
local function block_game()
    if let_through or not vise.native.available() then
        return
    end
    for _, group in ipairs({ 0, 2 }) do
        for _, control in ipairs(BLOCK) do
            pcall(vise.native.call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", group, control, true)
        end
    end
end

-- With the controls off, the kit can't read them from the game. It gets an XInput
-- pad from the plugin, and reads other pads and the keyboard itself.
local BITS = {
    up = 0x0001, down = 0x0002, left = 0x0004, right = 0x0008, accept = 0x1000, back = 0x2000,
    alt = 0x4000, extra = 0x8000, tab_left = 0x0100, tab_right = 0x0200,
}
local controls_set = false
local function set_controls()
    if controls_set then
        return
    end
    controls_set = true
    local held: { [string]: () -> boolean } = {}
    for action, bit in pairs(BITS) do
        held[action] = function()
            -- keyboard tools press pad buttons for these keys, which only mean typing here
            for _, k in ipairs({ "SHIFT", "ALT", "TAB" }) do
                local ok, down = pcall(vise.input.is_down, k)
                if ok and down == true then
                    return false
                end
            end
            return bit32.band(pad_buttons, bit) ~= 0
        end
    end
    UI.input.use_game_controls(held, block_game)
end

-- Messages ------------------------------------------------------------------------
-- Drawn here, and only on the plate page. The game keeps its own notices back while
-- a shop is open and shows them after you leave, when they can be out of date.
local message: string? = nil
local message_left = 0
local function say(text: string, seconds: number?)
    message = text
    message_left = seconds or 3
end

-- The keyboard ----------------------------------------------------------------------
-- The kit's keyboard with DMVI's own keys and look: capitals only and no Shift key or
-- punctuation, since the game's plate lettering has nothing to show for those.
local TYPED: { string } = { "RETURN", "BACK", "SPACE", "ESCAPE" }
for i = 0, 25 do
    table.insert(TYPED, string.char(65 + i))
end
for d = 0, 9 do
    table.insert(TYPED, tostring(d))
end
local function typing_now(): boolean
    for _, k in ipairs(TYPED) do
        local ok, down = pcall(vise.input.is_down, k)
        if ok and down == true then
            return true
        end
    end
    return false
end

-- Where on the car the plate goes, by the game's own numbers. Until you choose, a plate goes
-- where the game puts it: most of Leonida's are only for the back.
local BOTH, FRONT, BACK = 0, 1, 2
local sides = false -- whether this car and this game let you choose
local side_now = BACK -- how the car has it
local mount_now = false -- whether the car has a plate mount, the frame that holds the plate
-- Every plate style of the game, as the plugin finds them, by group. `extra`: no shop sells it,
-- so it is free. `blank`: the game writes no text on it.
type Style = { name: string, group: string, extra: boolean, blank: boolean, side: number }
local styles: { Style } = {}
local style_count = 0
local small: { [number]: { picture: any, cell: number } } = {} -- the small pictures, by style

-- The row shows one of two sets: what the shops sell, or the extra plates, which come after
-- those in the list. Gives the first and the last style of a set.
local function set_ends(extra: boolean): (number, number)
    local cut = #styles
    for i, s in ipairs(styles) do
        if s.extra then
            cut = i - 1
            break
        end
    end
    if extra then
        return cut + 1, #styles
    end
    return 1, cut
end
local function has_extras(): boolean
    return #styles == style_count and styles[style_count] ~= nil and styles[style_count].extra
end
local function in_extras(kb: any): boolean
    return styles[kb.style] ~= nil and styles[kb.style].extra
end
-- The row has two ends: it stops there.
local function pick_style(kb: any, i: number)
    if style_count > 0 and #styles == style_count then
        local lo, hi = set_ends(in_extras(kb))
        i = math.clamp(i, lo, math.max(lo, hi))
        if i ~= kb.style then
            kb.style = i
            kb.picked_t = kb.t
            vise.events.emit("dmvi:pick", { i = i - 1, side = if sides and kb.side ~= nil then kb.side else -1 })
        end
    end
end
-- To the first style of the next group, or of the one before. Stops at the ends too.
local function pick_group(kb: any, d: number)
    if style_count == 0 or #styles ~= style_count then
        return
    end
    local lo, hi = set_ends(in_extras(kb))
    local i = math.clamp(kb.style, lo, math.max(lo, hi))
    local function first_of(n: number): number
        while n > lo and styles[n - 1].group == styles[n].group do
            n -= 1
        end
        return n
    end
    if d > 0 then
        local n = i
        while n < hi and styles[n].group == styles[i].group do
            n += 1
        end
        if styles[n].group ~= styles[i].group then
            i = n
        end
    else
        i = first_of(i)
        if i > lo then
            i = first_of(i - 1)
        end
    end
    pick_style(kb, i)
end
-- To the other set, back to where you were in it.
local function switch_set(kb: any)
    if not has_extras() then
        return
    end
    local to = not in_extras(kb)
    local lo, hi = set_ends(to)
    if hi < lo then
        return
    end
    kb.places = kb.places or {}
    kb.places[not to] = kb.style
    local i = math.clamp(kb.places[to] or lo, lo, hi)
    kb.style, kb.picked_t, kb.first = i, kb.t, nil
    vise.events.emit("dmvi:pick", { i = i - 1, side = if sides and kb.side ~= nil then kb.side else -1 })
end
-- Some runners read the controller themselves, so the plugin can't tell what is pressed.
-- VISE reads it too.
local function on_pad(name: string): boolean
    local ok, down = pcall(vise.input.pad_is_down, name)
    return ok and down == true
end
-- L3 on a controller, Tab on a keyboard. Once for each press.
local SWITCH_BIT = 0x0040
local function switch_pressed(kb: any): boolean
    local function key(name: string): boolean
        local ok, down = pcall(vise.input.is_down, name)
        return ok and down == true
    end
    local down = bit32.band(pad_buttons, SWITCH_BIT) ~= 0 or on_pad("L3") or (key("TAB") and not key("ALT"))
    local fresh = down and kb.switch_down == false -- one held since before it opened doesn't count
    kb.switch_down = down
    return fresh
end

-- R3 on a controller, Ctrl on a keyboard: front, back, both.
local SIDE_BIT = 0x0080
local function side_pressed(kb: any): boolean
    local ok, key = pcall(vise.input.is_down, "CTRL")
    local down = bit32.band(pad_buttons, SIDE_BIT) ~= 0 or on_pad("R3") or (ok and key == true)
    local fresh = down and kb.side_down == false
    kb.side_down = down
    return fresh
end
-- R2 on a controller, F2 on a keyboard: the plate mount on or off.
local MOUNT_BIT = 0x10000
local function mount_pressed(kb: any): boolean
    local ok, key = pcall(vise.input.is_down, "F2")
    local down = bit32.band(pad_buttons, MOUNT_BIT) ~= 0 or on_pad("R2") or (ok and key == true)
    local fresh = down and kb.mount_down == false
    kb.mount_down = down
    return fresh
end
local function mount_of(kb: any): boolean
    if kb.mount ~= nil then
        return kb.mount
    end
    return mount_now
end
-- What the picked plate will be: what you chose, else as it is now, else as the game has it.
local function side_of(kb: any): number
    local style = styles[kb.style]
    return kb.side or (if style == nil or kb.style == mine then side_now else style.side)
end

local function plate_keys(kb: any)
    kb.rows = {}
    for _, keys in ipairs({ "1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" }) do
        local row = {}
        for i = 1, #keys do
            local ch = string.sub(keys, i, i)
            table.insert(row, { id = ch, text = ch, u = 1, u0 = i - 1 })
        end
        table.insert(kb.rows, row)
    end
    table.insert(kb.rows[3], { id = "delete", text = "", u = 1, u0 = 9 })
    table.insert(kb.rows[4], { id = "space", text = tr("space"), u = 1.5, u0 = 7 })
    table.insert(kb.rows[4], { id = "done", text = tr("done"), u = 1.5, u0 = 8.5 })
    kb.type = function(self: any, text: string)
        for ch in string.gmatch(string.upper(text), ".") do
            if #self.value < self.max and string.match(ch, "[A-Z0-9 ]") then
                self.value ..= ch
            end
        end
        self.shift = false
    end

    -- Up from the top keys, or down from the bottom ones, is the row of plate styles.
    kb.on_styles = false
    local keys_update = kb.update
    kb.update = function(self: any, dt: number): boolean
        if switch_pressed(self) then
            switch_set(self)
        end
        if side_pressed(self) and sides then
            local is = side_of(self)
            self.side = if is == FRONT then BACK elseif is == BACK then BOTH else FRONT
            vise.events.emit("dmvi:pick", { i = self.style - 1, side = self.side })
        end
        if mount_pressed(self) then
            self.mount = not mount_of(self)
        end
        local pressed = UI.input.pressed
        local move = nil
        for _, a in ipairs({ "tab_left", "tab_right", "up", "down", "left", "right", "accept" }) do
            if pressed(a) then
                move = a
                break
            end
        end
        if move == nil or self.quiet > 0 or typing_now() then
            return keys_update(self, dt)
        end
        if move == "tab_left" or move == "tab_right" then
            pick_group(self, if move == "tab_left" then -1 else 1)
        elseif self.on_styles then
            if move == "left" or move == "right" then
                pick_style(self, if self.style < 1 then 1 else self.style + (if move == "left" then -1 else 1))
            else -- back to the keys, to the one below or above the picked style
                self.on_styles = false
                self.row = if move == "up" then #self.rows else 1
                self.col = math.min(self.col, #self.rows[self.row])
            end
        elseif style_count > 0 and ((move == "up" and self.row == 1) or (move == "down" and self.row == #self.rows)) then
            self.on_styles = true
        else
            return keys_update(self, dt)
        end
        self.t += dt
        return true
    end
end

-- The screen ----------------------------------------------------------------------
-- The plate and its letters are the game's own pictures, which the plugin finds and hands
-- to VISE. Until they are there, or when they can't be read, a plain plate stands in.
type Look = { i: number, plate: any, letters: any, ink: { number } }
local look: Look = { i = -2, plate = nil, letters = nil, ink = { 30, 30, 34, 1 } }
local font: any = nil -- the picture with DMVI's letters (Saira Extra Condensed)

local NIGHT = { 20, 20, 34, 0.98 }
local ORANGE = { 228, 87, 46, 1 }
local BLUE = { 56, 56, 80, 1 } -- a key
local INKY = { 27, 27, 43, 1 } -- the letter on the picked key
local GREY = { 169, 169, 189, 1 }
local BOX = { 90, 90, 98, 1 } -- behind a small plate
local EMPTY = { 112, 112, 122, 1 }
local PURE = { 255, 255, 255, 1 }
local PLAIN = { 241, 239, 233, 1 }

-- { left, top, width, height, from the pen, from the line, to the next }, by letter
type Glyphs = { cap: number, space: number, glyphs: { [string]: { number } } }
local FONT: { [number]: Glyphs } = {
    [64] = { cap = 44, space = 12.2, glyphs = {
        ["A"] = { 1, 7, 29, 46, -1, -45, 27.02 }, ["B"] = { 32, 7, 28, 46, -1, -45, 26.23 },
        ["C"] = { 62, 6, 23, 48, -1, -46, 20.67 }, ["D"] = { 87, 7, 29, 46, -1, -45, 26.62 },
        ["E"] = { 118, 7, 24, 46, -1, -45, 22.08 }, ["F"] = { 144, 7, 23, 46, -1, -45, 20.55 },
        ["G"] = { 169, 6, 28, 48, -1, -46, 26.11 }, ["H"] = { 199, 7, 30, 46, -1, -45, 27.91 },
        ["I"] = { 231, 7, 15, 46, -1, -45, 13.44 }, ["J"] = { 248, 7, 18, 46, -1, -45, 15.69 },
        ["K"] = { 268, 7, 28, 46, -1, -45, 26.23 }, ["L"] = { 298, 7, 22, 46, -1, -45, 19.91 },
        ["M"] = { 322, 7, 41, 46, -1, -45, 39.11 }, ["N"] = { 365, 7, 30, 46, -1, -45, 28.09 },
        ["O"] = { 397, 6, 29, 48, -1, -46, 27.08 }, ["P"] = { 428, 7, 28, 46, -1, -45, 25.66 },
        ["Q"] = { 458, 6, 30, 54, -1, -46, 27.08 }, ["R"] = { 490, 7, 29, 46, -1, -45, 26.81 },
        ["S"] = { 521, 6, 26, 48, -1, -46, 23.55 }, ["T"] = { 549, 7, 24, 46, -1, -45, 22.34 },
        ["U"] = { 575, 7, 29, 47, -1, -45, 27.27 }, ["V"] = { 606, 7, 28, 46, -1, -45, 25.86 },
        ["W"] = { 636, 7, 43, 46, -1, -45, 41.16 }, ["X"] = { 681, 7, 29, 46, -1, -45, 26.94 },
        ["Y"] = { 712, 7, 28, 46, -2, -45, 24.77 }, ["Z"] = { 742, 7, 25, 46, -1, -45, 23.17 },
        ["0"] = { 769, 6, 28, 48, -1, -46, 25.59 }, ["1"] = { 799, 7, 19, 46, -1, -45, 17.09 },
        ["2"] = { 820, 6, 26, 47, -1, -46, 24.19 }, ["3"] = { 848, 6, 25, 48, -1, -46, 23.17 },
        ["4"] = { 875, 7, 27, 46, -1, -45, 25.16 }, ["5"] = { 904, 7, 26, 47, -1, -45, 24.19 },
        ["6"] = { 932, 6, 27, 48, -1, -46, 25.09 }, ["7"] = { 961, 7, 25, 46, -1, -45, 22.53 },
        ["8"] = { 988, 6, 28, 48, -1, -46, 25.86 }, ["9"] = { 1, 76, 27, 48, -1, -46, 25.09 },
        ["/"] = { 30, 74, 21, 53, -1, -48, 18.56 }, ["."] = { 53, 113, 16, 10, -1, -9, 13.95 },
        [","] = { 71, 113, 16, 20, -1, -9, 13.95 }, ["'"] = { 89, 77, 14, 46, -1, -45, 12.03 },
        ["&"] = { 105, 76, 32, 48, -1, -46, 29.50 }, ["!"] = { 139, 77, 17, 46, -1, -45, 14.53 },
        ["?"] = { 158, 76, 23, 47, -1, -46, 21.44 }, ["("] = { 183, 74, 18, 59, -1, -48, 16.45 },
        [")"] = { 203, 74, 18, 59, -1, -48, 16.45 }, ["-"] = { 223, 99, 19, 24, -1, -23, 17.28 },
        [":"] = { 244, 88, 16, 35, -1, -34, 13.95 }, ["+"] = { 262, 94, 31, 29, -1, -28, 28.61 },
        ["#"] = { 295, 77, 33, 46, -1, -45, 31.17 }, ["Ä"] = { 330, 65, 29, 58, -1, -57, 27.01 },
        ["Ö"] = { 361, 65, 29, 59, -1, -57, 27.07 }, ["Ü"] = { 392, 65, 29, 59, -1, -57, 27.26 },
    } },
    [32] = { cap = 23, space = 6.1, glyphs = {
        ["A"] = { 1, 143, 16, 25, -1, -24, 13.50 }, ["B"] = { 19, 143, 15, 25, -1, -24, 13.12 },
        ["C"] = { 36, 143, 12, 25, -1, -24, 10.34 }, ["D"] = { 50, 143, 15, 25, -1, -24, 13.31 },
        ["E"] = { 67, 143, 13, 25, -1, -24, 11.05 }, ["F"] = { 82, 143, 12, 25, -1, -24, 10.27 },
        ["G"] = { 96, 143, 15, 25, -1, -24, 13.06 }, ["H"] = { 113, 143, 16, 25, -1, -24, 13.95 },
        ["I"] = { 131, 143, 9, 25, -1, -24, 6.72 }, ["J"] = { 142, 143, 10, 25, -1, -24, 7.84 },
        ["K"] = { 154, 143, 15, 25, -1, -24, 13.12 }, ["L"] = { 171, 143, 12, 25, -1, -24, 9.95 },
        ["M"] = { 185, 143, 22, 25, -1, -24, 19.55 }, ["N"] = { 209, 143, 16, 25, -1, -24, 14.05 },
        ["O"] = { 227, 143, 16, 25, -1, -24, 13.53 }, ["P"] = { 245, 143, 15, 25, -1, -24, 12.83 },
        ["Q"] = { 262, 143, 16, 29, -1, -24, 13.53 }, ["R"] = { 280, 143, 15, 25, -1, -24, 13.41 },
        ["S"] = { 297, 143, 14, 25, -1, -24, 11.78 }, ["T"] = { 313, 143, 13, 25, -1, -24, 11.17 },
        ["U"] = { 328, 143, 16, 25, -1, -24, 13.62 }, ["V"] = { 346, 143, 15, 25, -1, -24, 12.92 },
        ["W"] = { 363, 143, 23, 25, -1, -24, 20.58 }, ["X"] = { 388, 143, 16, 25, -1, -24, 13.47 },
        ["Y"] = { 406, 143, 16, 25, -2, -24, 12.39 }, ["Z"] = { 424, 143, 14, 25, -1, -24, 11.58 },
        ["0"] = { 440, 143, 15, 25, -1, -24, 12.80 }, ["1"] = { 457, 143, 11, 25, -1, -24, 8.55 },
        ["2"] = { 470, 143, 14, 25, -1, -24, 12.09 }, ["3"] = { 486, 143, 14, 25, -1, -24, 11.58 },
        ["4"] = { 502, 143, 15, 25, -1, -24, 12.58 }, ["5"] = { 519, 143, 14, 25, -1, -24, 12.09 },
        ["6"] = { 535, 143, 15, 25, -1, -24, 12.55 }, ["7"] = { 552, 143, 13, 25, -1, -24, 11.27 },
        ["8"] = { 567, 143, 15, 25, -1, -24, 12.92 }, ["9"] = { 584, 143, 15, 25, -1, -24, 12.55 },
        ["/"] = { 601, 142, 11, 28, -1, -25, 9.28 }, ["."] = { 614, 162, 9, 6, -1, -5, 6.97 },
        [","] = { 625, 162, 9, 11, -1, -5, 6.97 }, ["'"] = { 636, 143, 8, 25, -1, -24, 6.02 },
        ["&"] = { 646, 143, 17, 25, -1, -24, 14.75 }, ["!"] = { 665, 143, 9, 25, -1, -24, 7.27 },
        ["?"] = { 676, 143, 13, 25, -1, -24, 10.72 }, ["("] = { 691, 142, 10, 31, -1, -25, 8.22 },
        [")"] = { 703, 142, 10, 31, -1, -25, 8.22 }, ["-"] = { 715, 154, 11, 14, -1, -13, 8.64 },
        [":"] = { 728, 149, 9, 19, -1, -18, 6.97 }, ["+"] = { 739, 152, 16, 16, -1, -15, 14.30 },
        ["#"] = { 757, 143, 18, 25, -1, -24, 15.58 }, ["Ä"] = { 777, 136, 16, 32, -1, -31, 13.50 },
        ["Ö"] = { 795, 136, 16, 32, -1, -31, 13.54 }, ["Ü"] = { 813, 136, 16, 32, -1, -31, 13.63 },
    } },
}
local LETTER = "[%z\1-\127\194-\244][\128-\191]*" -- one in UTF-8, where Ä is two bytes
-- Text with its capitals `cap` high from `top` down. Gives how wide it is.
local function words(text: string, x: number, top: number, cap: number, color: any, align: string?, measure: boolean?, apart: number?): number
    local D = UI.draw
    if font == nil then
        local size = D.cap_size(cap, "condensed")
        if not measure then
            D.text(text, x, top, { size = size, face = "condensed", color = color, align = align, capline = true })
        end
        return D.measure(text, size, "condensed")
    end
    local gap = apart or 0
    local set = FONT[if cap * (D.state.screen_h or 1080) / D.height() > 25 then 64 else 32]
    local k = cap / set.cap
    local wide = 0
    for ch in string.gmatch(text, LETTER) do
        local g = set.glyphs[ch]
        wide += (if g ~= nil then g[7] else set.space) * k + gap
    end
    if measure then
        return wide
    end
    local pen = if align == "center" then x - wide / 2 elseif align == "right" then x - wide else x
    for ch in string.gmatch(text, LETTER) do
        local g = set.glyphs[ch]
        if g ~= nil then
            D.image(font, pen + g[5] * k, top + cap + g[6] * k, g[3] * k, g[4] * k, color,
                { g[1] / 1024, g[2] / 256, (g[1] + g[3]) / 1024, (g[2] + g[4]) / 256 })
        end
        pen += (if g ~= nil then g[7] else set.space) * k + gap
    end
    return wide
end
-- The arrows in the same picture.
local SIGNS_AT = { delete = { 8, 190, 60, 44 }, left = { 80, 190, 36, 60 }, right = { 128, 190, 36, 60 } }
local function arrow(name: string, cx: number, cy: number, h: number, color: any)
    local a = SIGNS_AT[name]
    if font == nil then
        UI.draw.shape(if name == "right" then "chevron_right" else "chevron_left", cx - h / 2, cy - h / 2, h, h, color)
        return
    end
    local w = h * a[3] / a[4]
    UI.draw.image(font, cx - w / 2, cy - h / 2, w, h, color, { a[1] / 1024, a[2] / 256, (a[1] + a[3]) / 1024, (a[2] + a[4]) / 256 })
end

-- The key or button in front of an option. L3 and R3 mean pressing a thumbstick in, which
-- not everyone knows, so they are drawn as one. The picture is made further down.
local stick_picture: ((number) -> any)? = nil
local STICK = 44 -- its size on the screen
local function draw_key(key: string, x: number, y: number, stick: boolean?)
    local D = UI.draw
    if stick and shown ~= "keyboard" and stick_picture ~= nil then
        local scale = (D.state.screen_h or 1080) / D.height()
        local px = math.clamp(math.floor(STICK * scale + 0.5), 8, 256)
        local picture = stick_picture(px)
        if picture then
            -- on whole pixels, so it stays sharp
            local left = math.floor((x + 21 - STICK / 2) * scale + 0.5) / scale
            local top = math.floor((y - 13.5) * scale + 0.5) / scale
            D.image(picture, left, top, px / scale, px / scale, PURE)
            words(key, left + STICK / 2, top + 14.75, 10.5, INKY, "center")
            return
        end
    end
    D.round_rect(x, y - 5, 42, 30, 9, PURE)
    words(key, x + 21, y + 3, 14, INKY, "center")
end

-- Where the plate's 8 letter boxes are, as shares of the plate, measured on the game's
-- Leonida Classic White.
local BOXES = { width = 0.8635, height = 0.43, middle = 0.5 }
-- Where their middle is on the plates that have them lower.
local LOWER: { [string]: { middle: number, height: number } } = {
    ["Gloriana Classic Red"] = { middle = 0.624, height = 0.474 }, -- measured in the game
}
local CODES = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"
local PRESS = 0.14 -- seconds a letter takes to be pressed into the plate

local function draw_letters(text: string, x: number, y: number, w: number, h: number, ages: { number }, ink: { number }, boxes: any)
    local D = UI.draw
    local bw, bh = w * BOXES.width / 8, h * boxes.height
    local left, top = x + (w - bw * #text) / 2, y + h * boxes.middle - bh / 2
    local dark = { ink[1] * 0.45, ink[2] * 0.45, ink[3] * 0.45, 0.55 }
    local bright = { 255, 255, 255, 0.45 }
    local off = math.max(1, h / 215)
    for i = 1, #text do
        local at = string.find(CODES, string.sub(text, i, i), 1, true)
        if at ~= nil then
            local col, row = (at - 1) % 16, (at - 1) // 16
            local uv = { col / 16, row / 3, (col + 1) / 16, (row + 1) / 3 }
            local t = math.clamp((ages[i] or 1) / PRESS, 0, 1)
            local grow = 1 + 0.35 * (1 - t) * (1 - t)
            local lw, lh = bw * grow, bh * grow
            local lx, ly = left + (i - 0.5) * bw - lw / 2, top + (bh - lh) / 2
            if t >= 1 then -- pressed in: an edge in the light, one in the shade
                D.image(look.letters, lx - off, ly - off, lw, lh, bright, uv)
                D.image(look.letters, lx + off, ly + off, lw, lh, dark, uv)
            end
            D.image(look.letters, lx, ly, lw, lh, { ink[1], ink[2], ink[3], 0.35 + 0.65 * t }, uv)
        end
    end
    return left + bw * #text, top, bh
end

local function draw_small(i: number, x: number, y: number, w: number, h: number): boolean
    local s = small[i]
    if s == nil then
        return false
    end
    local col, row = s.cell % 8, s.cell // 8
    -- half a point in, so the plate beside it doesn't show at the edges
    UI.draw.image(s.picture, x, y, w, h, PURE,
        { (col + 0.002) / 8, (row + 0.004) / 8, (col + 0.998) / 8, (row + 0.996) / 8 })
    return true
end

local inks: { [number]: { number } } = {} -- the letters' colour, by style
local function draw_plate(style: number, text: string, x: number, y: number, w: number, h: number, ages: { number }, caret: boolean)
    local D = UI.draw
    local mine = look.i == style
    if mine and look.plate ~= nil then
        D.image(look.plate, x, y, w, h)
    elseif not draw_small(style, x, y, w, h) then
        D.round_rect(x, y, w, h, 34, PLAIN)
    end
    local ink = inks[style] or { 30, 30, 34, 1 }
    local cx, cy, ch
    local named = styles[style]
    local boxes = named ~= nil and LOWER[named.name] or BOXES
    if named ~= nil and named.blank then
        return
    elseif look.letters ~= nil then
        cx, cy, ch = draw_letters(text, x, y, w, h, ages, ink, boxes)
    else
        local wide = words(text, x + w / 2, y + h * (boxes.middle - 0.18), h * 0.36, ink, "center")
        cx, cy, ch = x + w / 2 + wide / 2 + 6, y + h * (boxes.middle - boxes.height / 2), h * boxes.height
    end
    if caret then
        D.rect(cx + 2, cy + ch * 0.06, 5, ch * 0.88, ORANGE)
    end
end

local PLATE = { x = 530, y = 70, w = 860, h = 430 }
local ROW = { x = 410, y = 526, w = 1100, h = 115, n = 6, gap = 12 }
local KEYS = { y = 663, w = 103.7, h = 58, gap = 7 }

-- What each button does, bottom right as the game has it, but in DMVI's letters. The plugin
-- hides the game's own hints there. If it can't, ours are under the keys instead, because the
-- game's are drawn after everything a script can draw.
local CORNER = { left = 60, right = 1860, middle = 1024 }
local UNDER_KEYS = { left = 410, right = 1510, middle = 956 }
local hints_at = CORNER
local function button(name: string, key: string, x: number, cy: number): number
    local D = UI.draw
    if shown ~= "keyboard" then
        D.icon(name, x - 36, cy - 18, 36, 36)
        return 36
    end
    local w = words(key, 0, 0, 14, INKY, nil, true) + 18
    D.round_rect(x - w, cy - 15, w, 30, 6, PURE)
    words(key, x - w / 2, cy - 7, 14, INKY, "center")
    return w
end
local function draw_hints(style: number)
    local x = hints_at.right
    local list = { { tr("back"), "btn_b", "ESC" }, { if style >= 1 and style ~= mine and not (styles[style] ~= nil and styles[style].extra) then tr("buy") else tr("save"), "btn_y", "ENTER" }, { tr("type"), "btn_a", "" } }
    if buying ~= nil then
        list = { { tr("cancel"), "btn_b", "ESC" } }
    end
    for _, h in ipairs(list) do
        if shown == "keyboard" and h[3] == "" then
            continue
        end
        x -= button(h[2], h[3], x, hints_at.middle) + 9
        x -= words(h[1], x, hints_at.middle - 10, 20.6, PURE, "right") + 30
    end
end
-- The shoulder buttons go from category to category.
local function draw_category_hint()
    if shown ~= "keyboard" and style_count > 0 then
        local D = UI.draw
        local x = hints_at.left
        for _, name in ipairs(if sony then { "L1", "R1" } else { "LB", "RB" }) do
            D.round_rect(x, hints_at.middle - 15, 42, 30, 9, PURE)
            words(name, x + 21, hints_at.middle - 7, 14, INKY, "center")
            x += 50
        end
        words(tr("category"), x + 1, hints_at.middle - 10, 20.6, PURE)
    end
end

-- How far into the row you are. The bar has a part for each category; yours is lighter.
local function draw_progress(i: number, lo: number, hi: number)
    local D = UI.draw
    local count = hi - lo + 1
    if count < 1 then
        return
    end
    local each, y, from = ROW.w / count, ROW.y + ROW.h + 8, lo
    while from <= hi do
        local to = from
        while to < hi and styles[to + 1].group == styles[from].group do
            to += 1
        end
        local gap = if to < hi then 4 else 0
        D.rect(ROW.x + (from - lo) * each, y, (to - from + 1) * each - gap, 6, if i >= from and i <= to then EMPTY else BLUE)
        from = to + 1
    end
    if i >= lo and i <= hi then
        D.rect(ROW.x + (i - lo) * each, y, each - 4, 6, ORANGE)
    end
end
-- Which set the row shows, over the name of the style, and the button for the other one.
local function draw_sets(self: any)
    if not has_extras() then
        return
    end
    local D = UI.draw
    local x, y = 60, 480
    local key = if shown == "keyboard" then "TAB" elseif sony then "L3" else "LS"
    draw_key(key, x, y, true)
    x += 60
    for _, extra in ipairs({ false, true }) do
        local lo, hi = set_ends(extra)
        local on = in_extras(self) == extra
        local count = tostring(hi - lo + 1)
        local w = words(tr(if extra then "extra" else "shop"), x, y, 20.6, if on then PURE else GREY) + 8
        -- how many there are, in a badge, so it doesn't read as part of the name
        local badge = words(count, 0, 0, 13, PURE, nil, true) + 14
        D.round_rect(x + w, y - 1, badge, 23, 7, if on then ORANGE else BOX)
        words(count, x + w + badge / 2, y + 4, 13, PURE, "center")
        w += badge
        if on then
            D.rect(x, y + 30, w, 4, ORANGE)
        end
        x += w + 30
    end
end

-- The settings on the right mirror the sets on the left: the button at the edge of the
-- screen, the title and the choices lined up beside it.
type Choice = { text: string, on: boolean }
local function draw_setting(y: number, key: string, stick: boolean, title: string, choices: { Choice })
    local right = 1800
    draw_key(key, right + 18, y, stick)
    words(title, right, y, 20.6, GREY, "right")
    y += 46
    local x = right + 26
    for _, c in ipairs(choices) do
        x -= words(c.text, 0, 0, 20.6, GREY, nil, true) + 26
    end
    for _, c in ipairs(choices) do
        local w = words(c.text, x, y, 20.6, if c.on then PURE else GREY)
        if c.on then
            UI.draw.rect(x, y + 30, w, 4, ORANGE)
        end
        x += w + 26
    end
end

-- Where the plate goes. Level with the sets on the left.
local function draw_sides(self: any)
    if not sides then
        return
    end
    local side = side_of(self)
    draw_setting(480, if shown == "keyboard" then tr("ctrl") elseif sony then "R3" else "RS", true, tr("placement"),
        { { text = tr("front"), on = side == FRONT }, { text = tr("rear"), on = side == BACK }, { text = tr("both"), on = side == BOTH } })
end

-- And the frame around it, at both ends alike. As far under the row's arrow as the
-- placement is over it, or in the placement's place.
local function draw_mount(self: any)
    local on = mount_of(self)
    draw_setting(if sides then 612 else 480, if shown == "keyboard" then "F2" elseif sony then "R2" else "RT", false, tr("mount"),
        { { text = tr("on"), on = on }, { text = tr("off"), on = not on } })
end

local function draw_styles(self: any)
    local D = UI.draw
    local box = (ROW.w - (ROW.n - 1) * ROW.gap) / ROW.n
    -- the picked style stays in sight, with a neighbour on each side if there is one
    local i = self.style
    local lo, hi = set_ends(in_extras(self))
    if i >= 1 then
        local first = self.first or i - 3
        first = math.max(math.min(first, i - 1), i - ROW.n + 2)
        self.first = math.clamp(first, lo, math.max(hi - ROW.n + 1, lo))
    end
    local first = self.first or lo
    for n = 0, ROW.n - 1 do
        local s = first + n
        local x = ROW.x + n * (box + ROW.gap)
        if style_count > 0 and s > hi then
            break
        end
        D.rect(x, ROW.y, box, ROW.h, BOX)
        if s <= style_count and not draw_small(s, x + 12, ROW.y + 20, box - 24, (box - 24) / 2) then
            D.rect(x + 12, ROW.y + 20, box - 24, (box - 24) / 2, EMPTY)
        end
        if s == i then
            D.frame(x, ROW.y, box, ROW.h, 4, if self.on_styles then ORANGE else PURE)
        end
    end
    if style_count == 0 then
        return
    end
    local color = if self.on_styles then ORANGE elseif buying ~= nil then BOX else PURE
    -- an arrow only where there is more
    if i ~= lo then
        arrow("left", ROW.x - 28, ROW.y + ROW.h / 2, 32, color)
    end
    if i < hi then
        arrow("right", ROW.x + ROW.w + 28, ROW.y + ROW.h / 2, 32, color)
    end
    draw_progress(i, lo, hi)
    draw_sets(self)
    draw_sides(self)
    draw_mount(self)
    -- its name, set like the title at the top
    local style = styles[i]
    if style ~= nil then
        local group_first, count = i, 0
        while group_first > 1 and styles[group_first - 1].group == style.group do
            group_first -= 1
        end
        while styles[group_first + count] ~= nil and styles[group_first + count].group == style.group do
            count += 1
        end
        local w = words(string.gsub(style.group, "^%a+", tr) .. " /", 60, 550, 20.6, GREY)
        words(" " .. tr("count", i - group_first + 1, count), 60 + w, 550, 20.6, GREY)
        local name = string.upper(style.name)
        local wide = words(name, 0, 0, 26, PURE, nil, true)
        words(name, 60, 584, 26 * math.min(1, 290 / wide), PURE)
        local notes = {}
        if style.extra then
            table.insert(notes, tr("free"))
        end
        if style.blank then
            table.insert(notes, tr("no_text"))
        end
        if small[i] == nil and (look.i ~= i or look.plate == nil) then
            table.insert(notes, tr("no_picture"))
        end
        for n, note in ipairs(notes) do
            words(note, 60, 622 + (n - 1) * 22, 14, GREY)
        end
    end
end

local function draw_screen(self: any)
    local D = UI.draw
    -- letters that are new since the last frame
    local text = self.value
    local passed = self.t - (self.drawn_t or self.t)
    self.drawn_t = self.t
    local ages = self.ages or {}
    for i = 1, #text do
        local same = self.drawn == nil or string.sub(self.drawn, i, i) == string.sub(text, i, i)
        ages[i] = if same then (ages[i] or 1) + passed else 0
    end
    self.ages, self.drawn = ages, text

    local W, H = UI.width(), UI.height()
    D.rect(0, 0, W, H, NIGHT)
    D.rect(0, 0, W, 5, ORANGE)
    words("DMVI /", 60, 48, 20.6, GREY, nil, false, 1)
    words(tr("title"), 60, 91, 40, PURE, nil, false, 0.5)

    D.shadow(PLATE.x + 6, PLATE.y + 20, PLATE.w - 12, PLATE.h - 12, 26, { 0, 0, 0, 0.6 })
    draw_plate(self.style, text, PLATE.x, PLATE.y, PLATE.w, PLATE.h, ages, #text < self.max and self.t % 1 < 0.6)
    draw_styles(self)

    for r, row in ipairs(self.rows) do
        local y = KEYS.y + (r - 1) * (KEYS.h + KEYS.gap)
        for c, k in ipairs(row) do
            local sel = r == self.row and c == self.col and not self.on_styles
            local x, w = ROW.x + k.u0 * (KEYS.w + KEYS.gap), k.u * KEYS.w + (k.u - 1) * KEYS.gap
            D.rect(x, y, w, KEYS.h, if sel then PURE else BLUE)
            if k.id == "delete" then
                arrow("delete", x + w / 2, y + KEYS.h / 2, 17, if sel then INKY else PURE)
            else
                words(k.text, x + w / 2, y + 18.7, 20.6, if sel then INKY else PURE, "center")
            end
        end
    end
    if buying == nil then
        draw_category_hint()
        draw_hints(self.style)
    elseif buying.sure and buying.t > 0.3 then -- mostly it is done before that
        words(tr("buying"), W / 2, KEYS.y + 74, 40, PURE, "center", false, 0.5)
        words(tr("price"), W / 2, KEYS.y + 134, 20.6, GREY, "center")
        local at = (buying.t * 0.8) % 1 -- on its way, however long that takes
        D.rect(ROW.x, KEYS.y + 192, ROW.w, 5, BLUE)
        local a, b = math.max(at * 1.25 - 0.25, 0), math.min(at * 1.25, 1)
        D.rect(ROW.x + ROW.w * a, KEYS.y + 192, ROW.w * (b - a), 5, ORANGE)
        draw_hints(self.style)
    end
end

local function picture(key: any, name: string): any
    return if type(key) == "string" and string.match(key, "[1-9A-Fa-f]", 3) then { key = key, name = name } else nil
end
-- The big plate. The plugin counts styles from 0 and calls one that isn't listed -1.
vise.events.on("dmvi:look", function(p: any)
    if type(p) ~= "table" then
        return
    end
    local i = (tonumber(p.i) or -1) + 1
    look = {
        i = i,
        plate = picture(p.plate, tostring(p.pn)),
        letters = picture(p.letters, tostring(p.ln)) or look.letters,
        ink = { tonumber(p.r) or 30, tonumber(p.g) or 30, tonumber(p.b) or 34, 1 },
    }
    inks[i] = look.ink
end)
vise.events.on("dmvi:font", function(p: any)
    font = if type(p) == "table" then picture(p.key, "dmvi_font") else nil
end)
vise.events.on("dmvi:styles", function(p: any)
    styles, small, inks = {}, {}, {}
    -- The plugin is about to hand its pictures over again under the same names. One that is
    -- still drawn then can crash the game, so none of them is, from now on.
    look, font = { i = -2, plate = nil, letters = nil, ink = { 30, 30, 34, 1 } }, nil
    style_count = if type(p) == "table" then tonumber(p.n) or 0 else 0
end)
vise.events.on("dmvi:style", function(p: any)
    if type(p) == "table" and tonumber(p.i) == #styles then
        table.insert(styles, { name = tostring(p.name), group = tostring(p.group), extra = p.extra == 1, blank = p.blank == 1, side = tonumber(p.side) or BACK })
    end
end)
vise.events.on("dmvi:small", function(p: any)
    if type(p) ~= "table" then
        return
    end
    local n = tonumber(p.n) or 1
    local sheet = picture(p.key, "dmvi_small" .. n)
    if sheet == nil then
        return
    end
    local cell = 0
    for i in string.gmatch(tostring(p.styles), "%d+") do
        small[(tonumber(i) :: number) + 1] = { picture = sheet, cell = cell }
        cell += 1
    end
end)
-- How many plates it knows the look of. It learns one when you rest on it in the shop.
local learned: { n: number, all: number, here: boolean, began: boolean } = { n = 0, all = 0, here = false, began = false }
vise.events.on("dmvi:known", function(p: any)
    if type(p) ~= "table" then
        return
    end
    learned.n, learned.all, learned.here = tonumber(p.n) or 0, tonumber(p.all) or 0, tonumber(p.here) == 1
    learned.began = learned.began or learned.n < learned.all
end)
-- The style on the car, once it is known while the screen is open already.
vise.events.on("dmvi:on", function(p: any)
    if keyboard ~= nil and keyboard.style < 1 and type(p) == "table" then
        keyboard.style = (tonumber(p.i) or -1) + 1
    end
end)

local function open_keyboard(value: string, style: number)
    pad_buttons = 0
    set_controls()
    keyboard = UI.keyboard({
        title = "License Plate",
        value = value,
        max = MAX_LEN,
        on_done = function(typed: string)
            local text = clean(typed)
            if text == "" then
                say(tr("empty"))
                return
            end
            local kb = keyboard
            buying = { text = text, style = if kb ~= nil then kb.style else 0, t = 0, sure = false, first = if kb ~= nil then kb.first else nil, down = true,
                side = if kb ~= nil then side_of(kb) else nil, mount = if kb ~= nil then mount_of(kb) else nil }
            vise.events.emit("dmvi:done", { text = text, i = if kb ~= nil then kb.style - 1 else -1,
                side = if kb ~= nil and sides and kb.side ~= nil then kb.side else -1,
                mount = if kb == nil or kb.mount == nil then -1 elseif kb.mount then 1 else 0 })
        end,
    })
    plate_keys(keyboard)
    keyboard.style = style
    keyboard.draw = draw_screen
    keyboard:open()
end

-- One button at a time. VISE knows the controller in use; it answers "none" until it
-- has looked, and "generic" also for a keyboard that a tool turns into a controller, so
-- what is really plugged in decides those.
local function pick_button()
    local pick = BUTTONS
    local kind: any = "none"
    if pick ~= "playstation" and pick ~= "xbox" and pick ~= "keyboard" then
        local ok, k = pcall(function()
            return vise.input.pad_type()
        end)
        kind = if ok then k else "none"
        if kind == "dualsense" or kind == "dualshock" or plugged == "playstation" then
            pick = "playstation"
        elseif plugged == "other" or kind == "nintendo" then
            pick = "xbox"
        else
            pick = "keyboard"
        end
    end
    sony = pick == "playstation"
    if pick ~= shown then
        shown = pick
        vise.log("dmvi: showing the " .. pick .. " button (VISE: " .. tostring(kind) .. ", plugged in: " .. plugged .. ")")
    end
end

vise.events.on("dmvi:page", function(p: any)
    page_open = type(p) == "table" and p.open == true
    pick_language()
    pair = if type(p) == "table" then tonumber(p.pair) or 0 else 0
    if type(p) == "table" and type(p.pad) == "string" then
        plugged = p.pad
    end
end)

vise.events.on("dmvi:open", function(p: any)
    if type(p) ~= "table" then
        return
    end
    pick_language()
    if pair ~= PAIR then
        vise.log("dmvi: dmvi.asi and dmvi.luau are from different versions (" .. pair .. " and " .. PAIR .. ")")
        say(tr(if pair < PAIR then "old_asi" else "old_luau"), 8)
    elseif p.stolen == true then
        say(tr("stolen"))
    elseif not UI.busy() and buying == nil then
        want_open = clean(tostring(p.text or ""))
        hints_at = CORNER
        want_style = (tonumber(p.i) or -1) + 1
        sides, side_now = p.sides == true, tonumber(p.side) or BACK
        mount_now = tonumber(p.mount) == 1
    end
end)

vise.events.on("dmvi:corner", function(p: any)
    hints_at = if type(p) == "table" and p.free == false then UNDER_KEYS else CORNER
end)

vise.events.on("dmvi:let", function(p: any)
    let_through = type(p) == "table" and p.on == true
end)
vise.events.on("dmvi:pad", function(p: any)
    pad_buttons = if type(p) == "table" and type(p.buttons) == "number" then p.buttons else 0
end)

-- The plate that is the player's own.
vise.events.on("dmvi:mine", function(p: any)
    mine = if type(p) == "table" then (tonumber(p.i) or -1) + 1 else 0
end)
-- The plugin is buying the style: it presses the shop's own buttons behind this screen.
vise.events.on("dmvi:buying", function(_: any)
    if buying ~= nil then
        buying.sure, buying.t = true, 0
    end
end)
local WHY: { [string]: string } = {
    ["cancelled"] = "cancelled", ["not found"] = "not_found", ["not sold"] = "not_sold",
    ["not fitted"] = "not_fitted", ["no controller"] = "no_controller",
}
vise.events.on("dmvi:result", function(p: any)
    if type(p) ~= "table" then
        return
    end
    local bought = buying
    buying = nil
    if p.ok ~= true then
        say(tr(WHY[tostring(p.why)] or "refused"), 6)
    elseif p.bought == true then
        local name = if bought ~= nil and styles[bought.style] ~= nil then styles[bought.style].name else tr("plate")
        local paid = tonumber(p.paid) or 0
        if p.mount ~= nil then -- your own plate, with another mount
            name = tr(if tonumber(p.mount) == 1 then "mount_on" else "mount_off")
        end
        say((if paid > 0 then tr("bought", name, paid) elseif p.mount ~= nil then name else tr("on_car", name)) .. ". " .. tr("set_to", tostring(p.text)), 5)
    elseif p.fitted == true then
        local style = if bought ~= nil then styles[bought.style] else nil
        say(tr("on_car", if style ~= nil then style.name else tr("plate")) .. ". " ..
            (if style ~= nil and style.blank then tr("blank") else tr("set_to", tostring(p.text))), 5)
    else
        say(tr("set_to", tostring(p.text)))
    end
end)
UI.hud(function(dt: number)
    if buying ~= nil then
        buying.t += dt
        draw_screen({ value = buying.text, max = #buying.text, style = buying.style, t = 1, rows = {}, row = 0, col = 0, on_styles = false,
            first = buying.first, side = buying.side, mount = buying.mount })
    end
end)

-- Button pictures ------------------------------------------------------------------
-- The kit only has Xbox letters. On a PlayStation pad its round buttons are drawn
-- here instead, in this script's own copy of the kit.
local Draw = UI.draw
local INK = { 28, 28, 33, 1 }
local WHITE = { 249, 249, 249, 1 }
local kit_icon = Draw.icon

-- Each picture is made at the size it has on the screen, with smooth edges. How far a
-- point is from the middle of the sign's outline, in button heights from the middle:
local function segment(px: number, py: number, ax: number, ay: number, bx: number, by: number): number
    local dx, dy = bx - ax, by - ay
    local t = math.clamp(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy), 0, 1)
    return math.sqrt((px - ax - dx * t) ^ 2 + (py - ay - dy * t) ^ 2)
end
local STROKE = 0.076
local SIGNS: { [string]: (number, number, number) -> number } = {
    btn_y = function(x, y, _) -- triangle, all sides equal
        local r = 0.262
        local w, low = r * 0.8660254, r / 2
        y -= 0.03
        return math.min(segment(x, y, 0, -r, w, low), segment(x, y, w, low, -w, low), segment(x, y, -w, low, 0, -r))
    end,
    btn_b = function(x, y, _) -- circle
        return math.abs(math.sqrt(x * x + y * y) - 0.208)
    end,
    btn_a = function(x, y, _) -- cross
        local s = 0.178
        return math.min(segment(x, y, -s, -s, s, s), segment(x, y, -s, s, s, -s))
    end,
    btn_x = function(x, y, px) -- square
        local line = math.max(1, math.floor(STROKE * px + 0.5)) / px -- whole pixels: straight sides stay sharp
        local s = math.floor(0.218 * px + 0.5) / px - line / 2
        return math.min(segment(x, y, -s, -s, s, -s), segment(x, y, s, -s, s, s),
            segment(x, y, s, s, -s, s), segment(x, y, -s, s, -s, -s)) + (STROKE - line) / 2
    end,
}

-- A thumbstick from the side, with an arrow pressing it in. How far a point is outside each
-- part, in a picture 44 wide and high, x from the middle.
local STICK_PARTS: { { any } } = {
    { GREY, function(x, y) -- the stem
        return math.max(x - 6 - (y - 27.5) * 2 / 9, y - 37, 27 - y)
    end },
    { ORANGE, function(x, y) -- the arrow
        return math.max(0.5 - y, (8 * x + 7 * (y - 8.5)) / 10.63)
    end },
    { PURE, function(x, y) -- the cap
        local a, b = x - 12, math.abs(y - 20) - 2.5
        return math.sqrt(math.max(a, 0) ^ 2 + math.max(b, 0) ^ 2) + math.min(math.max(a, b), 0) - 5
    end },
    { PURE, function(x, y) -- the dome it stands in
        local v = y - 43.5
        local k = math.sqrt((x / 20) ^ 2 + (v / 11) ^ 2)
        return math.max(v, k * (k - 1) / math.max(math.sqrt((x / 400) ^ 2 + (v / 121) ^ 2), 0.001))
    end },
}
local function paint_stick(out: buffer, px: number, from: number, to: number)
    local k = STICK / px
    for j = from, to do
        for i = 0, px - 1 do
            local x, y = math.abs((i + 0.5) * k - STICK / 2), (j + 0.5) * k
            local r, g, b, a = 255, 255, 255, 0
            for _, part in ipairs(STICK_PARTS) do
                local on = math.clamp(0.5 - part[2](x, y) / k, 0, 1)
                if on > 0 then
                    local c, sum = part[1], on + a * (1 - on)
                    local t = on / sum
                    r, g, b, a = r + (c[1] - r) * t, g + (c[2] - g) * t, b + (c[3] - b) * t, sum
                end
            end
            local at = (j * px + i) * 4
            buffer.writeu8(out, at, math.floor(r + 0.5))
            buffer.writeu8(out, at + 1, math.floor(g + 0.5))
            buffer.writeu8(out, at + 2, math.floor(b + 0.5))
            buffer.writeu8(out, at + 3, math.floor(a * 255 + 0.5))
        end
    end
end

-- VISE stops a script that does too much in one tick, so a picture is made a few rows at
-- a time, over several ticks.
local PIXELS_PER_TICK = 400
type Job = { id: string, name: string, px: number, out: buffer, row: number }
local jobs: { Job } = {}
local function paint_rows(job: Job, rows: number)
    local px, out = job.px, job.out
    if job.name == "stick" then
        rows = math.max(1, rows // 2) -- more work for each point
        paint_stick(out, px, job.row, math.min(job.row + rows, px) - 1)
        job.row += rows
        return
    end
    local far = SIGNS[job.name]
    for j = job.row, math.min(job.row + rows, px) - 1 do
        for i = 0, px - 1 do
            local x, y = (i + 0.5) / px - 0.5, (j + 0.5) / px - 0.5
            local d = math.sqrt(x * x + y * y)
            local disc = math.clamp((0.5 - d) * px, 0, 1) -- the dark ring's outer edge
            local white = math.clamp((0.5 - 1 / 15 - d) * px + 0.5, 0, 1)
            local mark = math.clamp((STROKE / 2 - far(x, y, px)) * px + 0.5, 0, 1)
            local k = white * (1 - mark)
            local at = (j * px + i) * 4
            for c = 1, 3 do
                buffer.writeu8(out, at + c - 1, math.floor(INK[c] + (WHITE[c] - INK[c]) * k + 0.5))
            end
            buffer.writeu8(out, at + 3, math.floor(disc * 255 + 0.5))
        end
    end
    job.row += rows
end

local signs: { [string]: any } = {} -- by name and size
local signs_from: any = nil -- the game's picture store they are in
local clock = 0 -- seconds, counted in the tick: scripts have no os.clock
local sign_retry = 0 -- when VISE couldn't take one, the time to ask again
local sign_told = false
local function sign_picture(name: string, px: number): any
    local id = "dmvi_" .. name .. "_" .. px
    if signs[id] == nil then
        signs[id] = false -- on its way
        table.insert(jobs, { id = id, name = name, px = px, out = buffer.create(px * px * 4), row = 0 })
    end
    return signs[id]
end
stick_picture = function(px: number): any
    return sign_picture("stick", px)
end

-- Each tick: a few rows of the next picture, or handing it to the game.
local function make_signs()
    local gameui = (vise :: any).gameui
    if type(gameui) ~= "table" or type(gameui.picture_rgba) ~= "function" then
        return
    end
    if type(gameui.generation) == "function" then
        local ok, generation = pcall(gameui.generation)
        if ok and generation ~= signs_from then
            signs_from = generation
            table.clear(signs)
            table.clear(jobs)
        end
    end
    local job = jobs[1]
    if job == nil then
        return
    elseif job.row < job.px then
        paint_rows(job, math.max(1, PIXELS_PER_TICK // job.px))
    elseif clock >= sign_retry then
        local ok, key, why = pcall(gameui.picture_rgba, job.id, job.px, job.px, job.out)
        if ok and type(key) == "string" then
            signs[job.id] = { key = key, name = job.id }
            table.remove(jobs, 1)
        else
            sign_retry = clock + 1
            if not sign_told then
                sign_told = true
                vise.log("dmvi: button picture not made yet: " .. tostring(if ok then why else key))
            end
        end
    end
end

-- For when the picture can't be made: the same signs from the kit's own shapes.
local function plain_sign(name: string, cx: number, cy: number, h: number)
    local s, w = h * 0.2, math.max(2, h * 0.085)
    if name == "btn_y" then -- the kit's triangle is wider than tall, so it is stretched
        local r = h * 0.27
        Draw.shape("tri_down", cx - r, cy - r * 1.52, r * 2, r * 2.77, INK, 180)
        r = h * 0.14
        Draw.shape("tri_down", cx - r, cy - r * 1.46, r * 2, r * 2.77, WHITE, 180)
    elseif name == "btn_a" then
        Draw.line(cx - s, cy - s, cx + s, cy + s, w, INK)
        Draw.line(cx - s, cy + s, cx + s, cy - s, w, INK)
    elseif name == "btn_x" then
        Draw.frame(cx - s, cy - s, s * 2, s * 2, w, INK)
    else
        local r = s * 1.15
        Draw.shape("circle", cx - r, cy - r, r * 2, r * 2, INK)
        r -= w
        Draw.shape("circle", cx - r, cy - r, r * 2, r * 2, WHITE)
    end
end

Draw.icon = function(name: string, x: number, y: number, w: number, h: number, c: any, ...: any): boolean
    if not sony or SIGNS[name] == nil then
        return kit_icon(name, x, y, w, h, c, ...)
    end
    local scale = (Draw.state.screen_h or 1080) / Draw.height()
    local px = math.clamp(math.floor(h * scale + 0.5), 8, 256)
    local picture = sign_picture(name, px)
    if picture then
        -- on whole pixels, so it stays sharp
        local size = px / scale
        local left = math.floor((x + (w - size) / 2) * scale + 0.5) / scale
        local top = math.floor((y + (h - size) / 2) * scale + 0.5) / scale
        Draw.image(picture, left, top, size, size, c)
        return true
    end
    local ring = h / 15
    Draw.shape("circle", x, y, w, h, INK)
    Draw.shape("circle", x + ring, y + ring, w - ring * 2, h - ring * 2, WHITE)
    plain_sign(name, x + w / 2, y + h / 2, h)
    return true
end

-- "Enter DMVI", on the line of the plate types (Standard, School...), in their lettering.
-- Measured on the game's page: their capitals are 969 to 986 down, and the row of plates
-- ends at 744 across, where the button's white part ends too.
local HINT = { right = 747, middle = 978, button = 30, cap = 18, gap = 11 }
local EDGE = { 12, 12, 14, 0.9 }
local function edit_hint()
    local size = Draw.cap_size(HINT.cap, "condensed")
    local b = HINT.button
    local x, y = HINT.right - b, HINT.middle - b / 2
    if shown == "keyboard" then
        local h, ring = b * 0.84, b / 15
        local ky = HINT.middle - h / 2
        Draw.round_rect(x, ky, b, h, 5, INK)
        Draw.round_rect(x + ring, ky + ring, b - ring * 2, h - ring * 2, 4, WHITE)
        Draw.text(EDIT_KEY, x + b / 2, HINT.middle - 6, { size = Draw.cap_size(12, "heavy"), face = "heavy", color = INK,
            align = "center", capline = true })
    else
        Draw.icon("btn_y", x, y, b, b)
    end
    local right, top = x - HINT.gap, HINT.middle - HINT.cap / 2
    for _, d in ipairs({ { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } }) do
        Draw.text(tr("enter"), right + d[1], top + d[2], { size = size, face = "condensed", color = EDGE, align = "right", capline = true })
    end
    Draw.text(tr("enter"), right, top, { size = size, face = "condensed", align = "right", capline = true })
end
-- The page slides in after the game first asks for its plates, so the hint waits a moment
-- and then fades in.
local HINT_WAIT, HINT_FADE = 0.6, 0.25
local page_time = 0
UI.hud(function(dt: number)
    page_time = if page_open then page_time + dt else 0
    if page_open and not UI.busy() and buying == nil then
        pick_button()
        local shade = math.clamp((page_time - HINT_WAIT) / HINT_FADE, 0, 1)
        if shade > 0 then
            Draw.set_alpha(shade)
            local ok, err = pcall(edit_hint)
            Draw.set_alpha(1)
            if not ok then
                error(err, 0)
            end
        end
        if sony then
            local scale = (Draw.state.screen_h or 1080) / Draw.height()
            sign_picture("btn_y", math.clamp(math.floor(HINT.button * scale + 0.5), 8, 256))
            for _, name in ipairs({ "btn_a", "btn_y", "btn_b" }) do
                sign_picture(name, math.clamp(math.floor(36 * scale + 0.5), 8, 256))
            end
        end
    end
end)

-- Acts on letting go, so the key isn't typed as well.
local keys_down: { [string]: boolean } = {}
local function watch_key(key: string, event: string)
    local ok, down = pcall(vise.input.is_down, key)
    down = ok and down == true and buying == nil
    if keys_down[key] and not down and page_open and not UI.busy() then
        vise.events.emit(event, {})
    end
    keys_down[key] = down and page_open and not UI.busy()
end

UI.hud(function()
    if message == nil and page_open and learned.began and not UI.busy() and buying == nil then
        local text = if learned.n >= learned.all then tr("knows_all", learned.all)
            else tr("knows", learned.n, learned.all, tr(if learned.here then "got_it" else "looking"))
        local w = UI.draw.measure(text, 26, "condensed")
        UI.draw.round_rect(UI.width() / 2 - w / 2 - 20, 50, w + 40, 48, 8, { 20, 20, 28, 0.85 })
        UI.draw.text(text, UI.width() / 2, 60, { size = 26, face = "condensed", align = "center" })
    end
    if message ~= nil and page_open and not UI.busy() then
        local style = { size = 30, face = "condensed", align = "center" }
        local w, h = UI.draw.measure(message, 30, "condensed"), 34
        local x, y = UI.width() / 2, 60
        UI.draw.round_rect(x - w / 2 - 24, y - 12, w + 48, h + 24, 8, { 20, 20, 28, 0.85 })
        UI.draw.text(message, x, y, style)
    end
end)

-- The key that closed the keyboard must be let go before the shop sees keys again.
local function closing_key_held(): boolean
    for _, k in ipairs({ "RETURN", "ESCAPE", "BACK", "F" }) do
        local ok, down = pcall(vise.input.is_down, k)
        if ok and down == true then
            return true
        end
    end
    return false
end

local block_left = 0
vise.on_tick(function(dt: number)
    clock += dt
    UI.tick(dt)
    -- The thumbstick is for every controller, and made long before the shop: DMVI can be opened
    -- as soon as you are there.
    if clock > 5 then
        local scale = (Draw.state.screen_h or 1080) / Draw.height()
        sign_picture("stick", math.clamp(math.floor(STICK * scale + 0.5), 8, 256))
    end
    if page_open or #jobs > 0 then
        make_signs()
    end
    watch_key(EDIT_KEY, "dmvi:key")
    if message ~= nil and not UI.busy() then
        message_left -= dt
        if message_left <= 0 or not page_open then
            message = nil
        end
    end
    if want_open ~= nil then
        local value = want_open
        want_open = nil
        open_keyboard(value, want_style)
    end
    if buying ~= nil and (buying.sure or keyboard == nil or not UI.is_open(keyboard)) then
        -- The game's own controls stay on: the plugin needs them, and keeps the player's away.
        block_left = 0.4
        vise.events.emit("dmvi:typing", {})
        local ok, escape = pcall(vise.input.is_down, "ESCAPE")
        local down = bit32.band(pad_buttons, BITS.back) ~= 0 or on_pad("B") or (ok and escape == true)
        if down and not buying.down and buying.sure then
            vise.events.emit("dmvi:cancel", {})
        end
        buying.down = down
        if buying.t > (if buying.sure then 75 else 2) then
            buying = nil -- the plugin went away
        end
    elseif keyboard ~= nil and UI.is_open(keyboard) then
        if page_open then
            block_left = 0.4
        else
            UI.close_all() -- the shop page went away under it
        end
        vise.events.emit("dmvi:typing", {})
    elseif block_left > 0 then
        if closing_key_held() then
            vise.events.emit("dmvi:typing", {})
        else
            block_left -= dt
        end
        block_game()
    else
        keyboard = nil
    end
end)

vise.log("dmvi: loaded")
