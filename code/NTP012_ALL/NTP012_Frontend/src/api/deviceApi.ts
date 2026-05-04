import { getMockDeviceUiContract } from "./mockDeviceApi";
import type { DeviceUiContract } from "./types";
export {
  connectBrowserSerial,
  disconnectBrowserSerial,
  getLatestRealtimeSnapshot,
  isBrowserSerialSupported,
  sendBrowserSerialText,
  subscribeSerialConnection,
  subscribeSerialFrames,
  subscribeRealtimeSnapshots,
  type ModbusRealtimeSnapshot,
  type SerialChunk,
  type SerialConnectionState,
} from "./webSerialDeviceApi";

export const getDeviceUiContract = (): DeviceUiContract => getMockDeviceUiContract();
