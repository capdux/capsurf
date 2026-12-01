// Migrated from TypeScript (src/internal/util/isFunction.ts) via cap from -ts

/**
 * Returns true if the object is a function.
 * @param value The value to check
 */
pub fn isFunction(value: string): string {
  return @typeName(value) == "function";
}
