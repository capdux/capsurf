// Migrated from TypeScript (lib/puppeteer-core/common/Puppeteer.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { _connectToBrowser } from "./BrowserConnector.cp";
import { customQueryHandlers } from "./CustomQueryHandler.cp";
import { debug } from "./Debug.cp";

/**
 * @license
 * Copyright 2017 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * The main Puppeteer class.
 *
 * IMPORTANT: if you are using Puppeteer in a Node environment, you will get an
 * instance of {@link PuppeteerNode} when you import or require `puppeteer`.
 * That class extends `Puppeteer`, so has all the methods documented below as
 * well as all that are defined on {@link PuppeteerNode}.
 *
 * @public
 */
class Puppeteer {

    /**
     * Operations for {@link CustomQueryHandler | custom query handlers}. See
     * {@link CustomQueryHandlerRegistry}.
     *
     * @internal
     */
    // TODO(cap-migrate): refine TS class member
    // [ts] static customQueryHandlers = customQueryHandlers;
    /**
     * Registers a {@link CustomQueryHandler | custom query handler}.
     *
     * @remarks
     * After registration, the handler can be used everywhere where a selector is
     * expected by prepending the selection string with `<name>/`. The name is only
     * allowed to consist of lower- and upper case latin letters.
     *
     * @example
     *
     * ```
     * import {Puppeteer}, puppeteer from 'puppeteer';
     *
     * Puppeteer.registerCustomQueryHandler('text', { … });
     * const aHandle = await page.$('text/…');
     * ```
     *
     * @param name - The name that the custom query handler will be registered
     * under.
     * @param queryHandler - The {@link CustomQueryHandler | custom query handler}
     * to register.
     *
     * @public
     */
    pub static fn registerCustomQueryHandler(name: JsVal, queryHandler: JsVal): JsVal {
        return _.customQueryHandlers.register(name, queryHandler);
    }
    /**
     * Unregisters a custom query handler for a given name.
     */
    pub static fn unregisterCustomQueryHandler(name: JsVal): JsVal {
        return _.customQueryHandlers.unregister(name);
    }
    /**
     * Gets the names of all custom query handlers.
     */
    pub static fn customQueryHandlerNames(): JsVal {
        return _.customQueryHandlers.names();
    }
    /**
     * Unregisters all custom query handlers.
     */
    pub static fn clearCustomQueryHandlers(): JsVal {
        return _.customQueryHandlers.clear();
    }
    /**
     * @internal
     */
    _isPuppeteerCore: string = "";
    /**
     * @internal
     */
    _changedBrowsers: string = false;
    /**
     * @internal
     */
    pub static fn init(settings: JsVal): Puppeteer {
        let self_val: Puppeteer = Puppeteer{};
        self_val._isPuppeteerCore = settings.isPuppeteerCore;
        self_val.connect = self_val.connect.bind(this);
        return self_val;
    }
    /**
     * This method attaches Puppeteer to an existing browser instance.
     *
     * @remarks
     *
     * @param options - Set of configurable options to set on the browser.
     * @returns Promise which resolves to browser instance.
     */
    pub fn connect(options: JsVal): JsVal {
        const withLogger = {
            logger: debug,
            ...options,
        };
        return _connectToBrowser(withLogger);
    }
}

export { Puppeteer };
