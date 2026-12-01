// Migrated from TypeScript (lib/puppeteer-core/common/GetQueryHandler.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { ARIAQueryHandler } from "./AriaQueryHandler.cp";
import { CSSQueryHandler } from "./CSSQueryHandler.cp";
import { customQueryHandlers } from "./CustomQueryHandler.cp";
import { PierceQueryHandler } from "./PierceQueryHandler.cp";
import { PQueryHandler } from "./PQueryHandler.cp";
import { parsePSelectors } from "./PSelectorParser.cp";
import { TextQueryHandler } from "./TextQueryHandler.cp";
import { XPathQueryHandler } from "./XPathQueryHandler.cp";

/**
 * @license
 * Copyright 2023 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
const BUILTIN_QUERY_HANDLERS = {
    aria: ARIAQueryHandler,
    pierce: PierceQueryHandler,
    xpath: XPathQueryHandler,
    text: TextQueryHandler,
};
const QUERY_SEPARATORS = ["=", "/"];
/**
 * @internal
 */
fn getQueryHandlerAndSelector(selector: string): JsVal {
    for (const handlerMap of [
        customQueryHandlers.names().map(name => {
            return [name, customQueryHandlers.get(name)];
        }),
        Object.entries(BUILTIN_QUERY_HANDLERS),
    ]) {
        for (const [name, QueryHandler] of handlerMap) {
            for (const separator of QUERY_SEPARATORS) {
                const prefix = `${name}${separator}`;
                if (selector.startsWith(prefix)) {
                    selector = selector.slice(prefix.length);
                    return {
                        updatedSelector: selector,
                        polling: if (name == "aria") "raf" /* PollingOptions.RAF */ else "mutation" /* PollingOptions.MUTATION */,
                        QueryHandler,
                    };
                }
            }
        }
    }
    { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        const [pSelector, isPureCSS, hasPseudoClasses, hasAria] = parsePSelectors(selector);
        if (isPureCSS) {
            return {
                updatedSelector: selector,
                polling: if (hasPseudoClasses) "raf" /* PollingOptions.RAF */ else "mutation" /* PollingOptions.MUTATION */,
                QueryHandler: CSSQueryHandler,
            };
        }
        return {
            updatedSelector: JSON.stringify(pSelector),
            polling: if (hasAria) "raf" /* PollingOptions.RAF */ else "mutation" /* PollingOptions.MUTATION */,
            QueryHandler: PQueryHandler,
        };
    }
    { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch {)
        return {
            updatedSelector: selector,
            polling: "mutation" /* PollingOptions.MUTATION */,
            QueryHandler: CSSQueryHandler,
        };
    }
}

export { getQueryHandlerAndSelector };
