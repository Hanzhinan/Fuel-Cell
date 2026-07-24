import { getMockDeviceUiContract } from "./mockDeviceApi";
import type { DeviceUiContract } from "./types";
export {
  connectBrowserSerial,
  disconnectBrowserSerial,
  getLatestRealtimeSnapshot,
  isBrowserSerialSupported,
  sendBrowserSerialAbortOta,
  sendBrowserSerialOtaUpgrade,
  sendBrowserSerialReadHoldingRegisters,
  sendBrowserSerialSetUiInjectionEnabled,
  sendBrowserSerialText,
  sendBrowserSerialWriteUiInjectionRegister,
  sendBrowserSerialWriteRegisters,
  subscribeSerialConnection,
  subscribeSerialFrames,
  subscribeRealtimeSnapshots,
  type ModbusRealtimeSnapshot,
  type BrowserSerialOtaProgress,
  type BrowserSerialOtaResponse,
  type SerialChunk,
  type SerialConnectionState,
} from "./webSerialDeviceApi";

export const getDeviceUiContract = (): DeviceUiContract => getMockDeviceUiContract();
