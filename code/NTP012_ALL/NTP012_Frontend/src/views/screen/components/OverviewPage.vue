<template>
  <section class="overview-page">
    <div class="overview-main">
      <div class="title-row">
        <div><h1>系统总览</h1><p>面向操作人员的结论优先视图，同时保留开发调试关键线索。</p></div>
      </div>
      <div class="overview-top-grid">
        <article class="verdict-card">
          <svg class="shield" viewBox="0 0 80 92" aria-hidden="true">
            <defs><linearGradient id="shieldGradient" x1="0" y1="0" x2="0" y2="1"><stop offset="0%" stop-color="#19d38c" /><stop offset="100%" stop-color="#0da464" /></linearGradient></defs>
            <path d="M40 4 70 16v28c0 20-12 34-30 43C22 78 10 64 10 44V16L40 4Z" fill="url(#shieldGradient)" />
            <path d="m26 45 9 10 20-24" />
          </svg>
          <div>
            <span>运行结论</span><strong>{{ verdictText }}</strong><p>{{ verdictNote }}</p>
            <div class="runtime-meta"><b>启动计时</b><strong>{{ startupTimerText }}</strong><small>{{ startupTimerHint }}</small></div>
            <div class="tag-row"><em v-for="tag in statusTags" :key="tag">{{ tag }}</em></div>
          </div>
        </article>
        <article class="power-flow-card">
          <div class="section-head"><h2>功率总览</h2><span>电堆侧 → DCDC → 系统母线</span></div>
          <div class="power-flow">
            <template v-for="(node, index) in powerFlow" :key="node.title">
              <div :class="['power-node', 'power-node--' + node.tone]">
                <span class="power-icon"><AppIcon :name="node.icon" /></span>
                <b>{{ node.title }}</b>
                <small>{{ node.label }}</small>
                <strong>{{ node.value }} <em v-if="node.unit">{{ node.unit }}</em></strong>
              </div>
              <span v-if="index < powerFlow.length - 1" class="flow-arrow">→</span>
            </template>
          </div>
        </article>
        <DiagnosticInfoCard class="overview-diagnostic-card" :rows="diagnosticRows" />
      </div>
      <div class="metric-section-grid">
        <article class="metric-section metric-section--stack">
          <div class="section-head"><h2>电堆侧</h2></div>
          <div class="metric-grid metric-grid--stack">
            <MetricCard v-for="metric in stackSideMetrics" :key="metric.name" :metric="metric" :spark-polyline="sparkPolyline" />
          </div>
        </article>
        <article class="metric-section metric-section--dcdc">
          <div class="section-head"><h2>DCDC / 母线侧</h2><span>输出到系统母线</span></div>
          <div class="metric-grid metric-grid--dcdc">
            <MetricCard v-for="metric in dcdcSideMetrics" :key="metric.name" :metric="metric" :spark-polyline="sparkPolyline" />
          </div>
        </article>
      </div>
      <div class="chart-grid two-cols"><TrendChart v-bind="voltageChart" dynamic-y-axis :dynamic-y-axis-lower-padding="2" :dynamic-y-axis-upper-padding="3" show-data-zoom show-pause-control /><TrendChart v-bind="currentChart" dynamic-y-axis :dynamic-y-axis-lower-padding="2" :dynamic-y-axis-upper-padding="3" show-data-zoom show-pause-control /></div>
      <div class="overview-bottom-grid">
        <AlertListCard class="overview-alert-card" :alerts="alerts" />
        <div class="overview-bottom-stack">
          <article class="panel-card startup-card">
            <div class="panel-head"><div><h2>启动状态摘要</h2><p>数据来自系统状态 / 事件码，非原始文本。</p></div><span>当前：{{ startupSummaryHeadline }}</span></div>
            <div class="stepper">
              <div v-for="step in startupSteps" :key="step.name" :class="['step', step.status]">
                <span>{{ step.mark }}</span><strong>{{ step.name }}</strong><small>{{ step.time }}</small>
              </div>
            </div>
          </article>
          <article class="panel-card maintenance-card">
            <div class="panel-head"><h2>维护升级</h2><span>总览入口</span></div>
            <div class="ota-entry"><div class="cloud-icon">OTA</div><div><strong>OTA 固件升级</strong><p>当前版本 SW {{ softwareVersionDisplayText }}</p></div><button type="button" disabled title="OTA功能待接入">›</button></div>
          </article>
        </div>
      </div>
    </div>
  </section>
</template>

<script setup lang="ts">
import { computed, defineAsyncComponent } from 'vue';
import type { AlertItem, MetricCard as MetricCardType, PowerFlowNode, StartupStep, TrendChartData } from '../../../api/types';
import AlertListCard from './AlertListCard.vue';
import AppIcon from './AppIcon.vue';
import DiagnosticInfoCard from './DiagnosticInfoCard.vue';
import MetricCard from './MetricCard.vue';

const TrendChart = defineAsyncComponent(() => import('../../../components/TrendChart.vue'));

const props = defineProps<{
  verdictText: string;
  verdictNote: string;
  startupTimerText: string;
  startupTimerHint: string;
  statusTags: string[];
  keyMetrics: MetricCardType[];
  powerFlow: PowerFlowNode[];
  sparkPolyline: (values: number[]) => string;
  voltageChart: TrendChartData;
  currentChart: TrendChartData;
  startupSteps: StartupStep[];
  startupSummaryHeadline: string;
  diagnosticRows: string[][];
  alerts: AlertItem[];
  softwareVersionDisplayText: string;
}>();

const stackSideMetrics = computed(() => props.keyMetrics.filter((metric) => metric.section === 'stack'));
const dcdcSideMetrics = computed(() => props.keyMetrics.filter((metric) => metric.section === 'dcdc'));
</script>

