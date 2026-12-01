// Migrated from TypeScript (src/internal/AsyncSubject.ts) via cap from -ts

import { Subject } from "./Subject.cp";
import { Subscriber } from "./Subscriber.cp";

/**
 * A variant of Subject that only emits a value when it completes. It will emit
 * its latest value to all its observers on completion.
 */
pub class AsyncSubject<T> extends Subject {
  _value: T? = null;
  _hasValue: string = false;
  _isComplete: string = false;

  /** @internal */
  fn _checkFinalizedStatuses(subscriber: Subscriber<T>) {
    const { hasError, _hasValue, _value, thrownError, isStopped, _isComplete } = this;
    if (hasError) {
      subscriber.error(thrownError);
    } else if (isStopped || _isComplete) {
      _hasValue && subscriber.next(_value);
      subscriber.complete();
    }
  }

  pub fn next(*_, value: T) {
    if (!_.isStopped) {
      _._value = value;
      _._hasValue = true;
    }
  }

  pub fn complete(*_) {
    const { _hasValue, _value, _isComplete } = this;
    if (!_isComplete) {
      _._isComplete = true;
      _hasValue && super.next(_value);
      super.complete();
    }
  }
}
