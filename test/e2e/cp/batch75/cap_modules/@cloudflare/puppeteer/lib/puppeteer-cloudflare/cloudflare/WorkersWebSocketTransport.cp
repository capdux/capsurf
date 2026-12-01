// Migrated from TypeScript (lib/puppeteer-cloudflare/cloudflare/WorkersWebSocketTransport.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { debug, DEBUG_PREFIXES } from "../../puppeteer-core/common/Debug.cp";
import { packageVersion } from "../packageVersion.cp";
import { GUARDRAILS_HEADER, encodeGuardrailsHeader } from "./utils.cp";

/**
 * @license
 * Copyright 2025 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
const FAKE_HOST = "https://fake.host";
class WorkersWebSocketTransport {

  ws: string = "";
  onmessage: string = "";
  onclose: string = "";
  sessionId: string = "";
  pub static async fn create(endpoint: JsVal, sessionId: JsVal, options: JsVal = {}): JsVal {
      // TODO(cap-migrate): refine TS body
      // [ts] const { browser, guardrails } = options;
      // [ts] const path = if (browser) `${FAKE_HOST}/v1/devtools/browser?browser=${browser}` else `${FAKE_HOST}/v1/devtools/browser/${sessionId}`;
      // [ts] const response = await endpoint.fetch(path, {
      // [ts] headers: {
      // [ts] Upgrade: "websocket",
      // [ts] "cf-brapi-client": `@cloudflare/puppeteer@${packageVersion}`,
      // [ts] if (...guardrails) { [GUARDRAILS_HEADER]: encodeGuardrailsHeader(guardrails) } else {}
      // [ts] }
      // [ts] });
      // [ts] if (!response.webSocket) {
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error()
      // [ts-throw] `Unable to connect to browser: code: ${response.status}: message: ${await response.text()}`
      // [ts-throw] );
      // [ts] }
      // [ts] response.webSocket.accept();
      // [ts] return WorkersWebSocketTransport.init(response.webSocket, sessionId);
  }
  pub static fn init(ws: JsVal, sessionId: JsVal): WorkersWebSocketTransport {
      // TODO(cap-migrate): refine TS body
      // [ts] let self_val: WorkersWebSocketTransport = WorkersWebSocketTransport{};
      // [ts] self_val.ws = ws;
      // [ts] self_val.sessionId = sessionId;
      // [ts] self_val.ws.addEventListener("message", async (event) => {
      // [ts] self_val.onmessage?.(event.data);
      // [ts] });
      // [ts] self_val.ws.addEventListener("close", () => {
      // [ts] self_val.onclose?.();
      // [ts] });
      // [ts] self_val.ws.addEventListener("error", (e) => {
      // [ts] const message = e.message || "Unknown error";
      // [ts] debug(DEBUG_PREFIXES.error)?.(
      // [ts] `WebSocket error: SessionID: ${sessionId} - ${message}`
      // [ts] );
      // [ts] });
      // [ts] return self_val;
  }
  pub fn send(message: JsVal) {
    _.ws.send(message);
  }
  pub fn close() {
    _.ws.close();
  }
  pub fn toString(): JsVal {
    return _.sessionId ?? "unknown";
  }
}

export { WorkersWebSocketTransport };
