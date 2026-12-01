// Migrated from TypeScript (src/internal/observable/fromSubscribable.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { Subscriber } from "../Subscriber.cp";
import { Subscribable } from "../types.cp";

/**
 * Used to convert a subscribable to an observable.
 *
 * Currently, this is only used within internals.
 *
 * TODO: Discuss ObservableInput supporting "Subscribable".
 * https://github.com/ReactiveX/rxjs/issues/5909
 *
 * @param subscribable A subscribable
 */
pub fn fromSubscribable<T>(subscribable: Subscribable<T>) {
  return Observable.init((subscriber) => subscribable.subscribe(subscriber));
}
