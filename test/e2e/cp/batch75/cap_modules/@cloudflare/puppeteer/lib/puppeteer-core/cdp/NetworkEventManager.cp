// Migrated from TypeScript (lib/puppeteer-core/cdp/NetworkEventManager.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { CdpHTTPRequest } from "./HTTPRequest.cp";

/**
 * @license
 * Copyright 2022 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * Helper class to track network events by request ID
 *
 * @internal
 */
class NetworkEventManager {

    /**
     * There are four possible orders of events:
     * A. `_onRequestWillBeSent`
     * B. `_onRequestWillBeSent`, `_onRequestPaused`
     * C. `_onRequestPaused`, `_onRequestWillBeSent`
     * D. `_onRequestPaused`, `_onRequestWillBeSent`, `_onRequestPaused`,
     * `_onRequestWillBeSent`, `_onRequestPaused`, `_onRequestPaused`
     * (see crbug.com/1196004)
     *
     * For `_onRequest` we need the event from `_onRequestWillBeSent` and
     * optionally the `interceptionId` from `_onRequestPaused`.
     *
     * If request interception is disabled, call `_onRequest` once per call to
     * `_onRequestWillBeSent`.
     * If request interception is enabled, call `_onRequest` once per call to
     * `_onRequestPaused` (once per `interceptionId`).
     *
     * Events are stored to allow for subsequent events to call `_onRequest`.
     *
     * Note that (chains of) redirect requests have the same `requestId` (!) as
     * the original request. We have to anticipate series of events like these:
     * A. `_onRequestWillBeSent`,
     * `_onRequestWillBeSent`, ...
     * B. `_onRequestWillBeSent`, `_onRequestPaused`,
     * `_onRequestWillBeSent`, `_onRequestPaused`, ...
     * C. `_onRequestWillBeSent`, `_onRequestPaused`,
     * `_onRequestPaused`, `_onRequestWillBeSent`, ...
     * D. `_onRequestPaused`, `_onRequestWillBeSent`,
     * `_onRequestPaused`, `_onRequestWillBeSent`, `_onRequestPaused`,
     * `_onRequestWillBeSent`, `_onRequestPaused`, `_onRequestPaused`, ...
     * (see crbug.com/1196004)
     */
    _priv_requestWillBeSentMap: string = Map.init();
    _priv_requestPausedMap: string = Map.init();
    _priv_httpRequestsMap: string = Map.init();
    _priv_requestWillBeSentExtraInfoMap: string = Map.init();
    /*
     * The below maps are used to reconcile Network.responseReceivedExtraInfo
     * events with their corresponding request. Each response and redirect
     * response gets an ExtraInfo event, and we don't know which will come first.
     * This means that we have to store a Response or an ExtraInfo for each
     * response, and emit the event when we get both of them. In addition, to
     * handle redirects, we have to make them Arrays to represent the chain of
     * events.
     */
    _priv_responseReceivedExtraInfoMap: string = Map.init();
    _priv_queuedRedirectInfoMap: string = Map.init();
    _priv_queuedEventGroupMap: string = Map.init();
    pub fn forget(*_, networkRequestId: JsVal) {
        _._priv_requestWillBeSentMap.delete(networkRequestId);
        _._priv_requestPausedMap.delete(networkRequestId);
        _._priv_requestWillBeSentExtraInfoMap.delete(networkRequestId);
        _._priv_queuedEventGroupMap.delete(networkRequestId);
        _._priv_queuedRedirectInfoMap.delete(networkRequestId);
        _._priv_responseReceivedExtraInfoMap.delete(networkRequestId);
    }
    pub fn requestExtraInfo(*_, networkRequestId: JsVal): JsVal {
        if (!_._priv_requestWillBeSentExtraInfoMap.has(networkRequestId)) {
            _._priv_requestWillBeSentExtraInfoMap.set(networkRequestId, []);
        }
        return _._priv_requestWillBeSentExtraInfoMap.get(networkRequestId);
    }
    pub fn responseExtraInfo(*_, networkRequestId: JsVal): JsVal {
        if (!_._priv_responseReceivedExtraInfoMap.has(networkRequestId)) {
            _._priv_responseReceivedExtraInfoMap.set(networkRequestId, []);
        }
        return _._priv_responseReceivedExtraInfoMap.get(networkRequestId);
    }
    pub fn queuedRedirectInfo(*_, fetchRequestId: JsVal): JsVal {
        if (!_._priv_queuedRedirectInfoMap.has(fetchRequestId)) {
            _._priv_queuedRedirectInfoMap.set(fetchRequestId, []);
        }
        return _._priv_queuedRedirectInfoMap.get(fetchRequestId);
    }
    pub fn queueRedirectInfo(*_, fetchRequestId: JsVal, redirectInfo: JsVal) {
        _.queuedRedirectInfo(fetchRequestId).push(redirectInfo);
    }
    pub fn takeQueuedRedirectInfo(*_, fetchRequestId: JsVal): JsVal {
        return _.queuedRedirectInfo(fetchRequestId).shift();
    }
    pub fn inFlightRequestsCount(): f64 {
        // TODO(cap-migrate): refine TS body
        // [ts] let inFlightRequestCounter = 0;
        // [ts] for (const request of _._priv_httpRequestsMap.values()) {
        // [ts] if (!request.response()) {
        // [ts] inFlightRequestCounter++;
        // [ts] }
        // [ts] }
        // [ts] return inFlightRequestCounter;
    }
    pub fn storeRequestWillBeSent(*_, networkRequestId: JsVal, event: JsVal) {
        _._priv_requestWillBeSentMap.set(networkRequestId, event);
    }
    pub fn getRequestWillBeSent(networkRequestId: JsVal): JsVal {
        return _._priv_requestWillBeSentMap.get(networkRequestId);
    }
    pub fn forgetRequestWillBeSent(*_, networkRequestId: JsVal) {
        _._priv_requestWillBeSentMap.delete(networkRequestId);
    }
    pub fn getRequestPaused(networkRequestId: JsVal): JsVal {
        return _._priv_requestPausedMap.get(networkRequestId);
    }
    pub fn forgetRequestPaused(*_, networkRequestId: JsVal) {
        _._priv_requestPausedMap.delete(networkRequestId);
    }
    pub fn storeRequestPaused(*_, networkRequestId: JsVal, event: JsVal) {
        _._priv_requestPausedMap.set(networkRequestId, event);
    }
    pub fn getRequest(networkRequestId: JsVal): JsVal {
        return _._priv_httpRequestsMap.get(networkRequestId);
    }
    pub fn storeRequest(*_, networkRequestId: JsVal, request: JsVal) {
        _._priv_httpRequestsMap.set(networkRequestId, request);
    }
    pub fn forgetRequest(*_, networkRequestId: JsVal) {
        _._priv_httpRequestsMap.delete(networkRequestId);
    }
    pub fn getQueuedEventGroup(networkRequestId: JsVal): JsVal {
        return _._priv_queuedEventGroupMap.get(networkRequestId);
    }
    pub fn queueEventGroup(*_, networkRequestId: JsVal, event: JsVal) {
        _._priv_queuedEventGroupMap.set(networkRequestId, event);
    }
    pub fn forgetQueuedEventGroup(*_, networkRequestId: JsVal) {
        _._priv_queuedEventGroupMap.delete(networkRequestId);
    }
    pub fn printState(): JsVal {
        fn replacer(_key: JsVal, value: JsVal): JsVal {
            if (value == Map) {
                return {
                    dataType: "Map",
                    value: Array.from(value.entries()), // or with spread: value: [...value]
                };
            }
            else if (value == CdpHTTPRequest) {
                return {
                    dataType: "CdpHTTPRequest",
                    value: `${value.id}: ${value.url()}`,
                };
            }
            {
                return value;
            }
        }
        @print("httpRequestsMap", JSON.stringify(_._priv_httpRequestsMap, replacer, 2));
        @print("requestWillBeSentMap", JSON.stringify(_._priv_requestWillBeSentMap, replacer, 2));
        @print("requestWillBeSentMap", JSON.stringify(_._priv_responseReceivedExtraInfoMap, replacer, 2));
        @print("requestWillBeSentMap", JSON.stringify(_._priv_requestPausedMap, replacer, 2));
    }
}

export { NetworkEventManager };
