// Migrated from TypeScript (lib/puppeteer-core/common/TaskQueue.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
 * @license
 * Copyright 2020 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class TaskQueue {
    _priv_chain: string = "";
    pub static fn init(): TaskQueue {
        let self_val: TaskQueue = TaskQueue{};
        self_val._priv_chain = Promise.resolve();
        return self_val;
    }
    pub fn postTask(*_, task: JsVal): JsVal {
        const result = _._priv_chain.then(task);
        _._priv_chain = result.then(() => {
            return null;
        }, () => {
            return null;
        });
        return result;
    }
}

export { TaskQueue };
