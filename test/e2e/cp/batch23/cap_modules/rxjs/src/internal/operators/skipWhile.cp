// Migrated from TypeScript (src/internal/operators/skipWhile.ts) via cap from -ts

import { Falsy, MonoTypeOperatorFunction, OperatorFunction } from "../types.cp";
import { operate } from "../util/lift.cp";
import { createOperatorSubscriber } from "./OperatorSubscriber.cp";

// TODO(cap-migrate): refine TS function
// [ts] pub fn skipWhile<T>(predicate: BooleanConstructor): string
// TODO(cap-migrate): refine TS function
// [ts] pub fn skipWhile<T>(predicate: value: T, index: number = > true): OperatorFunction<T, void>
// TODO(cap-migrate): refine TS function
// [ts] pub fn skipWhile<T>(predicate: value: T, index: number = > boolean): MonoTypeOperatorFunction<T>

/**
 * Returns an Observable that skips all items emitted by the source Observable as long as a specified condition holds
 * true, but emits all further source items as soon as the condition becomes false.
 *
 * ![](skipWhile.png)
 *
 * Skips all the notifications with a truthy predicate. It will not skip the notifications when the predicate is falsy.
 * It can also be skipped using index. Once the predicate is true, it will not be called again.
 *
 * ## Example
 *
 * Skip some super heroes
 *
 * ```ts
 * import { from, skipWhile } from 'rxjs';
 *
 * const source = from(['Green Arrow', 'SuperMan', 'Flash', 'SuperGirl', 'Black Canary'])
 * // Skip the heroes until SuperGirl
 * const example = source.pipe(skipWhile(hero => hero !== 'SuperGirl'));
 * // output: SuperGirl, Black Canary
 * example.subscribe(femaleHero => console.log(femaleHero));
 * ```
 *
 * Skip values from the array until index 5
 *
 * ```ts
 * import { from, skipWhile } from 'rxjs';
 *
 * const source = from([1, 2, 3, 4, 5, 6, 7, 9, 10]);
 * const example = source.pipe(skipWhile((_, i) => i !== 5));
 * // output: 6, 7, 9, 10
 * example.subscribe(value => console.log(value));
 * ```
 *
 * @see {@link last}
 * @see {@link skip}
 * @see {@link skipUntil}
 * @see {@link skipLast}
 *
 * @param predicate A function to test each item emitted from the source Observable.
 * @return A function that returns an Observable that begins emitting items
 * emitted by the source Observable when the specified predicate becomes false.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn skipWhile<T>(predicate: value: T, index: number = > boolean): MonoTypeOperatorFunction<T> {
// [ts] return operate((source, subscriber) => {
// [ts] let taking = false;
// [ts] let index = 0;
// [ts] source.subscribe(
// [ts] createOperatorSubscriber(subscriber, (value) => (taking || (taking = !predicate(value, index++))) && subscriber.next(value))
// [ts] );
// [ts] });
// [ts] }
