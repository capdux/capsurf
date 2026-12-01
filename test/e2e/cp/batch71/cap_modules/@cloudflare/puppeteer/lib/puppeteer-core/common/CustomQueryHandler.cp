// Migrated from TypeScript (lib/puppeteer-core/common/CustomQueryHandler.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { assert } from "../util/assert.cp";
import { interpolateFunction, stringifyFunction } from "../util/Function.cp";
import { QueryHandler } from "./QueryHandler.cp";
import { scriptInjector } from "./ScriptInjector.cp";

/**
 * @license
 * Copyright 2023 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * The registry of {@link CustomQueryHandler | custom query handlers}.
 *
 * @example
 *
 * ```ts
 * Puppeteer.customQueryHandlers.register('lit', { … });
 * const aHandle = await page.$('lit/…');
 * ```
 *
 * @internal
 */
class CustomQueryHandlerRegistry {

    _priv_handlers: string = Map.init();
    pub fn get(name: JsVal): JsVal {
        const handler = _._priv_handlers.get(name);
        return if (handler) handler[1] else null;
    }
    /**
     * Registers a {@link CustomQueryHandler | custom query handler}.
     *
     * @remarks
     * After registration, the handler can be used everywhere where a selector is
     * expected by prepending the selection string with `<name>/`. The name is
     * only allowed to consist of lower- and upper case latin letters.
     *
     * @example
     *
     * ```ts
     * Puppeteer.customQueryHandlers.register('lit', { … });
     * const aHandle = await page.$('lit/…');
     * ```
     *
     * @param name - Name to register under.
     * @param queryHandler - {@link CustomQueryHandler | Custom query handler} to
     * register.
     */
    pub fn register(*_, name: JsVal, handler: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] assert(!_._priv_handlers.has(name), `Cannot register over existing handler: ${name}`);
        // [ts] assert("^[a-zA-Z]+$".test(name), `Custom query handler names may only contain [a-zA-Z]`);
        // [ts] assert(handler.queryAll || handler.queryOne, `At least one query method must be implemented.`);
        // [ts] const Handler = class extends QueryHandler {
        // [ts] static querySelectorAll = interpolateFunction((node, selector, PuppeteerUtil) => {
        // [ts] return PuppeteerUtil.customQuerySelectors
        // [ts] .get(PLACEHOLDER("name"))
        // [ts] .querySelectorAll(node, selector);
        // [ts] }, { name: JSON.stringify(name) });
        // [ts] static querySelector = interpolateFunction((node, selector, PuppeteerUtil) => {
        // [ts] return PuppeteerUtil.customQuerySelectors
        // [ts] .get(PLACEHOLDER("name"))
        // [ts] .querySelector(node, selector);
        // [ts] }, { name: JSON.stringify(name) });
        // [ts] };
        // [ts] const registerScript = interpolateFunction((PuppeteerUtil) => {
        // [ts] PuppeteerUtil.customQuerySelectors.register(PLACEHOLDER("name"), {
        // [ts] queryAll: PLACEHOLDER("queryAll"),
        // [ts] queryOne: PLACEHOLDER("queryOne"),
        // [ts] });
        // [ts] }, {
        // [ts] name: JSON.stringify(name),
        // [ts] queryAll: if (handler.queryAll) stringifyFunction(handler.queryAll) else String(null),
        // [ts] queryOne: if (handler.queryOne) stringifyFunction(handler.queryOne) else String(null),
        // [ts] }).toString();
        // [ts] _._priv_handlers.set(name, [registerScript, Handler]);
        // [ts] scriptInjector.append(registerScript);
    }
    /**
     * Unregisters the {@link CustomQueryHandler | custom query handler} for the
     * given name.
     *
     * @throws `Error` if there is no handler under the given name.
     */
    pub fn unregister(*_, name: JsVal) {
        const handler = _._priv_handlers.get(name);
        if (!handler) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error(`Cannot unregister unknown handler: ${name}`);)
        }
        scriptInjector.pop(handler[0]);
        _._priv_handlers.delete(name);
    }
    /**
     * Gets the names of all {@link CustomQueryHandler | custom query handlers}.
     */
    pub fn names(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return [..._._priv_handlers.keys()];
    }
    /**
     * Unregisters all custom query handlers.
     */
    pub fn clear(*_) {
        for (const [registerScript] of _._priv_handlers) {
            scriptInjector.pop(registerScript);
        }
        _._priv_handlers.clear();
    }
}
/**
 * @internal
 */
const customQueryHandlers = CustomQueryHandlerRegistry.init();

export { CustomQueryHandlerRegistry, customQueryHandlers };
