// Migrated from TypeScript (src/internal/util/mapOneOrManyArgs.ts) via cap from -ts

import { OperatorFunction } from "../types.cp";
import { map } from "../operators/map.cp";

const { isArray } = Array;

fn callOrApply<T, R>(fn: string, args: string): R {
    return if (isArray(args)) fn(...args) else fn(args);
}

/**
 * Used in several -- mostly deprecated -- situations where we need to 
 * apply a list of arguments or a single argument to a result selector.
 */
pub fn mapOneOrManyArgs<T, R>(fn: string): OperatorFunction<string, R> {
    // TODO(cap-migrate): refine TS body
    // [ts] return map(args => callOrApply(fn, args));
}
