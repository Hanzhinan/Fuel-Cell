<template>
  <div class="mid-right-top diagnostic-panel">
    <el-card>
      <template #header>
        <div class="card-header">
          <span>诊断信息</span>
        </div>
      </template>

      <div class="panel-content">
        <!-- 状态信息 -->
        <div class="section">
          <h4 class="section-title">状态信息</h4>
          <div class="grid-2">
            <div class="data-item">
              <span class="label">新状态机状态</span>
              <span class="value" :class="getStatusClass(diagData.stateMachineState)">{{
                getStateMachineStateText(diagData.stateMachineState) }}</span>
            </div>
            <div class="data-item">
              <span class="label">上一次状态</span>
              <span class="value">{{ getStateMachineStateText(diagData.stateMachineLastState) }}</span>
            </div>
            <div class="data-item">
              <span class="label">旧系统状态</span>
              <span class="value">{{ getLegacyStatusText(diagData.legacyStatus) }}</span>
            </div>
            <div class="data-item">
              <span class="label">上一次旧状态</span>
              <span class="value">{{ getLegacyStatusText(diagData.legacyLastStatus) }}</span>
            </div>
          </div>
        </div>

        <!-- 错误信息 -->
        <div class="section">
          <h4 class="section-title">错误信息</h4>
          <div class="grid-2">
            <div class="data-item">
              <span class="label">当前错误码</span>
              <span class="value" :class="{ error: diagData.activeBugNumber !== 0 }">{{
                getErrorCodeText(diagData.activeBugNumber)
                }}</span>
            </div>
            <div class="data-item">
              <span class="label">最近错误码</span>
              <span class="value" :class="{ error: diagData.lastBugNumber !== 0 }">{{
                getErrorCodeText(diagData.lastBugNumber)
                }}</span>
            </div>
            <div class="data-item">
              <span class="label">DCDC故障码</span>
              <span class="value" :class="{ error: diagData.dcdcFaultCode !== 0 }">{{
                formatValue(diagData.dcdcFaultCode)
                }}</span>
            </div>
            <div class="data-item">
              <span class="label">事件等级</span>
              <span class="value" :class="getSeverityClass(diagData.severity)">{{ getSeverityText(diagData.severity)
                }}</span>
            </div>
          </div>
        </div>

        <!-- 保护信息 -->
        <div class="section">
          <h4 class="section-title">保护信息</h4>
          <div class="grid-2">
            <div class="data-item">
              <span class="label">保护来源</span>
              <span class="value" :class="{ warning: diagData.protectId !== 0 }">{{ getProtectIdText(diagData.protectId)
                }}</span>
            </div>
            <div class="data-item">
              <span class="label">触发次数</span>
              <span class="value">{{ formatValue(diagData.triggerCount) }}</span>
            </div>
            <div class="data-item full-width">
              <span class="label">最近事件时间戳</span>
              <span class="value">{{ formatTimestamp(diagData.tickHigh, diagData.tickLow) }}</span>
            </div>
          </div>
        </div>

        <!-- 事件快照 -->
        <div class="section">
          <h4 class="section-title">事件快照</h4>
          <div class="grid-3">
            <div class="data-item">
              <span class="label">电堆电压</span>
              <span class="value">{{ formatVoltage(diagData.pileVoltage) }} V</span>
            </div>
            <div class="data-item">
              <span class="label">电堆电流</span>
              <span class="value">{{ formatCurrent(diagData.pileCurrent) }} A</span>
            </div>
            <div class="data-item">
              <span class="label">电堆温度</span>
              <span class="value">{{ formatTemp(diagData.pileTemp) }} ℃</span>
            </div>
            <div class="data-item">
              <span class="label">DCDC电压</span>
              <span class="value">{{ formatVoltage(diagData.dcVoltage) }} V</span>
            </div>
            <div class="data-item">
              <span class="label">DCDC电流</span>
              <span class="value">{{ formatCurrent(diagData.dcCurrent) }} A</span>
            </div>
            <div class="data-item">
              <span class="label">DCDC温度</span>
              <span class="value">{{ formatTemp(diagData.dcTemp) }} ℃</span>
            </div>
            <div class="data-item">
              <span class="label">环境温度</span>
              <span class="value">{{ formatTemp(diagData.envTemp) }} ℃</span>
            </div>
            <div class="data-item">
              <span class="label">进氢压力</span>
              <span class="value">{{ formatPressure(diagData.inH2Pressure) }} kPa</span>
            </div>
            <div class="data-item">
              <span class="label">氢瓶压力</span>
              <span class="value">{{ formatPressure(diagData.bottleH2Pressure) }} kPa</span>
            </div>
          </div>
        </div>

        <!-- 当前跟跑镜像 -->
        <div class="section">
          <h4 class="section-title">当前跟跑镜像</h4>
          <div class="grid-3">
            <div class="data-item">
              <span class="label">风扇占空比</span>
              <span class="value">{{ formatValue(diagData.fanDutyPct) }} %</span>
            </div>
            <div class="data-item">
              <span class="label">进氢阀</span>
              <span class="value" :class="getValveClass(getIntakeValveStatus())">{{ getValveText(getIntakeValveStatus())
                }}</span>
            </div>
            <div class="data-item">
              <span class="label">排氢阀</span>
              <span class="value" :class="getValveClass(getExhaustValveStatus())">{{
                getValveText(getExhaustValveStatus())
                }}</span>
            </div>
            <div class="data-item">
              <span class="label">DCDC使能</span>
              <span class="value" :class="{ enabled: diagData.dcdcEnable === 1 }">{{
                getDcdcEnableText(diagData.dcdcEnable)
                }}</span>
            </div>
            <div class="data-item">
              <span class="label">目标电压</span>
              <span class="value">{{ formatVoltage(diagData.dcdcTargetVoltage) }} V</span>
            </div>
            <div class="data-item">
              <span class="label">目标电流</span>
              <span class="value">{{ formatCurrent(diagData.dcdcTargetCurrent) }} A</span>
            </div>
          </div>
        </div>

        <!-- 版本信息 -->
        <div class="section version-section">
          <h4 class="section-title">版本信息</h4>
          <div class="data-item inline">
            <span class="label">诊断寄存器版本</span>
            <span class="value">v{{ formatValue(diagData.diagVersion) }}</span>
          </div>
        </div>
      </div>
    </el-card>
  </div>
</template>

<script setup lang="ts">
import { inject, computed } from 'vue';
import { formatSystemErrorCode } from '../../protocol/diagnosticMaps';

const serialPort = inject<any>('serialPort');

const diagData = computed(() => serialPort?.diagData?.value || {
  diagVersion: 0,
  currentStatus: 0,
  lastStatus: 0,
  activeBugNumber: 0,
  lastBugNumber: 0,
  dcdcFaultCode: 0,
  severity: 0,
  protectId: 0,
  triggerCount: 0,
  tickHigh: 0,
  tickLow: 0,
  pileVoltage: 0,
  pileCurrent: 0,
  dcVoltage: 0,
  dcCurrent: 0,
  pileTemp: 0,
  dcTemp: 0,
  envTemp: 0,
  inH2Pressure: 0,
  bottleH2Pressure: 0,
  fanDutyPct: 0,
  valveStatusBits: 0,
  stateMachineState: 0,
  stateMachineLastState: 0,
  legacyStatus: 0,
  legacyLastStatus: 0,
  dcdcEnable: 0,
  dcdcTargetVoltage: 0,
  dcdcTargetCurrent: 0,
});

const port = computed(() => serialPort?.port?.value || null);

const isConnected = computed(() => port.value !== null);

const getErrorCodeText = (code: number): string => {
  if (!isConnected.value) return '--';
  return formatSystemErrorCode(code);
};

const stateMachineStateMap = inject<Record<number, string>>('stateMachineStateMap', {});
const legacySystemStatusMap = inject<Record<number, string>>('legacySystemStatusMap', {});
const protectIdMap = inject<Record<number, string>>('protectIdMap', {});
const severityMap = inject<Record<number, string>>('severityMap', {});
const dcdcEnableMap = inject<Record<number, string>>('dcdcEnableMap', {});

const getStateMachineStateText = (state: number): string => {
  return stateMachineStateMap[state] || `未知(${state})`;
};

const getLegacyStatusText = (status: number): string => {
  return legacySystemStatusMap[status] || `未知(${status})`;
};

const getProtectIdText = (id: number): string => {
  return protectIdMap[id] || `未知(${id})`;
};

const getSeverityText = (severity: number): string => {
  return severityMap[severity] || `未知(${severity})`;
};

const getDcdcEnableText = (enable: number): string => {
  return dcdcEnableMap[enable] || `未知(${enable})`;
};

const getIntakeValveStatus = (): number => {
  return (diagData.value.valveStatusBits >> 0) & 0x01;
};

const getExhaustValveStatus = (): number => {
  return (diagData.value.valveStatusBits >> 1) & 0x01;
};

const getValveText = (status: number): string => {
  return status === 1 ? '开' : '关';
};

const formatValue = (value: number): string => {
  if (!isConnected.value) return '--';
  return value.toString();
};

const formatVoltage = (value: number): string => {
  if (!isConnected.value) return '--';
  return (value / 10).toFixed(1);
};

const formatCurrent = (value: number): string => {
  if (!isConnected.value) return '--';
  return (value / 10).toFixed(1);
};

const formatTemp = (value: number): string => {
  if (!isConnected.value) return '--';
  return value.toString();
};

const formatPressure = (value: number): string => {
  if (!isConnected.value) return '--';
  return (value / 10).toFixed(1);
};

const formatTimestamp = (high: number, low: number): string => {
  if (!isConnected.value) return '--';
  const tickMs = (high * 65536) + low;
  const seconds = Math.floor(tickMs / 1000);
  const minutes = Math.floor(seconds / 60);
  const hours = Math.floor(minutes / 60);
  const remainingMinutes = minutes % 60;
  const remainingSeconds = seconds % 60;
  return `${hours.toString().padStart(2, '0')}:${remainingMinutes.toString().padStart(2, '0')}:${remainingSeconds.toString().padStart(2, '0')}`;
};

const getStatusClass = (state: number): string => {
  const stateClassMap: Record<number, string> = {
    0: 'status-self-test',
    1: 'status-standby',
    2: 'status-starting',
    3: 'status-running',
    4: 'status-alarm',
    5: 'status-stopping',
    6: 'status-fault',
    7: 'status-test',
  };
  return stateClassMap[state] || '';
};

const getSeverityClass = (severity: number): string => {
  if (severity === 1) return 'warning';
  if (severity === 2) return 'error';
  return '';
};

const getValveClass = (status: number): string => {
  return status === 1 ? 'enabled' : 'disabled';
};
</script>

<style lang="scss" scoped>
.diagnostic-panel {
  grid-area: mid-right-top;
  height: 100%;
  width: 100%;
  margin: 0;
  padding: 0;
  box-sizing: border-box;
  overflow: hidden;
}

.diagnostic-panel .el-card {
  height: 100%;
  width: 100%;
  margin: 0;
  padding: 0;
  display: flex;
  flex-direction: column;
  border-radius: 0;
}

.card-header {
  display: flex;
  justify-content: center;
  align-items: center;
  width: 100%;
  padding: 12px 20px;
  box-sizing: border-box;

  span {
    font-size: 18px;
    font-weight: 600;
    color: #303133;
  }
}

.panel-content {
  flex: 1;
  overflow-y: auto;
  padding: 12px;
}

.section {
  margin-bottom: 15px;
  padding: 12px;
  background: #f8f9fa;
  border-radius: 6px;
  border: 1px solid #e9ecef;

  &.version-section {
    margin-bottom: 0;
  }
}

.section-title {
  margin: 0 0 12px 0;
  font-size: 15px;
  font-weight: 600;
  color: #6c757d;
  text-transform: uppercase;
  letter-spacing: 0.5px;
}

.grid-2 {
  display: grid;
  grid-template-columns: repeat(2, 1fr);
  gap: 10px;
}

.grid-3 {
  display: grid;
  grid-template-columns: repeat(3, 1fr);
  gap: 10px;
}

.data-item {
  display: flex;
  flex-direction: column;
  padding: 12px 15px;
  background: #fff;
  border-radius: 4px;
  border: 1px solid #e9ecef;

  &.full-width {
    grid-column: span 2;
  }

  &.inline {
    flex-direction: row;
    align-items: center;
    gap: 15px;
  }

  .label {
    font-size: 14px;
    color: #6c757d;
    margin-bottom: 6px;
  }

  .value {
    font-size: 18px;
    font-weight: 600;
    color: #212529;

    &.error {
      color: #dc3545;
    }

    &.warning {
      color: #ffa502;
    }

    &.enabled {
      color: #28a745;
    }

    &.disabled {
      color: #6c757d;
    }

    &.status-running {
      color: #28a745;
    }

    &.status-alarm {
      color: #f59e0b;
    }

    &.status-fault {
      color: #dc3545;
    }

    &.status-standby {
      color: #3b82f6;
    }
  }
}

:deep(.el-card__header) {
  padding: 0;
  height: 50px;
  display: flex;
  align-items: center;
}

::-webkit-scrollbar {
  width: 4px;
}

::-webkit-scrollbar-track {
  background: #f1f1f1;
}

::-webkit-scrollbar-thumb {
  background: #c1c1c1;
  border-radius: 2px;
}

::-webkit-scrollbar-thumb:hover {
  background: #a8a8a8;
}
</style>
