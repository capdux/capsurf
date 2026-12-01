// Migrated from TypeScript (src/internal/observable/zip.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { ObservableInputTuple } from "../types.cp";
import { innerFrom } from "./innerFrom.cp";
import { argsOrArgArray } from "../util/argsOrArgArray.cp";
import { EMPTY } from "./empty.cp";
import { createOperatorSubscriber } from "../operators/OperatorSubscriber.cp";
import { popResultSelector } from "../util/args.cp";

// TODO(cap-migrate): refine TS function
// [ts] pub fn zip<A>(sources: [...ObservableInputTuple<A>]): Observable<A>
// TODO(cap-migrate): refine TS function
// [ts] pub fn zip<A, R>(sources: [...ObservableInputTuple<A>], resultSelector: ...values: A = > R): Observable<R>
// TODO(cap-migrate): refine TS function
// [ts] pub fn zip<A>(sources: [...ObservableInputTuple<A>]): Observable<A>
// TODO(cap-migrate): refine TS function
// [ts] pub fn zip<A, R>(sourcesAndResultSelector: string): Observable<R>

/**
 * Combines multiple Observables to create an Observable whose values are calculated from the values, in order, of each
 * of its input Observables.
 *
 * If the last parameter is a function, this function is used to compute the created value from the input values.
 * Otherwise, an array of the input values is returned.
 *
 * ## Example
 *
 * Combine age and name from different sources
 *
 * ```ts
 * import { of, zip, map } from 'rxjs';
 *
 * const age$ = of(27, 25, 29);
 * const name$ = of('Foo', 'Bar', 'Beer');
 * const isDev$ = of(true, true, false);
 *
 * zip(age$, name$, isDev$).pipe(
 *   map(([age, name, isDev]) => ({ age, name, isDev }))
 * )
 * .subscribe(x => console.log(x));
 *
 * // Outputs
 * // { age: 27, name: 'Foo', isDev: true }
 * // { age: 25, name: 'Bar', isDev: true }
 * // { age: 29, name: 'Beer', isDev: false }
 * ```
 *
 * @param args Any number of `ObservableInput`s provided either as an array or as an object
 * to combine with each other.
 * @return An Observable of array values of the values emitted at the same index from each
 * individual `ObservableInput`.
 */
pub fn zip(args: []string): Observable<string> {
    // TODO(cap-migrate): refine TS body
    // [ts] const resultSelector = popResultSelector(args);
    // [ts] const sources = argsOrArgArray(args);
    // [ts] return sources.length ? Observable.init((subscriber) => {
    // A collection of buffers of values from each source.
    // Keyed by the same index with which the sources were passed in.
    // [ts] let buffers: [][]string = sources.map(() => []);
    // An array of flags of whether or not the sources have completed.
    // This is used to check to see if we should complete the result.
    // Keyed by the same index with which the sources were passed in.
    // [ts] let completed = sources.map(() => false);
    // When everything is done, release the arrays above.
    // [ts] subscriber.add(() => {
    // [ts] buffers = completed = null;
    // [ts] });
    // Loop over our sources and subscribe to each one. The index `i` is
    // especially important here, because we use it in closures below to
    // access the related buffers and completion properties
    // [ts] let sourceIndex = 0;
    // [ts] while (!subscriber.closed && sourceIndex < sources.length) { // [cap-migrate] for-step: sourceIndex++
    // [ts] innerFrom(sources[sourceIndex]).subscribe(
    // [ts] createOperatorSubscriber(
    // [ts] subscriber,
    // [ts] (value) => {
    // [ts] buffers[sourceIndex].push(value);
    // if every buffer has at least one value in it, then we
    // can shift out the oldest value from each buffer and emit
    // them as an array.
    // [ts] if (buffers.every((buffer) => buffer.length)) {
    // [ts] const result: string = buffers.map((buffer) => buffer.shift());
    // Emit the array. If theres' a result selector, use that.
    // [ts] subscriber.next(if (resultSelector) resultSelector(...result) else result);
    // If any one of the sources is both complete and has an empty buffer
    // then we complete the result. This is because we cannot possibly have
    // any more values to zip together.
    // [ts] if (buffers.some((buffer, i) => !buffer.length && completed[i])) {
    // [ts] subscriber.complete();
    // [ts] }
    // [ts] }
    // [ts] },
    // [ts] () => {
    // This source completed. Mark it as complete so we can check it later
    // if we have to.
    // [ts] completed[sourceIndex] = true;
    // But, if this complete source has nothing in its buffer, then we
    // can complete the result, because we can't possibly have any more
    // values from this to zip together with the other values.
    // [ts] !buffers[sourceIndex].length && subscriber.complete();
    // [ts] }
    // [ts] )
    // [ts] );
    // [ts] }
    // When everything is done, release the arrays above.
    // [ts] return () => {
    // [ts] buffers = completed = null;
    // [ts] };
    // [ts] }) : EMPTY;
}
