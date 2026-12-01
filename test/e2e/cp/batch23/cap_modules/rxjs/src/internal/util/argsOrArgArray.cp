// Migrated from TypeScript (src/internal/util/argsOrArgArray.ts) via cap from -ts

const { isArray } = Array;

/**
 * Used in operators and functions that accept either a list of arguments, or an array of arguments
 * as a single argument.
 */
pub fn argsOrArgArray<T>(args: []string): []T {
  return if (args.length == 1 && isArray(args[0])) args[0] else (args);
}
