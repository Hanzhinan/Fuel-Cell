<template>
  <article class="panel-card endurance-card">
    <div class="endurance-head">
      <h2>持续输出观察</h2>
      <p>当前恒压工况，观察功率、温升和热衰减</p>
    </div>
    <div class="endurance-body">
      <section class="endurance-chart-panel">
        <div class="endurance-chart-head">
          <div>
            <h3>功率 / 温度趋势</h3>
            <p>最近 60s，观察功率是否随温升开始回落</p>
          </div>
          <div class="endurance-legend">
            <button type="button" :class="{ 'is-paused': isPaused }" @click="togglePause">
              {{ isPaused ? "恢复" : "暂停" }}
            </button>
            <span><i class="power"></i>输出功率</span>
            <span><i class="temperature"></i>电堆温度</span>
            <span><i class="decay"></i>热衰减标记</span>
          </div>
        </div>
        <div ref="chartEl" class="endurance-chart"></div>
      </section>
      <aside class="endurance-judge">
        <h3>当前判断</h3>
        <strong :class="['judge-pill', data.judgementTone]">{{ data.judgementText }}</strong>
        <p>{{ data.judgementNote }}</p>
      </aside>
    </div>
    <section class="endurance-event-strip">
      <div class="event-strip-head">
        <h3>关键事件迷你时间线</h3>
        <p>状态跳变、保护/故障出现或恢复，按时间倒序更新</p>
        <span>{{ events.length }} 条事件</span>
      </div>
      <div v-if="events.length" class="event-strip-rail">
        <span
          v-for="item in events"
          :key="`${item.time}-${item.type}-${item.text}`"
          :class="['event-strip-item', item.tone]"
        >
          <i></i>
          <b>{{ item.time }}</b>
          <strong>{{ item.type }}</strong>
          <em>{{ item.text }}</em>
        </span>
      </div>
      <div v-else class="event-strip-empty">等待关键事件</div>
    </section>
    <div class="endurance-footer">
      <div class="endurance-metric">
        <span>恒压目标</span>
        <strong class="blue">{{ data.targetVoltageText }}</strong>
      </div>
      <div class="endurance-metric">
        <span>输入电流上限</span>
        <strong class="purple">{{ data.targetCurrentText }}</strong>
      </div>
      <div class="endurance-metric">
        <span>当前功率</span>
        <strong class="orange">{{ data.currentPowerText }}</strong>
      </div>
      <div class="endurance-metric">
        <span>温升速度</span>
        <strong class="red">{{ data.temperatureRiseText }}</strong>
      </div>
      <div class="endurance-metric">
        <span>热余量</span>
        <strong class="green">{{ data.thermalMarginText }}</strong>
      </div>
      <div class="endurance-bars">
        <div>
          <span>功率稳定性</span>
          <b><i :style="{ width: `${data.powerStability}%` }" class="power"></i></b>
          <em>{{ data.powerStability }}%</em>
        </div>
        <div>
          <span>热安全余量</span>
          <b><i :style="{ width: `${data.heatSafety}%` }" class="heat"></i></b>
          <em>{{ data.heatSafety }}%</em>
        </div>
      </div>
    </div>
  </article>
</template>

<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, ref, watch } from "vue";
import { LineChart } from "echarts/charts";
import {
  GridComponent,
  MarkLineComponent,
  TooltipComponent,
} from "echarts/components";
import { init, use, type ECharts, type EChartsCoreOption } from "echarts/core";
import { CanvasRenderer } from "echarts/renderers";
import type { EnduranceObservationData, TimelineItem } from "../../../api/types";

use([CanvasRenderer, GridComponent, LineChart, MarkLineComponent, TooltipComponent]);

const props = defineProps<{ data: EnduranceObservationData; events: TimelineItem[] }>();

const chartEl = ref<HTMLDivElement | null>(null);
const isPaused = ref(false);
let chart: ECharts | null = null;
let renderFrame: number | null = null;

const hasData = computed(
  () => props.data.categories.length > 0 && props.data.powerSeries.length > 0,
);

const buildFallbackCategories = (): string[] => ["--", "--", "--", "--"];

const renderChart = (): void => {
  if (!chartEl.value) return;
  if (!chart) {
    chart = init(chartEl.value);
  }

  const categories = hasData.value ? props.data.categories : buildFallbackCategories();
  const powerData = hasData.value ? props.data.powerSeries : [];
  const temperatureData = hasData.value ? props.data.temperatureSeries : [];
  const decayIndex = props.data.decayIndex;
  const markLine =
    decayIndex >= 0 && decayIndex < categories.length
      ? {
          symbol: "none",
          data: [
            {
              xAxis: categories[decayIndex],
              label: {
                show: true,
                formatter: "功率回落",
                color: "#64748b",
                backgroundColor: "#f1f5f9",
                borderRadius: 6,
                padding: [3, 7],
              },
              lineStyle: { color: "#94a3b8", width: 2 },
            },
          ],
        }
      : undefined;

  const option: EChartsCoreOption = {
    animation: false,
    color: ["#f97316", "#ef4444"],
    tooltip: {
      trigger: "axis",
      backgroundColor: "rgba(255,255,255,0.96)",
      borderColor: "#dbe5f5",
      textStyle: { color: "#24324b" },
    },
    grid: { left: 46, right: 46, top: 18, bottom: 28 },
    xAxis: {
      type: "category",
      boundaryGap: false,
      data: categories,
      axisLine: { lineStyle: { color: "#d8e0ee" } },
      axisTick: { show: false },
      axisLabel: {
        color: "#8a96ac",
        fontSize: 10,
        interval: Math.max(0, Math.ceil(categories.length / 4) - 1),
      },
    },
    yAxis: [
      {
        type: "value",
        name: "W",
        min: 0,
        splitLine: { lineStyle: { color: "#edf2fa" } },
        axisLabel: { color: "#8a96ac", fontSize: 10 },
        nameTextStyle: { color: "#8a96ac" },
      },
      {
        type: "value",
        name: "°C",
        min: 0,
        splitLine: { show: false },
        axisLabel: { color: "#8a96ac", fontSize: 10 },
        nameTextStyle: { color: "#8a96ac" },
      },
    ],
    series: [
      {
        name: "输出功率",
        type: "line",
        smooth: true,
        showSymbol: false,
        symbol: "none",
        lineStyle: { width: 2.5, cap: "round", join: "round" },
        data: powerData,
        markLine,
      },
      {
        name: "电堆温度",
        type: "line",
        yAxisIndex: 1,
        smooth: true,
        showSymbol: false,
        symbol: "none",
        lineStyle: { width: 2.5, cap: "round", join: "round" },
        data: temperatureData,
      },
    ],
  };

  chart.setOption(option, false, true);
};

const togglePause = (): void => {
  isPaused.value = !isPaused.value;
  if (isPaused.value && renderFrame != null) {
    window.cancelAnimationFrame(renderFrame);
    renderFrame = null;
    return;
  }
  if (!isPaused.value) {
    scheduleRender();
  }
};

const scheduleRender = (): void => {
  if (isPaused.value) return;
  if (renderFrame != null) return;
  renderFrame = window.requestAnimationFrame(() => {
    renderFrame = null;
    renderChart();
  });
};

const resizeChart = (): void => {
  chart?.resize();
};

onMounted(() => {
  renderChart();
  window.addEventListener("resize", resizeChart);
});

watch(() => props.data, scheduleRender, { deep: true });

onBeforeUnmount(() => {
  window.removeEventListener("resize", resizeChart);
  if (renderFrame != null) {
    window.cancelAnimationFrame(renderFrame);
  }
  chart?.dispose();
});
</script>

<style scoped>
.endurance-card {
  min-width: 0;
  overflow: hidden;
  display: grid;
  grid-template-rows: auto minmax(0, 1fr) auto auto;
  gap: 10px;
  padding: 14px 16px;
}

.endurance-head {
  display: flex;
  align-items: baseline;
  gap: 16px;
}

.endurance-head h2,
.endurance-chart-head h3,
.endurance-judge h3 {
  margin: 0;
  color: #17233f;
  font-weight: 900;
}

.endurance-head h2 {
  font-size: 17px;
}

.endurance-head p,
.endurance-chart-head p,
.endurance-judge p {
  margin: 0;
  color: #718099;
}

.endurance-head p {
  font-size: 12px;
}

.endurance-body {
  min-width: 0;
  min-height: 0;
  display: grid;
  grid-template-columns: minmax(0, 1fr) minmax(240px, 320px);
  gap: 12px;
}

.endurance-chart-panel,
.endurance-judge,
.endurance-metric {
  border: 1px solid #e4ebf7;
  border-radius: 13px;
  background: #fff;
}

.endurance-chart-panel {
  min-width: 0;
  min-height: 0;
  display: grid;
  grid-template-rows: auto minmax(0, 1fr);
  padding: 12px 14px 6px;
}

.endurance-chart-head {
  min-width: 0;
  display: flex;
  justify-content: space-between;
  gap: 14px;
}

.endurance-chart-head h3,
.endurance-judge h3 {
  font-size: 15px;
}

.endurance-chart-head p {
  margin-top: 4px;
  font-size: 12px;
}

.endurance-legend {
  display: flex;
  align-items: center;
  gap: 14px;
  color: #536079;
  font-size: 12px;
  white-space: nowrap;
}

.endurance-legend span {
  display: inline-flex;
  align-items: center;
  gap: 6px;
}

.endurance-legend button {
  padding: 4px 8px;
  border: 1px solid #dce5f2;
  border-radius: 8px;
  background: #fff;
  color: #526079;
  font: inherit;
  font-weight: 800;
  cursor: pointer;
}

.endurance-legend button.is-paused {
  color: #d97706;
  border-color: #fde7bd;
  background: #fff7ed;
}

.endurance-legend i {
  width: 14px;
  height: 3px;
  border-radius: 999px;
}

.endurance-legend .power {
  background: #f97316;
}

.endurance-legend .temperature {
  background: #ef4444;
}

.endurance-legend .decay {
  background: #94a3b8;
}

.endurance-chart {
  min-height: 220px;
  height: 100%;
}

.endurance-judge {
  min-width: 0;
  display: grid;
  align-content: start;
  gap: 14px;
  padding: 18px 20px;
  background: #f8fbff;
}

.judge-pill {
  width: fit-content;
  padding: 7px 18px;
  border-radius: 999px;
  font-size: 14px;
}

.judge-pill.wait {
  color: #ea580c;
  background: #fff7ed;
}

.judge-pill.ok {
  color: #059669;
  background: #ecfdf5;
}

.judge-pill.warn {
  color: #d97706;
  background: #fff7ed;
}

.judge-pill.bad {
  color: #dc2626;
  background: #fef2f2;
}

.endurance-judge p {
  font-size: 13px;
  line-height: 1.7;
}

.endurance-event-strip {
  min-width: 0;
  overflow: hidden;
  display: grid;
  grid-template-rows: auto minmax(0, 1fr);
  gap: 8px;
  padding: 10px 12px 12px;
  border: 1px solid #e4ebf7;
  border-radius: 13px;
  background: #fff;
}

.event-strip-head {
  min-width: 0;
  display: grid;
  grid-template-columns: auto minmax(0, 1fr) auto;
  align-items: baseline;
  gap: 10px;
}

.event-strip-head h3 {
  margin: 0;
  color: #17233f;
  font-size: 15px;
  font-weight: 900;
}

.event-strip-head p {
  min-width: 0;
  margin: 0;
  overflow: hidden;
  color: #718099;
  font-size: 12px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.event-strip-head span {
  padding: 4px 10px;
  border: 1px solid #dbe7f5;
  border-radius: 999px;
  background: #f8fbff;
  color: #64748b;
  font-size: 12px;
  font-weight: 800;
  white-space: nowrap;
}

.event-strip-rail {
  position: relative;
  min-width: 0;
  display: grid;
  grid-template-columns: repeat(5, minmax(0, 1fr));
  gap: 12px;
  padding: 12px 4px 2px;
}

.event-strip-rail::before {
  content: "";
  position: absolute;
  left: 10px;
  right: 10px;
  top: 18px;
  height: 2px;
  background: #d5dfed;
}

.event-strip-item {
  position: relative;
  min-width: 0;
  display: grid;
  grid-template-columns: 56px minmax(0, 1fr);
  grid-template-rows: 24px 20px;
  column-gap: 8px;
  align-items: center;
  color: #17233f;
}

.event-strip-item i {
  position: absolute;
  top: 2px;
  left: 2px;
  width: 9px;
  height: 9px;
  border: 3px solid #fff;
  border-radius: 50%;
  background: #2474ff;
  box-shadow: 0 0 0 1px #dbe7f5;
}

.event-strip-item b {
  grid-column: 1;
  align-self: end;
  width: fit-content;
  max-width: 54px;
  margin-top: 2px;
  padding: 4px 8px;
  overflow: hidden;
  border-radius: 999px;
  background: #eef5ff;
  color: #2474ff;
  font-size: 12px;
  font-weight: 800;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.event-strip-item strong,
.event-strip-item em {
  min-width: 0;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.event-strip-item strong {
  grid-column: 2;
  align-self: end;
  font-size: 13px;
  font-style: normal;
  font-weight: 900;
}

.event-strip-item em {
  grid-column: 2;
  color: #718099;
  font-size: 12px;
  font-style: normal;
}

.event-strip-item.ok i {
  background: #10b981;
}

.event-strip-item.ok b {
  background: #ecfdf5;
  color: #059669;
}

.event-strip-item.warn i {
  background: #f97316;
}

.event-strip-item.warn b {
  background: #fff7ed;
  color: #ea580c;
}

.event-strip-item.bad i {
  background: #ef4444;
}

.event-strip-item.bad b,
.event-strip-item.bad em {
  color: #ef4444;
}

.event-strip-item.bad b {
  background: #fff1f0;
}

.event-strip-empty {
  display: grid;
  min-height: 58px;
  place-items: center;
  color: #94a3b8;
  font-size: 13px;
  font-weight: 800;
}

.endurance-footer {
  min-width: 0;
  display: grid;
  grid-template-columns:
    repeat(5, minmax(112px, 1fr))
    minmax(220px, 1.4fr);
  gap: 10px;
  align-items: stretch;
}

.endurance-metric {
  min-width: 0;
  padding: 10px 12px;
  background: #f8fbff;
}

.endurance-metric span {
  display: block;
  color: #718099;
  font-size: 12px;
  font-weight: 800;
}

.endurance-metric strong {
  display: block;
  margin-top: 7px;
  font-size: 20px;
  line-height: 1;
}

.endurance-metric .blue {
  color: #1f6dff;
}

.endurance-metric .purple {
  color: #7c3aed;
}

.endurance-metric .orange {
  color: #f97316;
}

.endurance-metric .red {
  color: #ef4444;
}

.endurance-metric .green {
  color: #10b981;
}

.endurance-bars {
  display: grid;
  align-content: center;
  gap: 14px;
  min-width: 0;
  padding: 6px 0 6px 8px;
}

.endurance-bars div {
  min-width: 0;
  display: grid;
  grid-template-columns: 90px minmax(0, 1fr) 42px;
  align-items: center;
  gap: 10px;
  color: #64748b;
  font-size: 12px;
}

.endurance-bars b {
  height: 12px;
  border-radius: 999px;
  background: #e9eff7;
  overflow: hidden;
}

.endurance-bars i {
  display: block;
  height: 100%;
  border-radius: inherit;
}

.endurance-bars .power {
  background: #f97316;
}

.endurance-bars .heat {
  background: #10b981;
}

.endurance-bars em {
  color: #33415f;
  font-style: normal;
  font-weight: 800;
}

@media (max-width: 1400px) {
  .endurance-body {
    grid-template-columns: minmax(0, 1fr);
  }

  .endurance-footer {
    grid-template-columns: repeat(3, minmax(0, 1fr));
  }

  .endurance-bars {
    grid-column: 1 / -1;
  }
}
</style>
