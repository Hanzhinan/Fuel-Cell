export type SerialConnectionState =
  | "unsupported"
  | "idle"
  | "connecting"
  | "connected"
  | "disconnecting"
  | "error";

export interface SerialChunk {
  bytes: Uint8Array;
  hex: string;
  text: string;
  receivedAt: number;
}

export interface SerialOpenOptions {
  baudRate: number;
  dataBits?: number;
  stopBits?: 1 | 2;
  parity?: "none" | "even" | "odd";
  flowControl?: "none" | "hardware";
}

type StateListener = (state: SerialConnectionState, errorMessage: string) => void;
type ChunkListener = (chunk: SerialChunk) => void;

type BrowserSerialPort = {
  readable: ReadableStream<Uint8Array> | null;
  writable: WritableStream<Uint8Array> | null;
  open: (options: SerialOpenOptions) => Promise<void>;
  close: () => Promise<void>;
};

type BrowserSerialNavigator = Navigator & {
  serial?: {
    requestPort: () => Promise<BrowserSerialPort>;
  };
};

const bytesToHex = (value: Uint8Array): string =>
  Array.from(value)
    .map((item) => item.toString(16).toUpperCase().padStart(2, "0"))
    .join(" ");

const bytesToText = (value: Uint8Array): string => {
  const text = new TextDecoder().decode(value);
  return text.replace(/\r/g, "\\r").replace(/\n/g, "\\n");
};

class WebSerialTransport {
  private port: BrowserSerialPort | null = null;
  private selectedPort: BrowserSerialPort | null = null;
  private reader: ReadableStreamDefaultReader<Uint8Array> | null = null;
  private writer: WritableStreamDefaultWriter<Uint8Array> | null = null;
  private readLoopToken = 0;
  private state: SerialConnectionState = this.isSupported() ? "idle" : "unsupported";
  private errorMessage = "";
  private readonly stateListeners = new Set<StateListener>();
  private readonly chunkListeners = new Set<ChunkListener>();

  isSupported(): boolean {
    const serialNavigator = navigator as BrowserSerialNavigator;
    return typeof window !== "undefined" && Boolean(serialNavigator.serial?.requestPort);
  }

  subscribeState(listener: StateListener): () => void {
    this.stateListeners.add(listener);
    listener(this.state, this.errorMessage);
    return () => {
      this.stateListeners.delete(listener);
    };
  }

  subscribeChunks(listener: ChunkListener): () => void {
    this.chunkListeners.add(listener);
    return () => {
      this.chunkListeners.delete(listener);
    };
  }

  async connect(options: SerialOpenOptions): Promise<void> {
    if (!this.isSupported()) {
      this.updateState("unsupported", "当前浏览器不支持 Web Serial");
      throw new Error("Web Serial is not supported in this browser.");
    }
    if (this.port) return;

    this.updateState("connecting");
    try {
      const serialNavigator = navigator as BrowserSerialNavigator;
      const port = this.selectedPort ?? (await serialNavigator.serial!.requestPort());
      await this.openPort(port, options);
    } catch (error) {
      this.updateState("error", this.normalizeError(error));
      throw error;
    }
  }

  async reopen(options: SerialOpenOptions): Promise<void> {
    if (!this.isSupported()) {
      this.updateState("unsupported", "当前浏览器不支持 Web Serial");
      throw new Error("Web Serial is not supported in this browser.");
    }
    const port = this.port ?? this.selectedPort;
    if (!port) {
      throw new Error("No remembered serial port is available.");
    }

    await this.closeActivePort(true);
    this.updateState("connecting");
    try {
      await this.openPort(port, options);
    } catch (error) {
      this.updateState("error", this.normalizeError(error));
      throw error;
    }
  }

  async disconnect(): Promise<void> {
    await this.closeActivePort(true);
  }

  private async openPort(port: BrowserSerialPort, options: SerialOpenOptions): Promise<void> {
    await port.open({
      baudRate: options.baudRate,
      dataBits: options.dataBits ?? 8,
      stopBits: options.stopBits ?? 1,
      parity: options.parity ?? "none",
      flowControl: options.flowControl ?? "none",
    });

    this.port = port;
    this.selectedPort = port;
    if (port.writable) {
      this.writer = port.writable.getWriter();
    }
    this.updateState("connected");
    void this.readLoop(++this.readLoopToken, port);
  }

  private async closeActivePort(keepSelectedPort: boolean): Promise<void> {
    if (!this.port) {
      this.updateState(this.isSupported() ? "idle" : "unsupported");
      return;
    }

    this.updateState("disconnecting");
    const closingPort = this.port;

    if (this.reader) {
      try {
        await this.reader.cancel();
      } catch {
        // Ignore cancellation race from browser serial stream shutdown.
      }
    }

    if (this.writer) {
      try {
        this.writer.releaseLock();
      } catch {
        // Ignore release race during disconnect.
      }
      this.writer = null;
    }

    try {
      await closingPort.close();
    } finally {
      if (this.port === closingPort) {
        this.port = null;
      }
      if (!keepSelectedPort) {
        this.selectedPort = null;
      }
      this.updateState(this.isSupported() ? "idle" : "unsupported");
    }
  }

  async sendText(text: string): Promise<void> {
    await this.sendBytes(new TextEncoder().encode(text));
  }

  async sendBytes(bytes: Uint8Array): Promise<void> {
    if (!this.writer) {
      throw new Error("Serial writer is not available.");
    }
    await this.writer.write(bytes);
  }
  private async readLoop(token: number, port: BrowserSerialPort): Promise<void> {
    if (!port.readable) return;
    const reader = port.readable.getReader();
    this.reader = reader;

    try {
      while (true) {
        const { value, done } = await reader.read();
        if (done) break;
        if (!value?.length) continue;

        const chunk: SerialChunk = {
          bytes: value,
          hex: bytesToHex(value),
          text: bytesToText(value),
          receivedAt: Date.now(),
        };
        this.chunkListeners.forEach((listener) => listener(chunk));
      }
    } catch (error) {
      if (this.state !== "disconnecting") {
        this.updateState("error", this.normalizeError(error));
      }
    } finally {
      try {
        reader.releaseLock();
      } catch {
        // Ignore release race during browser-driven close.
      }
      if (this.reader === reader) {
        this.reader = null;
      }
      if (this.state !== "disconnecting" && this.port === port && this.readLoopToken === token) {
        this.updateState("idle");
        this.port = null;
      }
    }
  }

  private normalizeError(error: unknown): string {
    if (error instanceof Error) return error.message;
    return String(error);
  }

  private updateState(state: SerialConnectionState, errorMessage = ""): void {
    this.state = state;
    this.errorMessage = errorMessage;
    this.stateListeners.forEach((listener) => listener(state, errorMessage));
  }
}

export const webSerialTransport = new WebSerialTransport();
