<template>
  <footer class="quick-footer">
    <div class="quick-section">
      <strong>快捷操作</strong>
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
      <strong>目标设置 <small>仅供参考，详细设置请前往【设置】页</small></strong>
      <span>目标电压 <b>{{ targetVoltage.toFixed(1) }} V</b></span>
      <span>目标电流 <b>{{ targetCurrent.toFixed(1) }} A</b></span>
      <button class="primary-action" type="button" :disabled="targetApplyBusy" @click="$emit('applyTargetSettings')">{{ targetApplyBusy ? '应用中...' : '应用' }}</button>
    </div>
  </footer>
</template>

<script setup lang="ts">
import type { SerialConnectionState } from '../../../api/deviceApi';
import AppIcon from './AppIcon.vue';

type SystemControlAction = 'poweron' | 'shutdown' | 'reset' | 'emergencyStop';

defineProps<{
  serialStatusText: string;
  serialDebugTitle: string;
  serialConnectionState: SerialConnectionState;
  controlCommandBusy: string | null;
  targetApplyBusy: boolean;
  targetVoltage: number;
  targetCurrent: number;
}>();

defineEmits<{
  serialConnect: [];
  systemControlCommand: [action: SystemControlAction];
  applyTargetSettings: [];
}>();
</script>
