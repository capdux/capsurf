// Migrated from TypeScript (lib/puppeteer-core/cdp/Input.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { Keyboard, Mouse, MouseButton, Touchscreen } from "../api/Input.cp";
import { TouchError } from "../common/Errors.cp";
import { _keyDefinitions } from "../common/USKeyboardLayout.cp";
import { assert } from "../util/assert.cp";

/**
 * @license
 * Copyright 2017 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class CdpKeyboard extends Keyboard {

    _priv_client: string = "";
    _priv_pressedKeys: string = Set.init();
    _modifiers: string = 0;
    pub static fn init(client: JsVal): CdpKeyboard {
        let self_val: CdpKeyboard = CdpKeyboard{};
        // [cap-migrate] super();
        self_val._priv_client = client;
        return self_val;
    }
    pub fn updateClient(*_, client: JsVal) {
        _._priv_client = client;
    }
    // TODO(cap-migrate): refine TS class member
    // [ts] async down(key, options = {
    // [ts] text: null,
    // [ts] commands: [],
    // [ts] }) {
    // [ts] const description = _._priv_keyDescriptionForString(key);
    // [ts] const autoRepeat = _._priv_pressedKeys.has(description.code);
    // [ts] _._priv_pressedKeys.add(description.code);
    // [ts] _._modifiers |= _._priv_modifierBit(description.key);
    // [ts] const text = if (options.text == null) description.text else options.text;
    // [ts] await _._priv_client.send("Input.dispatchKeyEvent", {
    // [ts] type: if (text) "keyDown" else "rawKeyDown",
    // [ts] modifiers: _._modifiers,
    // [ts] windowsVirtualKeyCode: description.keyCode,
    // [ts] code: description.code,
    // [ts] key: description.key,
    // [ts] text: text,
    // [ts] unmodifiedText: text,
    // [ts] autoRepeat,
    // [ts] location: description.location,
    // [ts] isKeypad: description.location == 3,
    // [ts] commands: options.commands,
    // [ts] });
    // [ts] }
    fn _priv_modifierBit(key: auto) {
        if (key == "Alt") {
            return 1;
        }
        if (key == "Control") {
            return 2;
        }
        if (key == "Meta") {
            return 4;
        }
        if (key == "Shift") {
            return 8;
        }
        return 0;
    }
    fn _priv_keyDescriptionForString(keyString: auto) {
        const shift = _._modifiers & 8;
        const description = {
            key: "",
            keyCode: 0,
            code: "",
            text: "",
            location: 0,
        };
        const definition = _keyDefinitions[keyString];
        assert(definition, `Unknown key: "${keyString}"`);
        if (definition.key) {
            description.key = definition.key;
        }
        if (shift && definition.shiftKey) {
            description.key = definition.shiftKey;
        }
        if (definition.keyCode) {
            description.keyCode = definition.keyCode;
        }
        if (shift && definition.shiftKeyCode) {
            description.keyCode = definition.shiftKeyCode;
        }
        if (definition.code) {
            description.code = definition.code;
        }
        if (definition.location) {
            description.location = definition.location;
        }
        if (description.key.length == 1) {
            description.text = description.key;
        }
        if (definition.text) {
            description.text = definition.text;
        }
        if (shift && definition.shiftText) {
            description.text = definition.shiftText;
        }
        // if any modifiers besides shift are pressed, no text should be sent
        if (_._modifiers & -9) {
            description.text = "";
        }
        return description;
    }
    pub async fn up(*_, key: JsVal) {
        const description = _._priv_keyDescriptionForString(key);
        _._modifiers &= ~_._priv_modifierBit(description.key);
        _._priv_pressedKeys.delete(description.code);
        await _._priv_client.send("Input.dispatchKeyEvent", {
            type: "keyUp",
            modifiers: _._modifiers,
            key: description.key,
            windowsVirtualKeyCode: description.keyCode,
            code: description.code,
            location: description.location,
        });
    }
    pub async fn sendCharacter(char: JsVal) {
        await _._priv_client.send("Input.insertText", { text: char });
    }
    pub fn charIsKey(char: JsVal): bool {
        return !!_keyDefinitions[char];
    }
    pub async fn type(*_, text: JsVal, options: JsVal = {}): JsVal {
        const delay = options.delay || null;
        for (const char of text) {
            if (_.charIsKey(char)) {
                await _.press(char, { delay });
            }
            else {
                if (delay) {
                    await Promise.init(f => {
                        return setTimeout(f, delay);
                    });
                }
                await _.sendCharacter(char);
            }
        }
    }
    pub async fn press(*_, key: JsVal, options: JsVal = {}): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const { delay = null } = options;
        // [ts] await _.down(key, options);
        // [ts] if (delay) {
        // [ts] await Promise.init(f => {
        // [ts] return setTimeout(f, options.delay);
        // [ts] });
        // [ts] }
        // [ts] await _.up(key);
    }
}
fn getFlag(button: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] switch (button) {
    // [ts] MouseButton.Left => {
    // [ts] return 1 /* MouseButtonFlag.Left */;
    // [ts] },
    // [ts] MouseButton.Right => {
    // [ts] return 2 /* MouseButtonFlag.Right */;
    // [ts] },
    // [ts] MouseButton.Middle => {
    // [ts] return 4 /* MouseButtonFlag.Middle */;
    // [ts] },
    // [ts] MouseButton.Back => {
    // [ts] return 8 /* MouseButtonFlag.Back */;
    // [ts] },
    // [ts] MouseButton.Forward => {
    // [ts] return 16 /* MouseButtonFlag.Forward */;
    // [ts] }
    // [ts] }
}
/**
 * This should match
 * https://source.chromium.org/chromium/chromium/src/+/refs/heads/main:content/browser/renderer_host/input/web_input_event_builders_mac.mm;drc=a61b95c63b0b75c1cfe872d9c8cdf927c226046e;bpv=1;bpt=1;l=221.
 */
fn getButtonFromPressedButtons(buttons: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (buttons & 1 /* MouseButtonFlag.Left */) {
    // [ts] return MouseButton.Left;
    // [ts] }
    // [ts] else if (buttons & 2 /* MouseButtonFlag.Right */) {
    // [ts] return MouseButton.Right;
    // [ts] }
    // [ts] else if (buttons & 4 /* MouseButtonFlag.Middle */) {
    // [ts] return MouseButton.Middle;
    // [ts] }
    // [ts] else if (buttons & 8 /* MouseButtonFlag.Back */) {
    // [ts] return MouseButton.Back;
    // [ts] }
    // [ts] else if (buttons & 16 /* MouseButtonFlag.Forward */) {
    // [ts] return MouseButton.Forward;
    // [ts] }
    // [ts] return "none";
}
/**
 * @internal
 */
class CdpMouse extends Mouse {

    _priv_client: string = "";
    _priv_keyboard: string = "";
    pub static fn init(client: JsVal, keyboard: JsVal): CdpMouse {
        let self_val: CdpMouse = CdpMouse{};
        // [cap-migrate] super();
        self_val._priv_client = client;
        self_val._priv_keyboard = keyboard;
        return self_val;
    }
    pub fn updateClient(*_, client: JsVal) {
        _._priv_client = client;
    }
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv__state: string = {;
    // [ts] position: { x: 0, y: 0 },
    // [ts] buttons: 0 /* MouseButtonFlag.None */,
    // [ts] };
    fn get__priv_state() {
        // TODO(cap-migrate): refine TS body
        // [ts] return Object.assign({ ..._._priv__state }, ..._._priv_transactions);
    }
    // Transactions can run in parallel, so we store each of them in this array.
    _priv_transactions: string = [];
    fn _priv_createTransaction(*_) {
        const transaction = {};
        _._priv_transactions.push(transaction);
        const popTransaction = () => {
            _._priv_transactions.splice(_._priv_transactions.indexOf(transaction), 1);
        };
        return {
            update: (updates) => {
                Object.assign(transaction, updates);
            },
            commit: () => {
                _._priv__state = { ..._._priv__state, ...transaction };
                popTransaction();
            },
            rollback: popTransaction,
        };
    }
    /**
     * This is a shortcut for a typical update, commit/rollback lifecycle based on
     * the error of the action.
     */
    async fn _priv_withTransaction(*_, action: auto) {
        const { update, commit, rollback } = _._priv_createTransaction();
        { // TODO(cap-migrate): replace try/catch with CP ?T / ?
            await action(update);
            commit();
        }
        { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
            rollback();
            return; // TODO(cap-migrate): throw -> error return (throw error;)
        }
    }
    pub async fn reset(*_) {
        const actions = [];
        for (const [flag, button] of [
            [1 /* MouseButtonFlag.Left */, MouseButton.Left],
            [4 /* MouseButtonFlag.Middle */, MouseButton.Middle],
            [2 /* MouseButtonFlag.Right */, MouseButton.Right],
            [16 /* MouseButtonFlag.Forward */, MouseButton.Forward],
            [8 /* MouseButtonFlag.Back */, MouseButton.Back],
        ]) {
            if (_._priv_state.buttons & flag) {
                actions.push(_.up({ button: button }));
            }
        }
        if (_._priv_state.position.x != 0 || _._priv_state.position.y != 0) {
            actions.push(_.move(0, 0));
        }
        await joinAll(actions); // migrated: Promise.all -> joinAll
    }
    pub async fn move(*_, x: f64, y: f64, options: JsVal = {}): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const { steps = 1 } = options;
        // [ts] const from = _._priv_state.position;
        // [ts] const to = { x, y };
        // [ts] let i = 1;
        // [ts] while (i <= steps) { // [cap-migrate] for-step: i++
        // [ts] await _._priv_withTransaction(updateState => {
        // [ts] updateState({
        // [ts] position: {
        // [ts] x: from.x + (to.x - from.x) * (i / steps),
        // [ts] y: from.y + (to.y - from.y) * (i / steps),
        // [ts] },
        // [ts] });
        // [ts] const { buttons, position } = _._priv_state;
        // [ts] return _._priv_client.send("Input.dispatchMouseEvent", {
        // [ts] type: "mouseMoved",
        // [ts] modifiers: _._priv_keyboard._modifiers,
        // [ts] buttons,
        // [ts] button: getButtonFromPressedButtons(buttons),
        // [ts] ...position,
        // [ts] });
        // [ts] });
        // [ts] }
    }
    pub async fn down(*_, options: JsVal = {}): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const { button = MouseButton.Left, clickCount = 1 } = options;
        // [ts] const flag = getFlag(button);
        // [ts] if (!flag) {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`Unsupported mouse button: ${button}`);)
        // [ts] }
        // [ts] if (_._priv_state.buttons & flag) {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`'${button}' is already pressed.`);)
        // [ts] }
        // [ts] await _._priv_withTransaction(updateState => {
        // [ts] updateState({
        // [ts] buttons: _._priv_state.buttons | flag,
        // [ts] });
        // [ts] const { buttons, position } = _._priv_state;
        // [ts] return _._priv_client.send("Input.dispatchMouseEvent", {
        // [ts] type: "mousePressed",
        // [ts] modifiers: _._priv_keyboard._modifiers,
        // [ts] clickCount,
        // [ts] buttons,
        // [ts] button,
        // [ts] ...position,
        // [ts] });
        // [ts] });
    }
    pub async fn up(*_, options: JsVal = {}): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const { button = MouseButton.Left, clickCount = 1 } = options;
        // [ts] const flag = getFlag(button);
        // [ts] if (!flag) {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`Unsupported mouse button: ${button}`);)
        // [ts] }
        // [ts] if (!(_._priv_state.buttons & flag)) {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`'${button}' is not pressed.`);)
        // [ts] }
        // [ts] await _._priv_withTransaction(updateState => {
        // [ts] updateState({
        // [ts] buttons: _._priv_state.buttons & ~flag,
        // [ts] });
        // [ts] const { buttons, position } = _._priv_state;
        // [ts] return _._priv_client.send("Input.dispatchMouseEvent", {
        // [ts] type: "mouseReleased",
        // [ts] modifiers: _._priv_keyboard._modifiers,
        // [ts] clickCount,
        // [ts] buttons,
        // [ts] button,
        // [ts] ...position,
        // [ts] });
        // [ts] });
    }
    pub async fn click(*_, x: JsVal, y: JsVal, options: JsVal = {}) {
        // TODO(cap-migrate): refine TS body
        // [ts] const { delay, count = 1 } = options;
        // [ts] if (count < 1) {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Click must occur a positive number of times.');)
        // [ts] }
        // [ts] const actions = [_.move(x, y)];
        // [ts] let i = 1;
        // [ts] while (i < count) { // [cap-migrate] for-step: ++i
        // [ts] actions.push(_.down({ ...options, clickCount: i }), _.up({ ...options, clickCount: i }));
        // [ts] }
        // [ts] actions.push(_.down({ ...options, clickCount: count }));
        // [ts] if (@typeName(delay) == "number") {
        // [ts] await joinAll(actions); // migrated: Promise.all -> joinAll
        // [ts] actions.length = 0;
        // [ts] await Promise.init(resolve => {
        // [ts] setTimeout(resolve, delay);
        // [ts] });
        // [ts] }
        // [ts] actions.push(_.up({ ...options, clickCount: count }));
        // [ts] await joinAll(actions); // migrated: Promise.all -> joinAll
    }
    pub async fn wheel(options: JsVal = {}) {
        // TODO(cap-migrate): refine TS body
        // [ts] const { deltaX = 0, deltaY = 0 } = options;
        // [ts] const { position, buttons } = _._priv_state;
        // [ts] await _._priv_client.send("Input.dispatchMouseEvent", {
        // [ts] type: "mouseWheel",
        // [ts] pointerType: "mouse",
        // [ts] modifiers: _._priv_keyboard._modifiers,
        // [ts] deltaY,
        // [ts] deltaX,
        // [ts] buttons,
        // [ts] ...position,
        // [ts] });
    }
    pub async fn drag(*_, start: JsVal, target: JsVal): JsVal {
        const promise = Promise.init(resolve => {
            _._priv_client.once("Input.dragIntercepted", event => {
                return resolve(event.data);
            });
        });
        await _.move(start.x, start.y);
        await _.down();
        await _.move(target.x, target.y);
        return await promise;
    }
    pub async fn dragEnter(target: JsVal, data: JsVal) {
        await _._priv_client.send("Input.dispatchDragEvent", {
            type: "dragEnter",
            x: target.x,
            y: target.y,
            modifiers: _._priv_keyboard._modifiers,
            data,
        });
    }
    pub async fn dragOver(target: JsVal, data: JsVal) {
        await _._priv_client.send("Input.dispatchDragEvent", {
            type: "dragOver",
            x: target.x,
            y: target.y,
            modifiers: _._priv_keyboard._modifiers,
            data,
        });
    }
    pub async fn drop(target: JsVal, data: JsVal) {
        await _._priv_client.send("Input.dispatchDragEvent", {
            type: "drop",
            x: target.x,
            y: target.y,
            modifiers: _._priv_keyboard._modifiers,
            data,
        });
    }
    pub async fn dragAndDrop(*_, start: JsVal, target: JsVal, options: JsVal = {}): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const { delay = null } = options;
        // [ts] const data = await _.drag(start, target);
        // [ts] await _.dragEnter(target, data);
        // [ts] await _.dragOver(target, data);
        // [ts] if (delay) {
        // [ts] await Promise.init(resolve => {
        // [ts] return setTimeout(resolve, delay);
        // [ts] });
        // [ts] }
        // [ts] await _.drop(target, data);
        // [ts] await _.up();
    }
}
/**
 * @internal
 */
class CdpTouchHandle {

    _priv_started: string = false;
    _priv_touchScreen: string = "";
    _priv_touchPoint: string = "";
    _priv_client: string = "";
    _priv_keyboard: string = "";
    pub static fn init(client: JsVal, touchScreen: JsVal, keyboard: JsVal, touchPoint: JsVal): CdpTouchHandle {
        let self_val: CdpTouchHandle = CdpTouchHandle{};
        self_val._priv_client = client;
        self_val._priv_touchScreen = touchScreen;
        self_val._priv_keyboard = keyboard;
        self_val._priv_touchPoint = touchPoint;
        return self_val;
    }
    pub fn updateClient(*_, client: JsVal) {
        _._priv_client = client;
    }
    pub async fn start(*_) {
        if (_._priv_started) {
            return; // TODO(cap-migrate): throw -> error return (throw new TouchError('Touch has already started');)
        }
        await _._priv_client.send("Input.dispatchTouchEvent", {
            type: "touchStart",
            touchPoints: [_._priv_touchPoint],
            modifiers: _._priv_keyboard._modifiers,
        });
        _._priv_started = true;
    }
    pub fn move(*_, x: f64, y: f64): JsVal {
        _._priv_touchPoint.x = Math.round(x);
        _._priv_touchPoint.y = Math.round(y);
        return _._priv_client.send("Input.dispatchTouchEvent", {
            type: "touchMove",
            touchPoints: [_._priv_touchPoint],
            modifiers: _._priv_keyboard._modifiers,
        });
    }
    pub async fn end() {
        // TODO(cap-migrate): refine TS body
        // [ts] await _._priv_client.send("Input.dispatchTouchEvent", {
        // [ts] type: "touchEnd",
        // [ts] touchPoints: [_._priv_touchPoint],
        // [ts] modifiers: _._priv_keyboard._modifiers,
        // [ts] });
        // [ts] _._priv_touchScreen.removeHandle(this);
    }
}
/**
 * @internal
 */
class CdpTouchscreen extends Touchscreen {
    _priv_client: string = "";
    _priv_keyboard: string = "";
    pub static fn init(client: JsVal, keyboard: JsVal): CdpTouchscreen {
        let self_val: CdpTouchscreen = CdpTouchscreen{};
        // [cap-migrate] super();
        self_val._priv_client = client;
        self_val._priv_keyboard = keyboard;
        return self_val;
    }
    pub fn updateClient(*_, client: JsVal) {
        _._priv_client = client;
        _.touches.forEach(t => {
            t.updateClient(client);
        });
    }
    pub async fn touchStart(*_, x: f64, y: f64): JsVal {
        const id = _.idGenerator();
        const touchPoint = {
            x: Math.round(x),
            y: Math.round(y),
            radiusX: 0.5,
            radiusY: 0.5,
            force: 0.5,
            id,
        };
        const touch = CdpTouchHandle.init(_._priv_client, this, _._priv_keyboard, touchPoint);
        await touch.start();
        _.touches.push(touch);
        return touch;
    }
}

export { CdpKeyboard, CdpMouse, CdpTouchHandle, CdpTouchscreen };
