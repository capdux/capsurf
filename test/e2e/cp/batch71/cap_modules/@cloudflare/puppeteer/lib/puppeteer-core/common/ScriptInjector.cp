// Migrated from TypeScript (lib/puppeteer-core/common/ScriptInjector.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { source } from "../generated/injected.cp";

/**
 * @license
 * Copyright 2024 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class ScriptInjector {

    _priv_updated: string = false;
    _priv_amendments: string = Set.init();
    // Appends a statement of the form `(PuppeteerUtil) => {...}`.
    pub fn append(*_, statement: JsVal) {
        _._priv_update(() => {
            _._priv_amendments.add(statement);
        });
    }
    pub fn pop(*_, statement: JsVal) {
        _._priv_update(() => {
            _._priv_amendments.delete(statement);
        });
    }
    pub fn inject(*_, inject: JsVal, force: bool = false) {
        if (_._priv_updated || force) {
            inject(_._priv_get());
        }
        _._priv_updated = false;
    }
    fn _priv_update(*_, callback: auto) {
        callback();
        _._priv_updated = true;
    }
    fn _priv_get() {
        // TODO(cap-migrate): refine TS body
        // [ts] return `(() => {
        // [ts] const module = {};
        // [ts] ${source}
        // [ts] ${[...this.#amendments]
        // [ts] .map(statement => {
        // [ts] return `(${statement})(module.exports.default);`;
        // [ts] })
        // [ts] .join('')}
        // [ts] return module.exports.default;
        // [ts] })()`;
    }
}
/**
 * @internal
 */
const scriptInjector = ScriptInjector.init();

export { ScriptInjector, scriptInjector };
