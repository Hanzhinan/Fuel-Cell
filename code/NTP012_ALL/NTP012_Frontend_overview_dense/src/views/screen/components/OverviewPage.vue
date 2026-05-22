<template>
  <section class="overview-page overview-page--dense">
    <div class="overview-main dense-overview">
      <div class="title-row dense-title-row">
        <div>
          <h1>系统总览</h1>
          <p>高密度调试版：弱化大信息框，优先展示电压/电流曲线、告警列表和开发诊断信息。</p>
        </div>
        <div class="dense-actions">
          <button type="button">抓取快照</button>
          <button type="button">导出诊断包</button>
          <button type="button" class="primary">高密度总览</button>
        </div>
      </div>

      <div class="overview-kpi-strip">
        <article class="overview-verdict-tile">
          <svg class="shield" viewBox="0 0 80 92" aria-hidden="true">
            <defs>
              <linearGradient id="overviewShieldGradient" x1="0" y1="0" x2="0" y2="1">
                <stop offset="0%" stop-color="#22d486" />
                <stop offset="100%" stop-color="#13b876" />
              </linearGradient>
            </defs>
            <path d="M40 4 70 16v28c0 20-12 34-30 43C22 78 10 64 10 44V16L40 4Z" fill="url(#overviewShieldGradient)" />
            <path d="m26 45 9 10 20-24" />
          </svg>
          <div>
            <span>运行结论</span>
            <strong>{{ verdictText }}</strong>
            <b>{{ verdictNote }}</b>
            <small>{{ startupTimerText }}</small>
          </div>
        </article>

        <article v-for="tile in summaryTiles" :key="tile.name" class="overview-kpi-tile">
          <div class="overview-kpi-title">
            <span class="overview-kpi-icon" :style="{ color: tile.color }">
              <AppIcon :name="tile.icon || 'settings'" />
            </span>
            <label>{{ tile.name }}</label>
          </div>
          <b>{{ tile.value }}<span v-if="tile.unit">{{ tile.unit }}</span></b>
          <svg class="overview-kpi-spark" viewBox="0 0 140 42" preserveAspectRatio="none" aria-hidden="true">
            <polyline
              v-if="tile.spark.length"
              :points="sparkPolyline(tile.spark)"
              :style="{ stroke: tile.color }"
            />
            <line v-else x1="8" y1="32" x2="132" y2="32" />
          </svg>
        </article>
      </div>

      <div class="overview-dashboard-grid">
        <div class="overview-left-focus">
          <article class="dense-panel overview-main-trend">
            <div class="dense-panel-head">
              <div>
                <h2>电压 / 电流主曲线</h2>
                <p>主屏优先区域：同一时间轴，上方电压，下方电流，底部时间条用于查看局部波动。</p>
              </div>
              <div class="dense-legend">
                <span><i style="background:#2874ff"></i>系统电压</span>
                <span><i style="background:#7a4dff"></i>电堆电压</span>
                <span><i style="background:#ff8a00"></i>系统电流</span>
                <span><i style="background:#09adbf"></i>电堆电流</span>
              </div>
            </div>
            <div class="overview-main-chart-pair">
              <OverviewDualTrendChart :voltage-chart="voltageChart" :current-chart="currentChart" />
            </div>
          </article>

          <div class="overview-mini-trend-row">
            <article class="dense-panel overview-mini-trend">
              <div>
                <h2>功率 / 压力趋势</h2>
                <p>辅助曲线收纳到底部，不占主视觉高度。</p>
              </div>
              <svg viewBox="0 0 140 42" preserveAspectRatio="none" aria-hidden="true">
                <polyline :points="sparkPolyline(stackPowerSpark)" stroke="#7a4dff" />
                <polyline :points="sparkPolyline(pressureSpark)" stroke="#14b978" />
              </svg>
            </article>
            <article class="dense-panel overview-mini-trend">
              <div>
                <h2>温度 / 风扇趋势</h2>
                <p>保留运行安全相关信息，低频查看。</p>
              </div>
              <svg viewBox="0 0 140 42" preserveAspectRatio="none" aria-hidden="true">
                <polyline :points="sparkPolyline(temperatureSpark)" stroke="#19bd83" />
                <polyline :points="sparkPolyline(fanSpark)" stroke="#5093ff" />
              </svg>
            </article>
          </div>
        </div>

        <aside class="overview-right-focus">
          <article class="dense-panel overview-dev-card">
            <div class="dense-panel-head">
              <div>
                <h2>开发诊断信息</h2>
                <p>直接展示底层代表码、保护来源、触发次数、DCDC 原始码。</p>
              </div>
              <span class="dense-chip">实时</span>
            </div>
            <div class="overview-dev-grid">
              <div v-for="row in diagnosticRows" :key="row[0]">
                <span>{{ row[0] }}</span>
                <strong>{{ row[1] }}</strong>
              </div>
            </div>
          </article>

          <article class="dense-panel overview-alert-panel">
            <div class="dense-panel-head">
              <div>
                <h2>故障 / 告警列表</h2>
                <p>倒序显示，左故障右告警，当前存在故障恢复后清空。</p>
              </div>
              <div class="dense-tabs">
                <span class="active">当前</span>
                <span>历史</span>
              </div>
            </div>
            <div class="overview-alert-columns">
              <div class="overview-alert-column">
                <div class="overview-alert-title"><strong>故障</strong><span>{{ faultAlerts.length }} 项</span></div>
                <div v-if="faultAlerts.length" class="overview-alert-list">
                  <div v-for="item in faultAlerts" :key="item.text + item.time" class="overview-alert-item fault">
                    <b>{{ item.levelText }}</b>
                    <div><strong>{{ item.text }}</strong><small>{{ item.time }}</small></div>
                  </div>
                </div>
                <div v-else class="overview-empty-note">暂无故障记录</div>
              </div>
              <div class="overview-alert-column">
                <div class="overview-alert-title"><strong>告警</strong><span>{{ warningAlerts.length }} 项</span></div>
                <div v-if="warningAlerts.length" class="overview-alert-list">
                  <div v-for="item in warningAlerts" :key="item.text + item.time" :class="['overview-alert-item', item.level]">
                    <b>{{ item.levelText }}</b>
                    <div><strong>{{ item.text }}</strong><small>{{ item.time }}</small></div>
                  </div>
                </div>
                <div v-else class="overview-empty-note">暂无告警记录</div>
              </div>
            </div>
          </article>

          <article class="dense-panel overview-startup-card">
            <div class="dense-panel-head">
              <div>
                <h2>启动链路追踪</h2>
                <p>不占主曲线区域，保留关键条件状态。</p>
              </div>
              <span>当前：{{ startupSummaryHeadline }}</span>
            </div>
            <div class="overview-startup-steps">
              <div v-for="step in startupSteps" :key="step.name" :class="['overview-startup-step', step.status]">
                <span>{{ step.mark }}</span>
                <strong>{{ step.name }}</strong>
                <small>{{ step.time }}</small>
              </div>
            </div>
          </article>
        </aside>
      </div>
    </div>
  </section>
</template>

<script setup lang="ts">
import { computed, defineAsyncComponent } from "vue";
import AppIcon from "./AppIcon.vue";
import type {
  AlertItem,
  MetricCard as MetricCardType,
  PowerFlowNode,
  StartupStep,
  TrendChartData,
} from "../../../api/types";

const OverviewDualTrendChart = defineAsyncComponent(() => import("./OverviewDualTrendChart.vue"));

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

const metricAt = (index: number) =>
  computed(() => props.keyMetrics[index] ?? {
    name: "--",
    value: "--",
    unit: "",
    symbol: "",
    icon: "",
    color: "#9aa9bc",
    spark: [],
  });

const stackVoltageMetric = metricAt(0);
const stackCurrentMetric = metricAt(1);
const stackPowerMetric = metricAt(2);
const fanMetric = metricAt(3);
const temperatureMetric = metricAt(4);
const pressureMetric = metricAt(5);
const busVoltageMetric = metricAt(6);
const busCurrentMetric = metricAt(7);

const summaryTiles = computed(() => [
  stackVoltageMetric.value,
  stackCurrentMetric.value,
  busVoltageMetric.value,
  busCurrentMetric.value,
  temperatureMetric.value,
  pressureMetric.value,
  stackPowerMetric.value,
  {
    name: "DCDC状态",
    value: props.powerFlow[1]?.value ?? "--",
    unit: "",
    icon: "dcdc",
    color: "#9aa9bc",
    spark: [],
  },
]);

const stackPowerSpark = computed(() => stackPowerMetric.value.spark);
const pressureSpark = computed(() => pressureMetric.value.spark);
const temperatureSpark = computed(() => temperatureMetric.value.spark);
const fanSpark = computed(() => fanMetric.value.spark);

const faultAlerts = computed(() => props.alerts.filter((item) => item.level === "fault"));
const warningAlerts = computed(() => props.alerts.filter((item) => item.level !== "fault"));
</script>
