<template>
  <footer class="quick-footer">
    <div class="quick-section">
      <div class="quick-actions">
        <button type="button" class="serial-connect-button" :data-status="serialStatusText" :title="serialDebugTitle" :class="{ connected: serialConnectionState === 'connected' }" @click="$emit('serialConnect')">
          <i class="quick-icon link-icon"><AppIcon name="link" /></i><span>连接</span><small>{{ serialStatusText }}</small>
        </button>
        <button type="button" class="success" :disabled="controlCommandBusy != null" @click="$emit('systemControlCommand', 'poweron')"><i class="quick-icon play-icon"><AppIcon name="play" /></i><span>开机</span><small>启动系统</small></button>
        <button type="button" class="danger" :disabled="controlCommandBusy != null" @click="$emit('systemControlCommand', 'shutdown')"><i class="quick-icon stop-icon"><AppIcon name="stop" /></i><span>关机</span><small>停止系统</small></button>
        <button type="button" :disabled="controlCommandBusy != null" @click="$emit('systemControlCommand', 'reset')"><i class="quick-icon reset-icon"><AppIcon name="reset" /></i><span>复位</span><small>系统复位</small></button>
        <button type="button" class="danger solid" :disabled="controlCommandBusy != null" @click="$emit('systemControlCommand', 'emergencyStop')"><i class="quick-icon estop-icon"><AppIcon name="emergency" /></i><span>急停</span><small>紧急停止</small></button>
      </div>
    </div>
    <div class="target-box">
      <strong>目标输出/输入设置 <small>仅供参考，详细设置请前往【设置】页</small></strong>
      <label class="target-field">
        <span>目标输出电压</span>
        <div class="target-input-wrap">
          <input
            v-model.number="targetVoltage"
            type="number"
            :min="targetVoltageMin"
            :max="targetVoltageMax"
            step="0.1"
            :disabled="targetApplyBusy"
          />
          <em>V</em>
        </div>
      </label>
      <label class="target-field">
        <span>输入电流</span>
        <div class="target-input-wrap">
          <input v-model.number="targetCurrent" type="number" min="0" max="14" step="0.1" :disabled="targetApplyBusy" />
          <em>A</em>
        </div>
      </label>
      <button class="primary-action" type="button" :disabled="targetApplyBusy" @click="$emit('applyTargetSettings')">{{ targetApplyBusy ? '应用中...' : '应用' }}</button>
    </div>
  </footer>
</template>

<script setup lang="ts">
import type { SerialConnectionState } from '../../../api/deviceApi';
import AppIcon from './AppIcon.vue';

type SystemControlAction = 'poweron' | 'shutdown' | 'reset' | 'emergencyStop';

const targetVoltage = defineModel<number>('targetVoltage', { required: true });
const targetCurrent = defineModel<number>('targetCurrent', { required: true });

defineProps<{
  serialStatusText: string;
  serialDebugTitle: string;
  serialConnectionState: SerialConnectionState;
  controlCommandBusy: string | null;
  targetApplyBusy: boolean;
  targetVoltageMin: number;
  targetVoltageMax: number;
}>();

defineEmits<{
  serialConnect: [];
  systemControlCommand: [action: SystemControlAction];
  applyTargetSettings: [];
}>();
</script>
