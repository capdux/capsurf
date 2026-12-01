// Migrated from TypeScript (src/internal/util/subscribeToArray.ts) via cap from -ts

import { Subscriber } from "../Subscriber.cp";

/**
 * Subscribes to an ArrayLike with a subscriber
 * @param array The array or array-like to subscribe to
 */
pub fn subscribeToArray<T>(array: ArrayLike<T>) {
    // TODO(cap-migrate): refine TS body
    // [ts] return (subscriber) => {; }
    // [ts] let i = 0, len = array.length;
    // [ts] while (i < len && !subscriber.closed) { // [cap-migrate] for-step: i++
    // [ts] subscriber.next(array[i]);
    // [ts] }
    // [ts] subscriber.complete();
}
