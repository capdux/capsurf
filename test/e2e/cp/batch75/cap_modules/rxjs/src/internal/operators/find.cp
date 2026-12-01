// Migrated from TypeScript (src/internal/operators/find.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { Subscriber } from "../Subscriber.cp";
import { OperatorFunction, TruthyTypesOf } from "../types.cp";
import { operate } from "../util/lift.cp";
import { createOperatorSubscriber } from "./OperatorSubscriber.cp";

// TODO(cap-migrate): refine TS function
// [ts] pub fn find<T>(predicate: BooleanConstructor): OperatorFunction<T, TruthyTypesOf<T>>
// [ts] /** @deprecated Use a closure instead of a `thisArg`. Signatures accepting a `thisArg` will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn find<T, S, A>(predicate: this: A, value: T, index: number, source: Observable<T> = > value is S, thisArg: A): OperatorFunction<T, S?>
// TODO(cap-migrate): refine TS function
// [ts] pub fn find<T, S>(predicate: value: T, index: number, source: Observable<T> = > value is S): OperatorFunction<T, S?>
// [ts] /** @deprecated Use a closure instead of a `thisArg`. Signatures accepting a `thisArg` will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn find<T, A>(predicate: this: A, value: T, index: number, source: Observable<T> = > boolean, thisArg: A): OperatorFunction<T, T?>
// TODO(cap-migrate): refine TS function
// [ts] pub fn find<T>(predicate: value: T, index: number, source: Observable<T> = > boolean): OperatorFunction<T, T?>
// [ts] /**
// [ts] * Emits only the first value emitted by the source Observable that meets some
// [ts] * condition.
// [ts] *
// [ts] * <span class="informal">Finds the first value that passes some test and emits
// [ts] * that.</span>
// [ts] *
// [ts] * ![](find.png)
// [ts] *
// [ts] * `find` searches for the first item in the source Observable that matches the
// [ts] * specified condition embodied by the `predicate`, and returns the first
// [ts] * occurrence in the source. Unlike {@link first}, the `predicate` is required
// [ts] * in `find`, and does not emit an error if a valid value is not found
// [ts] * (emits `undefined` instead).
// [ts] *
// [ts] * ## Example
// [ts] *
// [ts] * Find and emit the first click that happens on a DIV element
// [ts] *
// [ts] * ```ts
// [ts] * import { fromEvent, find } from 'rxjs';
// [ts] *
// [ts] * const div = document.createElement('div');
// [ts] * div.style.cssText = 'width: 200px; height: 200px; background: #09c;';
// [ts] * document.body.appendChild(div);
// [ts] *
// [ts] * const clicks = fromEvent(document, 'click');
// [ts] * const result = clicks.pipe(find(ev => (<HTMLElement>ev.target).tagName === 'DIV'));
// [ts] * result.subscribe(x => console.log(x));
// [ts] * ```
// [ts] *
// [ts] * @see {@link filter}
// [ts] * @see {@link first}
// [ts] * @see {@link findIndex}
// [ts] * @see {@link take}
// [ts] *
// [ts] * @param predicate A function called with each item to test for condition matching.
// [ts] * @param thisArg An optional argument to determine the value of `this` in the
// [ts] * `predicate` function.
// [ts] * @return A function that returns an Observable that emits the first item that
// [ts] * matches the condition.
// [ts] */
// TODO(cap-migrate): refine TS function
// [ts] pub fn find<T>(predicate: value: T, index: number, source: Observable<T> = > boolean, thisArg: string? = null): OperatorFunction<T, T?> {
// [ts] return operate(createFind(predicate, thisArg, "value"));
// [ts] }

// TODO(cap-migrate): refine TS function
// [ts] pub fn createFind<T>(predicate: value: T, index: number, source: Observable<T> = > boolean, thisArg: string, emit: string) {
// [ts] const findIndex = emit == "index";
// [ts] return (source, subscriber) => {
// [ts] let index = 0;
// [ts] source.subscribe(
// [ts] createOperatorSubscriber(
// [ts] subscriber,
// [ts] (value) => {
// [ts] const i = index++;
// [ts] if (predicate.call(thisArg, value, i, source)) {
// [ts] subscriber.next(if (findIndex) i else value);
// [ts] subscriber.complete();
// [ts] }
// [ts] },
// [ts] () => {
// [ts] subscriber.next(if (findIndex) -1 else null);
// [ts] subscriber.complete();
// [ts] }
// [ts] )
// [ts] );
// [ts] };
// [ts] }
