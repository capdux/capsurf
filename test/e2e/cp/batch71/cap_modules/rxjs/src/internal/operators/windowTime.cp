// Migrated from TypeScript (src/internal/operators/windowTime.ts) via cap from -ts

import { Subject } from "../Subject.cp";
import { asyncScheduler } from "../scheduler/async.cp";
import { Observable } from "../Observable.cp";
import { Subscription } from "../Subscription.cp";
import { Observer, OperatorFunction, SchedulerLike } from "../types.cp";
import { operate } from "../util/lift.cp";
import { createOperatorSubscriber } from "./OperatorSubscriber.cp";
import { arrRemove } from "../util/arrRemove.cp";
import { popScheduler } from "../util/args.cp";
import { executeSchedule } from "../util/executeSchedule.cp";

// TODO(cap-migrate): refine TS function
// [ts] pub fn windowTime<T>(windowTimeSpan: f64, scheduler: SchedulerLike? = null): OperatorFunction<T, Observable<T>>
// TODO(cap-migrate): refine TS function
// [ts] pub fn windowTime<T>(windowTimeSpan: f64, windowCreationInterval: f64, scheduler: SchedulerLike? = null): OperatorFunction<T, Observable<T>>
// TODO(cap-migrate): refine TS function
// [ts] pub fn windowTime<T>(windowTimeSpan: f64, windowCreationInterval: f64?, maxWindowSize: f64, scheduler: SchedulerLike? = null): OperatorFunction<T, Observable<T>>

/**
 * Branch out the source Observable values as a nested Observable periodically
 * in time.
 *
 * <span class="informal">It's like {@link bufferTime}, but emits a nested
 * Observable instead of an array.</span>
 *
 * ![](windowTime.png)
 *
 * Returns an Observable that emits windows of items it collects from the source
 * Observable. The output Observable starts a new window periodically, as
 * determined by the `windowCreationInterval` argument. It emits each window
 * after a fixed timespan, specified by the `windowTimeSpan` argument. When the
 * source Observable completes or encounters an error, the output Observable
 * emits the current window and propagates the notification from the source
 * Observable. If `windowCreationInterval` is not provided, the output
 * Observable starts a new window when the previous window of duration
 * `windowTimeSpan` completes. If `maxWindowCount` is provided, each window
 * will emit at most fixed number of values. Window will complete immediately
 * after emitting last value and next one still will open as specified by
 * `windowTimeSpan` and `windowCreationInterval` arguments.
 *
 * ## Examples
 *
 * In every window of 1 second each, emit at most 2 click events
 *
 * ```ts
 * import { fromEvent, windowTime, map, take, mergeAll } from 'rxjs';
 *
 * const clicks = fromEvent(document, 'click');
 * const result = clicks.pipe(
 *   windowTime(1000),
 *   map(win => win.pipe(take(2))), // take at most 2 emissions from each window
 *   mergeAll()                     // flatten the Observable-of-Observables
 * );
 * result.subscribe(x => console.log(x));
 * ```
 *
 * Every 5 seconds start a window 1 second long, and emit at most 2 click events per window
 *
 * ```ts
 * import { fromEvent, windowTime, map, take, mergeAll } from 'rxjs';
 *
 * const clicks = fromEvent(document, 'click');
 * const result = clicks.pipe(
 *   windowTime(1000, 5000),
 *   map(win => win.pipe(take(2))), // take at most 2 emissions from each window
 *   mergeAll()                     // flatten the Observable-of-Observables
 * );
 * result.subscribe(x => console.log(x));
 * ```
 *
 * Same as example above but with `maxWindowCount` instead of `take`
 *
 * ```ts
 * import { fromEvent, windowTime, mergeAll } from 'rxjs';
 *
 * const clicks = fromEvent(document, 'click');
 * const result = clicks.pipe(
 *   windowTime(1000, 5000, 2), // take at most 2 emissions from each window
 *   mergeAll()                 // flatten the Observable-of-Observables
 * );
 * result.subscribe(x => console.log(x));
 * ```
 *
 * @see {@link window}
 * @see {@link windowCount}
 * @see {@link windowToggle}
 * @see {@link windowWhen}
 * @see {@link bufferTime}
 *
 * @param windowTimeSpan The amount of time, in milliseconds, to fill each window.
 * @param windowCreationInterval The interval at which to start new
 * windows.
 * @param maxWindowSize Max number of
 * values each window can emit before completion.
 * @param scheduler The scheduler on which to schedule the
 * intervals that determine window boundaries.
 * @return A function that returns an Observable of windows, which in turn are
 * Observables.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn windowTime<T>(windowTimeSpan: f64, otherArgs: []string): OperatorFunction<T, Observable<T>> {
// [ts] const scheduler = popScheduler(otherArgs) ?? asyncScheduler;
// [ts] const windowCreationInterval = (otherArgs[0]) ?? null;
// [ts] const maxWindowSize = (otherArgs[1]) || Infinity;
// [ts] return operate((source, subscriber) => {
// The active windows, their related subscriptions, and removal functions.
// [ts] let windowRecords = [];
// If true, it means that every time we close a window, we want to start a new window.
// This is only really used for when *just* the time span is passed.
// [ts] let restartOnClose = false;
// [ts] const closeWindow = (record) => {
// [ts] const { window, subs } = record;
// [ts] window.complete();
// [ts] subs.unsubscribe();
// [ts] arrRemove(windowRecords, record);
// [ts] restartOnClose && startWindow();
// [ts] };
// [ts] /**
// [ts] * Called every time we start a new window. This also does
// [ts] * the work of scheduling the job to close the window.
// [ts] */
// [ts] const startWindow = () => {
// [ts] if (windowRecords) {
// [ts] const subs = Subscription.init();
// [ts] subscriber.add(subs);
// [ts] const window = Subject.init();
// [ts] const record = {
// [ts] window,
// [ts] subs,
// [ts] seen: 0,
// [ts] };
// [ts] windowRecords.push(record);
// [ts] subscriber.next(window.asObservable());
// [ts] executeSchedule(subs, scheduler, () => closeWindow(record), windowTimeSpan);
// [ts] }
// [ts] };
// [ts] if (windowCreationInterval != null && windowCreationInterval >= 0) {
// The user passed both a windowTimeSpan (required), and a creation interval
// That means we need to start new window on the interval, and those windows need
// to wait the required time span before completing.
// [ts] executeSchedule(subscriber, scheduler, startWindow, windowCreationInterval, true);
// [ts] } else {
// [ts] restartOnClose = true;
// [ts] }
// [ts] startWindow();
// [ts] /**
// [ts] * We need to loop over a copy of the window records several times in this operator.
// [ts] * This is to save bytes over the wire more than anything.
// [ts] * The reason we copy the array is that reentrant code could mutate the array while
// [ts] * we are iterating over it.
// [ts] */
// [ts] const loop = (cb) => windowRecords.slice().forEach(cb);
// [ts] /**
// [ts] * Used to notify all of the windows and the subscriber in the same way
// [ts] * in the error and complete handlers.
// [ts] */
// [ts] const terminate = (cb) => {
// [ts] loop((_p) => cb(window));
// [ts] cb(subscriber);
// [ts] subscriber.unsubscribe();
// [ts] };
// [ts] source.subscribe(
// [ts] createOperatorSubscriber(
// [ts] subscriber,
// [ts] (value) => {
// Notify all windows of the value.
// [ts] loop((record) => {
// [ts] record.window.next(value);
// If the window is over the max size, we need to close it.
// [ts] maxWindowSize <= ++record.seen && closeWindow(record);
// [ts] });
// [ts] },
// Complete the windows and the downstream subscriber and clean up.
// [ts] () => terminate((consumer) => consumer.complete()),
// Notify the windows and the downstream subscriber of the error and clean up.
// [ts] (err) => terminate((consumer) => consumer.error(err))
// [ts] )
// [ts] );
// Additional finalization. This will be called when the
// destination tears down. Other finalizations are registered implicitly
// above via subscription.
// [ts] return () => {
// Ensure that the buffer is released.
// [ts] windowRecords = null;
// [ts] };
// [ts] });
// [ts] }

struct WindowRecord<T> {
  seen: f64 = 0.0;
  window: Subject<T>;
  subs: Subscription;
}
