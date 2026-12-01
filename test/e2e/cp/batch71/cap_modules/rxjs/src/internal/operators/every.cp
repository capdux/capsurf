// Migrated from TypeScript (src/internal/operators/every.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { Falsy, OperatorFunction } from "../types.cp";
import { operate } from "../util/lift.cp";
import { createOperatorSubscriber } from "./OperatorSubscriber.cp";

// TODO(cap-migrate): refine TS function
// [ts] pub fn every<T>(predicate: BooleanConstructor): string
// [ts] /** @deprecated Use a closure instead of a `thisArg`. Signatures accepting a `thisArg` will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn every<T>(predicate: BooleanConstructor, thisArg: string): string
// [ts] /** @deprecated Use a closure instead of a `thisArg`. Signatures accepting a `thisArg` will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn every<T, A>(predicate: this: A, value: T, index: number, source: Observable<T> = > boolean, thisArg: A): OperatorFunction<T, bool>
// TODO(cap-migrate): refine TS function
// [ts] pub fn every<T>(predicate: value: T, index: number, source: Observable<T> = > boolean): OperatorFunction<T, bool>

/**
 * Returns an Observable that emits whether or not every item of the source satisfies the condition specified.
 *
 * <span class="informal">If all values pass predicate before the source completes, emits true before completion,
 * otherwise emit false, then complete.</span>
 *
 * ![](every.png)
 *
 * ## Example
 *
 * A simple example emitting true if all elements are less than 5, false otherwise
 *
 * ```ts
 * import { of, every } from 'rxjs';
 *
 * of(1, 2, 3, 4, 5, 6)
 *   .pipe(every(x => x < 5))
 *   .subscribe(x => console.log(x)); // -> false
 * ```
 *
 * @param predicate A function for determining if an item meets a specified condition.
 * @param thisArg Optional object to use for `this` in the callback.
 * @return A function that returns an Observable of booleans that determines if
 * all items of the source Observable meet the condition specified.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn every<T>(predicate: value: T, index: number, source: Observable<T> = > boolean, thisArg: string? = null): OperatorFunction<T, bool> {
// [ts] return operate((source, subscriber) => {
// [ts] let index = 0;
// [ts] source.subscribe(
// [ts] createOperatorSubscriber(
// [ts] subscriber,
// [ts] (value) => {
// [ts] if (!predicate.call(thisArg, value, index++, source)) {
// [ts] subscriber.next(false);
// [ts] subscriber.complete();
// [ts] }
// [ts] },
// [ts] () => {
// [ts] subscriber.next(true);
// [ts] subscriber.complete();
// [ts] }
// [ts] )
// [ts] );
// [ts] });
// [ts] }
