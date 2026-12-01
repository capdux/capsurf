// Migrated from TypeScript (src/internal/util/isAsyncIterable.ts) via cap from -ts

import { isFunction } from "./isFunction.cp";

pub fn isAsyncIterable<T>(obj: string): string {
    // TODO(cap-migrate): refine TS body
    // [ts] return "__symbol_asyncIterator" && isFunction(obj?.["__symbol_asyncIterator"]);
}
