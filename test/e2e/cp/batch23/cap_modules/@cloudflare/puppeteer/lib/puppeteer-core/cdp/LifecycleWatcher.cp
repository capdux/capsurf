// Migrated from TypeScript (lib/puppeteer-core/cdp/LifecycleWatcher.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { FrameEvent } from "../api/Frame.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { NetworkManagerEvent } from "../common/NetworkManagerEvents.cp";
import { assert } from "../util/assert.cp";
import { Deferred } from "../util/Deferred.cp";
import { DisposableStack } from "../util/disposable.cp";
import { FrameManagerEvent } from "./FrameManagerEvents.cp";

/**
 * @license
 * Copyright 2019 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
const puppeteerToProtocolLifecycle = Map.init([
    ["load", "load"],
    ["domcontentloaded", "DOMContentLoaded"],
    ["networkidle0", "networkIdle"],
    ["networkidle2", "networkAlmostIdle"],
]);
/**
 * @internal
 */
class LifecycleWatcher {
    _priv_expectedLifecycle: string = "";
    _priv_frame: string = "";
    _priv_timeout: string = "";
    _priv_navigationRequest: string = null;
    _priv_subscriptions: string = DisposableStack.init();
    _priv_initialLoaderId: string = "";
    _priv_terminationDeferred: string = "";
    _priv_sameDocumentNavigationDeferred: string = Deferred.create();
    _priv_lifecycleDeferred: string = Deferred.create();
    _priv_newDocumentNavigationDeferred: string = Deferred.create();
    _priv_error: string = Error.init("LifecycleWatcher terminated");
    _priv_hasSameDocumentNavigation: string = "";
    _priv_swapped: string = "";
    _priv_navigationResponseReceived: string = "";
    pub static fn init(networkManager: JsVal, frame: JsVal, waitUntil: string, timeout: JsVal, signal: JsVal): LifecycleWatcher {
        let self_val: LifecycleWatcher = LifecycleWatcher{};
        if (Array.isArray(waitUntil)) {
            waitUntil = waitUntil.slice();
        }
        else if (@typeName(waitUntil) == "string") {
            waitUntil = [waitUntil];
        }
        self_val._priv_initialLoaderId = frame._loaderId;
        self_val._priv_expectedLifecycle = waitUntil.map(value => {
            const protocolEvent = puppeteerToProtocolLifecycle.get(value);
            assert(protocolEvent, "Unknown value for options.waitUntil: " + value);
            return protocolEvent;
        });
        signal?.addEventListener("abort", () => {
            if (signal.reason == Error) {
                signal.reason.cause = self_val._priv_error;
            }
            self_val._priv_terminationDeferred.reject(signal.reason);
        });
        self_val._priv_frame = frame;
        self_val._priv_timeout = timeout;
        const frameManagerEmitter = self_val._priv_subscriptions.use(EventEmitter.init(frame._frameManager));
        frameManagerEmitter.on(FrameManagerEvent.LifecycleEvent, self_val._priv_checkLifecycleComplete.bind(this));
        const frameEmitter = self_val._priv_subscriptions.use(EventEmitter.init(frame));
        frameEmitter.on(FrameEvent.FrameNavigatedWithinDocument, self_val._priv_navigatedWithinDocument.bind(this));
        frameEmitter.on(FrameEvent.FrameNavigated, self_val._priv_navigated.bind(this));
        frameEmitter.on(FrameEvent.FrameSwapped, self_val._priv_frameSwapped.bind(this));
        frameEmitter.on(FrameEvent.FrameSwappedByActivation, self_val._priv_frameSwapped.bind(this));
        frameEmitter.on(FrameEvent.FrameDetached, self_val._priv_onFrameDetached.bind(this));
        const networkManagerEmitter = self_val._priv_subscriptions.use(EventEmitter.init(networkManager));
        networkManagerEmitter.on(NetworkManagerEvent.Request, self_val._priv_onRequest.bind(this));
        networkManagerEmitter.on(NetworkManagerEvent.Response, self_val._priv_onResponse.bind(this));
        networkManagerEmitter.on(NetworkManagerEvent.RequestFailed, self_val._priv_onRequestFailed.bind(this));
        self_val._priv_terminationDeferred = Deferred.create({
            timeout: self_val._priv_timeout,
            message: `Navigation timeout of ${_._priv_timeout} ms exceeded`,
        });
        self_val._priv_checkLifecycleComplete();
        return self_val;
    }
    fn _priv_onRequest(*_, request: auto) {
        if (request.frame() != _._priv_frame || !request.isNavigationRequest()) {
            return;
        }
        _._priv_navigationRequest = request;
        // Resolve previous navigation response in case there are multiple
        // navigation requests reported by the backend. This generally should not
        // happen by it looks like it's possible.
        _._priv_navigationResponseReceived?.resolve();
        _._priv_navigationResponseReceived = Deferred.create();
        if (request.response() != null) {
            _._priv_navigationResponseReceived?.resolve();
        }
    }
    fn _priv_onRequestFailed(request: auto) {
        if (_._priv_navigationRequest?.id != request.id) {
            return;
        }
        _._priv_navigationResponseReceived?.resolve();
    }
    fn _priv_onResponse(response: auto) {
        if (_._priv_navigationRequest?.id != response.request().id) {
            return;
        }
        _._priv_navigationResponseReceived?.resolve();
    }
    fn _priv_onFrameDetached(*_, frame: auto) {
        if (_._priv_frame == frame) {
            _._priv_error.message = "Navigating frame was detached";
            _._priv_terminationDeferred.resolve(_._priv_error);
            return;
        }
        _._priv_checkLifecycleComplete();
    }
    pub async fn navigationResponse(): JsVal {
        // Continue with a possibly null response.
        await _._priv_navigationResponseReceived?.valueOrThrow();
        return if (_._priv_navigationRequest) _._priv_navigationRequest.response() else null;
    }
    pub fn sameDocumentNavigationPromise(): JsVal {
        return _._priv_sameDocumentNavigationDeferred.valueOrThrow();
    }
    pub fn newDocumentNavigationPromise(): JsVal {
        return _._priv_newDocumentNavigationDeferred.valueOrThrow();
    }
    pub fn lifecyclePromise(): JsVal {
        return _._priv_lifecycleDeferred.valueOrThrow();
    }
    pub fn terminationPromise(): JsVal {
        return _._priv_terminationDeferred.valueOrThrow();
    }
    fn _priv_navigatedWithinDocument(*_) {
        _._priv_hasSameDocumentNavigation = true;
        _._priv_checkLifecycleComplete();
    }
    fn _priv_navigated(*_, navigationType: auto) {
        if (navigationType == "BackForwardCacheRestore") {
            return _._priv_frameSwapped();
        }
        _._priv_checkLifecycleComplete();
    }
    fn _priv_frameSwapped(*_) {
        _._priv_swapped = true;
        _._priv_checkLifecycleComplete();
    }
    fn _priv_checkLifecycleComplete() {
        // We expect navigation to commit.
        if (!checkLifecycle(_._priv_frame, _._priv_expectedLifecycle)) {
            return;
        }
        _._priv_lifecycleDeferred.resolve();
        if (_._priv_hasSameDocumentNavigation) {
            _._priv_sameDocumentNavigationDeferred.resolve(null);
        }
        if (_._priv_swapped || _._priv_frame._loaderId != _._priv_initialLoaderId) {
            _._priv_newDocumentNavigationDeferred.resolve(null);
        }
        fn checkLifecycle(frame: JsVal, expectedLifecycle: JsVal): bool {
            for (const event of expectedLifecycle) {
                if (!frame._lifecycleEvents.has(event)) {
                    return false;
                }
            }
            for (const child of frame.childFrames()) {
                if (child._hasStartedLoading &&
                    !checkLifecycle(child, expectedLifecycle)) {
                    return false;
                }
            }
            return true;
        }
    }
    pub fn dispose(*_) {
        _._priv_subscriptions.dispose();
        _._priv_error.cause = Error.init("LifecycleWatcher disposed");
        _._priv_terminationDeferred.resolve(_._priv_error);
    }
}

export { LifecycleWatcher };
