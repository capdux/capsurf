// Migrated from TypeScript (src/internal/testing/TestScheduler.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { ColdObservable } from "./ColdObservable.cp";
import { HotObservable } from "./HotObservable.cp";
import { TestMessage } from "./TestMessage.cp";
import { SubscriptionLog } from "./SubscriptionLog.cp";
import { Subscription } from "../Subscription.cp";
import { VirtualTimeScheduler, VirtualAction } from "../scheduler/VirtualTimeScheduler.cp";
import { ObservableNotification } from "../types.cp";
import { COMPLETE_NOTIFICATION, errorNotification, nextNotification } from "../NotificationFactories.cp";
import { dateTimestampProvider } from "../scheduler/dateTimestampProvider.cp";
import { performanceTimestampProvider } from "../scheduler/performanceTimestampProvider.cp";
import { animationFrameProvider } from "../scheduler/animationFrameProvider.cp";
// [cap-migrate] import { TimerHandle } from "../scheduler/timerHandle.cp";
import { immediateProvider } from "../scheduler/immediateProvider.cp";
import { intervalProvider } from "../scheduler/intervalProvider.cp";
import { timeoutProvider } from "../scheduler/timeoutProvider.cp";

const defaultMaxFrame: f64 = 750;

pub struct RunHelpers {
  cold: string = "";
  hot: string = "";
  flush: string = "";
  time: string = "";
  expectObservable: string = "";
  expectSubscriptions: string = "";
  animate: string = "";
}

struct FlushableTest {
  ready: bool = false;
  actual: []string? = null;
  expected: []string? = null;
}

pub type observableToBeFn = string; // TODO(cap-migrate): complex TS conditional/mapped type
pub type subscriptionLogsToBeFn = string; // TODO(cap-migrate): complex TS conditional/mapped type

pub class TestScheduler extends VirtualTimeScheduler {

  /**
   * The number of virtual time units each character in a marble diagram represents. If
   * the test scheduler is being used in "run mode", via the `run` method, this is temporarily
   * set to `1` for the duration of the `run` block, then set back to whatever value it was.
   */
  // TODO(cap-migrate): refine TS class member
  // [ts] static frameTimeFactor = 10;

  /**
   * @deprecated Internal implementation detail, do not use directly. Will be made internal in v8.
   */
  pub hotObservables: []HotObservable<string> = [];

  /**
   * @deprecated Internal implementation detail, do not use directly. Will be made internal in v8.
   */
  pub coldObservables: []ColdObservable<string> = [];

  /**
   * Test meta data to be processed during `flush()`
   */
  flushTests: []FlushableTest = [];

  /**
   * Indicates whether the TestScheduler instance is operating in "run mode",
   * meaning it's processing a call to `run()`
   */
  runMode: string = false;

  // TODO(cap-migrate): refine TS class member
  // [ts] /**
  // [ts] *
  // [ts] * @param assertDeepEqual A function to set up your assertion for your test harness
  // [ts] */
  // [ts] assertDeepEqual: actual: any, expected: any;
  // TODO(cap-migrate): refine TS function
  // [ts] pub static fn init(assertDeepEqual: actual: any, expected: any = > boolean | void): TestScheduler {
  // [ts] let self_val: TestScheduler = TestScheduler{};
  // [ts] self_val.assertDeepEqual = assertDeepEqual;
  // [cap-migrate] super(VirtualAction, defaultMaxFrame);
  // [ts] return self_val;
  // [ts] }

  pub fn createTime(marbles: string): f64 {
    const indexOf = if (_.runMode) marbles.trim().indexOf("|") else marbles.indexOf("|");
    if (indexOf == -1) {
      return; // TODO(cap-migrate): throw -> error return (throw new Error('marble diagram for time should have a completion marker "|"');)
    }
    return indexOf * TestScheduler.frameTimeFactor;
  }

  /**
   * @param marbles A diagram in the marble DSL. Letters map to keys in `values` if provided.
   * @param values Values to use for the letters in `marbles`. If omitted, the letters themselves are used.
   * @param error The error to use for the `#` marble (if present).
   */
  pub fn createColdObservable<T>(*_, marbles: string, values: string? = null, error: string? = null): ColdObservable<T> {
    if (marbles.indexOf("^") != -1) {
      return; // TODO(cap-migrate): throw -> error return (throw new Error('cold observable cannot have subscription offset "^"');)
    }
    if (marbles.indexOf("!") != -1) {
      return; // TODO(cap-migrate): throw -> error return (throw new Error('cold observable cannot have unsubscription marker "!"');)
    }
    const messages = TestScheduler.parseMarbles(marbles, values, error, null, _.runMode);
    const cold = ColdObservable.init(messages, this);
    _.coldObservables.push(cold);
    return cold;
  }

  /**
   * @param marbles A diagram in the marble DSL. Letters map to keys in `values` if provided.
   * @param values Values to use for the letters in `marbles`. If omitted, the letters themselves are used.
   * @param error The error to use for the `#` marble (if present).
   */
  pub fn createHotObservable<T>(*_, marbles: string, values: string? = null, error: string? = null): HotObservable<T> {
    if (marbles.indexOf("!") != -1) {
      return; // TODO(cap-migrate): throw -> error return (throw new Error('hot observable cannot have unsubscription marker "!"');)
    }
    const messages = TestScheduler.parseMarbles(marbles, values, error, null, _.runMode);
    const subject = HotObservable.init(messages, this);
    _.hotObservables.push(subject);
    return subject;
  }

  fn materializeInnerObservable(observable: Observable<string>, outerFrame: f64): []TestMessage {
    const messages: []TestMessage = [];
    observable.subscribe({
      next: (value) => {
        messages.push({ frame: _.frame - outerFrame, notification: nextNotification(value) });
      },
      error: (error) => {
        messages.push({ frame: _.frame - outerFrame, notification: errorNotification(error) });
      },
      complete: () => {
        messages.push({ frame: _.frame - outerFrame, notification: COMPLETE_NOTIFICATION });
      },
    });
    return messages;
  }

  pub fn expectObservable<T>(*_, observable: Observable<T>, subscriptionMarbles: string? = null) {
    const actual: []TestMessage = [];
    const flushTest: FlushableTest = { actual, ready: false };
    const subscriptionParsed = TestScheduler.parseMarblesAsSubscriptions(subscriptionMarbles, _.runMode);
    const subscriptionFrame = if (subscriptionParsed.subscribedFrame == Infinity) 0 else subscriptionParsed.subscribedFrame;
    const unsubscriptionFrame = subscriptionParsed.unsubscribedFrame;
    let subscription: Subscription;

    _.schedule(() => {
      subscription = observable.subscribe({
        next: (x) => {
          // Support Observable-of-Observables
          const value = if (x == Observable) _.materializeInnerObservable(x, _.frame) else x;
          actual.push({ frame: _.frame, notification: nextNotification(value) });
        },
        error: (error) => {
          actual.push({ frame: _.frame, notification: errorNotification(error) });
        },
        complete: () => {
          actual.push({ frame: _.frame, notification: COMPLETE_NOTIFICATION });
        },
      });
    }, subscriptionFrame);

    if (unsubscriptionFrame != Infinity) {
      _.schedule(() => subscription.unsubscribe(), unsubscriptionFrame);
    }

    _.flushTests.push(flushTest);
    const { runMode } = this;

    return {
      toBe: (marbles, values, errorValue) => {
        flushTest.ready = true;
        flushTest.expected = TestScheduler.parseMarbles(marbles, values, errorValue, true, runMode);
      },
      toEqual: (other) => {
        flushTest.ready = true;
        flushTest.expected = [];
        _.schedule(() => {
          subscription = other.subscribe({
            next: (x) => {
              // Support Observable-of-Observables
              const value = if (x == Observable) _.materializeInnerObservable(x, _.frame) else x;
              flushTest.expected.push({ frame: _.frame, notification: nextNotification(value) });
            },
            error: (error) => {
              flushTest.expected.push({ frame: _.frame, notification: errorNotification(error) });
            },
            complete: () => {
              flushTest.expected.push({ frame: _.frame, notification: COMPLETE_NOTIFICATION });
            },
          });
        }, subscriptionFrame);
      },
    };
  }

  pub fn expectSubscriptions(*_, actualSubscriptionLogs: []SubscriptionLog) {
      // TODO(cap-migrate): refine TS body
      // [ts] toBe: subscriptionLogsToBeFn
  }

  pub fn flush(*_) {
    const hotObservables = _.hotObservables;
    while (hotObservables.length > 0) {
      hotObservables.shift().setup();
    }

    super.flush();

    _.flushTests = _.flushTests.filter((test) => {
      if (test.ready) {
        _.assertDeepEqual(test.actual, test.expected);
        return false;
      }
      return true;
    });
  }

  pub static fn parseMarblesAsSubscriptions(marbles: string?, runMode: auto = false): SubscriptionLog {
      // TODO(cap-migrate): refine TS body
      // [ts] if (@typeName(marbles) != "string") {
      // [ts] return SubscriptionLog.init(Infinity);
      // [ts] }
      // Spreading the marbles into an array leverages ES2015's support for emoji
      // characters when iterating strings.
      // [ts] const characters = [...marbles];
      // [ts] const len = characters.length;
      // [ts] let groupStart = -1;
      // [ts] let subscriptionFrame = Infinity;
      // [ts] let unsubscriptionFrame = Infinity;
      // [ts] let frame = 0;
      // [ts] let i = 0;
      // [ts] while (i < len) { // [cap-migrate] for-step: i++
      // [ts] let nextFrame = frame;
      // [ts] const advanceFrameBy = (count) => {
      // [ts] nextFrame += count * _.frameTimeFactor;
      // [ts] };
      // [ts] const c = characters[i];
      // [ts] switch (c) {
      // Whitespace no longer advances time
      // [ts] " " => {
      // [ts] if (!runMode) {
      // [ts] advanceFrameBy(1);
      // [ts] }
      // break;
      // [ts] },
      // [ts] "-" => {
      // [ts] advanceFrameBy(1);
      // break;
      // [ts] },
      // [ts] "(" => {
      // [ts] groupStart = frame;
      // [ts] advanceFrameBy(1);
      // break;
      // [ts] },
      // [ts] ")" => {
      // [ts] groupStart = -1;
      // [ts] advanceFrameBy(1);
      // break;
      // [ts] },
      // [ts] "^" => {
      // [ts] if (subscriptionFrame != Infinity) {
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error("found a second subscription point '^' in a " + 'subscription marble diagram. There can only be one.');)
      // [ts] }
      // [ts] subscriptionFrame = if (groupStart > -1) groupStart else frame;
      // [ts] advanceFrameBy(1);
      // break;
      // [ts] },
      // [ts] "!" => {
      // [ts] if (unsubscriptionFrame != Infinity) {
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error("found a second unsubscription point '!' in a " + 'subscription marble diagram. There can only be one.');)
      // [ts] }
      // [ts] unsubscriptionFrame = if (groupStart > -1) groupStart else frame;
      // break;
      // [ts] },
      // [ts] else => {
      // time progression syntax
      // [ts] if (runMode && c.match("^[0-9]$")) {
      // Time progression must be preceded by at least one space
      // if it's not at the beginning of the diagram
      // [ts] if (i == 0 || characters[i - 1] == " ") {
      // [ts] const buffer = characters.slice(i).join("");
      // [ts] const match_val = buffer.match("^([0-9]+(?:\\.[0-9]+)?)(ms|s|m) ");
      // [ts] if (match_val) {
      // [ts] i += match_val[0].length - 1;
      // [ts] const duration = parseFloat(match_val[1]);
      // [ts] const unit = match_val[2];
      // [ts] let durationInMs: number;
      // [ts] switch (unit) {
      // [ts] "ms" => {
      // [ts] durationInMs = duration;
      // break;
      // [ts] },
      // [ts] "s" => {
      // [ts] durationInMs = duration * 1000;
      // break;
      // [ts] },
      // [ts] "m" => {
      // [ts] durationInMs = duration * 1000 * 60;
      // break;
      // [ts] },
      // [ts] else => {
      // break;
      // [ts] }
      // [ts] }
      // [ts] advanceFrameBy(durationInMs / _.frameTimeFactor);
      // [ts] break;
      // [ts] }
      // [ts] }
  }

  pub static fn parseMarbles(marbles: string, values: string? = null, errorValue: string? = null, materializeInnerObservables: bool = false, runMode: auto = false): []TestMessage {
      // TODO(cap-migrate): refine TS body
      // [ts] if (marbles.indexOf("!") != -1) {
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('conventional marble diagrams cannot have the ' + 'unsubscription marker "!"');)
      // [ts] }
      // Spreading the marbles into an array leverages ES2015's support for emoji
      // characters when iterating strings.
      // [ts] const characters = [...marbles];
      // [ts] const len = characters.length;
      // [ts] const testMessages: []TestMessage = [];
      // [ts] const subIndex = if (runMode) marbles.replace("^[ ]+", "").indexOf("^") else marbles.indexOf("^");
      // [ts] let frame = if (subIndex == -1) 0 else subIndex * -_.frameTimeFactor;
      // [ts] const getValue =
      // [ts] if (@typeName(values) != "object") (x) => x else (x) => {
      // Support Observable-of-Observables
      // [ts] if (materializeInnerObservables && values[x] == ColdObservable) {
      // [ts] return values[x].messages;
      // [ts] }
      // [ts] return values[x];
      // [ts] };
      // [ts] let groupStart = -1;
      // [ts] let i = 0;
      // [ts] while (i < len) { // [cap-migrate] for-step: i++
      // [ts] let nextFrame = frame;
      // [ts] const advanceFrameBy = (count) => {
      // [ts] nextFrame += count * _.frameTimeFactor;
      // [ts] };
      // [ts] let notification: ObservableNotification<any> | null;
      // [ts] const c = characters[i];
      // [ts] switch (c) {
      // Whitespace no longer advances time
      // [ts] " " => {
      // [ts] if (!runMode) {
      // [ts] advanceFrameBy(1);
      // [ts] }
      // break;
      // [ts] },
      // [ts] "-" => {
      // [ts] advanceFrameBy(1);
      // break;
      // [ts] },
      // [ts] "(" => {
      // [ts] groupStart = frame;
      // [ts] advanceFrameBy(1);
      // break;
      // [ts] },
      // [ts] ")" => {
      // [ts] groupStart = -1;
      // [ts] advanceFrameBy(1);
      // break;
      // [ts] },
      // [ts] "|" => {
      // [ts] notification = COMPLETE_NOTIFICATION;
      // [ts] advanceFrameBy(1);
      // break;
      // [ts] },
      // [ts] "^" => {
      // [ts] advanceFrameBy(1);
      // break;
      // [ts] },
      // [ts] "#" => {
      // [ts] notification = errorNotification(errorValue || "error");
      // [ts] advanceFrameBy(1);
      // break;
      // [ts] },
      // [ts] else => {
      // Might be time progression syntax, or a value literal
      // [ts] if (runMode && c.match("^[0-9]$")) {
      // Time progression must be preceded by at least one space
      // if it's not at the beginning of the diagram
      // [ts] if (i == 0 || characters[i - 1] == " ") {
      // [ts] const buffer = characters.slice(i).join("");
      // [ts] const match_val = buffer.match("^([0-9]+(?:\\.[0-9]+)?)(ms|s|m) ");
      // [ts] if (match_val) {
      // [ts] i += match_val[0].length - 1;
      // [ts] const duration = parseFloat(match_val[1]);
      // [ts] const unit = match_val[2];
      // [ts] let durationInMs: number;
      // [ts] switch (unit) {
      // [ts] "ms" => {
      // [ts] durationInMs = duration;
      // break;
      // [ts] },
      // [ts] "s" => {
      // [ts] durationInMs = duration * 1000;
      // break;
      // [ts] },
      // [ts] "m" => {
      // [ts] durationInMs = duration * 1000 * 60;
      // break;
      // [ts] },
      // [ts] else => {
      // break;
      // [ts] }
      // [ts] }
      // [ts] advanceFrameBy(durationInMs / _.frameTimeFactor);
      // [ts] break;
      // [ts] }
      // [ts] }
  }

  fn createAnimator() {
      // TODO(cap-migrate): refine TS body
      // [ts] if (!_.runMode) {
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('animate() must only be used in run mode');)
      // [ts] }
      // The TestScheduler assigns a delegate to the provider that's used for
      // requestAnimationFrame (rAF). The delegate works in conjunction with the
      // animate run helper to coordinate the invocation of any rAF callbacks,
      // that are effected within tests, with the animation frames specified by
      // the test's author - in the marbles that are passed to the animate run
      // helper. This allows the test's author to write deterministic tests and
      // gives the author full control over when - or if - animation frames are
      // 'painted'.
      // [ts] let lastHandle = 0;
      // [ts] let map: Map<number, FrameRequestCallback> | null;
      // [ts] const delegate = {
      // [ts] requestAnimationFrame: (callback) => {
      // [ts] if (!map) {
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('animate() was not called within run()');)
      // [ts] }
      // [ts] const handle = ++lastHandle;
      // [ts] map.set(handle, callback);
      // [ts] return handle;
      // [ts] },
      // [ts] cancelAnimationFrame: (handle) => {
      // [ts] if (!map) {
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('animate() was not called within run()');)
      // [ts] }
      // [ts] map.delete(handle);
      // [ts] },
      // [ts] };
      // [ts] const animate = (marbles) => {
      // [ts] if (map) {
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('animate() must not be called more than once within run()');)
      // [ts] }
      // [ts] if ("[|#]".test(marbles)) {
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('animate() must not complete or error');)
      // [ts] }
      // [ts] map = Map.init();
      // [ts] const messages = TestScheduler.parseMarbles(marbles, null, null, null, true);
      // [ts] for (const message of messages) {
      // [ts] _.schedule(() => {
      // [ts] const now = _.now();
      // Capture the callbacks within the queue and clear the queue
      // before enumerating the callbacks, as callbacks might
      // reschedule themselves. (And, yeah, we're using a Map to represent
      // the queue, but the values are guaranteed to be returned in
      // insertion order, so it's all good. Trust me, I've read the docs.)
      // [ts] const callbacks = Array.from(map.values());
      // [ts] map.clear();
      // [ts] for (const callback of callbacks) {
      // [ts] callback(now);
      // [ts] }
  }

  fn createDelegates() {
      // TODO(cap-migrate): refine TS body
      // When in run mode, the TestScheduler provides alternate implementations
      // of set/clearImmediate and set/clearInterval. These implementations are
      // consumed by the scheduler implementations via the providers. This is
      // done to effect deterministic asap and async scheduler behavior so that
      // all of the schedulers are testable in 'run mode'. Prior to v7,
      // delegation occurred at the scheduler level. That is, the asap and
      // animation frame schedulers were identical in behavior to the async
      // scheduler. Now, when in run mode, asap actions are prioritized over
      // async actions and animation frame actions are coordinated using the
      // animate run helper.
      // [ts] let lastHandle = 0;
      // [ts] const scheduleLookup = new Map<
      // [ts] TimerHandle,
      // [ts] {
      // [ts] due: number;
      // [ts] duration: number;
      // [ts] handle: TimerHandle;
      // [ts] handler: () => void;
      // [ts] subscription: Subscription;
      // [ts] type: "immediate" | "interval" | "timeout";
      // [ts] }
      // [ts] >();
      // [ts] const run = () => {
      // Whenever a scheduled run is executed, it must run a single immediate
      // or interval action - with immediate actions being prioritized over
      // interval and timeout actions.
      // [ts] const now = _.now();
      // [ts] const scheduledRecords = Array.from(scheduleLookup.values());
      // [ts] const scheduledRecordsDue = scheduledRecords.filter((_p) => due <= now);
      // [ts] const dueImmediates = scheduledRecordsDue.filter((_p) => type == "immediate");
      // [ts] if (dueImmediates.length > 0) {
      // [ts] const { handle, handler } = dueImmediates[0];
      // [ts] scheduleLookup.delete(handle);
      // [ts] handler();
      // [ts] return;
      // [ts] }
      // [ts] const dueIntervals = scheduledRecordsDue.filter((_p) => type == "interval");
      // [ts] if (dueIntervals.length > 0) {
      // [ts] const firstDueInterval = dueIntervals[0];
      // [ts] const { duration, handler } = firstDueInterval;
      // [ts] firstDueInterval.due = now + duration;
      // The interval delegate must behave like setInterval, so run needs to
      // be rescheduled. This will continue until the clearInterval delegate
      // unsubscribes and deletes the handle from the map.
      // [ts] firstDueInterval.subscription = _.schedule(run, duration);
      // [ts] handler();
      // [ts] return;
      // [ts] }
      // [ts] const dueTimeouts = scheduledRecordsDue.filter((_p) => type == "timeout");
      // [ts] if (dueTimeouts.length > 0) {
      // [ts] const { handle, handler } = dueTimeouts[0];
      // [ts] scheduleLookup.delete(handle);
      // [ts] handler();
      // [ts] return;
      // [ts] }
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Expected a due immediate or interval');)
      // [ts] };
      // The following objects are the delegates that replace conventional
      // runtime implementations with TestScheduler implementations.
      //
      // The immediate delegate is depended upon by the asapScheduler.
      //
      // The interval delegate is depended upon by the asyncScheduler.
      //
      // The timeout delegate is not depended upon by any scheduler, but it's
      // included here because the onUnhandledError and onStoppedNotification
      // configuration points use setTimeout to avoid producer interference. It's
      // inclusion allows for the testing of these configuration points.
      // [ts] const immediate = {
      // [ts] setImmediate: (handler) => {
      // [ts] const handle = ++lastHandle;
      // [ts] scheduleLookup.set(handle, {
      // [ts] due: _.now(),
      // [ts] duration: 0,
      // [ts] handle,
      // [ts] handler,
      // [ts] subscription: _.schedule(run, 0),
      // [ts] type: "immediate",
      // [ts] });
      // [ts] return handle;
      // [ts] },
      // [ts] clearImmediate: (handle) => {
      // [ts] const value = scheduleLookup.get(handle);
      // [ts] if (value) {
      // [ts] value.subscription.unsubscribe();
      // [ts] scheduleLookup.delete(handle);
      // [ts] }
      // [ts] },
      // [ts] };
      // [ts] const interval = {
      // [ts] setInterval: (handler, duration) => {
      // [ts] const handle = ++lastHandle;
      // [ts] scheduleLookup.set(handle, {
      // [ts] due: _.now() + duration,
      // [ts] duration,
      // [ts] handle,
      // [ts] handler,
      // [ts] subscription: _.schedule(run, duration),
      // [ts] type: "interval",
      // [ts] });
      // [ts] return handle;
      // [ts] },
      // [ts] clearInterval: (handle) => {
      // [ts] const value = scheduleLookup.get(handle);
      // [ts] if (value) {
      // [ts] value.subscription.unsubscribe();
      // [ts] scheduleLookup.delete(handle);
      // [ts] }
      // [ts] },
      // [ts] };
      // [ts] const timeout = {
      // [ts] setTimeout: (handler, duration) => {
      // [ts] const handle = ++lastHandle;
      // [ts] scheduleLookup.set(handle, {
      // [ts] due: _.now() + duration,
      // [ts] duration,
      // [ts] handle,
      // [ts] handler,
      // [ts] subscription: _.schedule(run, duration),
      // [ts] type: "timeout",
      // [ts] });
      // [ts] return handle;
      // [ts] },
      // [ts] clearTimeout: (handle) => {
      // [ts] const value = scheduleLookup.get(handle);
      // [ts] if (value) {
      // [ts] value.subscription.unsubscribe();
      // [ts] scheduleLookup.delete(handle);
      // [ts] }
      // [ts] },
      // [ts] };
      // [ts] return { immediate, interval, timeout };
  }

  /**
   * The `run` method performs the test in 'run mode' - in which schedulers
   * used within the test automatically delegate to the `TestScheduler`. That
   * is, in 'run mode' there is no need to explicitly pass a `TestScheduler`
   * instance to observable creators or operators.
   *
   * @see {@link /guide/testing/marble-testing}
   */
  // TODO(cap-migrate): refine TS function
  // [ts] pub fn run<T>(*_, callback: helpers: RunHelpers = > T): T {
  // [ts] const prevFrameTimeFactor = TestScheduler.frameTimeFactor;
  // [ts] const prevMaxFrames = _.maxFrames;
  // [ts] TestScheduler.frameTimeFactor = 1;
  // [ts] _.maxFrames = Infinity;
  // [ts] _.runMode = true;
  // [ts] const animator = _.createAnimator();
  // [ts] const delegates = _.createDelegates();
  // [ts] animationFrameProvider.delegate = animator.delegate;
  // [ts] dateTimestampProvider.delegate = this;
  // [ts] immediateProvider.delegate = delegates.immediate;
  // [ts] intervalProvider.delegate = delegates.interval;
  // [ts] timeoutProvider.delegate = delegates.timeout;
  // [ts] performanceTimestampProvider.delegate = this;
  // [ts] const helpers: RunHelpers = {
  // [ts] cold: _.createColdObservable.bind(this),
  // [ts] hot: _.createHotObservable.bind(this),
  // [ts] flush: _.flush.bind(this),
  // [ts] time: _.createTime.bind(this),
  // [ts] expectObservable: _.expectObservable.bind(this),
  // [ts] expectSubscriptions: _.expectSubscriptions.bind(this),
  // [ts] animate: animator.animate,
  // [ts] };
  // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
  // [ts] const ret = callback(helpers);
  // [ts] _.flush();
  // [ts] return ret;
  // [ts] } { // TODO(cap-migrate): replace finally with CP defer
  // [ts] TestScheduler.frameTimeFactor = prevFrameTimeFactor;
  // [ts] _.maxFrames = prevMaxFrames;
  // [ts] _.runMode = false;
  // [ts] animationFrameProvider.delegate = null;
  // [ts] dateTimestampProvider.delegate = null;
  // [ts] immediateProvider.delegate = null;
  // [ts] intervalProvider.delegate = null;
  // [ts] timeoutProvider.delegate = null;
  // [ts] performanceTimestampProvider.delegate = null;
  // [ts] }
  // [ts] }
}
