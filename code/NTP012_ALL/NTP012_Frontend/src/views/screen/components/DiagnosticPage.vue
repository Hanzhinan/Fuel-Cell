<template>
  <section class="diagnostic-page">
    <div class="page-head">
      <div><h1>开发诊断</h1><p>实时曲线 / 启动条件 / 错误码映射 / 保护故障</p></div>
      <div class="tool-row"><button type="button" disabled title="功能待接入">抓取快照</button><button type="button" disabled title="功能待接入">暂停刷新</button><button type="button" disabled title="功能待接入">导出诊断包</button><span>低速链路模式：仅刷新关键诊断量</span></div>
    </div>
    <div class="diagnostic-topline">
      <div class="diagnostic-stats"><article v-for="item in summary" :key="item.label" class="summary-card"><span>{{ item.label }}</span><strong>{{ item.value }}</strong><p>{{ item.note }}</p></article></div>
      <ErrorMappingCard :rows="errorMappingRows" :has-active-dcdc-fault="hasActiveDcdcFault" />
    </div>
    <div class="diagnostic-layout">
      <div class="diagnostic-center">
        <div class="diag-row top"><TrendChart class="voltage-wide" v-bind="voltageChart" /><div class="start-matrix-slot"><StartMatrixCard :rows="startMatrix" /></div></div>
        <div class="diag-row bottom"><TrendChart class="current-wide" v-bind="currentChart" /><TrendChart class="temperature-small" v-bind="temperatureChart" /></div>
      </div>
      <aside class="diagnostic-right"><ProtectCard :rows="protectRows" /><CommStatusCard :channel="communicationChannelText" :rows="commRows" /><StartupTraceCard :steps="startupSteps" /></aside>
    </div>
  </section>
</template>

<script setup lang="ts">
import { defineAsyncComponent } from 'vue';
import type { StartMatrixRow, StartupStep, TrendChartData } from '../../../api/types';
import CommStatusCard from './CommStatusCard.vue';
import ErrorMappingCard from './ErrorMappingCard.vue';
import ProtectCard from './ProtectCard.vue';
import StartMatrixCard from './StartMatrixCard.vue';
import StartupTraceCard from './StartupTraceCard.vue';

const TrendChart = defineAsyncComponent(() => import('../../../components/TrendChart.vue'));

defineProps<{
  summary: Array<{ label: string; value: string; note: string }>;
  voltageChart: TrendChartData;
  currentChart: TrendChartData;
  temperatureChart: TrendChartData;
  startMatrix: StartMatrixRow[];
  errorMappingRows: string[][];
  hasActiveDcdcFault: boolean;
  protectRows: string[][];
  communicationChannelText: string;
  commRows: string[][];
  startupSteps: StartupStep[];
}>();
</script>
