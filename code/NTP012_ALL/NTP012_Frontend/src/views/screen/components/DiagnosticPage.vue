<template>
  <section class="diagnostic-page">
    <div class="page-head">
      <div><h1>开发诊断</h1><p>实时曲线 / 启动条件 / 错误码映射 / 保护故障</p></div>
      <div class="diagnostic-manual-tools" aria-label="外设手动调试">
        <div class="manual-control">
          <b>进氢</b>
          <button type="button" :class="{ 'is-active': debugIntakeValveOpen }" :disabled="debugControlBusy === 'intake'" @click="$emit('debugValveCommand', 'intake', true)">开</button>
          <button type="button" :class="{ 'is-active': !debugIntakeValveOpen }" :disabled="debugControlBusy === 'intake'" @click="$emit('debugValveCommand', 'intake', false)">关</button>
        </div>
        <div class="manual-control">
          <b>排气</b>
          <button type="button" :class="{ 'is-active': debugExhaustValveOpen }" :disabled="debugControlBusy === 'exhaust'" @click="$emit('debugValveCommand', 'exhaust', true)">开</button>
          <button type="button" :class="{ 'is-active': !debugExhaustValveOpen }" :disabled="debugControlBusy === 'exhaust'" @click="$emit('debugValveCommand', 'exhaust', false)">关</button>
        </div>
        <div class="manual-control fan">
          <b>风扇</b>
          <div class="fan-duty-control" :style="{ '--fan-duty': `${fanDutyDraft}%` }">
            <span>0</span>
            <input v-model.number="fanDutyDraft" type="range" min="0" max="100" step="1" :disabled="debugControlBusy === 'fanDuty'" aria-label="风扇开度" />
            <span>100</span>
            <strong>{{ fanDutyDraft }}%</strong>
            <button type="button" class="fan-send" :disabled="debugControlBusy === 'fanDuty'" @click="sendFanDutyCommand">发送</button>
          </div>
        </div>
      </div>
      <div class="tool-row"><button type="button" disabled title="功能待接入">抓取快照</button><button type="button" disabled title="功能待接入">暂停刷新</button><button type="button" disabled title="功能待接入">导出诊断包</button><span>低速链路模式：仅刷新关键诊断量</span></div>
    </div>
    <div class="diagnostic-topline">
      <div class="diagnostic-stats"><article v-for="item in summary" :key="item.label" class="summary-card"><span>{{ item.label }}</span><strong>{{ item.value }}</strong><p>{{ item.note }}</p></article></div>
      <div class="diagnostic-topline-stack">
        <StartupTraceCard :steps="startupSteps" />
        <ErrorMappingCard
          :error-rows="errorMappingRows"
          :protect-rows="protectRows"
          :event-level-text="eventLevelText"
          :has-active-dcdc-fault="hasActiveDcdcFault"
        />
      </div>
    </div>
    <div class="diagnostic-layout">
      <div class="diagnostic-center">
        <div class="diag-row top"><TrendChart class="voltage-wide" v-bind="voltageChart" dynamic-y-axis :dynamic-y-axis-lower-padding="2" :dynamic-y-axis-upper-padding="3" :range-keys="diagnosticRealtimeRangeKeys" show-data-zoom show-pause-control /><TrendChart class="pressure-power-small" v-bind="pressurePowerChart" :range-keys="diagnosticRealtimeRangeKeys" show-data-zoom show-pause-control /></div>
        <div class="diag-row bottom"><TrendChart class="current-wide" v-bind="currentChart" dynamic-y-axis :dynamic-y-axis-lower-padding="2" :dynamic-y-axis-upper-padding="3" :range-keys="diagnosticRealtimeRangeKeys" show-data-zoom show-pause-control /><TrendChart class="temperature-small" v-bind="temperatureChart" :range-keys="diagnosticRealtimeRangeKeys" show-data-zoom show-pause-control /></div>
        <EnduranceObservationCard class="diagnostic-endurance-slot" :data="enduranceObservation" :events="keyEventItems" />
      </div>
      <aside class="diagnostic-right">
        <StartMatrixCard class="diagnostic-side-matrix" :rows="startMatrix" />
        <FaultHistoryCard :items="faultHistoryItems" />
        <CommStatusCard :channel="communicationChannelText" :rows="commRows" />
      </aside>
    </div>
    <IntegratedTrendChart :data="integratedTrend" :fault-code="faultCode" />
  </section>
</template>

<script setup lang="ts">
import { defineAsyncComponent, ref, watch } from 'vue';
import type { EnduranceObservationData, IntegratedTrendData, StartMatrixRow, StartupStep, TimelineItem, TrendChartData } from '../../../api/types';
import CommStatusCard from './CommStatusCard.vue';
import EnduranceObservationCard from './EnduranceObservationCard.vue';
import ErrorMappingCard from './ErrorMappingCard.vue';
import FaultHistoryCard from './FaultHistoryCard.vue';
import StartMatrixCard from './StartMatrixCard.vue';
import StartupTraceCard from './StartupTraceCard.vue';

const TrendChart = defineAsyncComponent(() => import('../../../components/TrendChart.vue'));
const IntegratedTrendChart = defineAsyncComponent(() => import('./IntegratedTrendChart.vue'));
const diagnosticRealtimeRangeKeys: Array<"live" | "5m"> = ["live", "5m"];

type DebugValveTarget = "intake" | "exhaust";
type DebugControlBusy = DebugValveTarget | "fanDuty" | null;

const props = defineProps<{
  summary: Array<{ label: string; value: string; note: string }>;
  voltageChart: TrendChartData;
  currentChart: TrendChartData;
  temperatureChart: TrendChartData;
  pressurePowerChart: TrendChartData;
  enduranceObservation: EnduranceObservationData;
  keyEventItems: TimelineItem[];
  integratedTrend: IntegratedTrendData;
  faultCode: number;
  startMatrix: StartMatrixRow[];
  errorMappingRows: string[][];
  eventLevelText: string;
  hasActiveDcdcFault: boolean;
  protectRows: string[][];
  faultHistoryItems: Array<{
    key: string;
    level: "fault" | "warning";
    levelText: string;
    text: string;
    time: string;
    timestampMs: number;
    count: number;
  }>;
  communicationChannelText: string;
  commRows: string[][];
  startupSteps: StartupStep[];
  debugIntakeValveOpen: boolean;
  debugExhaustValveOpen: boolean;
  debugFanDuty: number;
  debugControlBusy: DebugControlBusy;
}>();

const emit = defineEmits<{
  debugValveCommand: [target: DebugValveTarget, open: boolean];
  debugFanDutyCommand: [duty: number];
}>();

const clampFanDuty = (value: number): number =>
  Math.min(100, Math.max(0, Math.round(Number.isFinite(value) ? value : 0)));

const fanDutyDraft = ref(clampFanDuty(props.debugFanDuty));

watch(
  () => props.debugFanDuty,
  (value) => {
    fanDutyDraft.value = clampFanDuty(value);
  },
);

const sendFanDutyCommand = (): void => {
  emit('debugFanDutyCommand', clampFanDuty(fanDutyDraft.value));
};
</script>
