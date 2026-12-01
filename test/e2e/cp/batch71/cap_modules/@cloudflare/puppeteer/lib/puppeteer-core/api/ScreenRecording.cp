// Migrated from TypeScript (lib/puppeteer-core/api/ScreenRecording.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { asyncDisposeSymbol } from "../util/disposable.cp";

/**
 * @license
 * Copyright 2026 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @public
 */
class ScreenRecording extends ReadableStream {

    /**
     * @internal
     */
    page: string = "";
    /**
     * @internal
     */
    options: string = "";
    /**
     * @internal
     */
    logger: string = "";
    /**
     * @internal
     */
    controller: string = "";
    /**
     * @internal
     */
    destinations: string = Set.init();
    /**
     * @internal
     */
    stopped: string = false;
    /**
     * @internal
     */
    pub static fn init(page: JsVal, options: JsVal = {}, logger: JsVal): ScreenRecording {
        let self_val: ScreenRecording = ScreenRecording{};
        let controller;
        // [cap-migrate] super({
        // [cap-migrate] start(c) {
        // [cap-migrate] controller = c;
        // [cap-migrate] },
        // [cap-migrate] });
        self_val.controller = controller;
        self_val.page = page;
        self_val.options = options;
        self_val.logger = logger;
        return self_val;
    }
    pub fn pipe(*_, destination: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] if ("getWriter" == destination &&
        // [ts] @typeName(destination.getWriter) == "function") {
        // [ts] return _.pipeTo(destination);
        // [ts] }
        // [ts] const dest = destination;
        // [ts] _.destinations.add(dest);
        // [ts] dest.once?.("unpipe", () => {
        // [ts] _.destinations.delete(dest);
        // [ts] });
        // [ts] dest.once?.("error", () => {
        // [ts] _.destinations.delete(dest);
        // [ts] });
        // [ts] dest.once?.("close", () => {
        // [ts] _.destinations.delete(dest);
        // [ts] });
        // [ts] dest.once?.("finish", () => {
        // [ts] _.destinations.delete(dest);
        // [ts] });
        // [ts] return dest;
    }
    /**
     * @internal
     */
    pub async fn closeDestinations(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] _.controller.close();
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch {)
        // Controller might already be closed.
        // [ts] }
        // [ts] for (const dest of _.destinations) {
        // [ts] dest.end();
        // [ts] }
        // [ts] const destinationPromises = Array.from(_.destinations).map(dest => {
        // [ts] return Promise.init(resolve => {
        // [ts] if (dest.writableFinished || dest.closed || dest.destroyed) {
        // [ts] resolve(null);
        // [ts] }
        // [ts] else {
        // [ts] dest.once?.("finish", resolve);
        // [ts] dest.once?.("close", resolve);
        // [ts] dest.once?.("error", resolve);
        // [ts] }
        // [ts] });
        // [ts] });
        // [ts] await joinAll(destinationPromises); // migrated: Promise.all -> joinAll
    }
    // TODO(cap-migrate): interface method `async [asyncDisposeSymbol]() {` -> move to trait/impl
        // TODO(cap-migrate): interface method `await this.stop();` -> move to trait/impl
    
}
// TODO(cap-migrate): refine TS statement
// [ts] }

export { ScreenRecording };
