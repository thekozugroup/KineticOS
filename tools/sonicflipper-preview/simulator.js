"use strict";

const font = {
    A: "ehhvhhh", B: "uhhuhhu", C: "ehggghe", D: "sihhhis", E: "vgguggv", F: "vgguggg",
    G: "ehgnhhf", H: "hhhvhhh", I: "e44444e", J: "7222iic", K: "hikokih", L: "ggggggv",
    M: "hrllhhh", N: "hpljhhh", O: "ehhhhhe", P: "uhhuggg", Q: "ehhhlid", R: "uhhukih",
    S: "ehge1he", T: "v444444", U: "hhhhhhe", V: "hhhhaa4", W: "hhhllrh", X: "hha4ahh",
    Y: "hha4444", Z: "v1248gv",
    a: "00e1fhf", b: "ggeenhe", c: "00fhggf", d: "11fhhhf", e: "00ehvge", f: "6gogggg",
    g: "00fhhf1", h: "ggeenhh", i: "4044444", j: "102222c", k: "gghikih", l: "4444446",
    m: "00qlhhh", n: "00eenhh", o: "00ehhhe", p: "00uhhug", q: "00fhhf1", r: "00lokkg",
    s: "00fg1he", t: "08s8886", u: "00hhhhf", v: "00hhha4", w: "00hhllb", x: "00ha4ah",
    y: "00hhhf1", z: "00v248v",
    0: "ehjlphe", 1: "4c4444e", 2: "eh1248v", 3: "u11611u", 4: "26aiv22", 5: "vgug11u",
    6: "egguhhe", 7: "v124888", 8: "ehhehhe", 9: "ehhf11e",
    "-": "000e000", "+": "004e400", ".": "0000004", " ": "0000000",
};

const glyphs = Object.fromEntries(Object.entries(font).map(([character, pattern]) => {
    const rows = Array.from(pattern, (row) => Number.parseInt(row, 32));
    const ink = rows.reduce((combined, row) => combined | row, 0);
    const columns = [16, 8, 4, 2, 1];
    while (ink && !(ink & columns[0])) columns.shift();
    while (ink && !(ink & columns.at(-1))) columns.pop();
    return [character, { rows, columns: ink ? columns : [0, 0, 0] }];
}));

const robot = [
    "..............##..............",
    ".............####.............",
    "..............##..............",
    "..............##..............",
    ".........############.........",
    ".......################.......",
    "......##################......",
    "......##..............##......",
    "....####..###....###..####....",
    "....####..#.#....#.#..####....",
    "....####..###....###..####....",
    "....####..............####....",
    "......##.....####.....##......",
    "......##################......",
    "........##############........",
    "............######............",
    ".........############.........",
    "....######################....",
    "...##..###..........###..##...",
    "...##..###..####....###..##...",
    "...##..###..#..##...###..##...",
    "####...###..#####...###...####",
    "#..#...###..........###...#..#",
    "####....##############....####",
    ".........############.........",
    ".........###......###.........",
    ".........###......###.........",
    ".......#####......#####.......",
    ".......#####......#####.......",
];

function render(ctx, state, now) {
    const black = "#111";
    const white = "#fff";
    const { screen } = state;
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.fillStyle = white;
    ctx.fillRect(0, 0, 64, 128);
    ctx.fillStyle = black;

    const rect = (x, y, w, h) => ctx.fillRect(x, y, w, h);
    function frame(x, y, w, h) {
        ctx.strokeStyle = ctx.fillStyle;
        ctx.strokeRect(x + .5, y + .5, w - 1, h - 1);
    }
    function text(label, x, y, scale = 1, width = 64) {
        const letters = Array.from(label, (c) => glyphs[c]);
        if (x === null) {
            const advance = letters.reduce((sum, glyph) => sum + glyph.columns.length + 1, 0) - 1;
            x = Math.floor((width - advance * scale) / 2);
        }
        for (const { rows, columns } of letters) {
            rows.forEach((row, dy) => columns.forEach((bit, dx) => {
                if (row & bit) rect(x + dx * scale, y + dy * scale, scale, scale);
            }));
            x += (columns.length + 1) * scale;
        }
    }
    function header(label) {
        text(label, 3, 4);
        frame(51, 4, 9, 6);
        rect(60, 6, 1, 2);
        rect(53, 6, 5, 2);
        rect(0, 14, 64, 1);
    }
    function footer(label) {
        rect(0, 112, 64, 16);
        ctx.fillStyle = white;
        text(label, null, 117);
        ctx.fillStyle = black;
    }
    function rows(labels, y, active, spacing = 16) {
        labels.forEach((label, index) => {
            if (index === active) {
                rect(2, y, 60, 14);
                ctx.fillStyle = white;
            }
            text(label, 5, y + 4);
            ctx.fillStyle = black;
            y += spacing;
        });
    }
    function sparkle(x, y) {
        rect(x - 2, y, 5, 1);
        rect(x, y - 2, 1, 5);
    }

    if (screen === "advanced" || screen === "stock-entry") {
        ctx.setTransform(0, 1, -1, 0, 64, 0);
        const count = Sonic.stock.length;
        if (screen === "advanced") {
            [-1, 0, 1].forEach((delta) => {
                const item = Sonic.stock[(state.stockIndex + delta + count) % count];
                const y = 3 + (delta + 1) * 22;
                frame(4, y, 14, 14);
                text(item[0], 9, y + 4);
                text(item, 23, y + 4);
            });
            frame(0, 21, 123, 21);
            rect(125, 1, 1, 62);
            rect(124, 1 + Math.floor(54 * state.stockIndex / (count - 1)), 3, 8);
        } else {
            text(Sonic.stock[state.stockIndex], null, 9, 2, 128);
            text("Stock entry", null, 31, 1, 128);
            text("Back", null, 49, 1, 128);
        }
        ctx.setTransform(1, 0, 0, 1, 0, 0);
        return;
    }

    if (screen === "lock-menu") {
        ctx.setTransform(0, 1, -1, 0, 64, 0);
        text("Lock menu", null, 7, 2, 128);
        text("OK Lock", null, 31, 1, 128);
        text("Back Cancel", null, 48, 1, 128);
        ctx.setTransform(1, 0, 0, 1, 0, 0);
        return;
    }

    if (screen === "locked" || screen === "idle") {
        header("SONIC");
        if (screen === "locked") text("Locked", null, 24, 1);
        robot.forEach((row, y) => Array.from(row).forEach((pixel, x) => {
            if (pixel === "#") {
                const dx = Math.floor(x * 1.5);
                const dy = Math.floor(y * 1.5);
                rect(9 + dx, 40 + dy, Math.floor((x + 1) * 1.5) - dx, Math.floor((y + 1) * 1.5) - dy);
            }
        }));
        sparkle(9, 49);
        sparkle(54, 62);
        rect(50, 46, 1, 1);
        rect(13, 77, 1, 1);
        rect(18, 86, 28, 1);
        if (screen === "locked" && !state.pinEnabled) {
            for (let index = 0; index < 3; index++) {
                frame(21 + index * 8, 98, 6, 4);
                if (index < state.backCount) rect(22 + index * 8, 99, 4, 2);
            }
        }
        footer(screen === "idle" ? "OK open" : state.pinEnabled ? "Any key" : "Back x3");
        return;
    }

    if (screen === "pin" || screen === "pin-wait") {
        header("LOCK");
        text(screen === "pin" ? "PIN" : "Wait", null, 26, 2);
        if (screen === "pin-wait") {
            const seconds = Math.ceil((state.waitUntil - now) / 1000);
            text(seconds + " s", null, 63, seconds < 1000 ? 2 : 1);
            footer("Locked");
            return;
        }
        const count = Math.max(4, Math.min(state.pin.length + 1, 10));
        const start = Math.floor((65 - count * 6) / 2);
        for (let index = 0; index < count; index++) {
            const x = start + index * 6;
            frame(x, 58, 5, 8);
            if (index < state.pin.length) rect(x + 1, 60, 3, 4);
        }
        text(state.wrongUntil ? "Wrong PIN" : "Direction", null, 84);
        if (!state.wrongUntil) text("keys", null, 94);
        footer("OK confirm");
        return;
    }

    if (screen === "home") {
        header("SONIC");
        text("Apps", 4, 23, 2);
        rows(Sonic.home.map(({ label }) => label), 45, state.homeIndex);
        footer("OK open");
        return;
    }

    if (screen === "nfc-ready" || screen === "rfid-ready" || screen === "nfc-result" || screen === "rfid-result") {
        const nfc = screen.startsWith("nfc");
        const ready = screen.endsWith("ready");
        header(nfc ? "NFC" : "125 kHz");
        text(ready ? "Ready" : "Found", null, 24, 2);
        if (ready) {
            frame(19, 50, 26, 17);
            rect(20, 54, 24, 2);
            frame(23, 59, 6, 4);
            rect(29, 43, 6, 1);
            rect(26, 46, 12, 1);
            text("Waiting", null, 79);
            text("for tag", null, 89);
        } else {
            text(nfc ? "NTAG" : "EM4100", null, 49);
            rect(13, 62, 38, 1);
            text(nfc ? "Ultralight" : "125 kHz", null, 69);
            text(nfc ? "OK Again" : "OK Retry", null, 94);
        }
        footer("SIMULATED");
        return;
    }

    header("IR");
    if (screen === "remotes") {
        text("Saved", null, 23, 2);
        text("Remotes", null, 43);
        rows(["Desk TV"], 66, 0);
    } else {
        text("Desk TV", null, 27);
        rows(Sonic.commands, 45, state.commandIndex);
        if (state.sentUntil) text("Demo sent", null, 101);
    }
    footer("SIMULATED");
}

const lcd = document.getElementById("lcd").getContext("2d", { alpha: false });
const title = document.getElementById("screen-title");
const details = document.getElementById("screen-details");
const launch = document.getElementById("launch");
const tag = document.getElementById("present-tag");
let state = Sonic.lock();
let updateTimer;

function refresh() {
    const now = performance.now();
    state = Sonic.tick(state, now);
    render(lcd, state, now);
    const selected = Sonic.home[state.homeIndex].label;
    const command = Sonic.commands[state.commandIndex];
    const screens = {
        locked: ["Locked", state.pinEnabled ? "Press any device key to enter the demo PIN." : "Press Back three times quickly to open the app list."],
        idle: ["Screensaver", "OK returns to the app list. Hold Up for the lock menu."],
        "lock-menu": ["Lock menu", "OK locks the device. Back cancels."],
        pin: ["Enter PIN", state.wrongUntil ? "Wrong PIN. Try again." : "Use Up, Right, Down, Left, then OK. Back clears the entry or exits when it is empty. " + state.pin.length + " entered."],
        "pin-wait": ["PIN locked", "Try again in " + Math.ceil((state.waitUntil - now) / 1000) + " seconds."],
        home: ["App list", selected + " is selected. OK opens it. Back opens the screensaver. Hold Up for the lock menu."],
        "nfc-ready": ["NFC ready", "Present the demo tag to see a sample read. Back cancels."],
        "rfid-ready": ["125 kHz RFID ready", "Present the demo tag to see a sample read. Back cancels."],
        "nfc-result": ["NFC result", "Simulated NTAG or Ultralight. OK scans again. Back returns to the app list."],
        "rfid-result": ["RFID result", "Simulated EM4100. OK scans again. Back returns to the app list."],
        remotes: ["Saved remotes", "Open Desk TV with OK or return to the app list with Back."],
        commands: ["Desk TV", state.sentUntil ? command + " demo sent." : command + " is selected. OK simulates sending. Back returns to the app list."],
        advanced: ["Advanced", "Stock loader menu, sideways in the upright device. " + Sonic.stock[state.stockIndex] + " is selected."],
        "stock-entry": [Sonic.stock[state.stockIndex], "Standard stock entry. Back returns to the loader menu."],
    };
    const [screenTitle, screenDetails] = screens[state.screen];
    if (title.textContent !== screenTitle) title.textContent = screenTitle;
    if (details.textContent !== screenDetails) details.textContent = screenDetails;
    const showTag = state.screen.endsWith("-ready");
    if (!showTag && document.activeElement === tag) lcd.canvas.focus({ preventScroll: true });
    tag.hidden = !showTag;
    launch.hidden = !state.launch;
    if (state.launch) {
        const contract = state.launch.menu || state.launch.app + " • " + state.launch.args;
        if (launch.textContent !== contract) launch.textContent = contract;
    }
    clearTimeout(updateTimer);
    const next = Sonic.nextUpdate(state, now);
    if (Number.isFinite(next)) updateTimer = setTimeout(refresh, Math.max(1, next - now));
}

function route(key, type) {
    state = Sonic.input(state, key, performance.now(), type);
    refresh();
}

const buttons = Object.fromEntries(Array.from(document.querySelectorAll("[data-key]"), (button) => [button.dataset.key, button]));
const down = new Map();

function begin(key) {
    if (down.has(key)) return;
    const screen = state.screen;
    const press = { screen, began: performance.now() };
    down.set(key, press);
    buttons[key].dataset.pressed = "";
    route(key, "press");
    if (state.screen !== screen) return;
    press.hold = setTimeout(() => {
        if (state.screen !== screen) return;
        route(key, "long");
        if (state.screen === screen) {
            press.repeat = setInterval(() => {
                if (state.screen === screen) route(key, "repeat");
            }, 150);
        }
    }, Sonic.longPress);
}

function end(key, released) {
    const press = down.get(key);
    if (!press) return;
    clearTimeout(press.hold);
    clearInterval(press.repeat);
    down.delete(key);
    delete buttons[key].dataset.pressed;
    if (state.screen !== press.screen) return;
    if (released && performance.now() - press.began < Sonic.longPress) route(key, "short");
    if (state.screen === press.screen) route(key, "release");
}

for (const [key, button] of Object.entries(buttons)) {
    button.addEventListener("pointerdown", (event) => {
        if (event.button !== 0) return;
        event.preventDefault();
        button.setPointerCapture(event.pointerId);
        lcd.canvas.focus({ preventScroll: true });
        begin(key);
    });
    button.addEventListener("pointerup", () => end(key, true));
    button.addEventListener("pointercancel", () => end(key, false));
    button.addEventListener("click", (event) => {
        if (event.detail === 0) {
            begin(key);
            end(key, true);
        }
    });
}

const keys = { ArrowUp: "Up", ArrowDown: "Down", ArrowLeft: "Left", ArrowRight: "Right",
    Enter: "OK", Escape: "Back", Backspace: "Back" };

document.addEventListener("keydown", (event) => {
    const key = keys[event.key];
    if (!key || event.ctrlKey || event.metaKey || event.altKey || event.target.closest("a")) return;
    if (event.key === "Enter" && event.target.closest("button")) return;
    event.preventDefault();
    if (!event.repeat) begin(key);
});
document.addEventListener("keyup", (event) => {
    if (down.has(keys[event.key])) {
        event.preventDefault();
        end(keys[event.key], true);
    }
});
window.addEventListener("blur", () => {
    for (const key of down.keys()) end(key, false);
});

tag.addEventListener("click", () => {
    state = Sonic.presentTag(state);
    refresh();
});
for (const [id, pin] of [["replay-no-pin", false], ["replay-pin", true]]) {
    document.getElementById(id).addEventListener("click", () => {
        state = Sonic.lock(pin);
        lcd.canvas.focus({ preventScroll: true });
        refresh();
    });
}

refresh();
