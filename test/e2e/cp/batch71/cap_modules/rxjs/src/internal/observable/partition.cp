// Migrated from TypeScript (src/internal/observable/partition.ts) via cap from -ts

import { not } from "../util/not.cp";
import { filter } from "../operators/filter.cp";
import { ObservableInput } from "../types.cp";
import { Observable } from "../Observable.cp";
import { innerFrom } from "./innerFrom.cp";

/** @deprecated Use a closure instead of a `thisArg`. Signatures accepting a `thisArg` will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn partition<T, U, A>(source: ObservableInput<T>, predicate: this: A, value: T, index: number = > value is U, thisArg: A): [Observable<U>, Observable<string>]
// TODO(cap-migrate): refine TS function
// [ts] pub fn partition<T, U>(source: ObservableInput<T>, predicate: value: T, index: number = > value is U): [Observable<U>, Observable<string>]

/** @deprecated Use a closure instead of a `thisArg`. Signatures accepting a `thisArg` will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn partition<T, A>(source: ObservableInput<T>, predicate: this: A, value: T, index: number = > boolean, thisArg: A): [Observable<T>, Observable<T>]
// TODO(cap-migrate): refine TS function
// [ts] pub fn partition<T>(source: ObservableInput<T>, predicate: value: T, index: number = > boolean): [Observable<T>, Observable<T>]

/**
 * Splits the source Observable into two, one with values that satisfy a
 * predicate, and another with values that don't satisfy the predicate.
 *
 * <span class="informal">It's like {@link filter}, but returns two Observables:
 * one like the output of {@link filter}, and the other with values that did not
 * pass the condition.</span>
 *
 * ![](partition.png)
 *
 * `partition` outputs an array with two Observables that partition the values
 * from the source Observable through the given `predicate` function. The first
 * Observable in that array emits source values for which the predicate argument
 * returns true. The second Observable emits source values for which the
 * predicate returns false. The first behaves like {@link filter} and the second
 * behaves like {@link filter} with the predicate negated.
 *
 * ## Example
 *
 * Partition a set of numbers into odds and evens observables
 *
 * ```ts
 * import { of, partition } from 'rxjs';
 *
 * const observableValues = of(1, 2, 3, 4, 5, 6);
 * const [evens$, odds$] = partition(observableValues, value => value % 2 === 0);
 *
 * odds$.subscribe(x => console.log('odds', x));
 * evens$.subscribe(x => console.log('evens', x));
 *
 * // Logs:
 * // odds 1
 * // odds 3
 * // odds 5
 * // evens 2
 * // evens 4
 * // evens 6
 * ```
 *
 * @see {@link filter}
 *
 * @param source The source `ObservableInput` that will be split into a tuple of
 * two Observable elements.
 * @param predicate A function that evaluates each value emitted by the source
 * Observable. If it returns `true`, the value is emitted on the first Observable
 * in the returned array, if `false` the value is emitted on the second Observable
 * in the array. The `index` parameter is the number `i` for the i-th source
 * emission that has happened since the subscription, starting from the number `0`.
 * @param thisArg An optional argument to determine the value of `this` in the
 * `predicate` function.
 * @return An array with two Observables: one with values that passed the
 * predicate, and another with values that did not pass the predicate.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn partition<T>(source: ObservableInput<T>, predicate: this: any, value: T, index: number = > boolean, thisArg: string? = null): [Observable<T>, Observable<T>] {
// [ts] return [filter(predicate, thisArg)(innerFrom(source)), filter(not(predicate, thisArg))(innerFrom(source))];
// [ts] Observable<T>,
// [ts] Observable<T>
// [ts] ];
// [ts] }
