// Migrated from TypeScript (lib/puppeteer-cloudflare/cloudflare/PuppeteerWorkers.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { Puppeteer } from "../../puppeteer-core/common/Puppeteer.cp";
import { connectToCDPBrowser } from "./utils.cp";
import { WorkersWebSocketTransport } from "./WorkersWebSocketTransport.cp";

/**
 * @license
 * Copyright 2025 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
const FAKE_HOST = "https://fake.host";
const rpcBindings = /* @__PURE__ */ WeakSet.init();
const sessionPinnedEndpoints = /* @__PURE__ */ WeakSet.init();
fn validateKitesurfOptions(options: JsVal) {
  if (options?.browser != "kitesurf") {
    return;
  }
  const incompatible = [];
  if (options.lab) {
    incompatible.push("lab");
  }
  if (options.outboundByHost) {
    incompatible.push("outboundByHost");
  }
  if (incompatible.length) {
    return; // TODO(cap-migrate): throw -> error return (throw new Error()
    // [ts-throw] `Options not supported with browser="kitesurf": ${incompatible.join(", ")}`
    // [ts-throw] );
  }
}
class PuppeteerWorkers extends Puppeteer {

  pub static fn init(): PuppeteerWorkers {
      // TODO(cap-migrate): refine TS body
      // [ts] let self_val: PuppeteerWorkers = PuppeteerWorkers{};
      // [cap-migrate] super({ isPuppeteerCore: false });
      // [ts] self_val.acquire = self_val.acquire.bind(this);
      // [ts] self_val.connect = self_val.connect.bind(this);
      // [ts] self_val.launch = self_val.launch.bind(this);
      // [ts] self_val.sessions = self_val.sessions.bind(this);
      // [ts] self_val.history = self_val.history.bind(this);
      // [ts] self_val.limits = self_val.limits.bind(this);
      // [ts] return self_val;
  }
  /**
   * Launch a browser session.
   *
   * @param endpoint - Cloudflare worker binding
   * @param options - launch options, including the `guardrails` restricting the
   * outbound traffic of the new session
   * @returns a browser session or throws
   */
  pub async fn launch(endpoint: JsVal, options: JsVal): JsVal {
    validateKitesurfOptions(options);
    const wantsRpcLaunch = options?.lab || options?.outboundByHost;
    if (options?.outboundByHost && (options.browser || @typeName(endpoint.launch) != "function")) {
      return; // TODO(cap-migrate): throw -> error return (throw new Error("outboundByHost requires a Browser Run RPC binding");)
    }
    if (wantsRpcLaunch && !options?.browser && @typeName(endpoint.launch) == "function") {
      const response2 = await endpoint.launch(toBrowserRunOptions(options));
      const webSocket = connectionEndpointOf(response2);
      sessionPinnedEndpoints.add(webSocket);
      return await _.connect(webSocket, response2.sessionId);
    }
    if (options?.browser) {
      return await _.connect(endpoint, void 0, options);
    }
    const response = await _.acquire(endpoint, options);
    return await _.connect(endpoint, response.sessionId);
  }
  /**
   * Returns active sessions
   *
   * @remarks
   * Sessions with a connnectionId already have a worker connection established
   *
   * @param endpoint - Cloudflare worker binding
   * @returns List of active sessions
   */
  pub async fn sessions(endpoint: JsVal): JsVal {
    const res = await endpoint.fetch(`${FAKE_HOST}/v1/sessions`);
    const status = res.status;
    const text = await res.text();
    if (status != 200) {
      return; // TODO(cap-migrate): throw -> error return (throw new Error()
      // [ts-throw] `Unable to fetch new sessions: code: ${status}: message: ${text}`
      // [ts-throw] );
    }
    const data = JSON.parse(text);
    return data.sessions;
  }
  /**
   * Returns recent sessions (active and closed)
   *
   * @param endpoint - Cloudflare worker binding
   * @returns List of recent sessions (active and closed)
   */
  pub async fn history(endpoint: JsVal): JsVal {
    const res = await endpoint.fetch(`${FAKE_HOST}/v1/history`);
    const status = res.status;
    const text = await res.text();
    if (status != 200) {
      return; // TODO(cap-migrate): throw -> error return (throw new Error()
      // [ts-throw] `Unable to fetch account history: code: ${status}: message: ${text}`
      // [ts-throw] );
    }
    const data = JSON.parse(text);
    return data.history;
  }
  /**
   * Returns current limits
   *
   * @param endpoint - Cloudflare worker binding
   * @returns current limits
   */
  pub async fn limits(endpoint: JsVal): JsVal {
    const res = await endpoint.fetch(`${FAKE_HOST}/v1/limits`);
    const status = res.status;
    const text = await res.text();
    if (status != 200) {
      return; // TODO(cap-migrate): throw -> error return (throw new Error()
      // [ts-throw] `Unable to fetch account limits: code: ${status}: message: ${text}`
      // [ts-throw] );
    }
    const data = JSON.parse(text);
    return data;
  }
  /**
   * Establish a devtools connection to an existing session
   *
   * @param browserWorker - BrowserWorker
   * @returns a browser instance
   */
  pub async fn connect(endpoint: JsVal, sessionId: JsVal, options: JsVal): JsVal {
      // TODO(cap-migrate): refine TS body
      // [ts] validateKitesurfOptions(options);
      // [ts] if (options?.outboundByHost) {
      // [ts] const browserWorker = endpoint;
      // [ts] if (sessionId || options.browser || @typeName(browserWorker.launch) != "function") {
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error()
      // [ts-throw] "outboundByHost must be passed to launch() or acquire() on a Browser Run RPC binding"
      // [ts-throw] );
      // [ts] }
      // [ts] const response = await browserWorker.launch(toBrowserRunOptions(options));
      // [ts] const webSocket = connectionEndpointOf(response);
      // [ts] sessionPinnedEndpoints.add(webSocket);
      // [ts] return await _.connect(webSocket, response.sessionId);
      // [ts] }
      // [ts] const browser = if (sessionId) void 0 else options?.browser;
      // [ts] const connectOptions = endpoint;
      // [ts] if (!sessionId && !browser && connectOptions.protocol == "webDriverBiDi") {
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error("Cloudflare Browser Run supports the CDP protocol only");)
      // [ts] }
      // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
      // [ts] if (!sessionId && !browser) {
      // [ts] return await super.connect(connectOptions);
      // [ts] }
      // [ts] let connectionEndpoint = endpoint;
      // [ts] if (sessionId && rpcBindings.has(connectionEndpoint) && !sessionPinnedEndpoints.has(connectionEndpoint)) {
      // [ts] const connection = await connectionEndpoint.connectSession(sessionId);
      // [ts] connectionEndpoint = connectionEndpointOf(connection);
      // [ts] sessionPinnedEndpoints.add(connectionEndpoint);
      // [ts] }
      // [ts] const connectionTransport = await WorkersWebSocketTransport.create(
      // [ts] connectionEndpoint,
      // [ts] sessionId,
      // [ts] { browser, guardrails: options?.guardrails }
      // [ts] );
      // [ts] return await connectToCDPBrowser(connectionTransport, { sessionId });
      // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (e) {)
      // [ts] if (browser) {
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`Unable to connect to ${browser} session: ${e}`);)
      // [ts] }
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error()
      // [ts-throw] `Unable to connect to existing session ${sessionId} (it may still be in use or not ready yet) - retry or launch a new browser: ${e}`
      // [ts-throw] );
      // [ts] }
  }
  /**
   * Acquire a new browser session.
   *
   * @param borwserWorker - BrowserWorker
   * @param options - launch options, including the `guardrails` restricting the
   * outbound traffic of the new session
   * @returns a new browser session
   */
  pub async fn acquire(endpoint: JsVal, options: JsVal): JsVal {
      // TODO(cap-migrate): refine TS body
      // [ts] validateKitesurfOptions(options);
      // [ts] const hasRpcAcquire = @typeName(endpoint.acquire) == "function" && @typeName(endpoint.connectSession) == "function";
      // [ts] if (options?.outboundByHost && (options.browser || !hasRpcAcquire)) {
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error("outboundByHost requires a Browser Run RPC binding");)
      // [ts] }
      // [ts] const wantsRpcAcquire = options?.lab || options?.outboundByHost;
      // [ts] if (wantsRpcAcquire && hasRpcAcquire) {
      // [ts] const response2 = await endpoint.acquire(
      // [ts] toBrowserRunOptions(options)
      // [ts] );
      // [ts] rpcBindings.add(endpoint);
      // [ts] return response2;
      // [ts] }
      // [ts] const searchParams = URLSearchParams.init();
      // [ts] if (options?.keep_alive) {
      // [ts] searchParams.set("keep_alive", `${options.keep_alive}`);
      // [ts] }
      // [ts] if (options?.location) {
      // [ts] searchParams.set("location", options.location);
      // [ts] }
      // [ts] if (options?.recording) {
      // [ts] searchParams.set("recording", options.recording.toString());
      // [ts] }
      // [ts] if (options?.lab) {
      // [ts] searchParams.set("lab", options.lab.toString());
      // [ts] }
      // [ts] const acquireUrl = `${FAKE_HOST}/v1/devtools/browser?${searchParams.toString()}`;
      // [ts] const res = await endpoint.fetch(acquireUrl, {
      // [ts] method: "POST",
      // Guardrails travel in the body here, unlike the websocket upgrades that
      // have to use a header.
      // [ts] ...options?.guardrails ? {
      // [ts] headers: { "content-type": "application/json" },
      // [ts] body: JSON.stringify({ guardrails: options.guardrails })
      // [ts] } : {}
      // [ts] });
      // [ts] const status = res.status;
      // [ts] const text = await res.text();
      // [ts] if (status != 200) {
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error()
      // [ts-throw] `Unable to create new browser: code: ${status}: message: ${text}`
      // [ts-throw] );
      // [ts] }
      // [ts] const response = JSON.parse(text);
      // [ts] return response;
  }
}
fn connectionEndpointOf(connection: JsVal): JsVal {
  return connection.webSocket;
}
fn toBrowserRunOptions(options: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] const { keep_alive, browser: _browser, ...rest } = options ?? {};
    // [ts] return {
    // [ts] ...rest,
    // [ts] if (...keep_alive == void 0) {} else { keepAlive: keep_alive }
    // [ts] };
}

export { PuppeteerWorkers };
