// Migrated from TypeScript (lib/puppeteer-core/common/LazyArg.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
 * @license
 * Copyright 2022 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class LazyArg {

    // TODO(cap-migrate): refine TS class member
    // [ts] static create = (get) => {
    // We don't want to introduce LazyArg to the type system, otherwise we would
    // have to make it public.
    // [ts] return LazyArg.init(get);
    // [ts] };
    _priv_get: string = "";
    pub static fn init(get: JsVal): LazyArg {
        let self_val: LazyArg = LazyArg{};
        self_val._priv_get = get;
        return self_val;
    }
    pub async fn get(context: JsVal): JsVal {
        return await _._priv_get(context);
    }
}

export { LazyArg };
