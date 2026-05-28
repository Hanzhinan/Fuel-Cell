<template>
  <div class="ntp-shell">
    <ScreenTopbar
      :top-serial-status-class="topSerialStatusClass"
      :top-serial-status-text="topSerialStatusText"
      :top-refresh-status-text="topRefreshStatusText"
      :top-clock-text="topClockText"
      :top-alert-count="topAlertCount"
    />

    <div class="workbench">
      <ScreenDock v-model:active-page="activePage" :pages="pages" />
      <main class="content-shell">
        <PageTabs v-model:active-page="activePage" :pages="pages" />
        <section class="page-scroll">
          <OverviewPage
            v-if="activePage === 'overview'"
            :verdict-text="overviewVerdictText"
            :verdict-note="overviewVerdictNote"
            :startup-timer-text="startupTimerText"
            :startup-timer-hint="startupTimerHint"
            :status-tags="overviewStatusTags"
            :key-metrics="overviewKeyMetrics"
            :power-flow="overviewPowerFlow"
            :spark-polyline="sparkPolyline"
            :voltage-chart="voltageChart"
            :current-chart="currentChart"
            :startup-steps="overviewStartupSteps"
            :startup-summary-headline="startupSummaryHeadline"
            :diagnostic-rows="overviewDiagnosticRows"
            :alerts="overviewAlerts"
            :software-version-display-text="softwareVersionDisplayText"
          />
          <DiagnosticPage
            v-else-if="activePage === 'diagnostic'"
            :summary="diagnosticSummary"
            :voltage-chart="voltageChart"
            :current-chart="currentChart"
            :temperature-chart="temperatureChart"
            :pressure-power-chart="pressurePowerChart"
            :endurance-observation="enduranceObservation"
            :key-event-items="diagnosticKeyEventItems"
            :integrated-trend="integratedTrend"
            :fault-code="activeFaultCode"
            :start-matrix="startMatrix"
            :error-mapping-rows="errorMappingRows"
            :event-level-text="eventLevelText"
            :has-active-dcdc-fault="hasActiveDcdcFault"
            :protect-rows="protectRows"
            :fault-history-items="faultHistoryItems"
            :communication-channel-text="communicationChannelText"
            :comm-rows="commRows"
            :startup-steps="diagnosticStartupSteps"
            :debug-intake-valve-open="debugIntakeValveOpen"
            :debug-exhaust-valve-open="debugExhaustValveOpen"
            :debug-fan-duty="debugFanDuty"
            :debug-control-busy="debugControlBusy"
            @debug-valve-command="handleDebugValveCommand"
            @debug-fan-duty-command="handleDebugFanDutyCommand"
          />
          <LogsPage
            v-else-if="activePage === 'logs'"
            v-model:active-log-filter="activeLogFilter"
            v-model:timeline-search-query="timelineSearchQuery"
            :log-stats="logStats"
            :log-filters="logFilters"
            :filtered-timeline="filteredTimeline"
            :snapshot-rows="snapshotRows"
            :history-trend="historyTrend"
            :can-clear-csv="runtimeLogRecords.length > 0 || importedLogRecords.length > 0"
            :can-export-csv="runtimeLogRecords.length > 0"
            :has-imported-csv="importedLogRecords.length > 0"
            :realtime-snapshot="realtimeSnapshot"
            :current-fault-text="currentFaultText"
            :format-time-label="formatTimeLabel"
            :log-start="logStart"
            :log-stable="logStable"
            :freeze-window="freezeWindow"
            @export-csv="handleExportRuntimeCsv"
            @import-csv="handleImportRuntimeCsv"
            @clear-imported-csv="handleClearImportedCsv"
            @clear-runtime-csv="handleClearRuntimeCsv"
          />
          <SettingsPage
            v-else
            v-model:target-voltage="targetVoltage"
            v-model:target-current="targetCurrent"
            v-model:poll-interval="pollInterval"
            v-model:baud-rate="baudRate"
            v-model:protocol="protocol"
            v-model:serial-link="serialLink"
            v-model:data-bits="dataBits"
            v-model:stop-bits="stopBits"
            v-model:device-id="deviceId"
            v-model:fan-duty="fanDuty"
            v-model:dcdc-mode="dcdcMode"
            v-model:api-url="apiUrl"
            v-model:cloud-device-id="cloudDeviceId"
            v-model:cloud-period="cloudPeriod"
            v-model:cloud-ack="cloudAck"
            v-model:pile-over-voltage="pileOverVoltage"
            v-model:pile-low-voltage="pileLowVoltage"
            v-model:temp-limit="tempLimit"
            v-model:pressure-low="pressureLow"
            v-model:comm-timeout="commTimeout"
            v-model:log-start="logStart"
            v-model:log-stable="logStable"
            v-model:freeze-window="freezeWindow"
            v-model:cache-hours="cacheHours"
            v-model:debug-intake-valve-open="debugIntakeValveOpen"
            v-model:debug-exhaust-valve-open="debugExhaustValveOpen"
            v-model:debug-fan-duty="debugFanDuty"
            :setting-stats="settingStats"
            :communication-apply-busy="communicationApplyBusy"
            :target-apply-busy="targetApplyBusy"
            :debug-control-busy="debugControlBusy"
            :device-runtime-id-text="deviceRuntimeIdText"
            :hardware-version-display-text="hardwareVersionDisplayText"
            :software-version-display-text="softwareVersionDisplayText"
            :protocol-version-display-text="protocolVersionDisplayText"
            :config-rows="configRows"
            :target-voltage-min="targetOutputVoltageInputMin"
            :target-voltage-max="targetOutputVoltageMax"
            @serial-connect="handleSerialConnect"
            @apply-communication-settings="handleApplyCommunicationSettings"
            @restore-settings-defaults="handleRestoreSettingsDefaults"
            @apply-target-settings="handleApplyTargetSettings"
            @reset-target-defaults="handleResetTargetDefaults"
            @debug-valve-command="handleDebugValveCommand"
            @debug-fan-duty-command="handleDebugFanDutyCommand"
          />
        </section>
      </main>
    </div>

    <QuickControlFooter
      :serial-status-text="serialStatusText"
      :serial-debug-title="serialDebugTitle"
      :serial-connection-state="serialConnectionState"
      :control-command-busy="controlCommandBusy"
      :target-apply-busy="targetApplyBusy"
      :target-voltage-min="targetOutputVoltageInputMin"
      :target-voltage-max="targetOutputVoltageMax"
      v-model:target-voltage="targetVoltage"
      v-model:target-current="targetCurrent"
      @serial-connect="handleSerialConnect"
      @system-control-command="handleSystemControlCommand"
      @apply-target-settings="handleApplyTargetSettings"
    />
    <StatusFooter
      :serial-status-text="serialStatusText"
      :protocol="protocol"
      :device-runtime-id-text="deviceRuntimeIdText"
      :baud-rate="baudRate"
      :hardware-version-display-text="hardwareVersionDisplayText"
      :software-version-display-text="softwareVersionDisplayText"
      :poll-interval="pollInterval"
    />
  </div>
</template>

<script setup lang="ts">
import {
  computed,
  defineAsyncComponent,
  onBeforeUnmount,
  onMounted,
  reactive,
  ref,
  watch,
} from "vue";
import { ElMessage } from "element-plus/es/components/message/index.mjs";
import "element-plus/theme-chalk/base.css";
import "element-plus/theme-chalk/el-message.css";
import { Coin, Document, Flag, WarningFilled } from "@element-plus/icons-vue";
import {
  connectBrowserSerial,
  disconnectBrowserSerial,
  isBrowserSerialSupported,
  sendBrowserSerialWriteRegisters,
  subscribeRealtimeSnapshots,
  subscribeSerialConnection,
  subscribeSerialFrames,
  type ModbusRealtimeSnapshot,
  type SerialConnectionState,
} from "../../api/deviceApi";
import {
  formatDcdcFaultCode,
  formatSystemErrorCode,
  systemErrorCodeMap,
} from "../../protocol/diagnosticMaps";
import type {
  AlertItem,
  EnduranceObservationData,
  HistoryTrendData,
  IntegratedTrendData,
  LogFilterKey,
  PageKey,
  PageTab,
  PowerFlowNode,
  ResultState,
  RuntimeLogRecord,
  StartupStep,
  TableRow,
  TimelineItem,
} from "../../api/types";
import {
  buildRuntimeLogCsv,
  parseRuntimeLogCsv,
} from "../../utils/runtimeLogCsv";
import OverviewPage from "./components/OverviewPage.vue";
import PageTabs from "./components/PageTabs.vue";
import QuickControlFooter from "./components/QuickControlFooter.vue";
import ScreenDock from "./components/ScreenDock.vue";
import ScreenTopbar from "./components/ScreenTopbar.vue";
import StatusFooter from "./components/StatusFooter.vue";

const DiagnosticPage = defineAsyncComponent(
  () => import("./components/DiagnosticPage.vue"),
);
const LogsPage = defineAsyncComponent(() => import("./components/LogsPage.vue"));
const SettingsPage = defineAsyncComponent(
  () => import("./components/SettingsPage.vue"),
);

type FaultHistoryItem = {
  key: string;
  level: "fault" | "warning";
  levelText: string;
  text: string;
  time: string;
  timestampMs: number;
  count: number;
};

const activePage = ref<PageKey>("overview");
const activeLogFilter = ref<LogFilterKey>("all");
const timelineSearchQuery = ref("");
const targetVoltage = ref(54.0);
const targetCurrent = ref(8.0);
const pollInterval = ref(0.3);
const baudRate = ref("9600");
const protocol = ref("modbus");
const serialLink = ref("485");
const dataBits = ref("8");
const stopBits = ref("1");
const deviceId = ref("01");
const fanDuty = ref(30);
const dcdcMode = ref("cv");
const apiUrl = ref("https://api.example.com");
const cloudDeviceId = ref("FCU-20260526-001");
const cloudPeriod = ref(5);
const cloudAck = ref("ack");
const pileOverVoltage = ref(58);
const pileLowVoltage = ref(12);
const tempLimit = ref(85);
const pressureLow = ref(100);
const commTimeout = ref(3);
const logStart = ref(1);
const logStable = ref(5);
const freezeWindow = ref("10-30");
const cacheHours = ref(24);
const debugIntakeValveOpen = ref(false);
const debugExhaustValveOpen = ref(false);
const debugFanDuty = ref(0);
const configActionRows = ref<TableRow[]>([]);
const targetOutputWriteStartAddress = 0x0001;
const targetBoostInputVoltageMin = 15;
const targetBoostInputVoltageMax = 30;
const targetOutputVoltageHeadroom = 10;
const targetOutputVoltageMax = 54;
const inputCurrentMax = 14;
const modbusTargetScale = 10;
const debugIntakeValveRegisterAddress = 0x0003;
const debugExhaustValveRegisterAddress = 0x0004;
const debugFanDutyRegisterAddress = 0x0005;
const serialConnectionState = ref<SerialConnectionState>(
  isBrowserSerialSupported() ? "idle" : "unsupported",
);
const serialErrorMessage = ref("");
const lastSerialFrameHex = ref("");
const lastSerialFrameAt = ref("");
const lastSerialFrameTimestamp = ref<number | null>(null);
const realtimeSnapshot = ref<ModbusRealtimeSnapshot | null>(null);
const activeFaultStartedAt = ref<Record<string, number>>({});
const targetOutputVoltageMin = computed(() => {
  const inputVoltage = realtimeSnapshot.value?.stackVoltage;
  if (typeof inputVoltage !== "number" || !Number.isFinite(inputVoltage)) {
    return 0;
  }
  if (inputVoltage < targetBoostInputVoltageMin || inputVoltage > targetBoostInputVoltageMax) {
    return 0;
  }
  return Number((inputVoltage + targetOutputVoltageHeadroom).toFixed(1));
});
const targetOutputVoltageInputMin = computed(() =>
  Math.min(targetOutputVoltageMax, targetOutputVoltageMin.value),
);
const runtimeLogRecords = ref<RuntimeLogRecord[]>([]);
const importedLogRecords = ref<RuntimeLogRecord[]>([]);
const importedLogFileName = ref("");
const wallClockMs = ref(Date.now());
const stateEnteredAt = ref<number | null>(null);
const lastTransitionText = ref("--");
const currentStateDurationText = ref("--");
const lastNonZeroFaultCode = ref(0);
const protectionTriggerCount = ref(0);
const lastProtectionSource = ref("无");
const resetStatusText = ref("未复位");
const hasRealtimeChartData = ref(false);
const controlCommandBusy = ref<string | null>(null);
const targetApplyBusy = ref(false);
const communicationApplyBusy = ref(false);
type DebugValveTarget = "intake" | "exhaust";
type DebugControlBusy = DebugValveTarget | "fanDuty" | null;
const debugControlBusy = ref<DebugControlBusy>(null);
const startupTimerArmed = ref(false);
const startupTimerStartedAt = ref<number | null>(null);
const startupTimerLastDurationMs = ref<number | null>(null);

const chartHistoryWindowMs = 10 * 60 * 1000;
const pages: PageTab[] = [
  { key: "overview", label: "总览", mark: "总" },
  { key: "diagnostic", label: "诊断", mark: "诊" },
  { key: "logs", label: "日志", mark: "志" },
  { key: "settings", label: "设置", mark: "设" },
];

const voltageChart = reactive({
  title: "电压实时曲线",
  subtitle: "系统电压 / 电堆电压",
  unit: "V",
  categories: [] as string[],
  timestamps: [] as number[],
  yMin: 15,
  yMax: 60,
  yInterval: 5,
  thresholds: [
    { name: "目标", value: 54, color: "#f59e0b" },
    { name: "保护", value: 58, color: "#ef4444" },
  ],
  series: [
    {
      name: "系统电压",
      color: "#1f6dff",
      data: [] as number[],
    },
    {
      name: "电堆电压",
      color: "#7c3aed",
      data: [] as number[],
    },
  ],
});
const currentChart = reactive({
  title: "电流实时曲线",
  subtitle: "系统电流 / 电堆电流",
  unit: "A",
  categories: [] as string[],
  timestamps: [] as number[],
  yMin: 0,
  yMax: 10,
  yInterval: 2,
  thresholds: [
    { name: "目标", value: 20, color: "#f59e0b" },
    { name: "保护", value: 25, color: "#ef4444" },
  ],
  series: [
    {
      name: "系统电流",
      color: "#1f6dff",
      data: [] as number[],
    },
    {
      name: "电堆电流",
      color: "#7c3aed",
      data: [] as number[],
    },
  ],
});
const temperatureChart = reactive({
  title: "温度/风扇趋势",
  subtitle: "电堆温度 / 风扇占空比",
  unit: "°C / %",
  categories: [] as string[],
  timestamps: [] as number[],
  yMin: 0,
  yMax: 100,
  yInterval: 10,
  series: [
    {
      name: "电堆温度",
      color: "#f97316",
      data: [] as number[],
    },
    {
      name: "风扇占空比",
      color: "#0ea5e9",
      data: [] as number[],
    },
  ],
});
const pressurePowerChart = reactive({
  title: "压力/功率趋势",
  subtitle: "供氢压力 / 电堆功率",
  unit: "kPa / W",
  categories: [] as string[],
  timestamps: [] as number[],
  yMin: 0,
  yMax: 420,
  yInterval: 70,
  series: [
    {
      name: "供氢压力",
      color: "#06b6d4",
      data: [] as number[],
    },
    {
      name: "电堆功率",
      color: "#f97316",
      data: [] as number[],
    },
  ],
});
const metricSparkPointLimit = 10;
const pressureSparkHistory = ref<number[]>([]);
const fanSparkHistory = ref<number[]>([]);
const auxiliaryTrendChart = reactive({
  categories: [] as string[],
  timestamps: [] as number[],
  hydrogenPressure: [] as number[],
  fanDuty: [] as number[],
});
const formatFaultCodeHex = (code: number): string => `0x${code.toString(16).toUpperCase().padStart(4, "0")}`;
const getFaultText = (code: number): string => {
  if (code === 0) return "\u65e0\u6545\u969c";
  return systemErrorCodeMap[code] || `\u672a\u77e5\u6545\u969c(${formatFaultCodeHex(code)})`;
};

const formatFaultCodeLabel = (code: number): string => {
  if (code === 0) return "\u65e0\u6545\u969c (0x0000)";
  return formatSystemErrorCode(code);
};

const getProtectionSourceText = (faultText: string): string => {
  if (faultText === "\u65e0\u6545\u969c") return "\u65e0";
  if (faultText.includes("\u8fc7\u538b")) return "\u7535\u538b\u4fdd\u62a4";
  if (faultText.includes("\u6b20\u538b")) return "\u6b20\u538b\u4fdd\u62a4";
  if (faultText.includes("\u8fc7\u6e29")) return "\u6e29\u5ea6\u4fdd\u62a4";
  if (faultText.includes("\u4f9b\u538b")) return "\u4f9b\u538b\u4fdd\u62a4";
  return faultText;
};

const formatDurationText = (durationMs: number): string =>
  `${Math.max(0, durationMs / 1000).toFixed(1)}s`;

const formatElapsedTimerText = (durationMs: number): string => {
  const totalSeconds = Math.max(0, Math.floor(durationMs / 1000));
  const hours = Math.floor(totalSeconds / 3600);
  const minutes = Math.floor((totalSeconds % 3600) / 60);
  const seconds = totalSeconds % 60;
  const pad = (value: number) => value.toString().padStart(2, "0");
  return `${pad(hours)}:${pad(minutes)}:${pad(seconds)}`;
};

const formatDateTimeLabel = (timestampMs: number): string => {
  const date = new Date(timestampMs);
  const pad = (value: number) => value.toString().padStart(2, "0");
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())} ${pad(date.getHours())}:${pad(date.getMinutes())}:${pad(date.getSeconds())}`;
};

const formatTimeLabel = (receivedAt: number): string => {
  const date = new Date(receivedAt);
  const pad = (value: number, size = 2) => value.toString().padStart(size, "0");
  const base = `${pad(date.getHours())}:${pad(date.getMinutes())}:${pad(date.getSeconds())}`;
  if (pollInterval.value < 1) {
    return `${base}.${pad(Math.floor(date.getMilliseconds() / 10), 2)}`;
  }
  return base;
};

const formatReplayTimeLabel = (receivedAt: number): string => {
  const date = new Date(receivedAt);
  const pad = (value: number, size = 2) => value.toString().padStart(size, "0");
  return `${pad(date.getHours())}:${pad(date.getMinutes())}:${pad(date.getSeconds())}.${pad(Math.floor(date.getMilliseconds() / 10), 2)}`;
};

const pushConfigActionRow = (
  target: string,
  command: string,
  result: string,
): void => {
  configActionRows.value = [
    {
      时间: formatTimeLabel(Date.now()),
      类型: "外设测试",
      对象: target,
      命令: command,
      结果: result,
    },
    ...configActionRows.value,
  ].slice(0, 30);
};

const createRuntimeLogRecord = (
  snapshot: ModbusRealtimeSnapshot,
): RuntimeLogRecord => ({
  timestampMs: snapshot.receivedAt,
  systemStatus: snapshot.systemStateText,
  lastSystemStatus: snapshot.lastSystemStateText,
  faultSeverity: snapshot.faultSeverityText,
  systemVoltage: snapshot.systemVoltage,
  systemCurrent: snapshot.systemCurrent,
  stackVoltage: snapshot.stackVoltage,
  stackCurrent: snapshot.stackCurrent,
  stackTemperature: snapshot.stackTemperature,
  hydrogenPressure: snapshot.hydrogenPressure,
  fanDuty: snapshot.fanDuty,
  valveStatusBits: snapshot.valveStatusBits,
  currentFaultCode: snapshot.currentFaultCode,
  lastFaultCode: snapshot.lastFaultCode,
  dcdcFaultCode: snapshot.dcdcFaultCode,
  activeFaultBitsLow: snapshot.activeFaultBitsLow,
  activeFaultBitsHigh: snapshot.activeFaultBitsHigh,
  activeFaultBits: snapshot.activeFaultBits,
  activeFaultSummary: snapshot.activeFaultTexts.join(" / "),
  protectSource: snapshot.protectSourceText,
  protectionTriggerCount: snapshot.protectionTriggerCount,
  stateMachineState: snapshot.stateMachineState,
  stateMachineLast: snapshot.stateMachineLast,
  dcdcEnable: snapshot.dcdcEnableCode,
  resetReason: snapshot.resetReasonText,
});

const pushRuntimeLogRecord = (snapshot: ModbusRealtimeSnapshot): void => {
  runtimeLogRecords.value.push(createRuntimeLogRecord(snapshot));
  const cutoffTimestamp = snapshot.receivedAt - cacheHours.value * 60 * 60 * 1000;
  while (
    runtimeLogRecords.value.length > 0 &&
    runtimeLogRecords.value[0]!.timestampMs < cutoffTimestamp
  ) {
    runtimeLogRecords.value.shift();
  }
};

const buildLogFileName = (): string => {
  const date = new Date();
  const pad = (value: number) => value.toString().padStart(2, "0");
  return `NTP012_run_${date.getFullYear()}${pad(date.getMonth() + 1)}${pad(date.getDate())}_${pad(date.getHours())}${pad(date.getMinutes())}${pad(date.getSeconds())}.csv`;
};

const downloadTextFile = (
  fileName: string,
  content: string,
  mimeType: string,
): void => {
  const blob = new Blob([content], { type: mimeType });
  const url = URL.createObjectURL(blob);
  const link = document.createElement("a");
  link.href = url;
  link.download = fileName;
  document.body.appendChild(link);
  link.click();
  link.remove();
  URL.revokeObjectURL(url);
};

const topSerialStatusClass = computed(() => {
  if (serialConnectionState.value === "connected") {
    if (!lastSerialFrameTimestamp.value) return "is-warn";
    const staleThresholdMs = Math.max(2500, Math.round(Number(pollInterval.value) * 3000));
    return wallClockMs.value - lastSerialFrameTimestamp.value <= staleThresholdMs
      ? "is-connected"
      : "is-warn";
  }

  if (serialConnectionState.value === "error") return "is-error";
  if (serialConnectionState.value === "connecting") return "is-warn";
  return "is-idle";
});

const topSerialStatusText = computed(() => {
  const prefix = `串口/${serialLink.value}`;
  switch (serialConnectionState.value) {
    case "connecting":
      return `${prefix} 连接中`;
    case "connected":
      if (!lastSerialFrameTimestamp.value) return `${prefix} 已连接·等待数据`;
      return topSerialStatusClass.value === "is-connected"
        ? `${prefix} 已连接`
        : `${prefix} 已连接·无新帧`;
    case "disconnecting":
      return `${prefix} 断开中`;
    case "error":
      return `${prefix} 连接异常`;
    case "unsupported":
      return `${prefix} 浏览器不支持`;
    default:
      return `${prefix} 未连接`;
  }
});

const topRefreshStatusText = computed(() => {
  if (lastSerialFrameAt.value) return `最近帧 ${lastSerialFrameAt.value}`;
  return `轮询 ${pollInterval.value.toFixed(1)}s`;
});

const topClockText = computed(() => formatDateTimeLabel(wallClockMs.value));
const topAlertCount = computed(() => overviewAlerts.value.length);
const deviceRuntimeIdText = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) return deviceId.value;
  if (snapshot.deviceIdHigh === 0 && snapshot.deviceIdLow <= 0xff) {
    return snapshot.deviceIdLow.toString(16).toUpperCase().padStart(2, "0");
  }
  return `${snapshot.deviceIdHigh.toString(16).toUpperCase().padStart(4, "0")}-${snapshot.deviceIdLow.toString(16).toUpperCase().padStart(4, "0")}`;
});
const hardwareVersionDisplayText = computed(
  () => realtimeSnapshot.value?.hardwareVersionText ?? "V1.0",
);
const softwareVersionDisplayText = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) return "V2.1.0";
  if (snapshot.softwareVersionHigh <= 99 && snapshot.softwareVersionLow <= 9999) {
    return `V${snapshot.softwareVersionHigh}.${snapshot.softwareVersionLow}`;
  }
  return snapshot.softwareVersionText;
});
const protocolVersionDisplayText = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) return "Modbus v5";
  return snapshot.payloadSupported ? "Modbus v5" : "Modbus 未识别";
});
const startupTimerText = computed(() => {
  if (startupTimerStartedAt.value != null) {
    return formatElapsedTimerText(wallClockMs.value - startupTimerStartedAt.value);
  }
  if (startupTimerLastDurationMs.value != null) {
    return formatElapsedTimerText(startupTimerLastDurationMs.value);
  }
  if (startupTimerArmed.value) {
    return "等待建压";
  }
  return "--";
});
const startupTimerHint = computed(() => {
  if (startupTimerStartedAt.value != null) {
    return "点击开机后，电堆电压大于 18V 开始计时";
  }
  if (startupTimerArmed.value) {
    return "已收到开机操作，等待电堆电压大于 18V";
  }
  return "未开始计时";
});
const getActiveFaultCode = (snapshot: ModbusRealtimeSnapshot | null): number => {
  if (!snapshot) return 0;
  return snapshot.currentFaultCode || 0;
};

const hasBitFlag = (value: number | null | undefined, bitIndex: number): boolean =>
  value != null && ((value >> bitIndex) & 0x0001) === 0x0001;

type CurrentDisplaySource = {
  systemVoltage: number;
  systemCurrent: number;
  stackVoltage: number;
  stackCurrent: number;
};

const currentDisplayVoltageThreshold = 1.0;
const getDisplayCurrent = (voltage: number, current: number): number =>
  Number.isFinite(voltage) && voltage < currentDisplayVoltageThreshold ? 0 : current;

const getDisplaySystemCurrent = (source: CurrentDisplaySource): number =>
  getDisplayCurrent(source.systemVoltage, source.systemCurrent);

const getDisplayStackCurrent = (source: CurrentDisplaySource): number =>
  getDisplayCurrent(source.stackVoltage, source.stackCurrent);

const resetChartSeries = (
  chart: { categories: string[]; timestamps: number[]; series: Array<{ data: number[] }> },
): void => {
  chart.categories.splice(0, chart.categories.length);
  chart.timestamps.splice(0, chart.timestamps.length);
  chart.series.forEach((series) => {
    series.data.splice(0, series.data.length);
  });
};

const pushChartPoint = (
  chart: { categories: string[]; timestamps: number[]; series: Array<{ data: number[] }> },
  timeLabel: string,
  timestampMs: number,
  values: number[],
): void => {
  chart.categories.push(timeLabel);
  chart.timestamps.push(timestampMs);
  chart.series.forEach((series, index) => {
    series.data.push(values[index] ?? 0);
  });

  const cutoffTimestamp = timestampMs - chartHistoryWindowMs;
  while (chart.timestamps.length && chart.timestamps[0]! < cutoffTimestamp) {
    chart.timestamps.shift();
    chart.categories.shift();
    chart.series.forEach((series) => {
      series.data.shift();
    });
  }
};

const resetAuxiliaryTrendChart = (): void => {
  auxiliaryTrendChart.categories.splice(0, auxiliaryTrendChart.categories.length);
  auxiliaryTrendChart.timestamps.splice(0, auxiliaryTrendChart.timestamps.length);
  auxiliaryTrendChart.hydrogenPressure.splice(0, auxiliaryTrendChart.hydrogenPressure.length);
  auxiliaryTrendChart.fanDuty.splice(0, auxiliaryTrendChart.fanDuty.length);
};

const pushAuxiliaryTrendPoint = (
  timeLabel: string,
  timestampMs: number,
  hydrogenPressure: number,
  fanDutyValue: number,
): void => {
  auxiliaryTrendChart.categories.push(timeLabel);
  auxiliaryTrendChart.timestamps.push(timestampMs);
  auxiliaryTrendChart.hydrogenPressure.push(hydrogenPressure);
  auxiliaryTrendChart.fanDuty.push(fanDutyValue);

  const cutoffTimestamp = timestampMs - chartHistoryWindowMs;
  while (auxiliaryTrendChart.timestamps.length && auxiliaryTrendChart.timestamps[0]! < cutoffTimestamp) {
    auxiliaryTrendChart.timestamps.shift();
    auxiliaryTrendChart.categories.shift();
    auxiliaryTrendChart.hydrogenPressure.shift();
    auxiliaryTrendChart.fanDuty.shift();
  }
};

const getAxisStep = (range: number): number => {
  if (range <= 3) return 0.5;
  if (range <= 8) return 1;
  if (range <= 16) return 2;
  if (range <= 35) return 5;
  if (range <= 80) return 10;
  if (range <= 200) return 20;
  return 50;
};

const roundAxisValue = (
  value: number,
  step: number,
  direction: "down" | "up",
): number => {
  const ratio = value / step;
  const rounded = direction === "down" ? Math.floor(ratio) : Math.ceil(ratio);
  return Number((rounded * step).toFixed(2));
};

const updateChartAxisRange = (
  chart: {
    yMin: number;
    yMax: number;
    yInterval?: number;
    series: Array<{ data: number[] }>;
  },
  options: {
    minSpan: number;
    minPadding?: number;
    paddingRatio?: number;
    lowerPadding?: number;
    upperPadding?: number;
    preferZeroFloor?: boolean;
  },
): void => {
  const values = chart.series
    .flatMap((series) => series.data)
    .filter((value) => Number.isFinite(value));
  if (!values.length) return;

  const minValue = Math.min(...values);
  const maxValue = Math.max(...values);
  const span = Math.max(maxValue - minValue, options.minSpan);
  const fallbackPadding = Math.max(
    options.minPadding ?? 0,
    span * (options.paddingRatio ?? 0),
  );
  const lowerPadding = options.lowerPadding ?? fallbackPadding;
  const upperPadding = options.upperPadding ?? fallbackPadding;

  let axisMin = minValue - lowerPadding;
  let axisMax = maxValue + upperPadding;

  if (options.preferZeroFloor && minValue >= 0) {
    axisMin = Math.max(0, axisMin);
  }

  const currentSpan = axisMax - axisMin;
  if (currentSpan < options.minSpan) {
    const extend = (options.minSpan - currentSpan) / 2;
    axisMin -= extend;
    axisMax += extend;
    if (options.preferZeroFloor && minValue >= 0) {
      axisMin = Math.max(0, axisMin);
    }
  }

  const axisStep = getAxisStep(axisMax - axisMin);
  chart.yMin = roundAxisValue(axisMin, axisStep, "down");
  chart.yMax = roundAxisValue(axisMax, axisStep, "up");
  chart.yInterval = axisStep;

  if (chart.yMax <= chart.yMin) {
    chart.yMax = Number((chart.yMin + axisStep).toFixed(2));
  }
};

updateChartAxisRange(voltageChart, {
  minSpan: 0,
  lowerPadding: 2,
  upperPadding: 3,
  preferZeroFloor: true,
});
updateChartAxisRange(currentChart, {
  minSpan: 0,
  lowerPadding: 2,
  upperPadding: 3,
  preferZeroFloor: true,
});

const keyMetrics = [
  {
    name: "\u7535\u5806\u7535\u538b",
    value: "--",
    unit: "V",
    symbol: "V",
    icon: "voltage",
    color: "#28b883",
    section: "stack" as const,
    spark: [] as number[],
  },
  {
    name: "\u7535\u5806\u7535\u6d41",
    value: "--",
    unit: "A",
    symbol: "A",
    icon: "current",
    color: "#4f83ff",
    section: "stack" as const,
    spark: [] as number[],
  },
  {
    name: "\u7535\u5806\u529f\u7387",
    value: "--",
    unit: "W",
    symbol: "P",
    icon: "power",
    color: "#ff7a1a",
    section: "stack" as const,
    spark: [] as number[],
  },
  {
    name: "\u7535\u5806\u4fa7\u98ce\u6247",
    value: "--",
    unit: "%",
    symbol: "F",
    icon: "fan",
    color: "#3b82f6",
    section: "stack" as const,
    spark: [] as number[],
  },
  {
    name: "\u7535\u5806\u6e29\u5ea6",
    value: "--",
    unit: "\u00b0C",
    symbol: "T",
    icon: "temperature",
    color: "#20b981",
    section: "stack" as const,
    spark: [] as number[],
  },
  {
    name: "\u4f9b\u6c22\u538b\u529b",
    value: "--",
    unit: "kPa",
    symbol: "P",
    icon: "pressure",
    color: "#19a873",
    section: "stack" as const,
    spark: [] as number[],
  },
  {
    name: "\u6bcd\u7ebf\u7535\u538b",
    value: "--",
    unit: "V",
    symbol: "DC",
    icon: "dcdc",
    color: "#8b5cf6",
    section: "dcdc" as const,
    spark: [] as number[],
  },
  {
    name: "\u6bcd\u7ebf\u7535\u6d41",
    value: "--",
    unit: "A",
    symbol: "A",
    icon: "current",
    color: "#7c3aed",
    section: "dcdc" as const,
    spark: [] as number[],
  },
  {
    name: "\u6bcd\u7ebf\u529f\u7387",
    value: "--",
    unit: "W",
    symbol: "P",
    icon: "power",
    color: "#ff7a1a",
    section: "dcdc" as const,
    spark: [] as number[],
  },
];
const stackVoltageMetric = keyMetrics[0]!;
const stackCurrentMetric = keyMetrics[1]!;
const stackPowerMetric = keyMetrics[2]!;
const fanDutyMetric = keyMetrics[3]!;
const stackTemperatureMetric = keyMetrics[4]!;
const hydrogenPressureMetric = keyMetrics[5]!;
const dcdcVoltageMetric = keyMetrics[6]!;
const dcdcCurrentMetric = keyMetrics[7]!;
const dcdcPowerMetric = keyMetrics[8]!;

const startupSteps: StartupStep[] = [
  { name: "\u81ea\u68c0\u5b8c\u6210", time: "--", status: "wait", mark: "\u25cb" },
  { name: "\u8fdb\u6c22\u9600\u5f00", time: "--", status: "wait", mark: "\u25cb" },
  { name: "\u542f\u52a8\u5439\u626b", time: "--", status: "wait", mark: "\u25cb" },
  { name: "\u7535\u538b\u7a33\u5b9a", time: "--", status: "wait", mark: "\u25cb" },
  { name: "DCDC\u542f\u52a8", time: "--", status: "wait", mark: "\u25cb" },
  { name: "\u8fd0\u884c\u4e2d", time: "--", status: "wait", mark: "\u25cb" },
];

const replayLogRecords = computed(() =>
  importedLogRecords.value.length ? importedLogRecords.value : runtimeLogRecords.value,
);

const replaySourceText = computed(() => {
  if (importedLogRecords.value.length) {
    return `导入回放：${importedLogFileName.value || "CSV"}`;
  }
  return "当前运行记录";
});

const logStats = computed(() => {
  const snapshot = realtimeSnapshot.value;
  const replayRecords = replayLogRecords.value;
  return [
    {
      label: "\u6570\u636e\u6765\u6e90",
      value: replayRecords.length ? replaySourceText.value : "--",
      note: snapshot ? `最近帧 ${formatTimeLabel(snapshot.receivedAt)}` : "\u7b49\u5f85\u8bbe\u5907\u6570\u636e",
      tone: "blue",
      icon: Document,
    },
    {
      label: "\u5feb\u7167\u6570\u91cf",
      value: String(replayRecords.length),
      note: importedLogRecords.value.length ? "\u5df2\u5bfc\u5165CSV" : "\u672c\u6b21\u8fd0\u884c\u7d2f\u8ba1",
      tone: "green",
      icon: Coin,
    },
    {
      label: "\u4e8b\u4ef6\u6570\u91cf",
      value: String(filteredTimeline.value.length),
      note: "\u5f53\u524d\u5df2\u89e3\u6790\u4e8b\u4ef6",
      tone: "orange",
      icon: Flag,
    },
    {
      label: "\u6545\u969c\u51bb\u7ed3\u5e27",
      value: String(replayRecords.filter((record) => record.currentFaultCode !== 0).length),
      note: "\u57fa\u4e8e\u8bb0\u5f55\u6570\u636e\u7edf\u8ba1",
      tone: "red",
      icon: WarningFilled,
    },
  ];
});

const logFilters: Array<{ key: LogFilterKey; label: string }> = [
  { key: "all", label: "全部" },
  { key: "event", label: "事件" },
  { key: "warning", label: "告警" },
  { key: "fault", label: "故障" },
  { key: "operation", label: "操作" },
];

const timeline = computed(() => {
  const records = replayLogRecords.value;
  if (!records.length) {
    return [] as TimelineItem[];
  }

  const rows: TimelineItem[] = [];
  let lastStatus = "";
  let lastFaultCode = 0;
  let lastDcdcFaultCode = 0;
  let lastProtectSource = "";

  records.forEach((record) => {
    const time = formatReplayTimeLabel(record.timestampMs);
    if (record.systemStatus && record.systemStatus !== lastStatus) {
      rows.push({
        time,
        type: "\u72b6\u6001",
        text: lastStatus ? `${lastStatus} \u2192 ${record.systemStatus}` : record.systemStatus,
        tone: "info",
      });
      lastStatus = record.systemStatus;
    }

    if (record.currentFaultCode !== 0 && record.currentFaultCode !== lastFaultCode) {
      rows.push({
        time,
        type: "\u6545\u969c",
        text: formatFaultCodeLabel(record.currentFaultCode),
        tone: "bad",
      });
    }
    lastFaultCode = record.currentFaultCode;

    if (record.dcdcFaultCode !== 0 && record.dcdcFaultCode !== lastDcdcFaultCode) {
      rows.push({
        time,
        type: "\u6545\u969c",
        text: `DCDC：${formatDcdcFaultCode(record.dcdcFaultCode)}`,
        tone: "bad",
      });
    }
    lastDcdcFaultCode = record.dcdcFaultCode;

    if (
      record.protectSource &&
      record.protectSource !== "\u65e0" &&
      record.protectSource !== "None" &&
      record.protectSource !== lastProtectSource
    ) {
      rows.push({
        time,
        type: "\u4fdd\u62a4",
        text: record.protectSource,
        tone: "warn",
      });
    }
    lastProtectSource = record.protectSource;
  });

  return rows.slice(-200);
});

const filteredTimeline = computed(() =>
  timeline.value
    .filter((item) => {
      const keyword = timelineSearchQuery.value.trim().toLowerCase();
      const matchesKeyword =
        !keyword ||
        item.time.toLowerCase().includes(keyword) ||
        item.type.toLowerCase().includes(keyword) ||
        item.text.toLowerCase().includes(keyword);
      if (!matchesKeyword) {
        return false;
      }
      switch (activeLogFilter.value) {
        case "event":
          return item.type === "\u72b6\u6001" || item.type === "\u52a8\u4f5c" || item.type === "\u63d0\u793a";
        case "warning":
          return item.type === "\u4fdd\u62a4" || item.tone === "warn";
        case "fault":
          return item.type === "\u6545\u969c" || item.tone === "bad";
        case "operation":
          return item.type === "\u64cd\u4f5c";
        default:
          return true;
      }
    })
    .reverse(),
);

const diagnosticKeyEventItems = computed<TimelineItem[]>(() => {
  const rows: TimelineItem[] = [];
  let lastStatus = "";
  let lastFaultCode = 0;
  let lastDcdcFaultCode = 0;
  let lastProtectSource = "";

  replayLogRecords.value.forEach((record) => {
    const time = formatReplayTimeLabel(record.timestampMs);

    if (record.systemStatus && record.systemStatus !== lastStatus) {
      rows.push({
        time,
        type: "状态",
        text: lastStatus ? `${lastStatus} → ${record.systemStatus}` : record.systemStatus,
        tone: "info",
      });
      lastStatus = record.systemStatus;
    }

    if (record.currentFaultCode !== lastFaultCode) {
      rows.push({
        time,
        type: record.currentFaultCode === 0 ? "恢复" : "故障",
        text:
          record.currentFaultCode === 0
            ? "当前故障清零"
            : formatFaultCodeLabel(record.currentFaultCode),
        tone: record.currentFaultCode === 0 ? "ok" : "bad",
      });
      lastFaultCode = record.currentFaultCode;
    }

    if (record.dcdcFaultCode !== lastDcdcFaultCode) {
      rows.push({
        time,
        type: record.dcdcFaultCode === 0 ? "恢复" : "故障",
        text:
          record.dcdcFaultCode === 0
            ? "DCDC故障清零"
            : `DCDC：${formatDcdcFaultCode(record.dcdcFaultCode)}`,
        tone: record.dcdcFaultCode === 0 ? "ok" : "bad",
      });
      lastDcdcFaultCode = record.dcdcFaultCode;
    }

    const hasProtectSource =
      record.protectSource &&
      record.protectSource !== "无" &&
      record.protectSource !== "None";
    if (record.protectSource !== lastProtectSource) {
      if (hasProtectSource) {
        rows.push({
          time,
          type: "保护",
          text: record.protectSource,
          tone: "warn",
        });
      } else if (lastProtectSource && lastProtectSource !== "无" && lastProtectSource !== "None") {
        rows.push({
          time,
          type: "恢复",
          text: "保护来源清除",
          tone: "ok",
        });
      }
      lastProtectSource = record.protectSource;
    }
  });

  return rows.slice(-5).reverse();
});

const snapshotRows = computed<TableRow[]>(() => {
  const records = replayLogRecords.value;
  return records.slice(-200).map((record) => {
    const stackCurrent = getDisplayStackCurrent(record);
    return {
      "\u65f6\u95f4": formatReplayTimeLabel(record.timestampMs),
      "\u7cfb\u7edf\u72b6\u6001": record.systemStatus || "--",
      "\u7535\u5806\u7535\u538b(V)": record.stackVoltage.toFixed(1),
      "\u7535\u5806\u7535\u6d41(A)": stackCurrent.toFixed(1),
      "DCDC\u8f93\u51fa(V)": record.systemVoltage.toFixed(1),
      "\u6e29\u5ea6(\u00b0C)": record.stackTemperature.toFixed(1),
      "\u538b\u529b(kPa)": record.hydrogenPressure.toFixed(1),
      "\u9519\u8bef\u7801": record.currentFaultCode ? formatFaultCodeLabel(record.currentFaultCode) : "--",
      "\u4e8b\u4ef6": record.protectSource || "--",
    };
  });
});

const historyTrend = computed<HistoryTrendData>(() => {
  const records = replayLogRecords.value;
  const categories = records.map((record) => formatReplayTimeLabel(record.timestampMs));
  const markers: HistoryTrendData["markers"] = [];
  let lastFaultCode = 0;
  let lastDcdcFaultCode = 0;

  records.forEach((record) => {
    if (record.currentFaultCode !== 0 && record.currentFaultCode !== lastFaultCode) {
      markers.push({
        xAxis: formatReplayTimeLabel(record.timestampMs),
        name: formatFaultCodeLabel(record.currentFaultCode),
        tone: "bad",
      });
    }
    if (record.dcdcFaultCode !== 0 && record.dcdcFaultCode !== lastDcdcFaultCode) {
      markers.push({
        xAxis: formatReplayTimeLabel(record.timestampMs),
        name: `DCDC：${formatDcdcFaultCode(record.dcdcFaultCode)}`,
        tone: "bad",
      });
    }
    lastFaultCode = record.currentFaultCode;
    lastDcdcFaultCode = record.dcdcFaultCode;
  });

  return {
    title: "\u5386\u53f2\u8d8b\u52bf\u56de\u653e",
    subtitle: records.length
      ? `${replaySourceText.value} / ${records.length}\u6761`
      : "\u5bfc\u51faCSV\u6216\u5bfc\u5165CSV\u540e\u53ef\u56de\u653e",
    categories,
    series: [
      {
        name: "\u7cfb\u7edf\u7535\u538b",
        unit: "V",
        grid: 0,
        data: records.map((record) => record.systemVoltage),
      },
      {
        name: "\u7535\u5806\u7535\u538b",
        unit: "V",
        grid: 0,
        data: records.map((record) => record.stackVoltage),
      },
      {
        name: "\u7cfb\u7edf\u7535\u6d41",
        unit: "A",
        grid: 1,
        data: records.map((record) => getDisplaySystemCurrent(record)),
      },
      {
        name: "\u7535\u5806\u7535\u6d41",
        unit: "A",
        grid: 1,
        data: records.map((record) => getDisplayStackCurrent(record)),
      },
      {
        name: "\u7535\u5806\u6e29\u5ea6",
        unit: "\u00b0C",
        grid: 2,
        data: records.map((record) => record.stackTemperature),
      },
      {
        name: "\u8fdb\u6c22\u538b\u529b",
        unit: "kPa",
        grid: 3,
        data: records.map((record) => record.hydrogenPressure),
      },
    ],
    markers,
    yAxes: [
      { name: "\u7535\u538b(V)", min: 0, max: 80, interval: 20 },
      { name: "\u7535\u6d41(A)", min: 0, max: 40, interval: 10 },
      { name: "\u6e29\u5ea6(\u00b0C)", min: 0, max: 100, interval: 25 },
      { name: "\u538b\u529b(kPa)", min: 0, max: 300, interval: 100 },
    ],
    faultLabel: records.some((record) => record.currentFaultCode !== 0)
      ? "\u542b\u6545\u969c\u70b9"
      : "\u65e0\u6545\u969c\u70b9",
  };
});

const settingStats = computed(() => [
  { label: "\u5f53\u524d\u6a21\u5f0f", value: "\u672c\u5730\u4e32\u53e3\u8c03\u8bd5", note: "\u4e32\u53e3\u8f6c485" },
  { label: "\u901a\u4fe1\u534f\u8bae", value: "Modbus RTU", note: "9600 8N1" },
  { label: "\u8bbe\u5907ID", value: deviceRuntimeIdText.value, note: "\u5b9e\u65f6\u8bbe\u5907\u6807\u8bc6" },
  {
    label: "\u534f\u8bae\u7248\u672c",
    value: protocolVersionDisplayText.value,
    note: `HW ${hardwareVersionDisplayText.value} / SW ${softwareVersionDisplayText.value}`,
  },
]);

const configRows = computed<TableRow[]>(() => configActionRows.value);

const activeFaultCode = computed(() => getActiveFaultCode(realtimeSnapshot.value));
const currentFaultText = computed(() => getFaultText(activeFaultCode.value));
const currentErrorLabel = computed(() => formatFaultCodeLabel(activeFaultCode.value));
const lastErrorLabel = computed(() =>
  formatFaultCodeLabel(realtimeSnapshot.value?.lastFaultCode ?? lastNonZeroFaultCode.value),
);
const currentDcdcFaultCode = computed(() => realtimeSnapshot.value?.dcdcFaultCode ?? 0);
const currentDcdcFaultLabel = computed(() => formatDcdcFaultCode(currentDcdcFaultCode.value));
const hasActiveDcdcFault = computed(() => currentDcdcFaultCode.value !== 0);
const communicationChannelText = computed(() => `Modbus RTU / \u4e32\u53e3\u8f6c${serialLink.value}`);
const eventLevelText = computed(
  () => realtimeSnapshot.value?.faultSeverityText ?? "\u6b63\u5e38",
);

const diagnosticSummary = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) {
    return [
      {
        label: "\u5f53\u524d\u72b6\u6001",
        value: "--",
        note: "\u7b49\u5f85\u5b9e\u65f6\u5feb\u7167",
      },
      {
        label: "\u963b\u585e\u70b9",
        value: "--",
        note: "\u524d\u7aef\u5c06\u5728\u63a5\u6536\u5230\u72b6\u6001\u540e\u81ea\u52a8\u5206\u6790",
      },
      {
        label: "\u72b6\u6001\u505c\u7559",
        value: "--",
        note: "\u7b49\u5f85\u72b6\u6001\u8fdb\u5165",
      },
      {
        label: "\u6700\u8fd1\u8df3\u8f6c",
        value: "--",
        note: "\u6682\u65e0\u72b6\u6001\u8f68\u8ff9",
      },
    ];
  }

  const stackVoltage = snapshot.stackVoltage;
  const blockReason = hasActiveDcdcFault.value
    ? "DCDC内部保护触发"
    : activeFaultCode.value !== 0
    ? currentFaultText.value
    : snapshot?.payloadSupported && snapshot.startBlockReasonCode != null
      ? (snapshot.startBlockReasonCode === 0
          ? "\u65e0\u963b\u585e"
          : snapshot.startBlockReasonText)
      : stackVoltage < 12
        ? "\u7b49\u5f85DCDC\u542f\u52a8\u6761\u4ef6"
        : snapshot?.systemStateText === "SYSTEM_RUNNING"
          ? "\u65e0\u963b\u585e"
          : "\u542f\u52a8\u4e2d";

  return [
    {
      label: "\u5f53\u524d\u72b6\u6001",
      value: snapshot?.systemStateText ?? "SYSTEM_STARTING",
      note: snapshot ? "\u6765\u81ea\u5b9e\u65f6\u5feb\u7167" : "\u542f\u52a8\u6d41\u7a0b\u4e2d",
    },
    {
      label: "\u963b\u585e\u70b9",
      value: blockReason,
      note: hasActiveDcdcFault.value
        ? currentDcdcFaultLabel.value
        : stackVoltage < 12
          ? "\u7535\u5806\u7535\u538b\u672a\u8fbe\u5230\u542f\u52a8\u9608\u503c"
          : "\u5b9e\u65f6\u72b6\u6001\u5206\u6790",
    },
    {
      label: "\u72b6\u6001\u505c\u7559",
      value: currentStateDurationText.value,
      note: "\u5f53\u524d\u72b6\u6001\u6301\u7eed\u65f6\u957f",
    },
    {
      label: "\u6700\u8fd1\u8df3\u8f6c",
      value: lastTransitionText.value,
      note: "\u6765\u81ea\u7cfb\u7edf\u72b6\u6001\u8f68\u8ff9",
    },
  ];
});

const overviewVerdictText = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) return "待数据";
  if (activeFaultCode.value !== 0) {
    return snapshot.faultLevelCode >= 2 ? "保护中" : "告警中";
  }
  if (snapshot.systemStateText === "SYSTEM_RUNNING") return "运行中";
  if (
    snapshot.stackVoltage >= pileLowVoltage.value &&
    snapshot.hydrogenPressure >= pressureLow.value
  ) {
    return "可启动";
  }
  if (snapshot.systemStateText === "SYSTEM_STANDBY") return "待机中";
  return "启动中";
});

const overviewVerdictNote = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) return "等待串口实时数据";
  return `系统状态：${snapshot.systemStateText}`;
});

const overviewStatusTags = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) return ["等待数据", `串口转${serialLink.value}`];

  const tags = [snapshot.systemStateText, `串口转${serialLink.value}`];
  if (activeFaultCode.value !== 0) {
    tags.splice(1, 0, currentFaultText.value);
  } else {
    tags.splice(1, 0, snapshot.faultLevelText);
  }
  return tags;
});

const getSparkValues = (series: number[]) =>
  series.length ? [...series.slice(-metricSparkPointLimit)] : [];

const pushMetricSparkPoint = (target: number[], value: number): void => {
  target.push(value);
  if (target.length > metricSparkPointLimit) {
    target.splice(0, target.length - metricSparkPointLimit);
  }
};

const buildPowerSpark = (voltageValues: number[], currentValues: number[]): number[] =>
  voltageValues.map((voltage, index) =>
    Number((voltage * (currentValues[index] ?? 0)).toFixed(1)),
  );

const clampPercent = (value: number): number =>
  Number(Math.max(0, Math.min(100, value)).toFixed(0));

const getRecentIndices = (timestamps: number[], windowMs: number): number[] => {
  if (!timestamps.length) return [];
  const latestTimestamp = timestamps[timestamps.length - 1] ?? 0;
  const cutoffTimestamp = latestTimestamp - windowMs;
  return timestamps
    .map((timestamp, index) => ({ timestamp, index }))
    .filter((item) => item.timestamp >= cutoffTimestamp)
    .map((item) => item.index);
};

const enduranceObservation = computed<EnduranceObservationData>(() => {
  const snapshot = realtimeSnapshot.value;
  const timestamps = voltageChart.timestamps ?? [];
  const categories = voltageChart.categories;
  const powerValues = buildPowerSpark(
    voltageChart.series[0]?.data ?? [],
    currentChart.series[0]?.data ?? [],
  );
  const temperatureValues = temperatureChart.series[0]?.data ?? [];
  const recentIndices = getRecentIndices(timestamps, 60_000);
  const chartIndices = recentIndices.length ? recentIndices : powerValues.map((_, index) => index);
  const recentPowerValues = chartIndices.map((index) => powerValues[index] ?? 0);
  const recentTemperatureValues = chartIndices.map((index) => temperatureValues[index] ?? 0);
  const recentCategories = chartIndices.map((index) => categories[index] ?? "");
  const currentPower = snapshot
    ? snapshot.systemVoltage * getDisplaySystemCurrent(snapshot)
    : null;
  const lastPower = recentPowerValues[recentPowerValues.length - 1] ?? 0;
  const maxPower = recentPowerValues.length ? Math.max(...recentPowerValues) : 0;
  const powerDropPercent = maxPower > 0 ? Math.max(0, ((maxPower - lastPower) / maxPower) * 100) : 0;
  const maxPowerIndex = recentPowerValues.indexOf(maxPower);
  const decayIndex = powerDropPercent >= 2 ? maxPowerIndex : -1;
  const firstIndex = chartIndices[0] ?? -1;
  const lastIndex = chartIndices[chartIndices.length - 1] ?? -1;
  const firstTemperature = firstIndex >= 0 ? temperatureValues[firstIndex] : undefined;
  const lastTemperature = lastIndex >= 0 ? temperatureValues[lastIndex] : undefined;
  const firstTimestamp = firstIndex >= 0 ? timestamps[firstIndex] : undefined;
  const lastTimestamp = lastIndex >= 0 ? timestamps[lastIndex] : undefined;
  const elapsedMinutes =
    firstTimestamp != null && lastTimestamp != null
      ? (lastTimestamp - firstTimestamp) / 60_000
      : 0;
  const temperatureRiseRate =
    elapsedMinutes > 0 && firstTemperature != null && lastTemperature != null
      ? (lastTemperature - firstTemperature) / elapsedMinutes
      : null;
  const thermalMargin = snapshot ? Math.max(0, tempLimit.value - snapshot.stackTemperature) : null;
  const powerStability = recentPowerValues.length ? clampPercent(100 - powerDropPercent * 8) : 0;
  const heatSafety = thermalMargin == null ? 0 : clampPercent((thermalMargin / 30) * 100);

  let judgementText = "等待数据";
  let judgementTone: EnduranceObservationData["judgementTone"] = "wait";
  let judgementNote = "等待串口实时数据后开始评估功率和温升。";

  if (snapshot) {
    const hasActiveFault = snapshot.payloadSupported
      ? snapshot.activeFaultBits !== 0
      : activeFaultCode.value !== 0;
    if (hasActiveFault) {
      judgementText = "存在故障";
      judgementTone = "bad";
      judgementNote = "当前存在故障，暂停判断持续输出能力。";
    } else if (thermalMargin != null && thermalMargin <= 5) {
      judgementText = "接近温限";
      judgementTone = "bad";
      judgementNote = "电堆温度接近保护阈值，建议降低输入电流上限。";
    } else if (powerDropPercent >= 5) {
      judgementText = "功率回落";
      judgementTone = "warn";
      judgementNote = "最近窗口功率回落超过 5%，建议降低输入电流上限。";
    } else if (temperatureRiseRate != null && temperatureRiseRate >= 3) {
      judgementText = "温升偏快";
      judgementTone = "warn";
      judgementNote = "温升速度偏快，建议继续观察热稳定性。";
    } else if (recentPowerValues.length < 3) {
      judgementText = "继续观察";
      judgementTone = "wait";
      judgementNote = "数据窗口还较短，继续观察功率和温升变化。";
    } else {
      judgementText = "稳定运行";
      judgementTone = "ok";
      judgementNote = "功率暂未明显回落，温升处于可观察范围。";
    }
  }

  return {
    targetVoltageText: `${targetVoltage.value.toFixed(1)} V`,
    targetCurrentText: `${targetCurrent.value.toFixed(1)} A`,
    currentPowerText: currentPower == null ? "--" : `${currentPower.toFixed(0)} W`,
    temperatureRiseText:
      temperatureRiseRate == null ? "--" : `${temperatureRiseRate >= 0 ? "+" : ""}${temperatureRiseRate.toFixed(1)} °C/min`,
    thermalMarginText: thermalMargin == null ? "--" : `${thermalMargin.toFixed(0)} °C`,
    judgementText,
    judgementTone,
    judgementNote,
    powerStability,
    heatSafety,
    categories: recentCategories,
    powerSeries: recentPowerValues,
    temperatureSeries: recentTemperatureValues,
    decayIndex,
  };
});

const integratedTrend = computed<IntegratedTrendData>(() => {
  const systemVoltageData = voltageChart.series[0]?.data ?? [];
  const stackVoltageData = voltageChart.series[1]?.data ?? [];
  const systemCurrentData = currentChart.series[0]?.data ?? [];
  const stackCurrentData = currentChart.series[1]?.data ?? [];
  const temperatureData = temperatureChart.series[0]?.data ?? [];

  return {
    categories: [...voltageChart.categories],
    timestamps: [...voltageChart.timestamps],
    series: [
      {
        key: "systemVoltage",
        name: "系统电压",
        unit: "V",
        color: "#E11D48",
        max: 80,
        group: "voltage",
        emphasis: true,
        data: [...systemVoltageData],
      },
      {
        key: "stackVoltage",
        name: "电堆电压",
        unit: "V",
        color: "#2563EB",
        max: 80,
        group: "voltage",
        data: [...stackVoltageData],
      },
      {
        key: "systemCurrent",
        name: "系统电流",
        unit: "A",
        color: "#059669",
        max: 35,
        group: "current",
        data: [...systemCurrentData],
      },
      {
        key: "stackCurrent",
        name: "电堆电流",
        unit: "A",
        color: "#F97316",
        max: 35,
        group: "current",
        emphasis: true,
        data: [...stackCurrentData],
      },
      {
        key: "hydrogenPressure",
        name: "进氢压力",
        unit: "kPa",
        color: "#06B6D4",
        max: 200,
        group: "pressure",
        data: [...auxiliaryTrendChart.hydrogenPressure],
      },
      {
        key: "fanDuty",
        name: "风扇占空比",
        unit: "%",
        color: "#7C3AED",
        max: 100,
        group: "fan",
        data: [...auxiliaryTrendChart.fanDuty],
      },
      {
        key: "systemPower",
        name: "系统功率",
        unit: "W",
        color: "#0F172A",
        max: 420,
        group: "power",
        data: buildPowerSpark(systemVoltageData, systemCurrentData),
      },
      {
        key: "stackPower",
        name: "电堆功率",
        unit: "W",
        color: "#84CC16",
        max: 420,
        group: "power",
        dashed: true,
        data: buildPowerSpark(stackVoltageData, stackCurrentData),
      },
      {
        key: "stackTemperature",
        name: "电堆温度",
        unit: "℃",
        color: "#C026D3",
        max: 100,
        group: "temperature",
        data: [...temperatureData],
      },
    ],
  };
});

const overviewKeyMetrics = computed(() => {
  const snapshot = realtimeSnapshot.value;
  const voltagePrimarySpark = voltageChart.series[0]?.data ?? [];
  const voltageSecondarySpark = voltageChart.series[1]?.data ?? [];
  const currentPrimarySpark = currentChart.series[0]?.data ?? [];
  const currentSecondarySpark = currentChart.series[1]?.data ?? [];
  const temperatureSpark = temperatureChart.series[0]?.data ?? [];
  const pressureSpark = pressureSparkHistory.value;
  const fanSpark = fanSparkHistory.value;
  const stackPowerSpark = buildPowerSpark(voltageSecondarySpark, currentSecondarySpark);
  const dcdcPowerSpark = buildPowerSpark(voltagePrimarySpark, currentPrimarySpark);
  const stackCurrent = snapshot ? getDisplayStackCurrent(snapshot) : 0;
  const dcdcCurrent = snapshot ? getDisplaySystemCurrent(snapshot) : 0;
  const stackPower = snapshot ? snapshot.stackVoltage * stackCurrent : 0;
  const dcdcPower = snapshot ? snapshot.systemVoltage * dcdcCurrent : 0;

  return [
    {
      ...stackVoltageMetric,
      value: snapshot ? snapshot.stackVoltage.toFixed(1) : "--",
      spark: getSparkValues(voltageSecondarySpark),
    },
    {
      ...stackCurrentMetric,
      value: snapshot ? stackCurrent.toFixed(1) : "--",
      spark: getSparkValues(currentSecondarySpark),
    },
    {
      ...stackPowerMetric,
      value: snapshot ? stackPower.toFixed(1) : "--",
      spark: getSparkValues(stackPowerSpark),
    },
    {
      ...fanDutyMetric,
      value: snapshot ? String(snapshot.fanDuty) : "--",
      spark: getSparkValues(fanSpark),
    },
    {
      ...stackTemperatureMetric,
      value: snapshot ? snapshot.stackTemperature.toFixed(1) : "--",
      spark: getSparkValues(temperatureSpark),
    },
    {
      ...hydrogenPressureMetric,
      value: snapshot ? snapshot.hydrogenPressure.toFixed(1) : "--",
      spark: getSparkValues(pressureSpark),
    },
    {
      ...dcdcVoltageMetric,
      value: snapshot ? snapshot.systemVoltage.toFixed(1) : "--",
      spark: getSparkValues(voltagePrimarySpark),
    },
    {
      ...dcdcCurrentMetric,
      value: snapshot ? dcdcCurrent.toFixed(1) : "--",
      spark: getSparkValues(currentPrimarySpark),
    },
    {
      ...dcdcPowerMetric,
      value: snapshot ? dcdcPower.toFixed(1) : "--",
      spark: getSparkValues(dcdcPowerSpark),
    },
  ];
});

const overviewPowerFlow = computed<PowerFlowNode[]>(() => {
  const snapshot = realtimeSnapshot.value;
  const stackPower = snapshot
    ? snapshot.stackVoltage * getDisplayStackCurrent(snapshot)
    : null;
  const busPower = snapshot
    ? snapshot.systemVoltage * getDisplaySystemCurrent(snapshot)
    : null;
  return [
    {
      title: "\u7535\u5806\u4fa7",
      label: "\u7535\u5806\u529f\u7387",
      value: stackPower == null ? "--" : stackPower.toFixed(1),
      unit: "W",
      icon: "stack",
      tone: "blue",
    },
    {
      title: "DCDC",
      label: "\u53d8\u6362\u72b6\u6001",
      value: snapshot ? (snapshot.dcdcEnableCode !== 0 ? "\u542f\u7528" : "\u5f85\u673a") : "--",
      unit: "",
      icon: "dcdc",
      tone: "purple",
    },
    {
      title: "\u7cfb\u7edf\u6bcd\u7ebf",
      label: "\u6bcd\u7ebf\u529f\u7387",
      value: busPower == null ? "--" : busPower.toFixed(1),
      unit: "W",
      icon: "bus",
      tone: "orange",
    },
  ];
});

const overviewStartupSteps = computed(() =>
  realtimeSnapshot.value ? diagnosticStartupSteps.value : startupSteps,
);
const startupSummaryHeadline = computed(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) return "等待数据";
  return snapshot.systemStateText;
});

const overviewDiagnosticRows = computed(() => [
  ["错误码", currentErrorLabel.value],
  [
    "保护来源",
    realtimeSnapshot.value?.protectSourceText ??
      (activeFaultCode.value !== 0
        ? getProtectionSourceText(currentFaultText.value)
        : lastProtectionSource.value),
  ],
  [
    "触发次数",
    String(realtimeSnapshot.value?.protectionTriggerCount ?? protectionTriggerCount.value),
  ],
  [
    "DCDC故障码",
    realtimeSnapshot.value ? currentDcdcFaultLabel.value : "--",
  ],
]);

const overviewAlerts = computed<AlertItem[]>(() => {
  const snapshot = realtimeSnapshot.value;
  const rows: AlertItem[] = [];

  if (snapshot && activeFaultCode.value !== 0) {
    rows.push({
      level: "fault",
      levelText: "故障",
      text: currentFaultText.value,
      time: formatTimeLabel(snapshot.receivedAt),
    });
  }

  if (snapshot && hasActiveDcdcFault.value) {
    rows.push({
      level: "fault",
      levelText: "故障",
      text: `DCDC内部保护触发：${currentDcdcFaultLabel.value}`,
      time: formatTimeLabel(snapshot.receivedAt),
    });
  }

  if (snapshot && snapshot.hydrogenPressure < pressureLow.value) {
    rows.push({
      level: "warning",
      levelText: "警告",
      text: `供氢压力偏低（${snapshot.hydrogenPressure.toFixed(0)} kPa）`,
      time: formatTimeLabel(snapshot.receivedAt),
    });
  }

  if (snapshot) {
    rows.push({
      level: "info",
      levelText: "提示",
      text: `电堆侧风扇 ${snapshot.fanDuty}%`,
      time: formatTimeLabel(snapshot.receivedAt),
    });
  }

  return rows;
});

const startMatrix = computed<Array<{
  name: string;
  current: string;
  target: string;
  result: ResultState;
  resultText: string;
  note: string;
}>>(() => {
  const snapshot = realtimeSnapshot.value;
  const payloadUnavailableNote = "payload_version != 5，当前启动语义字段不可用";
  if (!snapshot) {
    return [
      {
        name: "电堆电压允许",
        current: "--",
        target: `>=${pileLowVoltage.value.toFixed(1)} V`,
        result: "wait",
        resultText: "等待",
        note: "等待实时快照",
      },
      {
        name: "供氢压力允许",
        current: "--",
        target: `>=${pressureLow.value.toFixed(0)} kPa`,
        result: "wait",
        resultText: "等待",
        note: "等待实时快照",
      },
      {
        name: "温传自检",
        current: "--",
        target: "传感器有效",
        result: "wait",
        resultText: "等待",
        note: "等待实时快照",
      },
      {
        name: "压传自检",
        current: "--",
        target: "传感器有效",
        result: "wait",
        resultText: "等待",
        note: "等待实时快照",
      },
      {
        name: "进氢阀状态",
        current: "--",
        target: "就绪",
        result: "wait",
        resultText: "等待",
        note: "等待实时快照",
      },
      {
        name: "排气阀状态",
        current: "--",
        target: "就绪",
        result: "wait",
        resultText: "等待",
        note: "等待实时快照",
      },
    ];
  }

  if (!snapshot.payloadSupported) {
    return [
      {
        name: "电堆电压允许",
        current: `${snapshot.stackVoltage.toFixed(1)} V`,
        target: `>=${pileLowVoltage.value.toFixed(1)} V`,
        result: "wait",
        resultText: "不可用",
        note: payloadUnavailableNote,
      },
      {
        name: "供氢压力允许",
        current: `${snapshot.hydrogenPressure.toFixed(0)} kPa`,
        target: `>=${pressureLow.value.toFixed(0)} kPa`,
        result: "wait",
        resultText: "不可用",
        note: payloadUnavailableNote,
      },
      {
        name: "温传自检",
        current: "不可用",
        target: "传感器有效",
        result: "wait",
        resultText: "不可用",
        note: payloadUnavailableNote,
      },
      {
        name: "压传自检",
        current: "不可用",
        target: "传感器有效",
        result: "wait",
        resultText: "不可用",
        note: payloadUnavailableNote,
      },
      {
        name: "进氢阀状态",
        current: snapshot.intakeValveText,
        target: "就绪",
        result: "wait",
        resultText: "不可用",
        note: payloadUnavailableNote,
      },
      {
        name: "排气阀状态",
        current: snapshot.exhaustValveText,
        target: "就绪",
        result: "wait",
        resultText: "不可用",
        note: payloadUnavailableNote,
      },
    ];
  }

  const stackVoltagePass = hasBitFlag(snapshot.startConditionBits, 0);
  const hydrogenPressurePass = hasBitFlag(snapshot.startConditionBits, 1);
  const stackTempSensorPass =
    snapshot.stackTempSensorOk ?? hasBitFlag(snapshot.startConditionBits, 2);
  const inletPressureSensorPass =
    snapshot.inH2PressureSensorOk ?? hasBitFlag(snapshot.startConditionBits, 3);
  const intakeValveReady = hasBitFlag(snapshot.startConditionBits, 4) || snapshot.intakeValveCode === 1;
  const exhaustValveReady = hasBitFlag(snapshot.startConditionBits, 5);
  const startBlockNote =
    snapshot.startBlockReasonCode && snapshot.startBlockReasonCode !== 0
      ? `阻塞原因：${snapshot.startBlockReasonText}`
      : "直接读取 start_condition_bits / start_block_reason";

  return [
    {
      name: "电堆电压允许",
      current: `${snapshot.stackVoltage.toFixed(1)} V`,
      target: `>=${pileLowVoltage.value.toFixed(1)} V`,
      result: stackVoltagePass ? "pass" : "wait",
      resultText: stackVoltagePass ? "通过" : "阻塞",
      note: startBlockNote,
    },
    {
      name: "供氢压力允许",
      current: `${snapshot.hydrogenPressure.toFixed(0)} kPa`,
      target: `>=${pressureLow.value.toFixed(0)} kPa`,
      result: hydrogenPressurePass ? "pass" : "wait",
      resultText: hydrogenPressurePass ? "通过" : "阻塞",
      note: startBlockNote,
    },
    {
      name: "温传自检",
      current: stackTempSensorPass ? "通过" : "失败",
      target: "传感器有效",
      result: stackTempSensorPass ? "pass" : "fail",
      resultText: stackTempSensorPass ? "通过" : "失败",
      note: startBlockNote,
    },
    {
      name: "压传自检",
      current: inletPressureSensorPass ? "通过" : "失败",
      target: "传感器有效",
      result: inletPressureSensorPass ? "pass" : "fail",
      resultText: inletPressureSensorPass ? "通过" : "失败",
      note: startBlockNote,
    },
    {
      name: "进氢阀状态",
      current: snapshot.intakeValveText,
      target: "就绪",
      result: intakeValveReady ? "pass" : "wait",
      resultText: intakeValveReady ? "通过" : "阻塞",
      note: "start_condition_bits.bit4 或 valve_status_bits.bit0",
    },
    {
      name: "排气阀状态",
      current: snapshot.exhaustValveText,
      target: "就绪",
      result: exhaustValveReady ? "pass" : "wait",
      resultText: exhaustValveReady ? "通过" : "阻塞",
      note: "直接读取 start_condition_bits.bit5 / valve_status_bits.bit1",
    },
  ];
});

const errorMappingRows = computed(() => [
  ["当前代表错误码", currentErrorLabel.value],
  ["最近历史错误码", lastErrorLabel.value],
  [
    "DCDC原始故障码",
    realtimeSnapshot.value ? currentDcdcFaultLabel.value : "--",
  ],
]);

watch(
  realtimeSnapshot,
  (snapshot) => {
    if (!snapshot) {
      activeFaultStartedAt.value = {};
      return;
    }

    const nextStartedAt: Record<string, number> = {};
    const seenFaultTexts = new Set<string>();
    snapshot.activeFaultTexts
      .map((faultText) => faultText.trim())
      .filter((faultText) => faultText.length > 0)
      .forEach((faultText) => {
        if (seenFaultTexts.has(faultText)) return;
        seenFaultTexts.add(faultText);
        nextStartedAt[faultText] =
          activeFaultStartedAt.value[faultText] ?? snapshot.receivedAt;
      });

    activeFaultStartedAt.value = nextStartedAt;
  },
  { immediate: true },
);

const faultHistoryItems = computed<FaultHistoryItem[]>(() => {
  const snapshot = realtimeSnapshot.value;
  if (!snapshot) return [];

  const seenFaultTexts = new Set<string>();
  return snapshot.activeFaultTexts
    .map((faultText) => faultText.trim())
    .filter((faultText) => faultText.length > 0)
    .filter((faultText) => {
      if (seenFaultTexts.has(faultText)) return false;
      seenFaultTexts.add(faultText);
      return true;
    })
    .map((faultText) => {
      const level: FaultHistoryItem["level"] = faultText.includes("告警")
        ? "warning"
        : "fault";
      const timestampMs = activeFaultStartedAt.value[faultText] ?? snapshot.receivedAt;
      return {
        key: `active-${faultText}`,
        level,
        levelText: level === "warning" ? "告警" : "故障",
        text: faultText,
        timestampMs,
        time: formatTimeLabel(timestampMs),
        count: 1,
      };
    })
    .sort((a, b) => b.timestampMs - a.timestampMs);
});

const protectRows = computed(() => {
  const activeProtectionSource =
    realtimeSnapshot.value?.protectSourceText ??
    getProtectionSourceText(currentFaultText.value);
  return [
    ["\u4fdd\u62a4\u6765\u6e90", activeProtectionSource],
    [
      "\u89e6\u53d1\u6b21\u6570",
      String(realtimeSnapshot.value?.protectionTriggerCount ?? protectionTriggerCount.value),
    ],
    ["\u6700\u8fd1\u4fdd\u62a4", realtimeSnapshot.value?.protectSourceText ?? lastProtectionSource.value],
    ["\u590d\u4f4d\u539f\u56e0", realtimeSnapshot.value?.resetReasonText ?? resetStatusText.value],
  ];
});

const commRows = computed(() => [
  ["\u54cd\u5e94", realtimeSnapshot.value?.responseTimeMs != null ? `${realtimeSnapshot.value.responseTimeMs}ms` : "--"],
  ["CRC", "0"],
  ["\u8d85\u65f6", serialConnectionState.value === "error" ? "1" : "0"],
  ["\u4e22\u5305\u7387", realtimeSnapshot.value ? "0%" : "--"],
]);

const diagnosticStartupSteps = computed<StartupStep[]>(() => {
  const snapshot = realtimeSnapshot.value;
  const stackVoltage = snapshot?.stackVoltage ?? 0;
  const running = snapshot?.systemStateText === "SYSTEM_RUNNING";
  const selfTestComplete = snapshot
    ? snapshot.systemStateText !== "SYSTEM_SELF_TESTING" &&
      snapshot.systemStateText !== "SYSTEM_STANDBY"
    : false;
  const intakeValveOpen = snapshot?.intakeValveCode === 1;
  const intakeReady = snapshot?.payloadSupported
    ? hasBitFlag(snapshot.startConditionBits, 4) || intakeValveOpen
    : intakeValveOpen;
  const dcdcAllowed = snapshot?.payloadSupported
    ? hasBitFlag(snapshot.startConditionBits, 7) || snapshot.dcdcEnableCode !== 0 || running
    : running;
  const blowCompleteByBit = snapshot?.payloadSupported
    ? hasBitFlag(snapshot.startConditionBits, 6)
    : false;
  const blowComplete = snapshot?.payloadSupported
    ? blowCompleteByBit || dcdcAllowed || snapshot.dcdcEnableCode !== 0 || running
    : snapshot?.exhaustValveCode === 0;

  return [
    {
      name: "\u81ea\u68c0\u5b8c\u6210",
      time: snapshot ? formatTimeLabel(snapshot.receivedAt) : "--",
      status: selfTestComplete ? "pass" : "wait",
      mark: selfTestComplete ? "\u2713" : "\u25cb",
    },
    {
      name: "\u8fdb\u6c22\u9600\u6253\u5f00",
      time: snapshot?.intakeValveText ?? "--",
      status: intakeReady ? "pass" : "wait",
      mark: intakeReady ? "\u2713" : "\u25cb",
    },
    {
      name: "\u5439\u626b\u5b8c\u6210",
      time: blowComplete
        ? (blowCompleteByBit ? "\u5df2\u5b8c\u6210" : "\u63a8\u65ad\u5b8c\u6210")
        : "\u7b49\u5f85\u4e2d",
      status: blowComplete ? "pass" : "wait",
      mark: blowComplete ? "\u2713" : "\u25cb",
    },
    {
      name: "\u7535\u538b\u7a33\u5b9a",
      time: snapshot ? `${stackVoltage.toFixed(1)}V` : "--",
      status: snapshot?.payloadSupported
        ? hasBitFlag(snapshot.startConditionBits, 0) ? "pass" : "wait"
        : stackVoltage >= 12 ? "pass" : "wait",
      mark: snapshot?.payloadSupported
        ? hasBitFlag(snapshot.startConditionBits, 0) ? "\u2713" : "\u25cb"
        : stackVoltage >= 12 ? "\u2713" : "\u25cb",
    },
    {
      name: "DCDC\u542f\u52a8",
      time: snapshot ? `${snapshot.systemVoltage.toFixed(1)}V` : "--",
      status: dcdcAllowed ? "pass" : "wait",
      mark: dcdcAllowed ? "\u2713" : "\u25cb",
    },
    {
      name: "\u8fd0\u884c\u4e2d",
      time: running ? "\u8fd0\u884c\u4e2d" : "\u7b49\u5f85\u4e2d",
      status: running ? "pass" : "wait",
      mark: running ? "\u2713" : "\u25cb",
    },
  ];
});

const serialStatusText = computed(() => {
  switch (serialConnectionState.value) {
    case "connecting":
      return "连接中";
    case "connected":
      return "已连接";
    case "disconnecting":
      return "断开中";
    case "error":
      return "连接异常";
    case "unsupported":
      return "浏览器不支持";
    default:
      return "未连接";
  }
});
const serialDebugTitle = computed(() => {
  const parts = [`Web Serial: ${serialStatusText.value}`];
  if (serialErrorMessage.value) parts.push(serialErrorMessage.value);
  if (lastSerialFrameAt.value) parts.push(`最近帧 ${lastSerialFrameAt.value}`);
  if (lastSerialFrameHex.value) parts.push(lastSerialFrameHex.value);
  return parts.join(" | ");
});

const sparkPolyline = (values: number[]) => {
  if (!values.length) return "";
  const max = Math.max(...values);
  const min = Math.min(...values);
  const range = Math.max(max - min, 1);
  return values
    .map((value, index) => {
      const x = (index / Math.max(values.length - 1, 1)) * 136 + 2;
      const y = 36 - ((value - min) / range) * 28;
      return x.toFixed(1) + "," + y.toFixed(1);
    })
    .join(" ");
};

const resetCommunicationSettings = (): void => {
  pollInterval.value = 0.3;
  baudRate.value = "9600";
  protocol.value = "modbus";
  serialLink.value = "485";
  dataBits.value = "8";
  stopBits.value = "1";
  deviceId.value = "01";
};

const resetTargetDefaults = (): void => {
  targetVoltage.value = targetOutputVoltageMax;
  targetCurrent.value = inputCurrentMax;
  fanDuty.value = 30;
  dcdcMode.value = "cv";
};

const resetProtectDefaults = (): void => {
  pileOverVoltage.value = 58;
  pileLowVoltage.value = 12;
  tempLimit.value = 85;
  pressureLow.value = 100;
  commTimeout.value = 3;
};

const resetLogPolicyDefaults = (): void => {
  logStart.value = 1;
  logStable.value = 5;
  freezeWindow.value = "10-30";
  cacheHours.value = 24;
};

const resetCloudDefaults = (): void => {
  apiUrl.value = "";
  cloudDeviceId.value = "";
  cloudPeriod.value = 5;
  cloudAck.value = "ack";
};

const getActiveDeviceAddress = (): number =>
  Number.parseInt(deviceId.value, 10) || 1;

const toModbus10xValue = (value: number): number =>
  Math.round(value * modbusTargetScale);

const systemControlRegisterMap = {
  poweron: 0x00aa,
  shutdown: 0x0055,
  emergencyStop: 0x00cc,
  reset: 0x0066,
} as const;

const systemControlLabelMap = {
  poweron: "开机",
  shutdown: "关机",
  emergencyStop: "急停",
  reset: "复位",
} as const;

type SystemControlAction = keyof typeof systemControlRegisterMap;
type PendingControlCommand = {
  action: SystemControlAction;
  label: string;
  requestedAt: number;
};

const pendingControlCommand = ref<PendingControlCommand | null>(null);

const getControlBusinessBlockReason = (
  snapshot: ModbusRealtimeSnapshot,
): string | null => {
  if (snapshot.currentFaultCode !== 0) {
    return `当前故障 ${formatSystemErrorCode(snapshot.currentFaultCode)}：${currentFaultText.value}`;
  }
  if (snapshot.dcdcFaultCode !== 0) {
    return `DCDC故障：${formatDcdcFaultCode(snapshot.dcdcFaultCode)}`;
  }
  if (snapshot.startBlockReasonCode !== 0) {
    return `启动阻塞：${snapshot.startBlockReasonText}`;
  }
  if (snapshot.protectSourceCode !== 0) {
    return `保护来源：${snapshot.protectSourceText}`;
  }
  return null;
};

const isControlBusinessObserved = (
  pending: PendingControlCommand,
  snapshot: ModbusRealtimeSnapshot,
): boolean => {
  const state = snapshot.systemStateText;
  switch (pending.action) {
    case "poweron":
      return (
        state === "SYSTEM_SELF_TESTING" ||
        state === "SYSTEM_STARTING" ||
        state === "SYSTEM_RUNNING"
      );
    case "shutdown":
      return (
        state === "SYSTEM_SHUTTING_DOWN" ||
        state === "SYSTEM_SHUTDOWN" ||
        state === "SYSTEM_STANDBY"
      );
    case "reset":
      return snapshot.resetReasonCode === 1 || state === "SYSTEM_STANDBY";
    case "emergencyStop":
      return (
        snapshot.resetReasonCode === 2 ||
        state === "SYSTEM_SHUTTING_DOWN" ||
        state === "SYSTEM_PROTECT_SHUTDOWN" ||
        state === "SYSTEM_CRITICAL_SHUTDOWN" ||
        state === "SYSTEM_SHUTDOWN"
      );
    default:
      return false;
  }
};

const observePendingControlCommand = (snapshot: ModbusRealtimeSnapshot): void => {
  const pending = pendingControlCommand.value;
  if (!pending) return;

  if (isControlBusinessObserved(pending, snapshot)) {
    ElMessage.success(`${pending.label}状态机已响应：${snapshot.systemStateText}`);
    pendingControlCommand.value = null;
    return;
  }

  const blockReason = getControlBusinessBlockReason(snapshot);
  if (pending.action === "poweron" && blockReason) {
    ElMessage.warning(`${pending.label}写入已确认，但状态机暂未执行：${blockReason}`);
    pendingControlCommand.value = null;
    return;
  }

  if (snapshot.receivedAt - pending.requestedAt > 5000) {
    const reason = blockReason ?? `当前状态 ${snapshot.systemStateText}`;
    ElMessage.warning(`${pending.label}写入已确认，但 5s 内未观察到业务状态变化：${reason}`);
    pendingControlCommand.value = null;
  }
};

const handleSystemControlCommand = async (
  action: SystemControlAction,
): Promise<void> => {
  if (serialConnectionState.value !== "connected") {
    ElMessage.error("串口未连接，无法发送控制命令。");
    return;
  }

  const label = systemControlLabelMap[action];
  const value = systemControlRegisterMap[action];
  controlCommandBusy.value = action;
  pendingControlCommand.value = null;

  try {
    await sendBrowserSerialWriteRegisters({
      deviceAddress: getActiveDeviceAddress(),
      startAddress: 0x0000,
      values: [value],
    });
    if (action === "poweron") {
      startupTimerArmed.value = true;
      startupTimerStartedAt.value = null;
      startupTimerLastDurationMs.value = null;
    } else {
      if (startupTimerStartedAt.value != null) {
        startupTimerLastDurationMs.value = Math.max(
          0,
          wallClockMs.value - startupTimerStartedAt.value,
        );
      }
      startupTimerArmed.value = false;
      startupTimerStartedAt.value = null;
    }
    pendingControlCommand.value = {
      action,
      label,
      requestedAt: Date.now(),
    };
    ElMessage.success(`${label}命令写入已确认，等待状态机响应。`);
  } catch (error) {
    const message =
      error instanceof Error ? error.message : `${label}命令发送失败。`;
    ElMessage.error(message);
  } finally {
    controlCommandBusy.value = null;
  }
};

const handleApplyTargetSettings = async (): Promise<void> => {
  const targetOutputVoltage = Number(targetVoltage.value);
  const inputCurrent = Number(targetCurrent.value);

  if (
    !Number.isFinite(targetOutputVoltage) ||
    !Number.isFinite(inputCurrent)
  ) {
    ElMessage.error("目标输出电压/输入电流无效，无法写入。");
    return;
  }

  if (targetOutputVoltage < 0 || inputCurrent < 0) {
    ElMessage.error("目标输出电压/输入电流不能为负数。");
    return;
  }

  if (targetOutputVoltage > targetOutputVoltageMax) {
    ElMessage.error(`目标输出电压不能超过 ${targetOutputVoltageMax.toFixed(1)}V。`);
    return;
  }

  if (inputCurrent > inputCurrentMax) {
    ElMessage.error(`输入电流不能超过 ${inputCurrentMax.toFixed(1)}A。`);
    return;
  }

  if (serialConnectionState.value !== "connected") {
    ElMessage.error("串口未连接，无法发送目标输出设置。");
    return;
  }

  const inputVoltage = realtimeSnapshot.value?.stackVoltage;
  if (typeof inputVoltage !== "number" || !Number.isFinite(inputVoltage)) {
    ElMessage.error("尚未收到实时输入电压，无法校验目标输出电压。");
    return;
  }

  if (inputVoltage < targetBoostInputVoltageMin || inputVoltage > targetBoostInputVoltageMax) {
    ElMessage.error(
      `输入电压需在 ${targetBoostInputVoltageMin.toFixed(1)}V ~ ${targetBoostInputVoltageMax.toFixed(1)}V 内才能升压：当前输入 ${inputVoltage.toFixed(1)}V。`,
    );
    return;
  }

  const minimumOutputVoltage = inputVoltage + targetOutputVoltageHeadroom;
  if (targetOutputVoltage < minimumOutputVoltage) {
    ElMessage.error(
      `目标输出电压至少需要比输入电压高 ${targetOutputVoltageHeadroom}V：当前输入 ${inputVoltage.toFixed(1)}V，目标需 ≥ ${minimumOutputVoltage.toFixed(1)}V。`,
    );
    return;
  }

  const targetOutputVoltage10x = toModbus10xValue(targetOutputVoltage);
  const inputCurrent10x = toModbus10xValue(inputCurrent);

  if (!Number.isFinite(targetOutputVoltage10x) || !Number.isFinite(inputCurrent10x)) {
    ElMessage.error("目标输出电压/输入电流无效，无法写入。");
    return;
  }

  if (
    targetOutputVoltage10x < 0 ||
    targetOutputVoltage10x > targetOutputVoltageMax * modbusTargetScale ||
    inputCurrent10x < 0 ||
    inputCurrent10x > inputCurrentMax * modbusTargetScale
  ) {
    ElMessage.error("目标输出电压/输入电流超出底层允许范围。");
    return;
  }

  targetApplyBusy.value = true;

  try {
    await sendBrowserSerialWriteRegisters({
      deviceAddress: getActiveDeviceAddress(),
      startAddress: targetOutputWriteStartAddress,
      values: [targetOutputVoltage10x, inputCurrent10x],
    });
    ElMessage.success(
      `目标输出电压/输入电流写入已确认：${targetOutputVoltage.toFixed(1)}V / ${inputCurrent.toFixed(1)}A。`,
    );
  } catch (error) {
    const message =
      error instanceof Error ? error.message : "目标设置发送失败。";
    ElMessage.error(message);
  } finally {
    targetApplyBusy.value = false;
  }
};

const writeDebugControlRegister = async (
  busyKey: DebugControlBusy,
  startAddress: number,
  value: number,
  targetName: string,
  commandText: string,
): Promise<boolean> => {
  if (serialConnectionState.value !== "connected") {
    ElMessage.error("串口未连接，无法发送外设调试命令。");
    return false;
  }

  if (debugControlBusy.value !== null) {
    ElMessage.warning("上一条外设调试命令仍在写入，请稍后再试。");
    return false;
  }

  debugControlBusy.value = busyKey;
  try {
    await sendBrowserSerialWriteRegisters({
      deviceAddress: getActiveDeviceAddress(),
      startAddress,
      values: [value],
    });
    const feedback = `ACK 0x${startAddress.toString(16).toUpperCase().padStart(4, "0")}`;
    pushConfigActionRow(targetName, commandText, feedback);
    ElMessage.success(`${targetName}${commandText}命令写入已确认。`);
    return true;
  } catch (error) {
    const message =
      error instanceof Error ? error.message : `${targetName}${commandText}命令发送失败。`;
    pushConfigActionRow(targetName, commandText, message);
    ElMessage.error(message);
    return false;
  } finally {
    debugControlBusy.value = null;
  }
};

const handleDebugValveCommand = async (
  target: DebugValveTarget,
  open: boolean,
): Promise<void> => {
  const isIntake = target === "intake";
  const ok = await writeDebugControlRegister(
    target,
    isIntake ? debugIntakeValveRegisterAddress : debugExhaustValveRegisterAddress,
    open ? 1 : 0,
    isIntake ? "进氢阀" : "排气阀",
    open ? "打开" : "关闭",
  );
  if (!ok) return;
  if (isIntake) {
    debugIntakeValveOpen.value = open;
  } else {
    debugExhaustValveOpen.value = open;
  }
};

const handleDebugFanDutyCommand = async (duty: number): Promise<void> => {
  const normalizedDuty = Math.min(100, Math.max(0, Math.round(Number(duty))));
  if (!Number.isFinite(normalizedDuty)) {
    ElMessage.error("风扇占空比无效，无法写入。");
    return;
  }

  const ok = await writeDebugControlRegister(
    "fanDuty",
    debugFanDutyRegisterAddress,
    normalizedDuty,
    "风扇占空比",
    `设置为 ${normalizedDuty}%`,
  );
  if (!ok) return;
  debugFanDuty.value = normalizedDuty;
};

const connectWithCurrentSettings = async (): Promise<void> => {
  await connectBrowserSerial({
    baudRate: Number(baudRate.value),
    dataBits: Number(dataBits.value),
    stopBits: Number(stopBits.value) === 2 ? 2 : 1,
    pollIntervalMs: Math.max(200, Math.round(Number(pollInterval.value) * 1000)),
    deviceAddress: getActiveDeviceAddress(),
  });
};

const handleApplyCommunicationSettings = async (): Promise<void> => {
  if (!isBrowserSerialSupported()) {
    ElMessage.error("当前浏览器不支持 Web Serial，请使用 Chrome 或 Edge。");
    return;
  }

  communicationApplyBusy.value = true;
  try {
    if (serialConnectionState.value === "connected") {
      await disconnectBrowserSerial();
    }
    await connectWithCurrentSettings();
    ElMessage.success("通信设置已应用。");
  } catch (error) {
    if (error instanceof DOMException && error.name === "NotFoundError") {
      ElMessage.warning("你取消了串口选择。");
      return;
    }
    const message = error instanceof Error ? error.message : "通信设置应用失败。";
    ElMessage.error(message);
  } finally {
    communicationApplyBusy.value = false;
  }
};

const handleRestoreSettingsDefaults = (): void => {
  resetCommunicationSettings();
  resetTargetDefaults();
  resetProtectDefaults();
  resetLogPolicyDefaults();
  resetCloudDefaults();
  ElMessage.success("已恢复本页默认设置。");
};

const handleResetTargetDefaults = (): void => {
  resetTargetDefaults();
  ElMessage.success("已恢复目标参数默认值。");
};

const handleExportRuntimeCsv = (): void => {
  const records = runtimeLogRecords.value;
  if (!records.length) {
    ElMessage.warning("当前还没有可保存的运行数据。");
    return;
  }

  downloadTextFile(
    buildLogFileName(),
    `\uFEFF${buildRuntimeLogCsv(records)}`,
    "text/csv;charset=utf-8",
  );
  ElMessage.success(`已导出 ${records.length} 条运行数据。`);
};

const handleImportRuntimeCsv = async (file: File): Promise<void> => {
  try {
    const text = await file.text();
    const records = parseRuntimeLogCsv(text).filter(
      (record) => record.timestampMs > 0,
    );

    if (!records.length) {
      ElMessage.warning("CSV 中没有识别到有效运行数据。");
      return;
    }

    importedLogRecords.value = records;
    importedLogFileName.value = file.name;
    activePage.value = "logs";
    ElMessage.success(`已导入 ${records.length} 条历史数据。`);
  } catch (error) {
    const message = error instanceof Error ? error.message : "CSV 导入失败。";
    ElMessage.error(message);
  }
};

const handleClearImportedCsv = (): void => {
  importedLogRecords.value = [];
  importedLogFileName.value = "";
  ElMessage.success("已切回当前运行记录。");
};

const handleClearRuntimeCsv = (): void => {
  runtimeLogRecords.value = [];
  importedLogRecords.value = [];
  importedLogFileName.value = "";
  activeLogFilter.value = "all";
  ElMessage.success("当前 CSV 记录已清理，后续导出将从新测试开始。");
};

const handleSerialConnect = async () => {
  if (!isBrowserSerialSupported()) {
    ElMessage.error(
      "当前浏览器不支持 Web Serial，请使用 Chrome 或 Edge。",
    );
    return;
  }

  try {
    if (serialConnectionState.value === "connected") {
      await disconnectBrowserSerial();
      ElMessage.success("串口已断开。");
      return;
    }

    ElMessage.info("请在弹窗中选择 COM3 或 COM4。");
    await connectWithCurrentSettings();
    ElMessage.success("串口已连接，正在轮询实时快照。");
  } catch (error) {
    if (error instanceof DOMException && error.name === "NotFoundError") {
      ElMessage.warning("你取消了串口选择。");
      return;
    }
    const message = error instanceof Error ? error.message : "串口连接失败。";
    ElMessage.error(message);
  }
};

let stopSerialStateSync: (() => void) | null = null;
let stopSerialFrameSync: (() => void) | null = null;
let stopRealtimeSnapshotSync: (() => void) | null = null;
let stopWallClockTimer: ReturnType<typeof setInterval> | null = null;

onMounted(() => {
  stopWallClockTimer = setInterval(() => {
    wallClockMs.value = Date.now();
  }, 1000);
  stopSerialStateSync = subscribeSerialConnection((state, errorMessage) => {
    serialConnectionState.value = state;
    serialErrorMessage.value = errorMessage;
  });
  stopSerialFrameSync = subscribeSerialFrames((chunk) => {
    lastSerialFrameHex.value = chunk.hex;
    lastSerialFrameTimestamp.value = chunk.receivedAt;
    lastSerialFrameAt.value = new Date(chunk.receivedAt).toLocaleTimeString("zh-CN", {
      hour12: false,
    });
    console.info("[NTP012 serial rx]", chunk.hex, chunk.text);
  });
  stopRealtimeSnapshotSync = subscribeRealtimeSnapshots((snapshot: ModbusRealtimeSnapshot) => {
    const previousState = realtimeSnapshot.value?.systemStateText ?? null;
    const nextFaultCode = getActiveFaultCode(snapshot);
    const startupVoltageReady = snapshot.stackVoltage > 18;

    realtimeSnapshot.value = snapshot;
    wallClockMs.value = snapshot.receivedAt;
    pushRuntimeLogRecord(snapshot);

    if (startupTimerArmed.value && startupTimerStartedAt.value == null && startupVoltageReady) {
      startupTimerStartedAt.value = snapshot.receivedAt;
    }
    if (startupTimerStartedAt.value != null) {
      startupTimerLastDurationMs.value = Math.max(
        0,
        snapshot.receivedAt - startupTimerStartedAt.value,
      );
    }

    if (!stateEnteredAt.value || previousState !== snapshot.systemStateText) {
      if (previousState) {
        lastTransitionText.value = `${previousState} → ${snapshot.systemStateText}`;
      }
      stateEnteredAt.value = snapshot.receivedAt;
    }

    if (stateEnteredAt.value) {
      currentStateDurationText.value = formatDurationText(
        snapshot.receivedAt - stateEnteredAt.value,
      );
    }

    if (!hasRealtimeChartData.value) {
      resetChartSeries(voltageChart);
      resetChartSeries(currentChart);
      resetChartSeries(temperatureChart);
      resetChartSeries(pressurePowerChart);
      resetAuxiliaryTrendChart();
      pressureSparkHistory.value.splice(0, pressureSparkHistory.value.length);
      fanSparkHistory.value.splice(0, fanSparkHistory.value.length);
      hasRealtimeChartData.value = true;
    }

    const timeLabel = formatTimeLabel(snapshot.receivedAt);
    pushChartPoint(voltageChart, timeLabel, snapshot.receivedAt, [
      snapshot.systemVoltage,
      snapshot.stackVoltage,
    ]);
    pushChartPoint(currentChart, timeLabel, snapshot.receivedAt, [
      getDisplaySystemCurrent(snapshot),
      getDisplayStackCurrent(snapshot),
    ]);
    pushChartPoint(temperatureChart, timeLabel, snapshot.receivedAt, [
      snapshot.stackTemperature,
      snapshot.fanDuty,
    ]);
    pushChartPoint(pressurePowerChart, timeLabel, snapshot.receivedAt, [
      snapshot.hydrogenPressure,
      Number((snapshot.stackVoltage * getDisplayStackCurrent(snapshot)).toFixed(1)),
    ]);
    pushAuxiliaryTrendPoint(
      timeLabel,
      snapshot.receivedAt,
      snapshot.hydrogenPressure,
      snapshot.fanDuty,
    );
    pushMetricSparkPoint(pressureSparkHistory.value, snapshot.hydrogenPressure);
    pushMetricSparkPoint(fanSparkHistory.value, snapshot.fanDuty);
    updateChartAxisRange(voltageChart, {
      minSpan: 0,
      lowerPadding: 2,
      upperPadding: 3,
      preferZeroFloor: true,
    });
    updateChartAxisRange(currentChart, {
      minSpan: 0,
      lowerPadding: 2,
      upperPadding: 3,
      preferZeroFloor: true,
    });

    if (snapshot.lastFaultCode !== 0) {
      lastNonZeroFaultCode.value = snapshot.lastFaultCode;
    } else if (nextFaultCode !== 0) {
      lastNonZeroFaultCode.value = nextFaultCode;
    }

    protectionTriggerCount.value = snapshot.protectionTriggerCount;
    lastProtectionSource.value = snapshot.protectSourceText;
    resetStatusText.value = snapshot.resetReasonText;
    observePendingControlCommand(snapshot);

    console.info("[NTP012 parsed snapshot]", snapshot);
  });
});

onBeforeUnmount(() => {
  stopSerialStateSync?.();
  stopSerialStateSync = null;
  stopSerialFrameSync?.();
  stopSerialFrameSync = null;
  stopRealtimeSnapshotSync?.();
  stopRealtimeSnapshotSync = null;
  if (stopWallClockTimer) {
    clearInterval(stopWallClockTimer);
    stopWallClockTimer = null;
  }
});

</script>

<style lang="scss">
@use "./styles/base";
@use "./styles/overview";
@use "./styles/diagnostic";
@use "./styles/logs";
@use "./styles/settings";
@use "./styles/footer";
@use "./styles/settings-layout";
@use "./styles/footer-layout";
@use "./styles/history-trend";
@use "./styles/quick-icons";
@use "./styles/shell-compact";
@use "./styles/footer-compact";
@use "./styles/log-cards";
@use "./styles/diagnostic-layout";
@use "./styles/log-layout";
@use "./styles/responsive";
</style>

