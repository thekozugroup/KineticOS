"use strict";

const assert = require("node:assert/strict");
const { readFileSync } = require("node:fs");
const { runInThisContext } = require("node:vm");
const modelPath = require.resolve("./model.js");
const { home, advanced, stock, remotes, demoPin, lock, tick, input, presentTag, usbHostAction } =
    runInThisContext(readFileSync(modelPath, "utf8") + "\nKineticOS;", { filename: modelPath });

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
    ["Read NFC", { app: "NFC", args: "kinetic-read" }],
    ["Read RFID", { app: "125 kHz RFID", args: "kinetic-read" }],
    ["Remotes", { app: "Infrared", args: "kinetic-remotes" }],
    ["2FA Key", { app: "U2F", args: "kinetic-key" }],
    ["Advanced", undefined],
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

const remoteHub = play(appList, ["Down", "Down", "OK"], 400);
assert.equal(remoteHub.screen, "remotes");
assert.deepEqual(remoteHub.launch, home[2].launch);
assert.deepEqual(remotes.map(({ label }) => label), ["Saved", "TVs", "Audio", "Projectors", "A/C", "Fans"]);
assert.equal(tap(remoteHub, "Up", 700).remoteIndex, 5);
assert.deepEqual(remotes.at(-1).commands.map(({ label }) => label),
    ["Power", "Mode", "Speed+", "Speed-", "Rotate", "Timer"]);
for (const [index, remote] of remotes.entries()) {
    const grid = play(remoteHub, [...Array(index).fill("Down"), "OK"], 700);
    assert.equal(grid.screen, "commands");
    assert.equal(grid.remoteIndex, index);
    assert.equal(grid.commandIndex, 0);
    assert.equal(remote.commands[0].icon, "power");
    const returned = tap(grid, "Back", 1300);
    assert.equal(returned.screen, "remotes");
    assert.equal(returned.remoteIndex, index);
    assert.equal(tap(returned, "Back", 1400).screen, "home");
}

const grid = tap(remoteHub, "OK", 700);
assert.equal(play(grid, ["Up", "Left"], 800), grid);
const right = tap(grid, "Right", 800);
assert.equal(right.commandIndex, 1);
assert.equal(tap(right, "Right", 900), right);
assert.equal(input(right, "Down", 900, "repeat").commandIndex, 3);
const commands = play(right, ["Down", "Down", "Left"], 900);
assert.equal(commands.commandIndex, 4);
assert.equal(commands.commandFocusedAt, 1130);
assert.equal(remotes[commands.remoteIndex].commands[commands.commandIndex].label, "Switch television input");
assert.equal(tap(commands, "Down", 1200), commands);
assert.equal(tap(commands, "Up", 1200).commandIndex, 2);

const sending = input(commands, "OK", 1200, "press");
assert.equal(sending.sentUntil, 0);
assert.equal(input(sending, "OK", 1250, "long").sentUntil, 0);
const sent = input(sending, "OK", 1300, "short");
assert.equal(sent.sentUntil, 2500);
assert.equal(tick(sent, 2500).sentUntil, 0);
assert.equal(tap(sent, "Right", 1400).sentUntil, 0);
assert.equal(tap(sent, "Back", 1400).sentUntil, 0);

const securityKey = play(appList, ["Down", "Down", "Down", "OK"], 400);
assert.equal(securityKey.screen, "security-key");
assert.deepEqual(securityKey.launch, { app: "U2F", args: "kinetic-key" });
assert.equal(securityKey.keyStatus, "disconnected");
assert.equal(usbHostAction(appList), appList);
assert.equal(tap(securityKey, "OK", 900), securityKey);
const keyReady = usbHostAction(securityKey);
assert.equal(keyReady.keyStatus, "ready");
assert.equal(tap(keyReady, "OK", 900), keyReady);
const keyPending = usbHostAction(keyReady);
assert.equal(keyPending.keyStatus, "pending");
assert.equal(usbHostAction(keyPending), keyPending);
assert.equal(input(keyPending, "OK", 900, "long"), keyPending);
const keyApproved = tap(keyPending, "OK", 900);
assert.equal(keyApproved.keyStatus, "approved");
assert.equal(tap(keyApproved, "OK", 1000), keyApproved);
assert.equal(usbHostAction(keyApproved).keyStatus, "pending");
assert.equal(play(keyPending, ["Back", "OK"], 1000).keyStatus, "disconnected");

const advancedChoice = tap(appList, "Up", 400);
const advancedList = tap(advancedChoice, "OK", 500);
assert.equal(advancedList.screen, "advanced");
assert.equal(advancedList.launch, null);
assert.deepEqual(advanced, ["NFC", "125 kHz RFID", "Infrared", "Sub-GHz", "iButton", "GPIO", "Apps", "Settings"]);
for (const [index, app] of advanced.slice(0, -1).entries()) {
    const stockEntry = play(advancedList, [...Array(index).fill("Down"), "OK"], 600);
    assert.equal(stockEntry.screen, "stock-entry");
    assert.deepEqual(stockEntry.launch, { app });
    const returned = tap(stockEntry, "Back", 1400);
    assert.equal(returned.screen, "advanced");
    assert.equal(returned.advancedIndex, index);
}
const settings = tap(advancedList, "Up", 600);
assert.equal(settings.advancedIndex, advanced.length - 1);
const fromSettings = tap(settings, "OK", 700);
assert.equal(fromSettings.screen, "full-menu");
assert.deepEqual(fromSettings.launch, { menu: "loader_show_menu" });
assert.equal(stock[fromSettings.stockIndex], "Settings");
assert.deepEqual(tap(fromSettings, "OK", 800).launch, { app: "Settings" });
assert.equal(tap(fromSettings, "Back", 800).advancedIndex, settings.advancedIndex);

const legacy = input(advancedChoice, "OK", 600, "long");
assert.equal(legacy.screen, "legacy");
const fromLegacy = tap(legacy, "OK", 700);
assert.equal(fromLegacy.screen, "full-menu");
assert.equal(stock[fromLegacy.stockIndex], "Sub-GHz");
assert.equal(play(fromLegacy, ["Back", "Back"], 800).screen, "home");

console.log("KineticOS state self-test passed");
