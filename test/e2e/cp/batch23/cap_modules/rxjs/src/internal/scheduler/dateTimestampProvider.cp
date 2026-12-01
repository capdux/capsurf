// Migrated from TypeScript (src/internal/scheduler/dateTimestampProvider.ts) via cap from -ts

import { TimestampProvider } from "../types.cp";

struct DateTimestampProvider {
  delegate: TimestampProvider? = null;
}

pub const dateTimestampProvider: DateTimestampProvider = {
  now: () => {
    // Use the variable rather than `this` so that the function can be called
    // without being bound to the provider.
    return (dateTimestampProvider.delegate || Date).now();
  },
  delegate: null,
};
