"use strict";

const KineticOS = (() => {
    // Labels mirror launcher_items in applications/services/desktop/views/desktop_view_main.c.
    const home = [
        { label: "Read NFC", screen: "nfc-ready", launch: { app: "NFC", args: "kinetic-read" } },
        { label: "Read RFID", screen: "rfid-ready", launch: { app: "125 kHz RFID", args: "kinetic-read" } },
        { label: "Remotes", screen: "remotes", launch: { app: "Infrared", args: "kinetic-remotes" } },
        { label: "2FA Key", screen: "security-key", launch: { app: "U2F", args: "kinetic-key" } },
        { label: "Advanced", screen: "advanced" },
    ];
    // `short` is the row label drawn beside a 12 px icon (39 px label budget, see documentation/UI-Kit.md).
    const advanced = ["NFC", "125 kHz RFID", "Infrared", "Sub-GHz", "iButton", "GPIO", "Apps", "Settings"];
    const advancedRows = {
        "NFC": { icon: "card" },
        "125 kHz RFID": { icon: "rfid", short: "RFID" },
        "Infrared": { icon: "remote", short: "IR" },
        "Sub-GHz": { icon: "radio" },
        "iButton": { icon: "ibutton" },
        "GPIO": { icon: "gpio" },
        "Apps": { icon: "apps" },
        "Settings": { icon: "sliders" },
    };
    const fullMenu = { menu: "loader_show_menu" };
    const stock = ["Sub-GHz", "125 kHz RFID", "NFC", "Infrared", "GPIO", "iButton", "Bad USB", "U2F", "Settings", "Apps"];
    const power = { label: "Power", icon: "power" };
    const mute = { label: "Mute", icon: "volume-x" };
    const volumeUp = { label: "Vol+", icon: "volume-3" };
    const volumeDown = { label: "Vol-", icon: "volume-1" };
    const remotes = [
        { label: "Saved", title: "Desk TV", commands: [
            power, mute, { ...volumeUp, label: "Volume up" }, { ...volumeDown, label: "Volume down" },
            { label: "Switch television input", icon: "switch" },
            { label: "Open menu", icon: "menu" },
        ] },
        { label: "TVs", title: "TV", commands: [
            power, mute, volumeUp, { label: "Ch+", icon: "arrow-up" },
            volumeDown, { label: "Ch-", icon: "arrow-down" },
        ] },
        { label: "Audio", title: "Audio player", commands: [
            power, mute, { label: "Play", icon: "play" }, { label: "Pause", icon: "pause" },
            { label: "Prev", icon: "arrow-left" }, { label: "Next", icon: "arrow-right" },
            volumeDown, volumeUp,
        ] },
        { label: "Projectors", title: "Projector", commands: [power, mute, volumeUp, volumeDown] },
        { label: "A/C", title: "AC", commands: [
            { label: "Off", icon: "power" }, { label: "Dry", icon: "wind" },
            { label: "Cool high", icon: "snowflake-solid" }, { label: "Heat high", icon: "sun-solid" },
            { label: "Cool low", icon: "snowflake" }, { label: "Heat low", icon: "sun" },
        ] },
        { label: "Fans", title: "Fans", commands: [
            power, { label: "Mode", icon: "sliders" },
            { label: "Speed+", icon: "plus" }, { label: "Speed-", icon: "minus" },
            { label: "Rotate", icon: "repeat" }, { label: "Timer", icon: "clock" },
        ] },
    ];
    const demoPin = ["Up", "Right", "Down", "Left"];
    const backWindow = 600;
    const longPress = 300;
    const pinIdle = 15000;

    function lock(pinEnabled = false) {
        return {
            screen: "locked", pinEnabled, pin: [], pinFailures: 0, pinExpires: 0,
            wrongUntil: 0, waitUntil: 0, backCount: 0, backUntil: 0,
            homeIndex: 0, advancedIndex: 0, stockIndex: 0, remoteIndex: 0, commandIndex: 0,
            commandFocusedAt: 0, sentUntil: 0, keyStatus: "disconnected", launch: null,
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
        const holdStock = type === "long" && key === "OK" &&
            state.screen === "home" && home[state.homeIndex].screen === "advanced";
        if (type !== "short" && !repeatMove && !holdStock) return state;

        const step = key === "Down" ? 1 : key === "Up" ? -1 : 0;
        const cycle = (index, count) => (index + step + count) % count;
        switch (state.screen) {
            case "home":
                if (key === "Back") return { ...state, screen: "idle" };
                if (key === "OK") {
                    if (holdStock) return { ...state, screen: "legacy", launch: null };
                    const { screen, launch = null } = home[state.homeIndex];
                    return { ...state, screen, launch, advancedIndex: 0, remoteIndex: 0, keyStatus: "disconnected" };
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
                if (key === "OK") return { ...state, screen: "commands", commandIndex: 0, commandFocusedAt: now };
                if (step) return { ...state, remoteIndex: cycle(state.remoteIndex, remotes.length) };
                break;
            case "commands": {
                if (key === "Back") return { ...state, screen: "remotes", sentUntil: 0 };
                if (key === "OK") return { ...state, sentUntil: now + 1200 };

                let commandIndex = state.commandIndex + step * 2;
                if (key === "Left" && commandIndex % 2 === 1) commandIndex--;
                if (key === "Right" && commandIndex % 2 === 0) commandIndex++;
                const count = remotes[state.remoteIndex].commands.length;
                if (commandIndex >= 0 && commandIndex < count && commandIndex !== state.commandIndex) {
                    return { ...state, commandIndex, commandFocusedAt: now, sentUntil: 0 };
                }
                return state;
            }
            case "security-key":
                if (key === "OK" && state.keyStatus === "pending") return { ...state, keyStatus: "approved" };
                break;
            case "advanced":
                if (key === "OK") {
                    const app = advanced[state.advancedIndex];
                    if (app === "Settings") {
                        return {
                            ...state, screen: "full-menu", launch: fullMenu, menuReturn: "advanced",
                            stockIndex: stock.indexOf(app),
                        };
                    }
                    return { ...state, screen: "stock-entry", stockReturn: "advanced", launch: { app } };
                }
                if (step) return { ...state, advancedIndex: cycle(state.advancedIndex, advanced.length) };
                break;
            case "legacy":
                if (key === "OK") {
                    return { ...state, screen: "full-menu", launch: fullMenu, menuReturn: "legacy", stockIndex: 0 };
                }
                break;
            case "full-menu":
                if (key === "OK") {
                    return {
                        ...state, screen: "stock-entry", stockReturn: "full-menu",
                        launch: { app: stock[state.stockIndex] },
                    };
                }
                if (key === "Back") return { ...state, screen: state.menuReturn, launch: null };
                if (step) return { ...state, stockIndex: cycle(state.stockIndex, stock.length) };
                break;
            case "stock-entry":
                if (key === "Back") {
                    return {
                        ...state, screen: state.stockReturn,
                        launch: state.stockReturn === "full-menu" ? fullMenu : null,
                    };
                }
                break;
        }

        return key === "Back" ? { ...state, screen: "home", launch: null, sentUntil: 0 } : state;
    }

    function presentTag(state) {
        if (state.screen === "nfc-ready") return { ...state, screen: "nfc-result" };
        if (state.screen === "rfid-ready") return { ...state, screen: "rfid-result" };
        return state;
    }

    function usbHostAction(state) {
        if (state.screen !== "security-key" || state.keyStatus === "pending") return state;
        return { ...state, keyStatus: state.keyStatus === "disconnected" ? "ready" : "pending" };
    }

    function nextUpdate(state, now) {
        if (state.screen === "locked" && state.backCount) return state.backUntil + 1;
        if (state.screen === "pin") return Math.min(state.pinExpires, state.wrongUntil || Infinity);
        if (state.screen === "pin-wait") return Math.min(state.waitUntil, now + 250);
        return state.sentUntil || Infinity;
    }

    return { home, advanced, advancedRows, stock, remotes, demoPin, longPress, lock, tick, input, presentTag, usbHostAction, nextUpdate };
})();
