<template>
  <section class="settings-page">
    <div class="page-head">
      <div><h1>系统设置</h1><p>通信方式 / 目标参数 / 保护阈值 / 日志策略 / 云端接入</p></div>
      <div class="tool-row">
        <button type="button" disabled title="功能待接入">读取设备配置</button><button class="primary" type="button" disabled title="功能待接入">保存到设备</button><button type="button" @click="$emit('restoreSettingsDefaults')">恢复默认</button><button type="button" disabled title="功能待接入">导出配置</button><span class="warn-pill">未保存更改 0</span>
      </div>
    </div>
    <div class="settings-stats"><article v-for="item in settingStats" :key="item.label" class="summary-card"><span>{{ item.label }}</span><strong>{{ item.value }}</strong><p>{{ item.note }}</p></article></div>
    <div class="settings-layout">
      <article class="panel-card comm-settings">
        <div class="panel-head"><h2>通信设置</h2><div class="segmented"><button class="active">本地串口</button><button>云端/4G</button><button>Mock仿真</button></div></div>
        <div class="form-grid three">
          <label>协议<el-select v-model="protocol" size="large"><el-option label="Modbus RTU" value="modbus" /></el-select></label>
          <label>串口链路<el-select v-model="serialLink" size="large"><el-option label="串口转485" value="485" /></el-select></label>
          <label><span class="field-label">波特率</span><div class="field-control field-control--solo"><el-select v-model="baudRate" size="large"><el-option label="9600" value="9600" /></el-select></div></label>
          <label><span class="field-label">数据位</span><div class="field-control field-control--solo"><el-select v-model="dataBits" size="large"><el-option label="8" value="8" /></el-select></div></label>
          <label><span class="field-label">停止位</span><div class="field-control field-control--solo"><el-select v-model="stopBits" size="large"><el-option label="1" value="1" /></el-select></div></label>
          <label><span class="field-label">轮询周期</span><div class="field-control"><el-input-number v-model="pollInterval" :min="0.2" :max="5" :step="0.1" size="large" /><span class="field-unit">s</span></div></label>
          <label><span class="field-label">设备ID</span><div class="field-control field-control--solo"><el-input v-model="deviceId" size="large" /></div></label>
        </div>
        <div class="action-line"><span>低速链路建议仅刷新关键诊断量</span><button type="button" @click="$emit('serialConnect')">测试连接</button><button class="primary-action" type="button" :disabled="communicationApplyBusy" @click="$emit('applyCommunicationSettings')">{{ communicationApplyBusy ? '应用中...' : '应用通信设置' }}</button></div>
      </article>
      <article class="panel-card target-settings">
        <h2>目标参数</h2>
        <div class="form-grid two">
          <label><span class="field-label">目标电压</span><div class="field-control"><el-input-number v-model="targetVoltage" :min="0" :max="80" :step="0.1" size="large" /><span class="field-unit">V</span></div></label>
          <label><span class="field-label">目标电流</span><div class="field-control"><el-input-number v-model="targetCurrent" :min="0" :max="20" :step="0.1" size="large" /><span class="field-unit">A</span></div></label>
          <label><span class="field-label">默认电堆侧风扇</span><div class="field-control"><el-input-number v-model="fanDuty" :min="0" :max="100" size="large" /><span class="field-unit">%</span></div></label>
          <label><span class="field-label">DCDC模式</span><div class="field-control field-control--solo"><el-select v-model="dcdcMode" size="large"><el-option label="恒压模式" value="cv" /></el-select></div></label>
        </div>
        <div class="action-line"><button class="primary-action" type="button" :disabled="targetApplyBusy" @click="$emit('applyTargetSettings')">{{ targetApplyBusy ? '应用中...' : '应用目标参数' }}</button><button type="button" @click="$emit('resetTargetDefaults')">写入默认值</button></div>
      </article>
      <article class="panel-card cloud-settings">
        <h2>云端 / 4G预留 <em>Mode: 未启用</em></h2>
        <div class="form-grid two">
          <label><span class="field-label">API地址</span><div class="field-control field-control--solo"><el-input v-model="apiUrl" size="large" /></div></label>
          <label><span class="field-label">设备编号</span><div class="field-control field-control--solo"><el-input v-model="cloudDeviceId" size="large" /></div></label>
          <label><span class="field-label">上报周期</span><div class="field-control"><el-input-number v-model="cloudPeriod" :min="1" :max="60" size="large" /><span class="field-unit">s</span></div></label>
          <label><span class="field-label">异常确认</span><div class="field-control field-control--solo"><el-select v-model="cloudAck" size="large"><el-option label="异常确认" value="ack" /></el-select></div></label>
        </div>
        <div class="chip-row"><span>MQTT/HTTP预留</span><span class="warn">Token未配置</span></div>
        <button type="button" disabled title="功能待接入">配置云端接入</button>
      </article>
      <article class="panel-card protect-settings">
        <h2>保护阈值<em>修改需二次确认</em></h2>
        <div class="form-grid five">
          <label>电堆过压保护<el-input-number v-model="pileOverVoltage" size="large" />V</label>
          <label>电堆欠压告警<el-input-number v-model="pileLowVoltage" size="large" />V</label>
          <label>温度上限<el-input-number v-model="tempLimit" size="large" />°C</label>
          <label>供氢压力下限<el-input-number v-model="pressureLow" size="large" />kPa</label>
          <label>通信超时<el-input-number v-model="commTimeout" size="large" />s</label>
        </div>
        <div class="action-line"><button class="danger-outline" type="button" disabled title="功能待接入">申请修改</button><button type="button" disabled title="功能待接入">查看当前阈值</button></div>
      </article>
      <article class="panel-card log-policy">
        <h2>日志策略</h2>
        <div class="form-grid four">
          <label><span class="field-label">启动阶段快照</span><div class="field-control"><el-input-number v-model="logStart" size="large" /><span class="field-unit">s</span></div></label>
          <label><span class="field-label">稳态运行快照</span><div class="field-control"><el-input-number v-model="logStable" size="large" /><span class="field-unit">s</span></div></label>
          <label><span class="field-label">故障冻结帧</span><div class="field-control field-control--solo"><el-select v-model="freezeWindow" size="large"><el-option label="前10s / 后30s" value="10-30" /></el-select></div></label>
          <label><span class="field-label">本地日志缓存上限</span><div class="field-control"><el-input-number v-model="cacheHours" size="large" /><span class="field-unit">h</span></div></label>
        </div>
        <div class="action-line"><button class="primary-action" type="button" disabled title="功能待接入">应用日志策略</button><button type="button" disabled title="功能待接入">清理本地缓存</button></div>
      </article>
      <article class="panel-card device-card">
        <h2>设备信息 / 维护</h2>
        <div class="setting-list"><span>设备ID <strong>{{ deviceRuntimeIdText }}</strong></span><span>硬件版本 <strong>HW {{ hardwareVersionDisplayText }}</strong></span><span>软件版本 <strong>SW {{ softwareVersionDisplayText }}</strong></span><span>协议版本 <strong>{{ protocolVersionDisplayText }}</strong></span><span>OTA状态<strong>未升级</strong></span></div>
        <div class="action-line"><button type="button" disabled title="功能待接入">检查OTA</button><button type="button" disabled title="功能待接入">导入固件</button><button class="danger-outline" type="button" disabled title="功能待接入">重启设备</button></div>
      </article>
      <article class="panel-card change-log"><div class="panel-head"><h2>配置变更记录</h2></div><DataTable :rows="configRows" /></article>
    </div>
  </section>
</template>

<script setup lang="ts">
import { ElInput } from 'element-plus/es/components/input/index.mjs';
import { ElInputNumber } from 'element-plus/es/components/input-number/index.mjs';
import { ElOption, ElSelect } from 'element-plus/es/components/select/index.mjs';
import 'element-plus/theme-chalk/base.css';
import 'element-plus/theme-chalk/el-input.css';
import 'element-plus/theme-chalk/el-input-number.css';
import 'element-plus/theme-chalk/el-option.css';
import 'element-plus/theme-chalk/el-popper.css';
import 'element-plus/theme-chalk/el-scrollbar.css';
import 'element-plus/theme-chalk/el-select.css';
import type { TableRow } from '../../../api/types';
import DataTable from './DataTable.vue';

const targetVoltage = defineModel<number>('targetVoltage', { required: true });
const targetCurrent = defineModel<number>('targetCurrent', { required: true });
const pollInterval = defineModel<number>('pollInterval', { required: true });
const baudRate = defineModel<string>('baudRate', { required: true });
const protocol = defineModel<string>('protocol', { required: true });
const serialLink = defineModel<string>('serialLink', { required: true });
const dataBits = defineModel<string>('dataBits', { required: true });
const stopBits = defineModel<string>('stopBits', { required: true });
const deviceId = defineModel<string>('deviceId', { required: true });
const fanDuty = defineModel<number>('fanDuty', { required: true });
const dcdcMode = defineModel<string>('dcdcMode', { required: true });
const apiUrl = defineModel<string>('apiUrl', { required: true });
const cloudDeviceId = defineModel<string>('cloudDeviceId', { required: true });
const cloudPeriod = defineModel<number>('cloudPeriod', { required: true });
const cloudAck = defineModel<string>('cloudAck', { required: true });
const pileOverVoltage = defineModel<number>('pileOverVoltage', { required: true });
const pileLowVoltage = defineModel<number>('pileLowVoltage', { required: true });
const tempLimit = defineModel<number>('tempLimit', { required: true });
const pressureLow = defineModel<number>('pressureLow', { required: true });
const commTimeout = defineModel<number>('commTimeout', { required: true });
const logStart = defineModel<number>('logStart', { required: true });
const logStable = defineModel<number>('logStable', { required: true });
const freezeWindow = defineModel<string>('freezeWindow', { required: true });
const cacheHours = defineModel<number>('cacheHours', { required: true });

defineProps<{
  settingStats: Array<{ label: string; value: string; note: string }>;
  communicationApplyBusy: boolean;
  targetApplyBusy: boolean;
  deviceRuntimeIdText: string;
  hardwareVersionDisplayText: string;
  softwareVersionDisplayText: string;
  protocolVersionDisplayText: string;
  configRows: TableRow[];
}>();

defineEmits<{
  serialConnect: [];
  applyCommunicationSettings: [];
  restoreSettingsDefaults: [];
  applyTargetSettings: [];
  resetTargetDefaults: [];
}>();
</script>
