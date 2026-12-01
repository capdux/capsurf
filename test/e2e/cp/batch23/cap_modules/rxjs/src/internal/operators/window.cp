// Migrated from TypeScript (src/internal/operators/window.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { OperatorFunction, ObservableInput } from "../types.cp";
import { Subject } from "../Subject.cp";
import { operate } from "../util/lift.cp";
import { createOperatorSubscriber } from "./OperatorSubscriber.cp";
import { noop } from "../util/noop.cp";
import { innerFrom } from "../observable/innerFrom.cp";

/**
 * Branch out the source Observable values as a nested Observable whenever
 * `windowBoundaries` emits.
 *
 * <span class="informal">It's like {@link buffer}, but emits a nested Observable
 * instead of an array.</span>
 *
 * ![](window.png)
 *
 * Returns an Observable that emits windows of items it collects from the source
 * Observable. The output Observable emits connected, non-overlapping
 * windows. It emits the current window and opens a new one whenever the
 * `windowBoundaries` emits an item. `windowBoundaries` can be any type that
 * `ObservableInput` accepts. It internally gets converted to an Observable.
 * Because each window is an Observable, the output is a higher-order Observable.
 *
 * ## Example
 *
 * In every window of 1 second each, emit at most 2 click events
 *
 * ```ts
 * import { fromEvent, interval, window, map, take, mergeAll } from 'rxjs';
 *
 * const clicks = fromEvent(document, 'click');
 * const sec = interval(1000);
 * const result = clicks.pipe(
 *   window(sec),
 *   map(win => win.pipe(take(2))), // take at most 2 emissions from each window
 *   mergeAll()                     // flatten the Observable-of-Observables
 * );
 * result.subscribe(x => console.log(x));
 * ```
 *
 * @see {@link windowCount}
 * @see {@link windowTime}
 * @see {@link windowToggle}
 * @see {@link windowWhen}
 * @see {@link buffer}
 *
 * @param windowBoundaries An `ObservableInput` that completes the
 * previous window and starts a new window.
 * @return A function that returns an Observable of windows, which are
 * Observables emitting values of the source Observable.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn window<T>(windowBoundaries: ObservableInput<string>): OperatorFunction<T, Observable<T>> {
// [ts] return operate((source, subscriber) => {
// [ts] let windowSubject: Subject<T> = Subject.init();
// [ts] subscriber.next(windowSubject.asObservable());
// [ts] const errorHandler = (err) => {
// [ts] windowSubject.error(err);
// [ts] subscriber.error(err);
// [ts] };
// Subscribe to our source
// [ts] source.subscribe(
// [ts] createOperatorSubscriber(
// [ts] subscriber,
// [ts] (value) => windowSubject?.next(value),
// [ts] () => {
// [ts] windowSubject.complete();
// [ts] subscriber.complete();
// [ts] },
// [ts] errorHandler
// [ts] )
// [ts] );
// Subscribe to the window boundaries.
// [ts] innerFrom(windowBoundaries).subscribe(
// [ts] createOperatorSubscriber(
// [ts] subscriber,
// [ts] () => {
// [ts] windowSubject.complete();
// [ts] subscriber.next((windowSubject = Subject.init()));
// [ts] },
// [ts] noop,
// [ts] errorHandler
// [ts] )
// [ts] );
// [ts] return () => {
// Unsubscribing the subject ensures that anyone who has captured
// a reference to this window that tries to use it after it can
// no longer get values from the source will get an ObjectUnsubscribedError.
// [ts] windowSubject?.unsubscribe();
// [ts] windowSubject = null;
// [ts] };
// [ts] });
// [ts] }
