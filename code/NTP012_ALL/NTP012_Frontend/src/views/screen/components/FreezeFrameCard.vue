<template>
  <article class="panel-card freeze-panel">
    <div class="panel-head freeze-panel-head">
      <div class="head-with-icon"><span class="head-icon red"><el-icon><WarningFilled /></el-icon></span><h2>故障冻结帧</h2></div>
    </div>
    <div class="freeze-card">
      <div class="freeze-head">
        <span class="head-icon red"><el-icon><WarningFilled /></el-icon></span>
        <div><strong>{{ faultCodeText }}</strong><b>{{ faultTitle }}</b></div>
        <div class="freeze-meta"><span>时间</span><em>{{ faultTimeText }}</em><small>{{ snapshot ? '基于当前快照' : '暂无冻结帧数据' }}</small></div>
      </div>
      <div class="freeze-grid">
        <span v-for="row in rows" :key="row[0]">{{ row[0] }}<em>{{ row[1] }}</em></span>
      </div>
      <button class="freeze-action" type="button" :disabled="!snapshot || snapshot.currentFaultCode === 0">查看冻结片段</button>
    </div>
  </article>
</template>

<script setup lang="ts">
import { computed } from 'vue';
import { ElIcon } from 'element-plus/es/components/icon/index.mjs';
import { WarningFilled } from '@element-plus/icons-vue';
import type { ModbusRealtimeSnapshot } from '../../../api/deviceApi';

const props = defineProps<{
  snapshot: ModbusRealtimeSnapshot | null;
  currentFaultText: string;
  formatTimeLabel: (receivedAt: number) => string;
}>();

const faultCodeText = computed(() =>
  props.snapshot ? `0x${props.snapshot.currentFaultCode.toString(16).toUpperCase().padStart(4, '0')}` : '---',
);
const faultTitle = computed(() => (props.snapshot?.currentFaultCode ? props.currentFaultText : '等待冻结帧'));
const faultTimeText = computed(() => (props.snapshot ? props.formatTimeLabel(props.snapshot.receivedAt) : '--'));
const rows = computed(() => [
  ['故障时电压', props.snapshot ? props.snapshot.snapshotStackVoltage.toFixed(1) + ' V' : '--'],
  ['DCDC输出', props.snapshot ? props.snapshot.snapshotDcVoltage.toFixed(1) + ' V' : '--'],
  ['电堆温度', props.snapshot ? props.snapshot.snapshotStackTemperature.toFixed(1) + ' °C' : '--'],
  ['保护来源', props.snapshot?.protectSourceText ?? '--'],
]);
</script>
