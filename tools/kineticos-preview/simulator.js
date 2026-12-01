"use strict";

const font = {
    A: "ehhvhhh", B: "uhhuhhu", C: "ehggghe", D: "sihhhis", E: "vgguggv", F: "vgguggg",
    G: "ehgnhhf", H: "hhhvhhh", I: "e44444e", J: "7222iic", K: "hikokih", L: "ggggggv",
    M: "hrllhhh", N: "hpljhhh", O: "ehhhhhe", P: "uhhuggg", Q: "ehhhlid", R: "uhhukih",
    S: "ehge1he", T: "v444444", U: "hhhhhhe", V: "hhhhaa4", W: "hhhllrh", X: "hha4ahh",
    Y: "hha4444", Z: "v1248gv",
    a: "00e1fhf", b: "ggeenhe", c: "00fhggf", d: "11fhhhf", e: "00ehvge", f: "6gogggg",
    g: "00fhhf1", h: "ggeenhh", i: "4044444", j: "102222c", k: "gghikih", l: "4444446",
    m: "00qlhhh", n: "00eenhh", o: "0069996", p: "00uhhug", q: "00fhhf1", r: "00lokkg",
    s: "00fg1he", t: "04e4446", u: "00hhhhf", v: "00hhha4", w: "00hhllb", x: "00ha4ah",
    y: "00hhhf1", z: "00v248v",
    0: "ehjlphe", 1: "4c4444e", 2: "eh1248v", 3: "u11611u", 4: "26aiv22", 5: "vgug11u",
    6: "egguhhe", 7: "v124888", 8: "ehhehhe", 9: "ehhf11e",
    "-": "000e000", "+": "004e400", ".": "0000004", ":": "0040400", "/": "11248gg", "?": "eh12404", " ": "0000000",
};

const glyphs = Object.fromEntries(Object.entries(font).map(([character, pattern]) => {
    const rows = Array.from(pattern, (row) => Number.parseInt(row, 32));
    const ink = rows.reduce((combined, row) => combined | row, 0);
    const columns = [16, 8, 4, 2, 1];
    while (ink && !(ink & columns[0])) columns.shift();
    while (ink && !(ink & columns.at(-1))) columns.pop();
    return [character, { rows, columns: ink ? columns : [0] }];
}));

function loadImage(src) {
    const image = new Image();
    image.addEventListener("load", refresh);
    image.src = src;
    return image;
}

const iconNames = new Set(["card", "check", "menu", "sliders", ...KineticOS.remotes.flatMap(
    ({ commands }) => commands.map(({ icon }) => icon),
)]);
const icons = Object.fromEntries(Array.from(iconNames, (name) => [
    name, loadImage(`assets/pixelarticons/${name}.svg`),
]));
// Keep the same 12px masks as the native footer on the offline preview page.
const actionIcons = Object.fromEntries([
    "arrow-right", "corner-up-left", "check", "close", "reload", "send",
].map((name) => [name, loadImage(`assets/pixelarticons/${name}-12.png`)]));
// KineticOS-drawn 12 px one-bit row glyphs for tools the pinned Pixelarticons subset does not cover.
const rowGlyphs = {
    rfid: [
        "............", ".##########.", ".#........#.", ".#.######.#.", ".#.#....#.#.", ".#.#.##.#.#.",
        ".#.#.##.#.#.", ".#.#....#.#.", ".#.######.#.", ".#........#.", ".##########.", "............",
    ],
    remote: [
        "...######...", "..#......#..", "..#..##..#..", "..#..##..#..", "..#......#..", "..#.#..#.#..",
        "..#......#..", "..#.#..#.#..", "..#......#..", "..#.#..#.#..", "..#......#..", "...######...",
    ],
    key: [
        "............", "............", "............", ".###........", "#...#.......", "#...########",
        "#...#..#.#..", ".###...#.#..", "............", "............", "............", "............",
    ],
    radio: [
        ".#........#.", "#..#....#..#", "#.#..##..#.#", "#.#..##..#.#", "#..#.##.#..#", ".#...##...#.",
        ".....##.....", ".....##.....", ".....##.....", ".....##.....", "....####....", "...######...",
    ],
    ibutton: [
        "....####....", "..##....##..", ".#........#.", ".#..####..#.", "#..######..#", "#..######..#",
        "#..######..#", "#..######..#", ".#..####..#.", ".#........#.", "..##....##..", "....####....",
    ],
    gpio: [
        "............", "............", "############", "#..........#", "#.##.##.##.#", "#..........#",
        "#..........#", "#.##.##.##.#", "#..........#", "############", "............", "............",
    ],
    apps: [
        "............", ".####..####.", ".#..#..#..#.", ".#..#..#..#.", ".####..####.", "............",
        "............", ".####..####.", ".#..#..#..#.", ".#..#..#..#.", ".####..####.", "............",
    ],
};
const iconResolution = 24;
const iconBuffer = document.createElement("canvas");
iconBuffer.width = iconBuffer.height = iconResolution;
const iconContext = iconBuffer.getContext("2d");

const keyViews = {
    disconnected: { lines: ["Connect", "via USB"], action: "Simulate USB host connection" },
    ready: { lines: ["Ready"], action: "Request test sign-in" },
    pending: { lines: ["Approve", "sign-in?"] },
    approved: { lines: ["Approved"], action: "Request test sign-in" },
};

function textWidth(label) {
    return Array.from(label).reduce((width, character) => width + glyphs[character].columns.length + 1, 0) - 1;
}

// UI Kit metrics in LCD pixels (documentation/UI-Kit.md).
const kit = { margin: 4, gap: 4, chipPadding: 8, chipHeight: 15, icon: 12, rowLabelX: 19, rowLabelWidth: 39 };

// Native u8g2 corner insets, measured in whole LCD pixels from the top or bottom edge.
const roundedInsets = {
    3: [2, 1],
    4: [3, 1, 1],
};

function render(ctx, state, now) {
    const black = "#111";
    const white = "#fff";
    const { screen } = state;
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.imageSmoothingEnabled = false;
    ctx.fillStyle = white;
    ctx.fillRect(0, 0, 64, 128);
    ctx.fillStyle = black;

    const rect = (x, y, w, h) => ctx.fillRect(x, y, w, h);
    function frame(x, y, w, h) {
        ctx.strokeStyle = ctx.fillStyle;
        ctx.strokeRect(x + .5, y + .5, w - 1, h - 1);
    }
    function roundedRect(x, y, w, h, radius, filled = true) {
        const insets = roundedInsets[radius];
        for (let row = 0; row < h; row++) {
            const edge = Math.min(row, h - 1 - row);
            const inset = insets[edge] ?? 0;
            if (filled || edge === 0) {
                rect(x + inset, y + row, w - 2 * inset, 1);
            } else {
                const strokeWidth = Math.max(1, (insets[edge - 1] ?? 0) - inset);
                rect(x + inset, y + row, strokeWidth, 1);
                rect(x + w - inset - strokeWidth, y + row, strokeWidth, 1);
            }
        }
    }
    function text(label, x, y, scale = 1, width = 64) {
        if (x === null) x = Math.floor((width - textWidth(label) * scale) / 2);
        for (const character of label) {
            const { rows, columns } = glyphs[character];
            rows.forEach((row, dy) => columns.forEach((bit, dx) => {
                if (row & bit) rect(x + dx * scale, y + dy * scale, scale, scale);
            }));
            x += (columns.length + 1) * scale;
        }
    }
    // Every title is left aligned at x = 4 with a rule from x = 4 to x = 59 under it.
    function heading(label, y = 5, ruleY = 15) {
        text(label, kit.margin, y);
        rect(kit.margin, ruleY, 64 - 2 * kit.margin, 1);
    }
    function header(label) {
        heading(label);
        frame(51, 4, 9, 6);
        rect(60, 6, 1, 2);
        rect(53, 6, 5, 2);
    }
    function drawIcon(name, x, y, size, selected = false) {
        const icon = icons[name];
        if (!icon.naturalWidth) return;
        // Rasterize the SVG on its source grid before scaling with nearest-neighbor sampling.
        if (size !== iconResolution) {
            iconContext.clearRect(0, 0, iconResolution, iconResolution);
            iconContext.drawImage(icon, 0, 0, iconResolution, iconResolution);
        }
        if (selected) ctx.filter = "invert(1)";
        ctx.drawImage(size === iconResolution ? icon : iconBuffer, x, y, size, size);
        ctx.filter = "none";
    }
    function rowIcon(name, x, y, selected) {
        const glyph = rowGlyphs[name];
        if (!glyph) return drawIcon(name, x, y, 12, selected);
        glyph.forEach((line, dy) => Array.from(line, (pixel, dx) => {
            if (pixel === "#") rect(x + dx, y + dy, 1, 1);
        }));
    }
    // Status chips: square corners, 8 px side padding, 15 px tall, 4 px gaps, 4 px screen margin.
    function chips(items, y) {
        const lines = [[]];
        for (const item of items) {
            const chip = { ...item, width: textWidth(item.label) + 2 * kit.chipPadding };
            const line = lines.at(-1);
            const used = line.reduce((sum, { width }) => sum + width + kit.gap, 0);
            if (line.length && used + chip.width > 64 - 2 * kit.margin) lines.push([chip]);
            else line.push(chip);
        }
        for (const line of lines) {
            const total = line.reduce((sum, { width }) => sum + width, 0) + (line.length - 1) * kit.gap;
            let x = Math.floor((64 - total) / 2);
            for (const { label, width, filled } of line) {
                if (filled) rect(x, y, width, kit.chipHeight);
                else frame(x, y, width, kit.chipHeight);
                if (filled) ctx.fillStyle = white;
                text(label, x + kit.chipPadding, y + 4);
                ctx.fillStyle = black;
                x += width + kit.gap;
            }
            y += kit.chipHeight + kit.gap;
        }
    }
    function clock(y) {
        const time = new Date();
        text(String(time.getHours()).padStart(2, "0") + ":" + String(time.getMinutes()).padStart(2, "0"), null, y, 2);
        return now + 60050 - Date.now() % 60000;
    }
    function actions(primary, secondary) {
        if (actionIcons[primary]?.naturalWidth) ctx.drawImage(actionIcons[primary], 26, 116);
        if (actionIcons[secondary]?.naturalWidth) ctx.drawImage(actionIcons[secondary], 49, 116);
    }
    function footer(label) {
        rect(0, 112, 64, 16);
        ctx.fillStyle = white;
        text(label, null, 117);
        ctx.fillStyle = black;
    }
    function rows(items, y, active, spacing = 16, height = 15) {
        items.forEach(({ label, short = label, icon }, index) => {
            const selected = index === active;
            if (selected) {
                roundedRect(2, y, 60, height, 4);
                ctx.fillStyle = white;
            }
            if (icon) rowIcon(icon, kit.margin, y + Math.floor((height - kit.icon) / 2), selected);
            text(short, icon ? kit.rowLabelX : 6, y + Math.floor((height - 7) / 2));
            ctx.fillStyle = black;
            y += spacing;
        });
    }

    if (screen === "advanced") {
        heading("Advanced");
        const count = KineticOS.advanced.length;
        const visible = 6;
        const first = Math.max(0, Math.min(state.advancedIndex - 2, count - visible));
        rows(KineticOS.advanced.slice(first, first + visible).map(
            (label) => ({ label, ...KineticOS.advancedRows[label] }),
        ), 20, state.advancedIndex - first, 15, 14);
        text(state.advancedIndex + 1 + "/" + count, kit.margin, 119);
        actions("arrow-right", "corner-up-left");
        return;
    }

    if (screen === "legacy" || screen === "full-menu" || screen === "stock-entry") {
        ctx.setTransform(0, 1, -1, 0, 64, 0);
        const count = KineticOS.stock.length;
        if (screen === "full-menu") {
            [-1, 0, 1].forEach((delta) => {
                const item = KineticOS.stock[(state.stockIndex + delta + count) % count];
                const y = 3 + (delta + 1) * 22;
                frame(4, y, 14, 14);
                text(item[0], 9, y + 4);
                text(item, 23, y + 4);
            });
            frame(0, 21, 123, 21);
            rect(125, 1, 1, 62);
            rect(124, 1 + Math.floor(54 * state.stockIndex / (count - 1)), 3, 8);
        } else {
            const legacy = screen === "legacy";
            text(legacy ? "Stock desktop" : state.launch.app, null, 9, legacy ? 1 : 2, 128);
            text(legacy ? "OK Menu" : "Stock entry", null, 31, 1, 128);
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
        // desktop_main_draw_saver: the time centered, a small left-aligned Kinetic under it, nothing else.
        const nextMinute = clock(48);
        text("Kinetic", kit.margin, 78);
        // The firmware shows the unlock hint only briefly after a key press.
        if (screen === "locked" && !state.pinEnabled && state.backCount) text("Back x3", null, 112);
        return nextMinute;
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
        heading("Kinetic");
        KineticOS.home.forEach(({ label }, index) => {
            const y = 26 + index * 16;
            if (index === state.homeIndex) {
                roundedRect(3, y, 58, 15, 4);
                ctx.fillStyle = white;
            }
            text(label, 8, y + 4);
            ctx.fillStyle = black;
        });
        const advanced = KineticOS.home[state.homeIndex].screen === "advanced";
        if (advanced) text("Hold OK Stock", null, 106);
        actions("arrow-right", "corner-up-left");
        return;
    }

    if (screen === "nfc-ready" || screen === "rfid-ready" || screen === "nfc-result" || screen === "rfid-result") {
        const nfc = screen.startsWith("nfc");
        const ready = screen.endsWith("ready");
        header(nfc ? "NFC" : "125 kHz");
        text(ready ? "Ready" : "Found", null, 24, 2);
        drawIcon(ready ? "card" : "check", 20, 43, 24);
        if (ready) {
            text("Waiting", null, 72);
            text("for tag", null, 82);
        } else {
            text(nfc ? "NTAG" : "EM4100", null, 72);
            text(nfc ? "Ultralight" : "125 kHz", null, 82);
        }
        chips([{ label: "Demo" }], 96);
        actions(ready ? null : "reload", ready ? "close" : "corner-up-left");
        return;
    }

    if (screen === "security-key") {
        const [first, second] = keyViews[state.keyStatus].lines;
        heading("Security Key");
        chips([
            state.keyStatus === "disconnected" ? { label: "No USB" } : { label: "USB", filled: true },
            { label: "Demo" },
        ], 24);
        text(first, null, second ? 72 : 78);
        if (second) text(second, null, 85);
        if (state.keyStatus === "pending") {
            actions("check", "close");
        } else {
            actions(null, "corner-up-left");
        }
        return;
    }

    if (screen === "remotes") {
        header("Remotes");
        rows(KineticOS.remotes, 20, state.remoteIndex, 15, 14);
        actions("arrow-right", "corner-up-left");
        return;
    }

    const remote = KineticOS.remotes[state.remoteIndex];
    const saved = state.remoteIndex === 0;
    const gridTop = saved ? 17 : 14;
    const labelDivider = saved ? 102 : 118;
    const cellWidth = 24;
    const cellHeight = 22;
    const iconSize = 20;
    const rowCount = Math.ceil(remote.commands.length / 2);
    const gridHeight = labelDivider - gridTop;
    const rowPitch = saved ? 30 : Math.min(36, Math.round(gridHeight / rowCount));
    const rowInset = saved ? 0 : Math.floor((gridHeight - (rowCount - 1) * rowPitch - cellHeight) / 2);

    heading(remote.title, saved ? 5 : 4, saved ? 15 : 12);
    remote.commands.forEach(({ icon }, index) => {
        const x = 4 + (index % 2) * 32;
        const y = gridTop + Math.floor(index / 2) * rowPitch + rowInset;
        const selected = index === state.commandIndex;
        roundedRect(x, y, cellWidth, cellHeight, 4, selected);
        drawIcon(icon, x + (cellWidth - iconSize) / 2, y + (cellHeight - iconSize) / 2, iconSize, selected);
    });
    rect(0, labelDivider, 64, 1);
    if (saved) {
        if (state.sentUntil) text("Sent", 3, 119);
        actions("send", "corner-up-left");
    } else if (state.sentUntil) {
        rect(0, labelDivider, 64, 128 - labelDivider);
        ctx.fillStyle = white;
    }

    const label = remote.commands[state.commandIndex].label;
    const width = 56;
    const labelY = labelDivider + (saved ? 4 : 2);
    const overflow = textWidth(label) - width;
    if (overflow <= 0) {
        text(label, null, labelY);
        return;
    }

    const hold = 800;
    const pixelTime = 55;
    const phase = Math.max(0, now - state.commandFocusedAt) % (hold * 2 + overflow * pixelTime);
    const offset = Math.min(overflow, Math.max(0, Math.floor((phase - hold) / pixelTime)));
    ctx.save();
    ctx.beginPath();
    ctx.rect(4, labelY, width, 7);
    ctx.clip();
    text(label, 4 - offset, labelY);
    ctx.restore();
    return now + pixelTime;
}

const lcd = document.getElementById("lcd").getContext("2d", { alpha: false });
const title = document.getElementById("screen-title");
const details = document.getElementById("screen-details");
const launch = document.getElementById("launch");
const chipRow = document.getElementById("screen-chips");
const chipStates = {
    locked: "Locked", idle: "Saver", "lock-menu": "Lock menu", pin: "PIN", "pin-wait": "Wait", home: "Launcher",
    "nfc-ready": "Ready", "rfid-ready": "Ready", "nfc-result": "Found · NTAG", "rfid-result": "Found · EM4100",
    remotes: "Remotes", "security-key": "USB U2F", advanced: "Advanced",
    legacy: "Stock", "full-menu": "Stock", "stock-entry": "Stock",
};
const tag = document.getElementById("present-tag");
const usbHost = document.getElementById("usb-host");
let state = KineticOS.lock();
let updateTimer;

function refresh() {
    const now = performance.now();
    state = KineticOS.tick(state, now);
    const nextFrame = render(lcd, state, now) ?? Infinity;
    const selected = KineticOS.home[state.homeIndex].label;
    const remote = KineticOS.remotes[state.remoteIndex];
    const command = state.screen === "commands" ? remote.commands[state.commandIndex].label : "";
    const keyStatus = keyViews[state.keyStatus];
    const keyHint = {
        disconnected: "Simulate a USB host connection.",
        ready: "Request a test sign-in from the simulated host.",
        pending: "Press device OK to approve the simulated request.",
        approved: "The test sign-in was approved.",
    }[state.keyStatus];
    const advanced = KineticOS.advanced[state.advancedIndex];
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
        remotes: ["Remotes", remote.label + " is selected. OK opens its controls. Back returns to the app list."],
        commands: [remote.title, state.sentUntil ? command + " demo sent." : command + " is selected. Use the arrows to move. OK simulates sending. Back returns to Remotes."],
        "security-key": ["Security Key", keyStatus.lines.join(" ") + (state.keyStatus === "pending" ? " " : ". ") + keyHint],
        advanced: ["Advanced", advanced + " is selected. " + (advanced === "Settings" ?
            "OK opens Settings via Full Menu." : "OK opens the stock tool.")],
        legacy: ["Stock desktop", "OK opens Full Menu. Back returns to the app list."],
        "full-menu": ["Full Menu", KineticOS.stock[state.stockIndex] + " is selected. OK opens the stock tool."],
        "stock-entry": [state.launch?.app, "Stock tool preview. Back returns to the previous menu."],
    };
    const [screenTitle, screenDetails] = screens[state.screen];
    if (title.textContent !== screenTitle) title.textContent = screenTitle;
    if (details.textContent !== screenDetails) details.textContent = screenDetails;
    const landscape = ["legacy", "full-menu", "stock-entry", "lock-menu"].includes(state.screen);
    const chipLabels = [
        state.screen === "commands" ? (state.sentUntil ? "Sent" : "IR") : chipStates[state.screen],
        landscape ? "128 × 64" : "64 × 128",
        "Demo data",
    ];
    if (chipRow.dataset.labels !== chipLabels.join("|")) {
        chipRow.dataset.labels = chipLabels.join("|");
        chipRow.replaceChildren(...chipLabels.map((label, index) => {
            const chip = document.createElement("li");
            if (index === 0) chip.className = "state";
            chip.textContent = label;
            return chip;
        }));
    }
    const showTag = state.screen.endsWith("-ready");
    const showUsbHost = state.screen === "security-key" && Boolean(keyStatus.action);
    if ((!showTag && document.activeElement === tag) || (!showUsbHost && document.activeElement === usbHost)) {
        lcd.canvas.focus({ preventScroll: true });
    }
    tag.hidden = !showTag;
    if (showUsbHost && usbHost.textContent !== keyStatus.action) usbHost.textContent = keyStatus.action;
    usbHost.hidden = !showUsbHost;
    launch.hidden = !state.launch;
    if (state.launch) {
        const { app, args, menu } = state.launch;
        const contract = menu || (args ? app + " • " + args : app);
        if (launch.textContent !== contract) launch.textContent = contract;
    }
    clearTimeout(updateTimer);
    const next = Math.min(KineticOS.nextUpdate(state, now), nextFrame);
    if (Number.isFinite(next)) updateTimer = setTimeout(refresh, Math.max(1, next - now));
}

function route(key, type) {
    state = KineticOS.input(state, key, performance.now(), type);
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
    }, KineticOS.longPress);
}

function end(key, released) {
    const press = down.get(key);
    if (!press) return;
    clearTimeout(press.hold);
    clearInterval(press.repeat);
    down.delete(key);
    delete buttons[key].dataset.pressed;
    if (state.screen !== press.screen) return;
    if (released && performance.now() - press.began < KineticOS.longPress) route(key, "short");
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
    state = KineticOS.presentTag(state);
    refresh();
});
usbHost.addEventListener("click", () => {
    state = KineticOS.usbHostAction(state);
    refresh();
});
for (const [id, pin] of [["replay-no-pin", false], ["replay-pin", true]]) {
    document.getElementById(id).addEventListener("click", () => {
        state = KineticOS.lock(pin);
        lcd.canvas.focus({ preventScroll: true });
        refresh();
    });
}

refresh();
