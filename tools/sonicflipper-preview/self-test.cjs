"use strict";

const assert = require("node:assert/strict");
const { readFileSync } = require("node:fs");
const { runInThisContext } = require("node:vm");
const modelPath = require.resolve("./model.js");
const { home, stock, demoPin, lock, tick, input, presentTag } =
    runInThisContext(readFileSync(modelPath, "utf8") + "\nSonic;", { filename: modelPath });

function tap(state, key, now) {
    const pressed = input(state, key, now, "press");
    if (pressed.screen !== state.screen) return pressed;
    const released = input(pressed, key, now + 30, "short");
    return released.screen === pressed.screen ? input(released, key, now + 30, "release") : released;
}

function play(state, keys, start = 0) {
    return keys.reduce((current, key, index) => tap(current, key, start + 100 * index), state);
}

const noPin = lock();
const firstBack = tap(noPin, "Back", 0);
assert.equal(tick(firstBack, 630).backCount, 1);
assert.equal(tick(firstBack, 631).backCount, 0);
assert.equal(tap(firstBack, "Back", 630).backCount, 2);
assert.equal(tap(firstBack, "Back", 631).backCount, 1);
assert.equal(play(noPin, ["Back", "OK", "Back", "Back"]).screen, "locked");
assert.equal(input(noPin, "Back", 300, "long").backCount, 0);

const appList = play(noPin, ["Back", "Back", "Back"]);
assert.equal(appList.screen, "home");
assert.equal(appList.homeIndex, 0);
const lockMenu = input(appList, "Up", 400, "long");
assert.equal(lockMenu.screen, "lock-menu");
assert.equal(tap(lockMenu, "OK", 500).screen, "locked");
assert.equal(tap(lockMenu, "Back", 500).screen, "home");
const saver = tap(appList, "Back", 400);
assert.equal(saver.screen, "idle");
assert.equal(tap(saver, "OK", 500).screen, "home");
assert.equal(input(saver, "Up", 500, "long").screen, "lock-menu");
assert.equal(tap(appList, "Up", 400).homeIndex, home.length - 1);
assert.deepEqual(home.map(({ label, launch }) => [label, launch]), [
    ["Read NFC", { app: "NFC", args: "sonic-read" }],
    ["Read RFID", { app: "125 kHz RFID", args: "sonic-read" }],
    ["Remotes", { app: "Infrared", args: "sonic-remotes" }],
    ["Advanced", { menu: "loader_show_menu" }],
]);

const pin = tap(lock(true), "Up", 0);
assert.equal(pin.screen, "pin");
assert.deepEqual(pin.pin, []);
assert.equal(play(pin, ["Up", "OK"]).pin.length, 1);
assert.equal(play(pin, ["Up", "Right", "Back"]).screen, "pin");
assert.deepEqual(play(pin, ["Up", "Right", "Back"]).pin, []);
assert.equal(play(pin, ["Up", "Back", "Back"]).screen, "locked");
assert.equal(play(pin, Array(11).fill("Up")).pin.length, 10);
assert.equal(tick(pin, 15000).screen, "locked");
assert.equal(play(pin, [...demoPin, "OK"]).screen, "home");

let retry = pin;
for (let attempt = 0; attempt < 4; attempt++) {
    retry = play(retry, ["Up", "Up", "Up", "Up", "OK"], 500 * attempt);
    assert.equal(retry.pinFailures, attempt + 1);
    assert.deepEqual(retry.pin, []);
    assert.equal(retry.screen, attempt < 3 ? "pin" : "pin-wait");
}
assert.equal(retry.waitUntil, 31930);
assert.equal(tap(retry, "Back", 3000).screen, "pin-wait");
assert.equal(tick(retry, retry.waitUntil - 1).screen, "pin-wait");
assert.equal(play(tick(retry, retry.waitUntil), [...demoPin, "OK"], retry.waitUntil).pinFailures, 0);

for (const [index, radio] of ["nfc", "rfid"].entries()) {
    const selection = play(appList, Array(index).fill("Down"), 400);
    const ready = tap(selection, "OK", 600);
    assert.equal(ready.screen, radio + "-ready");
    assert.deepEqual(ready.launch, home[index].launch);
    assert.equal(tap(ready, "OK", 700).screen, ready.screen);
    const result = presentTag(ready);
    assert.equal(result.screen, radio + "-result");
    assert.equal(tap(result, "OK", 700).screen, radio + "-ready");
    assert.equal(tap(ready, "Back", 700).screen, "home");
    const returned = tap(result, "Back", 700);
    assert.equal(returned.screen, "home");
    assert.equal(returned.homeIndex, index);
    assert.equal(returned.launch, null);
    assert.equal(presentTag(returned), returned);
}

const remotes = play(appList, ["Down", "Down", "OK"], 400);
assert.equal(remotes.screen, "remotes");
assert.deepEqual(remotes.launch, home[2].launch);
const commands = play(remotes, ["OK", "Down"], 700);
assert.equal(commands.screen, "commands");
assert.equal(commands.commandIndex, 1);
const sending = input(commands, "OK", 900, "press");
assert.equal(sending.sentUntil, 0);
assert.equal(input(sending, "OK", 950, "long").sentUntil, 0);
const sent = input(sending, "OK", 1000, "short");
assert.equal(sent.sentUntil, 2200);
assert.equal(tick(sent, 2200).sentUntil, 0);
assert.equal(tap(sent, "Back", 1100).screen, "home");

const advanced = play(appList, ["Up", "OK"], 400);
assert.equal(advanced.screen, "advanced");
assert.deepEqual(advanced.launch, { menu: "loader_show_menu" });
assert.equal(tap(advanced, "Up", 600).stockIndex, stock.length - 1);
const stockEntry = play(advanced, ["Down", "OK"], 600);
assert.equal(stockEntry.screen, "stock-entry");
assert.equal(stock[stockEntry.stockIndex], "125 kHz RFID");
assert.equal(tap(stockEntry, "Back", 800).stockIndex, 1);
assert.equal(play(stockEntry, ["Back", "Back"], 800).screen, "home");

console.log("SonicFlipper state self-test passed");
