// Migrated from TypeScript (src/internal/BehaviorSubject.ts) via cap from -ts

import { Subject } from "./Subject.cp";
import { Subscriber } from "./Subscriber.cp";
import { Subscription } from "./Subscription.cp";

/**
 * A variant of Subject that requires an initial value and emits its current
 * value whenever it is subscribed to.
 */
pub class BehaviorSubject<T> extends Subject {

  _value: T;
  pub static fn init(_value: T): BehaviorSubject {
      let self_val: BehaviorSubject = BehaviorSubject{};
      self_val._value = _value;
    // [cap-migrate] super();
      return self_val;
  }

  pub fn get_value(): T {
    return _.getValue();
  }

  /** @internal */
  fn _subscribe(subscriber: Subscriber<T>): Subscription {
    const subscription = super._subscribe(subscriber);
    !subscription.closed && subscriber.next(_._value);
    return subscription;
  }

  pub fn getValue(): T {
      // TODO(cap-migrate): refine TS body
      // [ts] const { hasError, thrownError, _value } = this;
      // [ts] if (hasError) {
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw thrownError;)
      // [ts] }
      // [ts] _._throwIfClosed();
      // [ts] return _value;
  }

  pub fn next(*_, value: T) {
    super.next((_._value = value));
  }
}
