export const CAP_THREADED: bigint;
export const CAP_OWNER: bigint;
export const CAP_SWAP: bigint;
export const CAP_WORKER: bigint;
export const CAP_SANDBOX: bigint;
export const CAP_FORK_ISOLATED: bigint;
export const CAP_ASYNC_JOBS: bigint;

export type RunMode = "worker" | "sandbox";

export interface RunOptions {
  mode: RunMode;
  timeoutMs?: number;
  heapMb?: number;
  exe?: string;
}

export class JitError extends Error {
  readonly operation: string;
  readonly code: number;
  readonly diagnostic: string;
  constructor(operation: string, code: number, diagnostic: string);
}

/** Returns the runtime CFJIT_CAP_* capability bitmask from the loaded library. */
export function caps(): bigint;

/** In-process JIT context for trusted .cflib modules. */
export class Context {
  constructor();
  static ownerNew(): Context;
  close(): void;
  /** Register a synchronous-stack-only host callback `i64(i64 * arity)`. */
  register(name: string, fn: (...args: bigint[]) => bigint, arity?: number): void;
  load(data: Uint8Array): bigint;
  replace(module: bigint, data: Uint8Array): bigint;
  ownerReplace(module: bigint, data: Uint8Array): bigint;
  ownerDrain(): void;
  swap(module: bigint, data: Uint8Array): bigint;
  unload(module: bigint): void;
  callI64(name: string, ...args: bigint[]): bigint;
  callVoid(name: string, ...args: bigint[]): void;
  mapI64(name: string, inputs: BigInt64Array | readonly bigint[], workers?: number): BigInt64Array;
}

export function runI64(
  data: Uint8Array,
  name: string,
  args: readonly bigint[],
  options: RunOptions,
): bigint;

export function runVoid(
  data: Uint8Array,
  name: string,
  args: readonly bigint[],
  options: RunOptions,
): void;
