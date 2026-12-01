// Migrated from TypeScript (lib/puppeteer-core/cdp/NetworkManager.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { CDPSessionEvent } from "../api/CDPSession.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { NetworkManagerEvent } from "../common/NetworkManagerEvents.cp";
import { isString } from "../common/util.cp";
import { assert } from "../util/assert.cp";
import { DisposableStack } from "../util/disposable.cp";
import { isErrorLike } from "../util/ErrorLike.cp";
import { isTargetClosedError } from "./Connection.cp";
import { CdpHTTPRequest } from "./HTTPRequest.cp";
import { CdpHTTPResponse } from "./HTTPResponse.cp";
import { NetworkEventManager } from "./NetworkEventManager.cp";

/**
 * @license
 * Copyright 2017 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class NetworkManager extends EventEmitter {

    _priv_frameManager: string = "";
    _priv_networkEventManager: string = NetworkEventManager.init();
    _priv_extraHTTPHeaders: string = "";
    _priv_credentials: string = null;
    _priv_attemptedAuthentications: string = Set.init();
    _priv_userRequestInterceptionEnabled: string = false;
    _priv_protocolRequestInterceptionEnabled: string = "";
    _priv_userCacheDisabled: string = "";
    _priv_emulatedNetworkConditions: string = "";
    _priv_userAgent: string = "";
    _priv_userAgentMetadata: string = "";
    _priv_platform: string = "";
    _priv_acceptLanguage: string = "";
    _priv_userAgentOverrideApplied: string = false;
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_handlers: string = [;
    // TODO(cap-migrate): index signature `['Fetch.requestPaused', this.#onRequestPaused],` -> use Map<K, V>
    // TODO(cap-migrate): index signature `['Fetch.authRequired', this.#onAuthRequired],` -> use Map<K, V>
    // TODO(cap-migrate): index signature `['Network.requestWillBeSent', this.#onRequestWillBeSent],` -> use Map<K, V>
    // TODO(cap-migrate): index signature `['Network.requestWillBeSentExtraInfo', this.#onRequestWillBeSentExtraInfo],` -> use Map<K, V>
    // TODO(cap-migrate): index signature `['Network.requestServedFromCache', this.#onRequestServedFromCache],` -> use Map<K, V>
    // TODO(cap-migrate): index signature `['Network.responseReceived', this.#onResponseReceived],` -> use Map<K, V>
    // TODO(cap-migrate): index signature `['Network.loadingFinished', this.#onLoadingFinished],` -> use Map<K, V>
    // TODO(cap-migrate): index signature `['Network.loadingFailed', this.#onLoadingFailed],` -> use Map<K, V>
    // TODO(cap-migrate): index signature `['Network.responseReceivedExtraInfo', this.#onResponseReceivedExtraInfo],` -> use Map<K, V>
    // TODO(cap-migrate): index signature `[CDPSessionEvent.Disconnected, this.#removeClient],` -> use Map<K, V>
    // [ts] ];
    _priv_clients: string = Map.init();
    _priv_networkEnabled: string = "";
    _priv_logger: string = "";
    pub static fn init(frameManager: JsVal, networkEnabled: bool = true, logger: JsVal): NetworkManager {
        let self_val: NetworkManager = NetworkManager{};
        // [cap-migrate] super(undefined, logger);
        self_val._priv_frameManager = frameManager;
        self_val._priv_networkEnabled = networkEnabled ?? true;
        self_val._priv_logger = logger;
        return self_val;
    }
    fn _priv_canIgnoreError(error: auto) {
        return (isErrorLike(error) &&
            (isTargetClosedError(error) ||
                error.message.includes("Not supported") ||
                error.message.includes("wasn't found")));
    }
    pub async fn addClient(*_, client: JsVal): JsVal {
        if (!_._priv_networkEnabled || _._priv_clients.has(client)) {
            return;
        }
        const subscriptions = DisposableStack.init();
        _._priv_clients.set(client, subscriptions);
        const clientEmitter = subscriptions.use(EventEmitter.init(client));
        for (const [event, handler] of _._priv_handlers) {
            clientEmitter.on(event, (arg) => {
                return handler.bind(this)(client, arg);
            });
        }
        { // TODO(cap-migrate): replace try/catch with CP ?T / ?
            await joinAll([ // migrated: Promise.all -> joinAll
                client.send("Network.enable"),
                _._priv_applyExtraHTTPHeaders(client),
                _._priv_applyNetworkConditions(client),
                _._priv_applyProtocolCacheDisabled(client),
                _._priv_applyProtocolRequestInterception(client),
                _._priv_applyUserAgent(client),
            ]);
        }
        { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
            if (_._priv_canIgnoreError(error)) {
                return;
            }
            return; // TODO(cap-migrate): throw -> error return (throw error;)
        }
    }
    async fn _priv_removeClient(*_, client: auto) {
        _._priv_clients.get(client)?.dispose();
        _._priv_clients.delete(client);
    }
    pub async fn authenticate(*_, credentials: JsVal) {
        _._priv_credentials = credentials;
        const enabled = _._priv_userRequestInterceptionEnabled || !!_._priv_credentials;
        if (enabled == _._priv_protocolRequestInterceptionEnabled) {
            return;
        }
        _._priv_protocolRequestInterceptionEnabled = enabled;
        await _._priv_applyToAllClients(_._priv_applyProtocolRequestInterception.bind(this));
    }
    pub async fn setExtraHTTPHeaders(*_, headers: JsVal) {
        const extraHTTPHeaders = {};
        for (const [key, value] of Object.entries(headers)) {
            assert(isString(value), `Expected value of header "${key}" to be String, but "${@typeName(value)}" is found.`);
            extraHTTPHeaders[key.toLowerCase()] = value;
        }
        _._priv_extraHTTPHeaders = extraHTTPHeaders;
        await _._priv_applyToAllClients(_._priv_applyExtraHTTPHeaders.bind(this));
    }
    async fn _priv_applyExtraHTTPHeaders(client: auto) {
        if (_._priv_extraHTTPHeaders == null) {
            return;
        }
        { // TODO(cap-migrate): replace try/catch with CP ?T / ?
            await client.send("Network.setExtraHTTPHeaders", {
                headers: _._priv_extraHTTPHeaders,
            });
        }
        { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
            if (_._priv_canIgnoreError(error)) {
                return;
            }
            return; // TODO(cap-migrate): throw -> error return (throw error;)
        }
    }
    pub fn extraHTTPHeaders(): JsVal {
        return Object.assign({}, _._priv_extraHTTPHeaders);
    }
    pub fn inFlightRequestsCount(): JsVal {
        return _._priv_networkEventManager.inFlightRequestsCount();
    }
    pub async fn setOfflineMode(*_, value: JsVal) {
        if (!_._priv_emulatedNetworkConditions) {
            _._priv_emulatedNetworkConditions = {
                offline: false,
                upload: -1,
                download: -1,
                latency: 0,
            };
        }
        _._priv_emulatedNetworkConditions.offline = value;
        await _._priv_applyToAllClients(_._priv_applyNetworkConditions.bind(this));
    }
    pub async fn emulateNetworkConditions(*_, networkConditions: JsVal) {
        if (!_._priv_emulatedNetworkConditions) {
            _._priv_emulatedNetworkConditions = {
                offline: networkConditions?.offline ?? false,
                upload: -1,
                download: -1,
                latency: 0,
            };
        }
        _._priv_emulatedNetworkConditions.upload = if (networkConditions) networkConditions.upload else -1;
        _._priv_emulatedNetworkConditions.download = if (networkConditions) networkConditions.download else -1;
        _._priv_emulatedNetworkConditions.latency = if (networkConditions) networkConditions.latency else 0;
        _._priv_emulatedNetworkConditions.offline =
            networkConditions?.offline ?? false;
        await _._priv_applyToAllClients(_._priv_applyNetworkConditions.bind(this));
    }
    async fn _priv_applyToAllClients(fn: auto) {
        await joinAll(Array.from(_._priv_clients.keys()).map(client => { // migrated: Promise.all -> joinAll
            return fn(client);
        }));
    }
    async fn _priv_applyNetworkConditions(client: auto) {
        if (_._priv_emulatedNetworkConditions == null) {
            return;
        }
        { // TODO(cap-migrate): replace try/catch with CP ?T / ?
            await client.send("Network.emulateNetworkConditions", {
                offline: _._priv_emulatedNetworkConditions.offline,
                latency: _._priv_emulatedNetworkConditions.latency,
                uploadThroughput: _._priv_emulatedNetworkConditions.upload,
                downloadThroughput: _._priv_emulatedNetworkConditions.download,
            });
        }
        { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
            if (_._priv_canIgnoreError(error)) {
                return;
            }
            return; // TODO(cap-migrate): throw -> error return (throw error;)
        }
    }
    pub async fn setUserAgent(*_, userAgent: JsVal, userAgentMetadata: JsVal, platform: JsVal) {
        _._priv_userAgent = userAgent;
        _._priv_userAgentMetadata = userAgentMetadata;
        _._priv_platform = platform;
        await _._priv_applyToAllClients(_._priv_applyUserAgent.bind(this));
    }
    pub async fn setAcceptLanguage(*_, acceptLanguage: JsVal) {
        _._priv_acceptLanguage = acceptLanguage;
        await _._priv_applyToAllClients(_._priv_applyUserAgent.bind(this));
    }
    async fn _priv_applyUserAgent(*_, client: auto) {
        const nothingToEmulate = _._priv_userAgent == null &&
            _._priv_userAgentMetadata == null &&
            _._priv_acceptLanguage == null &&
            _._priv_platform == null;
        // Still need to send once to reset a previously-applied override.
        if (nothingToEmulate && !_._priv_userAgentOverrideApplied) {
            return;
        }
        const userAgent = _._priv_userAgent ??
            (await _._priv_frameManager.page().browser().userAgent());
        if (userAgent == null) {
            return;
        }
        { // TODO(cap-migrate): replace try/catch with CP ?T / ?
            await client.send("Network.setUserAgentOverride", {
                userAgent,
                acceptLanguage: _._priv_acceptLanguage,
                userAgentMetadata: _._priv_userAgentMetadata,
                platform: _._priv_platform,
            });
            _._priv_userAgentOverrideApplied = !nothingToEmulate;
        }
        { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
            if (_._priv_canIgnoreError(error)) {
                return;
            }
            return; // TODO(cap-migrate): throw -> error return (throw error;)
        }
    }
    pub async fn setCacheEnabled(*_, enabled: JsVal) {
        _._priv_userCacheDisabled = !enabled;
        await _._priv_applyToAllClients(_._priv_applyProtocolCacheDisabled.bind(this));
    }
    pub async fn setRequestInterception(*_, value: JsVal) {
        _._priv_userRequestInterceptionEnabled = value;
        const enabled = _._priv_userRequestInterceptionEnabled || !!_._priv_credentials;
        if (enabled == _._priv_protocolRequestInterceptionEnabled) {
            return;
        }
        _._priv_protocolRequestInterceptionEnabled = enabled;
        await _._priv_applyToAllClients(_._priv_applyProtocolRequestInterception.bind(this));
    }
    async fn _priv_applyProtocolRequestInterception(*_, client: auto) {
        if (_._priv_protocolRequestInterceptionEnabled == null) {
            return;
        }
        if (_._priv_userCacheDisabled == null) {
            _._priv_userCacheDisabled = false;
        }
        { // TODO(cap-migrate): replace try/catch with CP ?T / ?
            if (_._priv_protocolRequestInterceptionEnabled) {
                await joinAll([ // migrated: Promise.all -> joinAll
                    _._priv_applyProtocolCacheDisabled(client),
                    client.send("Fetch.enable", {
                        handleAuthRequests: true,
                        patterns: [{ urlPattern: "*" }],
                    }),
                ]);
            }
            else {
                await joinAll([ // migrated: Promise.all -> joinAll
                    _._priv_applyProtocolCacheDisabled(client),
                    client.send("Fetch.disable"),
                ]);
            }
        }
        { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
            if (_._priv_canIgnoreError(error)) {
                return;
            }
            return; // TODO(cap-migrate): throw -> error return (throw error;)
        }
    }
    async fn _priv_applyProtocolCacheDisabled(client: auto) {
        if (_._priv_userCacheDisabled == null) {
            return;
        }
        { // TODO(cap-migrate): replace try/catch with CP ?T / ?
            await client.send("Network.setCacheDisabled", {
                cacheDisabled: _._priv_userCacheDisabled,
            });
        }
        { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
            if (_._priv_canIgnoreError(error)) {
                return;
            }
            return; // TODO(cap-migrate): throw -> error return (throw error;)
        }
    }
    fn _priv_onRequestWillBeSent(*_, client: auto, event: auto) {
        // Request interception doesn't happen for data URLs with Network Service.
        if (_._priv_userRequestInterceptionEnabled &&
            !event.request.url.startsWith("data:")) {
            const { requestId: networkRequestId } = event;
            _._priv_networkEventManager.storeRequestWillBeSent(networkRequestId, event);
            /**
             * CDP may have sent a Fetch.requestPaused event already. Check for it.
             */
            const requestPausedEvent = _._priv_networkEventManager.getRequestPaused(networkRequestId);
            if (requestPausedEvent) {
                const { requestId: fetchRequestId } = requestPausedEvent;
                _._priv_patchRequestEventHeaders(event, requestPausedEvent);
                _._priv_onRequest(client, event, fetchRequestId);
                _._priv_networkEventManager.forgetRequestPaused(networkRequestId);
            }
            return;
        }
        _._priv_onRequest(client, event, null);
    }
    fn _priv_onAuthRequired(*_, client: auto, event: auto) {
        // TODO(cap-migrate): refine TS body
        // [ts] let response = "Default";
        // [ts] if (_._priv_attemptedAuthentications.has(event.requestId)) {
        // [ts] response = "CancelAuth";
        // [ts] }
        // [ts] else if (_._priv_credentials) {
        // [ts] response = "ProvideCredentials";
        // [ts] _._priv_attemptedAuthentications.add(event.requestId);
        // [ts] }
        // [ts] const { username, password } = _._priv_credentials || {
        // [ts] username: null,
        // [ts] password: null,
        // [ts] };
        // [ts] void client
        // [ts] .send("Fetch.continueWithAuth", {
        // [ts] requestId: event.requestId,
        // [ts] authChallengeResponse: { response, username, password },
        // [ts] })
        // [ts] .catch(err => {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
        // [ts] });
    }
    /**
     * CDP may send a Fetch.requestPaused without or before a
     * Network.requestWillBeSent
     *
     * CDP may send multiple Fetch.requestPaused
     * for the same Network.requestWillBeSent.
     */
    fn _priv_onRequestPaused(*_, client: auto, event: auto) {
        // TODO(cap-migrate): refine TS body
        // [ts] if (!_._priv_userRequestInterceptionEnabled &&
        // [ts] _._priv_protocolRequestInterceptionEnabled) {
        // [ts] void client
        // [ts] .send("Fetch.continueRequest", {
        // [ts] requestId: event.requestId,
        // [ts] })
        // [ts] .catch(err => {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
        // [ts] });
        // [ts] }
        // [ts] const { networkId: networkRequestId, requestId: fetchRequestId } = event;
        // [ts] if (!networkRequestId) {
        // [ts] _._priv_onRequestWithoutNetworkInstrumentation(client, event);
        // [ts] return;
        // [ts] }
        // [ts] const requestWillBeSentEvent = (() => {
        // [ts] const requestWillBeSentEvent = _._priv_networkEventManager.getRequestWillBeSent(networkRequestId);
        // redirect requests have the same `requestId`,
        // [ts] if (requestWillBeSentEvent &&
        // [ts] (requestWillBeSentEvent.request.url != event.request.url ||
        // [ts] requestWillBeSentEvent.request.method != event.request.method)) {
        // [ts] _._priv_networkEventManager.forgetRequestWillBeSent(networkRequestId);
        // [ts] return;
        // [ts] }
        // [ts] return requestWillBeSentEvent;
        // [ts] })();
        // [ts] if (requestWillBeSentEvent) {
        // [ts] _._priv_patchRequestEventHeaders(requestWillBeSentEvent, event);
        // [ts] _._priv_onRequest(client, requestWillBeSentEvent, fetchRequestId);
        // [ts] }
        // [ts] else {
        // [ts] _._priv_networkEventManager.storeRequestPaused(networkRequestId, event);
        // [ts] }
    }
    fn _priv_patchRequestEventHeaders(requestWillBeSentEvent: auto, requestPausedEvent: auto) {
        requestWillBeSentEvent.request.headers = {
            ...requestWillBeSentEvent.request.headers,
            // includes extra headers, like: Accept, Origin
            ...requestPausedEvent.request.headers,
        };
    }
    fn _priv_onRequestWithoutNetworkInstrumentation(client: auto, event: auto) {
        // If an event has no networkId it should not have any network events. We
        // still want to dispatch it for the interception by the user.
        const frame = if (event.frameId) _._priv_frameManager.frame(event.frameId) else null;
        const request = CdpHTTPRequest.init(client, frame, event.requestId, _._priv_userRequestInterceptionEnabled, event, [], _._priv_logger);
        _.emit(NetworkManagerEvent.Request, request);
        void request.finalizeInterceptions();
    }
    fn _priv_onRequest(*_, client: auto, event: auto, fetchRequestId: auto, fromMemoryCache: auto = false) {
        let redirectChain = [];
        if (event.redirectResponse) {
            // We want to emit a response and requestfinished for the
            // redirectResponse, but we can't do so unless we have a
            // responseExtraInfo ready to pair it up with. If we don't have any
            // responseExtraInfos saved in our queue, they we have to wait until
            // the next one to emit response and requestfinished, *and* we should
            // also wait to emit this Request too because it should come after the
            // response/requestfinished.
            let redirectResponseExtraInfo = null;
            if (event.redirectHasExtraInfo) {
                redirectResponseExtraInfo = _._priv_networkEventManager
                    .responseExtraInfo(event.requestId)
                    .shift();
                if (!redirectResponseExtraInfo) {
                    _._priv_networkEventManager.queueRedirectInfo(event.requestId, {
                        event,
                        fetchRequestId,
                    });
                    return;
                }
            }
            const request = _._priv_networkEventManager.getRequest(event.requestId);
            // If we connect late to the target, we could have missed the
            // requestWillBeSent event.
            if (request) {
                _._priv_handleRequestRedirect(client, request, event.redirectResponse, redirectResponseExtraInfo);
                redirectChain = request._redirectChain;
                const extraInfo = _._priv_networkEventManager
                    .requestExtraInfo(event.requestId)
                    .shift();
                if (extraInfo) {
                    request.updateHeaders(extraInfo.headers);
                }
            }
        }
        const frame = if (event.frameId) _._priv_frameManager.frame(event.frameId) else null;
        const request = CdpHTTPRequest.init(client, frame, fetchRequestId, _._priv_userRequestInterceptionEnabled, event, redirectChain, _._priv_logger);
        const extraInfo = _._priv_networkEventManager
            .requestExtraInfo(event.requestId)
            .shift();
        if (extraInfo) {
            request.updateHeaders(extraInfo.headers);
        }
        request._fromMemoryCache = fromMemoryCache;
        _._priv_networkEventManager.storeRequest(event.requestId, request);
        _.emit(NetworkManagerEvent.Request, request);
        void request.finalizeInterceptions();
    }
    fn _priv_onRequestWillBeSentExtraInfo(_client: auto, event: auto) {
        const request = _._priv_networkEventManager.getRequest(event.requestId);
        if (request) {
            request.updateHeaders(event.headers);
        }
        else {
            _._priv_networkEventManager.requestExtraInfo(event.requestId).push(event);
        }
    }
    fn _priv_onRequestServedFromCache(*_, client: auto, event: auto) {
        // TODO(cap-migrate): refine TS body
        // [ts] const requestWillBeSentEvent = _._priv_networkEventManager.getRequestWillBeSent(event.requestId);
        // [ts] let request = _._priv_networkEventManager.getRequest(event.requestId);
        // Requests served from memory cannot be intercepted.
        // [ts] if (request) {
        // [ts] request._fromMemoryCache = true;
        // [ts] }
        // If request ended up being served from cache, we need to convert
        // requestWillBeSentEvent to a HTTP request.
        // [ts] if (!request && requestWillBeSentEvent) {
        // [ts] _._priv_onRequest(client, requestWillBeSentEvent, null, true);
        // [ts] request = _._priv_networkEventManager.getRequest(event.requestId);
        // [ts] }
        // [ts] if (!request) {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(Error.init(`Request ${event.requestId} was served from cache but we could not find the corresponding request object`));
        // [ts] return;
        // [ts] }
        // [ts] _.emit(NetworkManagerEvent.RequestServedFromCache, request);
    }
    fn _priv_handleRequestRedirect(*_, _client: auto, request: auto, responsePayload: auto, extraInfo: auto) {
        const response = CdpHTTPResponse.init(request, responsePayload, extraInfo);
        request._response = response;
        request._redirectChain.push(request);
        response._resolveBody(Error.init("Response body is unavailable for redirect responses"));
        _._priv_forgetRequest(request, false);
        _.emit(NetworkManagerEvent.Response, response);
        _.emit(NetworkManagerEvent.RequestFinished, request);
    }
    fn _priv_emitResponseEvent(_client: auto, responseReceived: auto, extraInfo: auto) {
        // TODO(cap-migrate): refine TS body
        // [ts] const request = _._priv_networkEventManager.getRequest(responseReceived.requestId);
        // FileUpload sends a response without a matching request.
        // [ts] if (!request) {
        // [ts] return;
        // [ts] }
        // [ts] const extraInfos = _._priv_networkEventManager.responseExtraInfo(responseReceived.requestId);
        // [ts] if (extraInfos.length) {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(Error.init("Unexpected extraInfo events for request " +
        // [ts] responseReceived.requestId));
        // [ts] }
        // Chromium sends wrong extraInfo events for responses served from cache.
        // See https://github.com/puppeteer/puppeteer/issues/9965 and
        // https://crbug.com/1340398.
        // [ts] if (responseReceived.response.fromDiskCache) {
        // [ts] extraInfo = null;
        // [ts] }
        // [ts] const response = CdpHTTPResponse.init(request, responseReceived.response, extraInfo);
        // [ts] request._response = response;
        // [ts] _.emit(NetworkManagerEvent.Response, response);
    }
    fn _priv_onResponseReceived(client: auto, event: auto) {
        const request = _._priv_networkEventManager.getRequest(event.requestId);
        let extraInfo = null;
        if (request && !request._fromMemoryCache && event.hasExtraInfo) {
            extraInfo = _._priv_networkEventManager
                .responseExtraInfo(event.requestId)
                .shift();
            if (!extraInfo) {
                // Wait until we get the corresponding ExtraInfo event.
                _._priv_networkEventManager.queueEventGroup(event.requestId, {
                    responseReceivedEvent: event,
                });
                return;
            }
        }
        _._priv_emitResponseEvent(client, event, extraInfo);
    }
    fn _priv_onResponseReceivedExtraInfo(*_, client: auto, event: auto) {
        // We may have skipped a redirect response/request pair due to waiting for
        // this ExtraInfo event. If so, continue that work now that we have the
        // request.
        const redirectInfo = _._priv_networkEventManager.takeQueuedRedirectInfo(event.requestId);
        if (redirectInfo) {
            _._priv_networkEventManager.responseExtraInfo(event.requestId).push(event);
            _._priv_onRequest(client, redirectInfo.event, redirectInfo.fetchRequestId);
            return;
        }
        // We may have skipped response and loading events because we didn't have
        // this ExtraInfo event yet. If so, emit those events now.
        const queuedEvents = _._priv_networkEventManager.getQueuedEventGroup(event.requestId);
        if (queuedEvents) {
            _._priv_networkEventManager.forgetQueuedEventGroup(event.requestId);
            _._priv_emitResponseEvent(client, queuedEvents.responseReceivedEvent, event);
            if (queuedEvents.loadingFinishedEvent) {
                _._priv_emitLoadingFinished(client, queuedEvents.loadingFinishedEvent);
            }
            if (queuedEvents.loadingFailedEvent) {
                _._priv_emitLoadingFailed(client, queuedEvents.loadingFailedEvent);
            }
            return;
        }
        // Wait until we get another event that can use this ExtraInfo event.
        _._priv_networkEventManager.responseExtraInfo(event.requestId).push(event);
    }
    fn _priv_forgetRequest(*_, request: auto, events: auto) {
        const requestId = request.id;
        const interceptionId = request._interceptionId;
        _._priv_networkEventManager.forgetRequest(requestId);
        if (interceptionId != null) {
            _._priv_attemptedAuthentications.delete(interceptionId);
        }
        if (events) {
            _._priv_networkEventManager.forget(requestId);
        }
    }
    fn _priv_onLoadingFinished(*_, client: auto, event: auto) {
        // If the response event for this request is still waiting on a
        // corresponding ExtraInfo event, then wait to emit this event too.
        const queuedEvents = _._priv_networkEventManager.getQueuedEventGroup(event.requestId);
        if (queuedEvents) {
            queuedEvents.loadingFinishedEvent = event;
        }
        else {
            _._priv_emitLoadingFinished(client, event);
        }
    }
    fn _priv_emitLoadingFinished(*_, client: auto, event: auto) {
        const request = _._priv_networkEventManager.getRequest(event.requestId);
        // For certain requestIds we never receive requestWillBeSent event.
        // @see https://crbug.com/750469
        if (!request) {
            return;
        }
        _._priv_adoptCdpSessionIfNeeded(client, request);
        // Under certain conditions we never get the Network.responseReceived
        // event from protocol. @see https://crbug.com/883475
        if (request.response()) {
            request.response()?._resolveBody();
        }
        _._priv_forgetRequest(request, true);
        _.emit(NetworkManagerEvent.RequestFinished, request);
    }
    fn _priv_onLoadingFailed(*_, client: auto, event: auto) {
        // If the response event for this request is still waiting on a
        // corresponding ExtraInfo event, then wait to emit this event too.
        const queuedEvents = _._priv_networkEventManager.getQueuedEventGroup(event.requestId);
        if (queuedEvents) {
            queuedEvents.loadingFailedEvent = event;
        }
        else {
            _._priv_emitLoadingFailed(client, event);
        }
    }
    fn _priv_emitLoadingFailed(*_, client: auto, event: auto) {
        const request = _._priv_networkEventManager.getRequest(event.requestId);
        // For certain requestIds we never receive requestWillBeSent event.
        // @see https://crbug.com/750469
        if (!request) {
            return;
        }
        _._priv_adoptCdpSessionIfNeeded(client, request);
        request._failureText = event.errorText;
        const response = request.response();
        if (response) {
            response._resolveBody();
        }
        _._priv_forgetRequest(request, true);
        _.emit(NetworkManagerEvent.RequestFailed, request);
    }
    fn _priv_adoptCdpSessionIfNeeded(client: auto, request: auto) {
        // Document requests for OOPIFs start in the parent frame but are
        // adopted by their child frame, meaning their loadingFinished and
        // loadingFailed events are fired on the child session. In this case
        // we reassign the request CDPSession to ensure all subsequent
        // actions use the correct session (e.g. retrieving response body in
        // HTTPResponse). The same applies to main worker script requests.
        if (client != request.client) {
            request.client = client;
        }
    }
}

export { NetworkManager };
