export type Endpoint = { socketPath: string } | { host?: string; port: number };

export interface RunOptions {
  mode?: "worker" | "sandbox";
  timeoutMs?: number;
  heapMb?: number;
}

export class HostError extends Error {
  readonly code: number;
  constructor(code: number, message: string);
}

/** The broker uses JSON numbers. Keep integer inputs and results in the JS safe range. */
export class CfjitClient {
  private constructor();
  static connect(endpoint: Endpoint): Promise<CfjitClient>;
  close(): void;
  ping(): Promise<boolean>;
  caps(): Promise<number>;
  register(name: string, fn: (...args: number[]) => number, arity?: number): Promise<number>;
  listModules(): Promise<number[]>;
  load(data: Uint8Array): Promise<number>;
  replace(module: number, data: Uint8Array): Promise<number>;
  drain(): Promise<boolean>;
  unload(module: number): Promise<void>;
  callI64(name: string, ...args: number[]): Promise<number>;
  callVoid(name: string, ...args: number[]): Promise<void>;
  mapI64(name: string, inputs: readonly number[], workers?: number): Promise<number[]>;
  runI64(exe: string, data: Uint8Array, name: string, args?: readonly number[], options?: RunOptions): Promise<number>;
  runVoid(exe: string, data: Uint8Array, name: string, args?: readonly number[], options?: RunOptions): Promise<void>;
  shutdown(): Promise<boolean>;
}
