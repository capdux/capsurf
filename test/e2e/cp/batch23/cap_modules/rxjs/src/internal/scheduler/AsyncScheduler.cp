// Migrated from TypeScript (src/internal/scheduler/AsyncScheduler.ts) via cap from -ts

import { Scheduler } from "../Scheduler.cp";
import { Action } from "./Action.cp";
import { AsyncAction } from "./AsyncAction.cp";
import { TimerHandle } from "./timerHandle.cp";

pub class AsyncScheduler extends Scheduler {

  pub actions: []AsyncAction<string> = [];
  /**
   * A flag to indicate whether the Scheduler is currently executing a batch of
   * queued actions.
   * @internal
   */
  pub _active: bool = false;
  /**
   * An internal ID used to track the latest asynchronous task such as those
   * coming from `setTimeout`, `setInterval`, `requestAnimationFrame`, and
   * others.
   * @internal
   */
  pub _scheduled: TimerHandle? = null;

  // TODO(cap-migrate): refine TS function
  // [ts] pub static fn init(SchedulerAction: string, now:  = > number = Scheduler.now): AsyncScheduler {
  // [ts] let self_val: AsyncScheduler = AsyncScheduler{};
  // [cap-migrate] super(SchedulerAction, now);
  // [ts] return self_val;
  // [ts] }

  pub fn flush(*_, action: AsyncAction<string>) {
      // TODO(cap-migrate): refine TS body
      // [ts] const { actions } = this;
      // [ts] if (_._active) {
      // [ts] actions.push(action);
      // [ts] return;
      // [ts] }
      // [ts] let error: any;
      // [ts] _._active = true;
      // [ts] do {
      // [ts] if ((error = action.execute(action.state, action.delay))) {
      // [ts] break;
      // [ts] }
      // [ts] } while ((action = actions.shift())); // exhaust the scheduler queue
      // [ts] _._active = false;
      // [ts] if (error) {
      // [ts] while ((action = actions.shift())) {
      // [ts] action.unsubscribe();
      // [ts] }
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
      // [ts] }
  }
}
