export type PageKey = "overview" | "diagnostic" | "logs" | "settings";

export type ResultState = "pass" | "wait" | "fail";

export type LogFilterKey = "all" | "event" | "warning" | "fault" | "operation";

export type TimelineTone = "ok" | "info" | "warn" | "bad";

export type AlertLevel = "fault" | "warning" | "info";

export type TableRow = Record<string, string>;

export interface PageTab {
  key: PageKey;
  label: string;
  mark: string;
}

export interface ThresholdLine {
  name: string;
  value: number;
  color: string;
}

export interface TrendSeries {
  name: string;
  color: string;
  data: number[];
}

export interface TrendChartData {
  title: string;
  subtitle: string;
  unit: string;
  categories: string[];
  timestamps?: number[];
  series: TrendSeries[];
  yMin?: number;
  yMax?: number;
  yInterval?: number;
  thresholds?: ThresholdLine[];
}

export type IntegratedTrendGroup =
  | "voltage"
  | "current"
  | "pressure"
  | "fan"
  | "power"
  | "temperature";

export interface IntegratedTrendSeries {
  key: string;
  name: string;
  unit: string;
  color: string;
  max: number;
  group: IntegratedTrendGroup;
  data: number[];
  emphasis?: boolean;
  dashed?: boolean;
}

export interface IntegratedTrendPurgeEvent {
  key: string;
  category: string;
  startCategory: string;
  startTimestampMs: number;
  timestampMs: number;
  countDelta: number;
  durationMs: number;
}

export interface IntegratedTrendData {
  categories: string[];
  timestamps?: number[];
  series: IntegratedTrendSeries[];
  purgeEvents?: IntegratedTrendPurgeEvent[];
}

export interface EnduranceObservationData {
  targetVoltageText: string;
  targetCurrentText: string;
  currentPowerText: string;
  temperatureRiseText: string;
  thermalMarginText: string;
  judgementText: string;
  judgementTone: "wait" | "ok" | "warn" | "bad";
  judgementNote: string;
  powerStability: number;
  heatSafety: number;
  categories: string[];
  powerSeries: number[];
  temperatureSeries: number[];
  decayIndex: number;
}

export interface HistoryAxis {
  name: string;
  min: number;
  max: number;
  interval: number;
}

export interface HistoryMarker {
  xAxis: string;
  name: string;
  tone: TimelineTone;
}

export interface HistorySeries {
  name: string;
  unit: string;
  grid: number;
  data: number[];
}

export interface HistoryTrendData {
  title: string;
  subtitle: string;
  categories: string[];
  series: HistorySeries[];
  markers: HistoryMarker[];
  yAxes: HistoryAxis[];
  faultLabel: string;
}

export interface RuntimeLogRecord {
  timestampMs: number;
  systemStatus: string;
  lastSystemStatus: string;
  faultSeverity: string;
  systemVoltage: number;
  systemCurrent: number;
  stackVoltage: number;
  stackCurrent: number;
  stackTemperature: number;
  hydrogenPressure: number;
  fanDuty: number;
  valveStatusBits: number;
  currentFaultCode: number;
  lastFaultCode: number;
  dcdcFaultCode: number;
  activeFaultBitsLow: number;
  activeFaultBitsHigh: number;
  activeFaultBits: number;
  activeFaultSummary: string;
  purgeOpenCount: number;
  purgeOpenTimeMs: number;
  purgeOpenTimeS: number;
  protectSource: string;
  protectionTriggerCount: number;
  stateMachineState: number;
  stateMachineLast: number;
  dcdcEnable: number;
  resetReason: string;
}

export interface MetricCard {
  name: string;
  value: string;
  unit: string;
  symbol: string;
  icon: string;
  color: string;
  spark: number[];
  section?: "stack" | "dcdc";
}

export interface PowerFlowNode {
  title: string;
  label: string;
  value: string;
  unit: string;
  icon: string;
  tone: "blue" | "purple" | "orange";
}

export interface StartupStep {
  name: string;
  time: string;
  status: ResultState;
  mark: string;
}

export interface AlertItem {
  level: AlertLevel;
  levelText: string;
  text: string;
  time: string;
}

export interface SummaryCard {
  label: string;
  value: string;
  note: string;
}

export interface StartMatrixRow {
  name: string;
  current: string;
  target: string;
  result: ResultState;
  resultText: string;
  note: string;
}

export interface NamedValueRow {
  label: string;
  value: string;
}

export interface ErrorMappingSnapshot {
  currentCode: number;
  currentFault: string;
  lastCode: number;
  lastFault: string;
  dcdcFaultCode: string;
  eventLevel: string;
}

export interface CommunicationSnapshot {
  channel: string;
  rows: NamedValueRow[];
}

export interface TimelineItem {
  time: string;
  type: string;
  text: string;
  tone: TimelineTone;
}

export interface FreezeFrameSnapshot {
  code: string;
  title: string;
  time: string;
  beforeWindow: string;
  afterWindow: string;
  rows: NamedValueRow[];
}

export interface DeviceSettingsForm {
  targetVoltage: number;
  targetCurrent: number;
  pollInterval: number;
  baudRate: string;
  protocol: string;
  serialLink: string;
  dataBits: string;
  stopBits: string;
  deviceId: string;
  fanDuty: number;
  dcdcMode: string;
  apiUrl: string;
  cloudDeviceId: string;
  cloudPeriod: number;
  cloudAck: string;
  pileOverVoltage: number;
  pileLowVoltage: number;
  tempLimit: number;
  pressureLow: number;
  commTimeout: number;
  logStart: number;
  logStable: number;
  freezeWindow: string;
  cacheHours: number;
}

export interface DeviceUiContract {
  pages: PageTab[];
  overview: {
    voltageChart: TrendChartData;
    currentChart: TrendChartData;
    temperatureChart: TrendChartData;
    keyMetrics: MetricCard[];
    startupSteps: StartupStep[];
    alerts: AlertItem[];
    diagnosticRows: NamedValueRow[];
  };
  diagnostic: {
    summary: SummaryCard[];
    startMatrix: StartMatrixRow[];
    errorMapping: ErrorMappingSnapshot;
    protectRows: NamedValueRow[];
    communication: CommunicationSnapshot;
    startupTrace: StartupStep[];
  };
  logs: {
    stats: SummaryCard[];
    historyTrend: HistoryTrendData;
    timeline: TimelineItem[];
    freezeFrame: FreezeFrameSnapshot;
    recordPolicy: NamedValueRow[];
    snapshotRows: TableRow[];
  };
  settings: {
    stats: SummaryCard[];
    form: DeviceSettingsForm;
    configRows: TableRow[];
  };
}
