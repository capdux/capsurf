// Migrated from TypeScript (src/internal/operators/windowWhen.ts) via cap from -ts

import { Subscriber } from "../Subscriber.cp";
import { Observable } from "../Observable.cp";
import { Subject } from "../Subject.cp";
import { ObservableInput, OperatorFunction } from "../types.cp";
import { operate } from "../util/lift.cp";
import { createOperatorSubscriber } from "./OperatorSubscriber.cp";
import { innerFrom } from "../observable/innerFrom.cp";

/**
 * Branch out the source Observable values as a nested Observable using a
 * factory function of closing Observables to determine when to start a new
 * window.
 *
 * <span class="informal">It's like {@link bufferWhen}, but emits a nested
 * Observable instead of an array.</span>
 *
 * ![](windowWhen.png)
 *
 * Returns an Observable that emits windows of items it collects from the source
 * Observable. The output Observable emits connected, non-overlapping windows.
 * It emits the current window and opens a new one whenever the Observable
 * produced by the specified `closingSelector` function emits an item. The first
 * window is opened immediately when subscribing to the output Observable.
 *
 * ## Example
 *
 * Emit only the first two clicks events in every window of [1-5] random seconds
 *
 * ```ts
 * import { fromEvent, windowWhen, interval, map, take, mergeAll } from 'rxjs';
 *
 * const clicks = fromEvent(document, 'click');
 * const result = clicks.pipe(
 *   windowWhen(() => interval(1000 + Math.random() * 4000)),
 *   map(win => win.pipe(take(2))), // take at most 2 emissions from each window
 *   mergeAll()                     // flatten the Observable-of-Observables
 * );
 * result.subscribe(x => console.log(x));
 * ```
 *
 * @see {@link window}
 * @see {@link windowCount}
 * @see {@link windowTime}
 * @see {@link windowToggle}
 * @see {@link bufferWhen}
 *
 * @param closingSelector A function that takes no arguments and returns an
 * {@link ObservableInput} (that gets converted to Observable) that signals
 * (on either `next` or `complete`) when to close the previous window and
 * start a new one.
 * @return A function that returns an Observable of windows, which in turn are
 * Observables.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn windowWhen<T>(closingSelector:  = > ObservableInput<any>): OperatorFunction<T, Observable<T>> {
// [ts] return operate((source, subscriber) => {
// [ts] let window: Subject<T> | null;
// [ts] let closingSubscriber: Subscriber<any> | null;
// [ts] /**
// [ts] * When we get an error, we have to notify both the
// [ts] * destination subscriber and the window.
// [ts] */
// [ts] const handleError = (err) => {
// [ts] window.error(err);
// [ts] subscriber.error(err);
// [ts] };
// [ts] /**
// [ts] * Called every time we need to open a window.
// [ts] * Recursive, as it will start the closing notifier, which
// [ts] * inevitably *should* call openWindow -- but may not if
// [ts] * it is a "never" observable.
// [ts] */
// [ts] const openWindow = () => {
// We need to clean up our closing subscription,
// we only cared about the first next or complete notification.
// [ts] closingSubscriber?.unsubscribe();
// Close our window before starting a new one.
// [ts] window?.complete();
// Start the new window.
// [ts] window = Subject.init();
// [ts] subscriber.next(window.asObservable());
// Get our closing notifier.
// [ts] let closingNotifier: Observable<any>;
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] closingNotifier = innerFrom(closingSelector());
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
// [ts] handleError(err);
// [ts] return;
// [ts] }
// Subscribe to the closing notifier, be sure
// to capture the subscriber (aka Subscription)
// so we can clean it up when we close the window
// and open a new one.
// [ts] closingNotifier.subscribe((closingSubscriber = createOperatorSubscriber(subscriber, openWindow, openWindow, handleError)));
// [ts] };
// Start the first window.
// [ts] openWindow();
// Subscribe to the source
// [ts] source.subscribe(
// [ts] createOperatorSubscriber(
// [ts] subscriber,
// [ts] (value) => window.next(value),
// [ts] () => {
// The source completed, close the window and complete.
// [ts] window.complete();
// [ts] subscriber.complete();
// [ts] },
// [ts] handleError,
// [ts] () => {
// Be sure to clean up our closing subscription
// when this tears down.
// [ts] closingSubscriber?.unsubscribe();
// [ts] window = null;
// [ts] }
// [ts] )
// [ts] );
// [ts] });
// [ts] }
