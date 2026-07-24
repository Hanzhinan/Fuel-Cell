<template>
  <section class="logs-page">
    <div class="page-head">
      <div>
        <h1>运行日志</h1><p>周期快照 / 事件链 / 故障冻结帧 / 历史曲线</p>
        <small>日志策略：启动阶段1s快照 · 稳态5s快照 · 故障自动冻结前10s/后30s</small>
      </div>
      <div class="tool-row">
        <button class="log-tool time-range" type="button" :disabled="!hasImportedCsv" :title="hasImportedCsv ? '切回当前运行记录' : '当前显示本次运行记录'" @click="emit('clearImportedCsv')"><el-icon><Calendar /></el-icon><span>{{ hasImportedCsv ? '查看当前运行' : '当前运行' }}</span></button>
        <button class="log-tool" type="button" :disabled="!canClearCsv" title="清空当前运行 CSV 记录" @click="emit('clearRuntimeCsv')"><el-icon><Delete /></el-icon><span>清理CSV</span></button>
        <button class="log-tool" type="button" :class="{ active: autoExportCsvOnStop }" title="开机运行结束或故障停机后自动导出当前 CSV" @click="emit('toggleAutoExportCsvOnStop')"><el-icon><Download /></el-icon><span>{{ autoExportCsvOnStop ? '停机导出开' : '停机导出' }}</span></button>
        <button class="log-tool" type="button" :disabled="!hydrogenPersistenceSupported" :title="hydrogenPersistenceStatusText" @click="emit('selectHydrogenRuntimeDirectory')"><el-icon><FolderOpened /></el-icon><span>{{ hydrogenPersistenceEnabled ? '耗氢目录已选' : '耗氢目录' }}</span></button>
        <button class="log-tool" type="button" :disabled="!canExportCsv" title="保存当前运行记录为 CSV" @click="emit('exportCsv')"><el-icon><Download /></el-icon><span>导出CSV</span></button>
        <button class="log-tool" type="button" disabled title="功能待接入"><el-icon><Upload /></el-icon><span>导出诊断包</span></button>
        <button class="log-tool" type="button" title="导入历史 CSV 并回放" @click="openCsvPicker"><el-icon><FolderOpened /></el-icon><span>载入CSV</span></button>
        <input ref="csvInputRef" class="visually-hidden-file" type="file" accept=".csv,text/csv" @change="handleCsvPicked" />
      </div>
    </div>
    <div class="hydrogen-test-card">
      <div>
        <strong>氢气效率测试记录</strong>
        <span>{{ hydrogenSummaryText }}</span>
      </div>
      <label>氢气量(g)<input v-model="hydrogenBottleMassG" type="number" min="0" step="1" /></label>
      <label>测试前瓶重(g)<input v-model="hydrogenBottleWeightBeforeG" type="number" min="0" step="0.1" placeholder="可空" /></label>
      <label>测试后瓶重(g)<input v-model="hydrogenBottleWeightAfterG" type="number" min="0" step="0.1" placeholder="可空" /></label>
      <label>负载模式<input v-model="hydrogenLoadMode" type="text" placeholder="CV/CC/CR/CP" /></label>
      <label>电阻(Ω)<input v-model="hydrogenLoadResistanceOhm" type="number" min="0" step="0.01" placeholder="可空" /></label>
      <label>电流(A)<input v-model="hydrogenLoadCurrentA" type="number" min="0" step="0.01" placeholder="可空" /></label>
      <label>功率(W)<input v-model="hydrogenLoadPowerW" type="number" min="0" step="0.1" placeholder="可空" /></label>
      <button class="hydrogen-clear-button" type="button" :disabled="!canClearHydrogenRuntimeSummaries" title="默认当前瓶已用完，开始新一瓶记录；不删除本地已保存文件" @click="emit('clearHydrogenRuntimeSummaries')"><el-icon><CirclePlus /></el-icon><span>新一瓶</span></button>
    </div>
    <div class="logs-main-grid">
      <div class="logs-primary">
        <div class="log-stats">
          <article v-for="item in logStats" :key="item.label" class="summary-card">
            <span class="stat-icon" :class="item.tone"><el-icon><component :is="item.icon" /></el-icon></span>
            <span>{{ item.label }}</span><strong>{{ item.value }}</strong><p>{{ item.note }}</p>
          </article>
          <article class="panel-card log-filter-card"><div class="log-tabs"><button v-for="item in logFilters" :key="item.key" type="button" :class="{ active: activeLogFilter === item.key }" @click="activeLogFilter = item.key">{{ item.label }}</button></div></article>
        </div>
        <HistoryTrendChart :data="historyTrend" />
        <div class="log-bottom">
          <FreezeFrameCard :snapshot="realtimeSnapshot" :current-fault-text="currentFaultText" :format-time-label="formatTimeLabel" />
          <RecordPolicyCard :log-start="logStart" :log-stable="logStable" :freeze-window="freezeWindow" />
        </div>
      </div>
      <EventTimelineCard v-model:keyword="timelineSearchQuery" :rows="filteredTimeline" />
    </div>
    <article class="panel-card snapshot-detail-card">
      <div class="panel-head"><h2>快照明细</h2></div>
      <div class="snapshot-table-scroll"><DataTable :rows="snapshotRows" /></div>
    </article>
  </section>
</template>

<script setup lang="ts">
import { ElIcon } from 'element-plus/es/components/icon/index.mjs';
import 'element-plus/theme-chalk/base.css';
import 'element-plus/theme-chalk/el-icon.css';
import { Calendar, CirclePlus, Delete, Download, FolderOpened, Upload } from '@element-plus/icons-vue';
import { defineAsyncComponent, ref, type Component } from 'vue';
import type { ModbusRealtimeSnapshot } from '../../../api/deviceApi';
import type { HistoryTrendData, LogFilterKey, TableRow, TimelineItem } from '../../../api/types';
import DataTable from './DataTable.vue';
import EventTimelineCard from './EventTimelineCard.vue';
import FreezeFrameCard from './FreezeFrameCard.vue';
import RecordPolicyCard from './RecordPolicyCard.vue';

const HistoryTrendChart = defineAsyncComponent(
  () => import('../../../components/HistoryTrendChart.vue'),
);

const activeLogFilter = defineModel<LogFilterKey>('activeLogFilter', { required: true });
const timelineSearchQuery = defineModel<string>('timelineSearchQuery', { required: true });
const hydrogenBottleMassG = defineModel<string>('hydrogenBottleMassG', { required: true });
const hydrogenBottleWeightBeforeG = defineModel<string>('hydrogenBottleWeightBeforeG', { required: true });
const hydrogenBottleWeightAfterG = defineModel<string>('hydrogenBottleWeightAfterG', { required: true });
const hydrogenLoadMode = defineModel<string>('hydrogenLoadMode', { required: true });
const hydrogenLoadResistanceOhm = defineModel<string>('hydrogenLoadResistanceOhm', { required: true });
const hydrogenLoadCurrentA = defineModel<string>('hydrogenLoadCurrentA', { required: true });
const hydrogenLoadPowerW = defineModel<string>('hydrogenLoadPowerW', { required: true });

defineProps<{
  logStats: Array<{ label: string; value: string; note: string; tone: string; icon: Component }>;
  logFilters: Array<{ key: LogFilterKey; label: string }>;
  filteredTimeline: TimelineItem[];
  snapshotRows: TableRow[];
  historyTrend: HistoryTrendData;
  canClearCsv: boolean;
  canExportCsv: boolean;
  hasImportedCsv: boolean;
  autoExportCsvOnStop: boolean;
  hydrogenPersistenceSupported: boolean;
  hydrogenPersistenceEnabled: boolean;
  hydrogenPersistenceStatusText: string;
  hydrogenSummaryText: string;
  canClearHydrogenRuntimeSummaries: boolean;
  realtimeSnapshot: ModbusRealtimeSnapshot | null;
  currentFaultText: string;
  formatTimeLabel: (receivedAt: number) => string;
  logStart: number;
  logStable: number;
  freezeWindow: string;
}>();

const emit = defineEmits<{
  exportCsv: [];
  importCsv: [file: File];
  clearImportedCsv: [];
  clearRuntimeCsv: [];
  toggleAutoExportCsvOnStop: [];
  clearHydrogenRuntimeSummaries: [];
  selectHydrogenRuntimeDirectory: [];
}>();

const csvInputRef = ref<HTMLInputElement | null>(null);

const openCsvPicker = (): void => {
  csvInputRef.value?.click();
};

const handleCsvPicked = (event: Event): void => {
  const input = event.target as HTMLInputElement;
  const file = input.files?.[0] ?? null;
  if (file) {
    emit('importCsv', file);
  }
  input.value = '';
};
</script>

<style scoped>
.visually-hidden-file {
  display: none;
}
</style>
