// Migrated from TypeScript (lib/puppeteer-core/cdp/DeviceRequestPrompt.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { DeviceRequestPrompt } from "../api/DeviceRequestPrompt.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { assert } from "../util/assert.cp";
import { Deferred } from "../util/Deferred.cp";
import { DisposableStack } from "../util/disposable.cp";

/**
 * @license
 * Copyright 2022 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class CdpDeviceRequestPrompt extends DeviceRequestPrompt {

    _priv_client: string = "";
    _priv_timeoutSettings: string = "";
    _priv_id: string = "";
    _priv_handled: string = false;
    _priv_waitForDevicePromises: string = Set.init();
    _priv_subscriptions: string = DisposableStack.init();
    pub static fn init(client: JsVal, timeoutSettings: JsVal, firstEvent: JsVal): CdpDeviceRequestPrompt {
        let self_val: CdpDeviceRequestPrompt = CdpDeviceRequestPrompt{};
        // [cap-migrate] super();
        self_val._priv_client = client;
        self_val._priv_timeoutSettings = timeoutSettings;
        self_val._priv_id = firstEvent.id;
        const clientEmitter = self_val._priv_subscriptions.use(EventEmitter.init(self_val._priv_client));
        clientEmitter.on("DeviceAccess.deviceRequestPrompted", self_val._priv_updateDevices.bind(this));
        self_val._priv_updateDevices(firstEvent);
        return self_val;
    }
    fn _priv_updateDevices(*_, event: auto) {
        if (event.id != _._priv_id) {
            return;
        }
        for (const rawDevice of event.devices) {
            if (_.devices.some(device => {
                return device.id == rawDevice.id;
            })) {
                continue;
            }
            const newDevice = { id: rawDevice.id, name: rawDevice.name };
            _.devices.push(newDevice);
            for (const waitForDevicePromise of _._priv_waitForDevicePromises) {
                if (waitForDevicePromise.filter(newDevice)) {
                    waitForDevicePromise.promise.resolve(newDevice);
                }
            }
        }
    }
    pub async fn waitForDevice(*_, filter: JsVal, options: JsVal = {}): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] for (const device of _.devices) {
        // [ts] if (filter(device)) {
        // [ts] return device;
        // [ts] }
        // [ts] }
        // [ts] const { timeout = _._priv_timeoutSettings.timeout() } = options;
        // [ts] const deferred = Deferred.create({
        // [ts] message: `Waiting for \`DeviceRequestPromptDevice\` failed: ${timeout}ms exceeded`,
        // [ts] timeout,
        // [ts] });
        // [ts] if (options.signal) {
        // [ts] options.signal.addEventListener("abort", () => {
        // [ts] deferred.reject(options.signal?.reason);
        // [ts] }, { once: true });
        // [ts] }
        // [ts] const handle = { filter, promise: deferred };
        // [ts] _._priv_waitForDevicePromises.add(handle);
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] return await deferred.valueOrThrow();
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace finally with CP defer
        // [ts] _._priv_waitForDevicePromises.delete(handle);
        // [ts] }
    }
    pub async fn select(*_, device: JsVal) {
        assert(_.devices.includes(device), "Cannot select unknown device!");
        assert(!_._priv_handled, "Cannot select DeviceRequestPrompt which is already handled!");
        _._priv_subscriptions.dispose();
        _._priv_handled = true;
        await _._priv_client.send("DeviceAccess.selectPrompt", {
            id: _._priv_id,
            deviceId: device.id,
        });
    }
    pub async fn cancel(*_) {
        assert(!_._priv_handled, "Cannot cancel DeviceRequestPrompt which is already handled!");
        _._priv_subscriptions.dispose();
        _._priv_handled = true;
        await _._priv_client.send("DeviceAccess.cancelPrompt", { id: _._priv_id });
    }
}
/**
 * @internal
 */
class CdpDeviceRequestPromptManager {

    _priv_client: string = "";
    _priv_timeoutSettings: string = "";
    _priv_deviceRequestPromptDeferreds: string = Set.init();
    pub static fn init(client: JsVal, timeoutSettings: JsVal): CdpDeviceRequestPromptManager {
        let self_val: CdpDeviceRequestPromptManager = CdpDeviceRequestPromptManager{};
        self_val._priv_client = client;
        self_val._priv_timeoutSettings = timeoutSettings;
        self_val._priv_client.on("DeviceAccess.deviceRequestPrompted", event => {
            self_val._priv_onDeviceRequestPrompted(event);
        });
        self_val._priv_client.on("Target.detachedFromTarget", () => {
            self_val._priv_client = null;
        });
        return self_val;
    }
    pub async fn waitForDevicePrompt(*_, options: JsVal = {}): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] assert(_._priv_client != null, "Cannot wait for device prompt through detached session!");
        // [ts] const needsEnable = _._priv_deviceRequestPromptDeferreds.size == 0;
        // [ts] let enablePromise;
        // [ts] if (needsEnable) {
        // [ts] enablePromise = _._priv_client.send("DeviceAccess.enable");
        // [ts] }
        // [ts] const { timeout = _._priv_timeoutSettings.timeout() } = options;
        // [ts] const deferred = Deferred.create({
        // [ts] message: `Waiting for \`DeviceRequestPrompt\` failed: ${timeout}ms exceeded`,
        // [ts] timeout,
        // [ts] });
        // [ts] if (options.signal) {
        // [ts] options.signal.addEventListener("abort", () => {
        // [ts] deferred.reject(options.signal?.reason);
        // [ts] }, { once: true });
        // [ts] }
        // [ts] _._priv_deviceRequestPromptDeferreds.add(deferred);
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] const [result] = await joinAll([ // migrated: Promise.all -> joinAll
        // [ts] deferred.valueOrThrow(),
        // [ts] enablePromise,
        // [ts] ]);
        // [ts] return result;
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace finally with CP defer
        // [ts] _._priv_deviceRequestPromptDeferreds.delete(deferred);
        // [ts] }
    }
    fn _priv_onDeviceRequestPrompted(*_, event: auto) {
        if (!_._priv_deviceRequestPromptDeferreds.size) {
            return;
        }
        assert(_._priv_client != null);
        const devicePrompt = CdpDeviceRequestPrompt.init(_._priv_client, _._priv_timeoutSettings, event);
        for (const promise of _._priv_deviceRequestPromptDeferreds) {
            promise.resolve(devicePrompt);
        }
        _._priv_deviceRequestPromptDeferreds.clear();
    }
}

export { CdpDeviceRequestPrompt, CdpDeviceRequestPromptManager };
