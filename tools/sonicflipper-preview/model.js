"use strict";

const Sonic = (() => {
    const home = [
        { label: "Read NFC", screen: "nfc-ready", launch: { app: "NFC", args: "sonic-read" } },
        { label: "Read RFID", screen: "rfid-ready", launch: { app: "125 kHz RFID", args: "sonic-read" } },
        { label: "Remotes", screen: "remotes", launch: { app: "Infrared", args: "sonic-remotes" } },
        { label: "Advanced", screen: "advanced", launch: { menu: "loader_show_menu" } },
    ];
    const stock = ["Sub-GHz", "125 kHz RFID", "NFC", "Infrared", "GPIO", "iButton", "Bad USB", "U2F", "Settings", "Apps"];
    const commands = ["Power", "Vol +", "Vol -"];
    const demoPin = ["Up", "Right", "Down", "Left"];
    const backWindow = 600;
    const longPress = 300;
    const pinIdle = 15000;

    function lock(pinEnabled = false) {
        return {
            screen: "locked", pinEnabled, pin: [], pinFailures: 0, pinExpires: 0,
            wrongUntil: 0, waitUntil: 0, backCount: 0, backUntil: 0,
            homeIndex: 0, stockIndex: 0, commandIndex: 0, sentUntil: 0, launch: null,
        };
    }

    function tick(state, now) {
        if (state.screen === "locked" && state.backCount && now > state.backUntil) {
            return { ...state, backCount: 0, backUntil: 0 };
        }
        if (state.screen === "pin" && now >= state.pinExpires) {
            return { ...state, screen: "locked", pin: [], wrongUntil: 0, pinExpires: 0 };
        }
        if (state.screen === "pin-wait" && now >= state.waitUntil) {
            return { ...state, screen: "pin", waitUntil: 0, pinExpires: now + pinIdle };
        }
        if (state.wrongUntil && now >= state.wrongUntil) return { ...state, wrongUntil: 0 };
        if (state.sentUntil && now >= state.sentUntil) return { ...state, sentUntil: 0 };
        return state;
    }

    function unlock(state) {
        return { ...lock(state.pinEnabled), screen: "home" };
    }

    function input(state, key, now, type = "short") {
        state = tick(state, now);
        if (state.screen === "locked") {
            if (state.pinEnabled) {
                if (type !== "press") return state;
                if (state.waitUntil > now) return { ...state, screen: "pin-wait" };
                return { ...state, screen: "pin", pinExpires: now + pinIdle };
            }
            if (key !== "Back") return { ...state, backCount: 0, backUntil: 0 };
            if (type !== "short") return state.backCount ? { ...state, backUntil: now + backWindow } : state;
            if (state.backCount === 2) return unlock(state);
            return { ...state, backCount: state.backCount + 1, backUntil: now + backWindow };
        }

        if (state.screen === "pin") {
            state = { ...state, pinExpires: now + pinIdle };
            if (type !== "short") return state;
            if (demoPin.includes(key) && state.pin.length < 10) {
                return { ...state, pin: [...state.pin, key] };
            }
            if (key === "Back") {
                if (state.pin.length) return { ...state, pin: [] };
                return { ...state, screen: "locked", wrongUntil: 0, pinExpires: 0 };
            }
            if (key === "OK" && state.pin.length >= 4) {
                if (state.pin.join() === demoPin.join()) return unlock(state);
                const failures = state.pinFailures + 1;
                const waitSeconds = failures <= 9 ? Math.max(0, failures - 3) * 30 : 180 + (failures - 9) * 60;
                return {
                    ...state, pin: [], pinFailures: failures,
                    screen: waitSeconds ? "pin-wait" : "pin",
                    wrongUntil: waitSeconds ? 0 : now + 3000,
                    waitUntil: waitSeconds ? now + waitSeconds * 1000 : 0,
                };
            }
            return state;
        }

        if (state.screen === "pin-wait") return state;
        if (type === "long" && key === "Up" &&
            (state.screen === "home" || state.screen === "idle")) {
            return { ...state, screen: "lock-menu", lockReturn: state.screen };
        }

        const repeatMove = type === "repeat" && (key === "Up" || key === "Down");
        if (type !== "short" && !repeatMove) return state;

        const step = key === "Down" ? 1 : key === "Up" ? -1 : 0;
        const cycle = (index, count) => (index + step + count) % count;
        switch (state.screen) {
            case "home":
                if (key === "Back") return { ...state, screen: "idle" };
                if (key === "OK") {
                    const { screen, launch } = home[state.homeIndex];
                    return { ...state, screen, launch, stockIndex: 0, commandIndex: 0, sentUntil: 0 };
                }
                return step ? { ...state, homeIndex: cycle(state.homeIndex, home.length) } : state;
            case "idle":
                return key === "OK" ? { ...state, screen: "home" } : state;
            case "lock-menu":
                if (key === "OK") return lock(state.pinEnabled);
                return key === "Back" ? { ...state, screen: state.lockReturn } : state;
            case "nfc-result":
            case "rfid-result":
                if (key === "OK") return { ...state, screen: state.screen.replace("result", "ready") };
                break;
            case "remotes":
                if (key === "OK") return { ...state, screen: "commands", commandIndex: 0 };
                break;
            case "commands":
                if (step) {
                    const commandIndex = Math.max(0, Math.min(commands.length - 1, state.commandIndex + step));
                    return { ...state, commandIndex, sentUntil: 0 };
                }
                if (key === "OK") return { ...state, sentUntil: now + 1200 };
                break;
            case "advanced":
                if (key === "OK") return { ...state, screen: "stock-entry" };
                if (step) return { ...state, stockIndex: cycle(state.stockIndex, stock.length) };
                break;
            case "stock-entry":
                if (key === "Back") return { ...state, screen: "advanced" };
                break;
        }

        return key === "Back" ? { ...state, screen: "home", launch: null, sentUntil: 0 } : state;
    }

    function presentTag(state) {
        if (state.screen === "nfc-ready") return { ...state, screen: "nfc-result" };
        if (state.screen === "rfid-ready") return { ...state, screen: "rfid-result" };
        return state;
    }

    function nextUpdate(state, now) {
        if (state.screen === "locked" && state.backCount) return state.backUntil + 1;
        if (state.screen === "pin") return Math.min(state.pinExpires, state.wrongUntil || Infinity);
        if (state.screen === "pin-wait") return Math.min(state.waitUntil, now + 250);
        return state.sentUntil || Infinity;
    }

    return { home, stock, commands, demoPin, longPress, lock, tick, input, presentTag, nextUpdate };
})();
