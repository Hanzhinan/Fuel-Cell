<template>
  <section class="settings-page">
    <div class="page-head">
      <div>
        <h1>系统设置</h1>
        <p>把常用参数、联调工具和维护信息压缩在同一工作台内，减少跳转和大面积空白。</p>
      </div>
      <div class="tool-row">
        <button type="button" disabled title="功能待接入">读取设备配置</button>
        <button class="primary" type="button" disabled title="功能待接入">保存到设备</button>
        <button type="button" @click="$emit('restoreSettingsDefaults')">恢复默认</button>
        <button type="button" disabled title="功能待接入">导出配置</button>
        <span class="warn-pill">未保存更改 0</span>
      </div>
    </div>

    <div class="settings-status-rail">
      <article
        v-for="(item, index) in settingStats"
        :key="item.label"
        class="summary-card settings-status-card"
      >
        <i>{{ settingStatIcons[index] ?? 'ID' }}</i>
        <div>
          <span>{{ item.label }}</span>
          <strong>{{ item.value }}</strong>
          <p>{{ item.note }}</p>
        </div>
      </article>
      <article class="summary-card settings-status-card">
        <i>OUT</i>
        <div>
          <span>目标输出/输入</span>
          <strong>{{ targetVoltage.toFixed(1) }} V / {{ targetCurrent.toFixed(1) }} A</strong>
          <p>前端限幅校验</p>
        </div>
      </article>
    </div>

    <div class="settings-layout settings-workbench">
      <article class="panel-card comm-target-card">
        <section class="settings-split">
          <div class="panel-head">
            <div>
              <h2>通信链路</h2>
              <p>低速链路保持一问一答</p>
            </div>
            <div class="segmented">
              <button class="active" type="button">本地串口</button>
              <button type="button">云端/4G</button>
              <button type="button">Mock</button>
            </div>
          </div>
          <div class="form-grid three">
            <label>
              <span class="field-label">协议</span>
              <div class="field-control field-control--solo">
                <el-select v-model="protocol" size="large">
                  <el-option label="Modbus RTU" value="modbus" />
                </el-select>
              </div>
            </label>
            <label>
              <span class="field-label">链路</span>
              <div class="field-control field-control--solo">
                <el-select v-model="serialLink" size="large">
                  <el-option label="串口转485" value="485" />
                </el-select>
              </div>
            </label>
            <label>
              <span class="field-label">波特率</span>
              <div class="field-control field-control--solo">
                <el-select v-model="baudRate" size="large">
                  <el-option label="115200" value="115200" />
                </el-select>
              </div>
            </label>
            <label>
              <span class="field-label">数据位</span>
              <div class="field-control field-control--solo">
                <el-select v-model="dataBits" size="large">
                  <el-option label="8" value="8" />
                </el-select>
              </div>
            </label>
            <label>
              <span class="field-label">停止位</span>
              <div class="field-control field-control--solo">
                <el-select v-model="stopBits" size="large">
                  <el-option label="1" value="1" />
                </el-select>
              </div>
            </label>
            <label>
              <span class="field-label">轮询周期</span>
              <div class="field-control">
                <el-input-number v-model="pollInterval" :min="0.2" :max="5" :step="0.1" size="large" />
                <span class="field-unit">s</span>
              </div>
            </label>
            <label>
              <span class="field-label">设备ID</span>
              <div class="field-control field-control--solo">
                <el-input v-model="deviceId" size="large" />
              </div>
            </label>
          </div>
          <div class="action-line">
            <span>仅刷新关键诊断量可降负载</span>
            <button
              class="primary-action"
              type="button"
              :disabled="communicationApplyBusy"
              @click="$emit('applyCommunicationSettings')"
            >
              {{ communicationApplyBusy ? '应用中...' : '应用通信设置' }}
            </button>
          </div>
        </section>

        <section class="settings-split">
          <div class="panel-head">
            <div>
              <h2>目标输出 / 输入</h2>
              <p>安全边界在前端先拦截</p>
            </div>
          </div>
          <div class="form-grid two">
            <label>
              <span class="field-label">目标输出电压</span>
              <div class="field-control">
                <el-input-number
                  v-model="targetVoltage"
                  :min="targetVoltageMin"
                  :max="targetVoltageMax"
                  :step="0.1"
                  size="large"
                />
                <span class="field-unit">V</span>
              </div>
            </label>
            <label>
              <span class="field-label">输入电流</span>
              <div class="field-control">
                <el-input-number v-model="targetCurrent" :min="0" :max="14" :step="0.1" size="large" />
                <span class="field-unit">A</span>
              </div>
            </label>
            <label>
              <span class="field-label">默认电堆侧风扇</span>
              <div class="field-control">
                <el-input-number v-model="fanDuty" :min="0" :max="100" size="large" />
                <span class="field-unit">%</span>
              </div>
            </label>
            <label>
              <span class="field-label">DCDC 模式</span>
              <div class="field-control field-control--solo">
                <el-select v-model="dcdcMode" size="large">
                  <el-option label="恒压模式" value="cv" />
                </el-select>
              </div>
            </label>
          </div>
          <div class="action-line">
            <button type="button" @click="$emit('resetTargetDefaults')">写入默认值</button>
            <button class="primary-action" type="button" :disabled="targetApplyBusy" @click="$emit('applyTargetSettings')">
              {{ targetApplyBusy ? '应用中...' : '应用目标参数' }}
            </button>
          </div>
        </section>
      </article>

      <article class="panel-card peripheral-test-card">
        <div class="test-card-head">
          <div>
            <h2>外设联调工具</h2>
            <p>紧凑手动测试，不占主页面高度</p>
          </div>
          <div class="test-mode-indicator">
            <span>写入方式</span>
            <strong>0x10 单寄存器</strong>
          </div>
        </div>
        <div class="actuator-grid">
          <section class="actuator-card">
            <div class="actuator-title">
              <b>进氢阀</b>
              <span>命令 {{ debugIntakeValveOpen ? '开' : '关' }}</span>
            </div>
            <div class="actuator-switch">
              <button type="button" :class="{ 'is-on': !debugIntakeValveOpen }" :disabled="debugControlBusy === 'intake'" @click="$emit('debugValveCommand', 'intake', false)">关</button>
              <button type="button" :class="{ 'is-on': debugIntakeValveOpen }" :disabled="debugControlBusy === 'intake'" @click="$emit('debugValveCommand', 'intake', true)">开</button>
            </div>
          </section>
          <section class="actuator-card">
            <div class="actuator-title">
              <b>排气阀</b>
              <span>命令 {{ debugExhaustValveOpen ? '开' : '关' }}</span>
            </div>
            <div class="actuator-switch">
              <button type="button" :class="{ 'is-on': !debugExhaustValveOpen }" :disabled="debugControlBusy === 'exhaust'" @click="$emit('debugValveCommand', 'exhaust', false)">关</button>
              <button type="button" :class="{ 'is-on': debugExhaustValveOpen }" :disabled="debugControlBusy === 'exhaust'" @click="$emit('debugValveCommand', 'exhaust', true)">开</button>
            </div>
          </section>
          <section class="actuator-card actuator-card--wide">
            <div class="actuator-title">
              <b>风扇占空比</b>
              <span>命令 {{ debugFanDuty }}%</span>
            </div>
            <div class="fan-duty-preview">
              <input
                v-model.number="fanDutyDraft"
                class="fan-duty-range"
                type="range"
                min="0"
                max="100"
                step="1"
                aria-label="风扇占空比"
              />
              <strong>{{ fanDutyDraft }}%</strong>
              <button type="button" :disabled="debugControlBusy === 'fanDuty'" @click="$emit('debugFanDutyCommand', fanDutyDraft)">下发</button>
            </div>
          </section>
        </div>
      </article>

      <article class="panel-card device-card">
        <div class="panel-head">
          <div>
            <h2>设备维护</h2>
            <p>只读信息和低频维护操作</p>
          </div>
        </div>
        <div class="setting-list">
          <span>设备 ID <strong>{{ deviceRuntimeIdText }}</strong></span>
          <span>硬件版本 <strong>HW {{ hardwareVersionDisplayText }}</strong></span>
          <span>软件版本 <strong>SW {{ softwareVersionDisplayText }}</strong></span>
          <span>协议版本 <strong>{{ protocolVersionDisplayText }}</strong></span>
        </div>
        <div class="action-line">
          <button class="danger-outline" type="button" disabled title="功能待接入">重启设备</button>
        </div>
      </article>

      <article class="panel-card protect-settings online-calibration-card">
        <div class="panel-head">
          <div>
            <h2>在线标定</h2>
            <p>0x0200~0x020C，写入后立即生效，当前仅保存在 RAM</p>
          </div>
          <div class="head-actions">
            <button
              type="button"
              :disabled="onlineCalibrationBusy !== null"
              @click="$emit('readOnlineCalibration')"
            >
              {{ onlineCalibrationBusy === 'ordinaryRead' ? '读取中...' : '读取参数' }}
            </button>
            <button
              class="primary-action"
              type="button"
              :disabled="onlineCalibrationBusy !== null"
              @click="$emit('applyOnlineCalibration')"
            >
              {{ onlineCalibrationBusy === 'ordinaryWrite' ? '写入中...' : '写入在线参数' }}
            </button>
          </div>
        </div>
        <div class="calibration-groups">
          <section
            v-for="group in onlineCalibrationGroups"
            :key="group.title"
            class="calibration-group"
          >
            <h3>{{ group.title }}</h3>
            <div class="calibration-grid">
              <label v-for="row in group.rows" :key="row.key">
                <span class="field-label">{{ row.label }}</span>
                <div class="field-control">
                  <el-input-number
                    :model-value="row.value"
                    :min="row.min"
                    :max="row.max"
                    :step="row.step"
                    :precision="row.precision"
                    size="large"
                    @update:model-value="$emit('updateOnlineCalibrationValue', row.key, Number($event))"
                  />
                  <span class="field-unit">{{ row.unit }}</span>
                </div>
              </label>
            </div>
          </section>
        </div>
        <div class="action-line">
          <span>前端会先校验欠压/过压/过流等跨参数约束，非法值不下发。</span>
          <button type="button" @click="$emit('resetOnlineCalibrationDefaults')">恢复在线默认值</button>
        </div>
      </article>

      <article class="panel-card purge-calibration">
        <div class="panel-head">
          <div>
            <h2>排气阀 5 档标定</h2>
            <p>0x0220~0x022E，写入时必须一次下发完整 15 个寄存器</p>
          </div>
          <div class="head-actions">
            <button
              type="button"
              :disabled="onlineCalibrationBusy !== null"
              @click="$emit('readPurgeCalibration')"
            >
              {{ onlineCalibrationBusy === 'purgeRead' ? '读取中...' : '读取排气参数' }}
            </button>
            <button
              class="primary-action"
              type="button"
              :disabled="onlineCalibrationBusy !== null"
              @click="$emit('applyPurgeCalibration')"
            >
              {{ onlineCalibrationBusy === 'purgeWrite' ? '写入中...' : '写入排气参数' }}
            </button>
          </div>
        </div>
        <div class="purge-table">
          <div class="purge-row purge-row--head">
            <span>档位</span>
            <span>电流上限</span>
            <span>排气周期</span>
            <span>打开时间</span>
          </div>
          <div v-for="row in purgeCalibrationRows" :key="row.stage" class="purge-row">
            <strong>{{ row.stage }}档</strong>
            <div class="field-control">
              <el-input-number
                :model-value="row.currentLimitA"
                :min="0.1"
                :max="30"
                :step="0.1"
                :precision="1"
                size="large"
                @update:model-value="$emit('updatePurgeCalibrationValue', row.stage, 'currentLimitA', Number($event))"
              />
              <span class="field-unit">A</span>
            </div>
            <div class="field-control">
              <el-input-number
                :model-value="row.periodS"
                :min="1"
                :max="255"
                :step="1"
                size="large"
                @update:model-value="$emit('updatePurgeCalibrationValue', row.stage, 'periodS', Number($event))"
              />
              <span class="field-unit">s</span>
            </div>
            <div class="field-control">
              <el-input-number
                :model-value="row.openTimeS"
                :min="0.1"
                :max="25.5"
                :step="0.1"
                :precision="1"
                size="large"
                @update:model-value="$emit('updatePurgeCalibrationValue', row.stage, 'openTimeS', Number($event))"
              />
              <span class="field-unit">s</span>
            </div>
          </div>
        </div>
        <div class="action-line">
          <span>电流档位需递增；周期和打开时间不能为 0。</span>
        </div>
      </article>

      <article class="panel-card log-policy">
        <div class="panel-head">
          <div>
            <h2>日志策略</h2>
            <p>快照、冻结帧和本地缓存</p>
          </div>
        </div>
        <div class="form-grid two">
          <label>
            <span class="field-label">启动快照</span>
            <div class="field-control">
              <el-input-number v-model="logStart" size="large" />
              <span class="field-unit">s</span>
            </div>
          </label>
          <label>
            <span class="field-label">稳态快照</span>
            <div class="field-control">
              <el-input-number v-model="logStable" size="large" />
              <span class="field-unit">s</span>
            </div>
          </label>
          <label>
            <span class="field-label">故障冻结帧</span>
            <div class="field-control field-control--solo">
              <el-select v-model="freezeWindow" size="large">
                <el-option label="前10s / 后30s" value="10-30" />
              </el-select>
            </div>
          </label>
          <label>
            <span class="field-label">缓存上限</span>
            <div class="field-control">
              <el-input-number v-model="cacheHours" size="large" />
              <span class="field-unit">h</span>
            </div>
          </label>
        </div>
        <div class="action-line">
          <button class="primary-action" type="button" disabled title="功能待接入">应用日志策略</button>
          <button type="button" disabled title="功能待接入">清理本地缓存</button>
        </div>
      </article>

      <article class="panel-card cloud-settings">
        <div class="panel-head">
          <div>
            <h2>云端 / 4G 预留</h2>
            <p>Mode：未启用</p>
          </div>
        </div>
        <div class="form-grid two">
          <label>
            <span class="field-label">API 地址</span>
            <div class="field-control field-control--solo">
              <el-input v-model="apiUrl" size="large" />
            </div>
          </label>
          <label>
            <span class="field-label">设备编号</span>
            <div class="field-control field-control--solo">
              <el-input v-model="cloudDeviceId" size="large" />
            </div>
          </label>
          <label>
            <span class="field-label">上报周期</span>
            <div class="field-control">
              <el-input-number v-model="cloudPeriod" :min="1" :max="60" size="large" />
              <span class="field-unit">s</span>
            </div>
          </label>
          <label>
            <span class="field-label">异常确认</span>
            <div class="field-control field-control--solo">
              <el-select v-model="cloudAck" size="large">
                <el-option label="异常确认" value="ack" />
              </el-select>
            </div>
          </label>
        </div>
        <div class="chip-row">
          <span>MQTT/HTTP 预留</span>
          <span class="warn">Token 未配置</span>
        </div>
      </article>

      <article class="panel-card change-log">
        <div class="panel-head">
          <div>
            <h2>配置变更 / 测试动作记录</h2>
            <p>记录参数修改和外设测试下发，方便联调回溯。</p>
          </div>
          <button type="button" disabled title="功能待接入">导出记录</button>
        </div>
        <DataTable :rows="configRows" />
      </article>
    </div>
  </section>
</template>

<script setup lang="ts">
import { ElInput } from 'element-plus/es/components/input/index.mjs';
import { ElInputNumber } from 'element-plus/es/components/input-number/index.mjs';
import { ElOption, ElSelect } from 'element-plus/es/components/select/index.mjs';
import { ref, watch } from 'vue';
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
const logStart = defineModel<number>('logStart', { required: true });
const logStable = defineModel<number>('logStable', { required: true });
const freezeWindow = defineModel<string>('freezeWindow', { required: true });
const cacheHours = defineModel<number>('cacheHours', { required: true });
const debugIntakeValveOpen = defineModel<boolean>('debugIntakeValveOpen', { required: true });
const debugExhaustValveOpen = defineModel<boolean>('debugExhaustValveOpen', { required: true });
const debugFanDuty = defineModel<number>('debugFanDuty', { required: true });

const settingStatIcons = ['串', 'RTU', 'ID', 'V5'];
const fanDutyDraft = ref(debugFanDuty.value);

watch(debugFanDuty, (value) => {
  fanDutyDraft.value = value;
});

type DebugValveTarget = 'intake' | 'exhaust';
type DebugControlBusy = DebugValveTarget | 'fanDuty' | null;
type OnlineCalibrationBusy = 'ordinaryRead' | 'ordinaryWrite' | 'purgeRead' | 'purgeWrite' | null;
type OnlineCalibrationRow = {
  key: string;
  label: string;
  value: number;
  unit: string;
  min: number;
  max: number;
  step: number;
  precision?: number;
};
type OnlineCalibrationGroup = {
  title: string;
  rows: OnlineCalibrationRow[];
};
type PurgeCalibrationField = 'currentLimitA' | 'periodS' | 'openTimeS';
type PurgeCalibrationRow = {
  stage: number;
  currentLimitA: number;
  periodS: number;
  openTimeS: number;
};

defineProps<{
  settingStats: Array<{ label: string; value: string; note: string }>;
  communicationApplyBusy: boolean;
  targetApplyBusy: boolean;
  debugControlBusy: DebugControlBusy;
  onlineCalibrationBusy: OnlineCalibrationBusy;
  onlineCalibrationGroups: OnlineCalibrationGroup[];
  purgeCalibrationRows: PurgeCalibrationRow[];
  deviceRuntimeIdText: string;
  hardwareVersionDisplayText: string;
  softwareVersionDisplayText: string;
  protocolVersionDisplayText: string;
  configRows: TableRow[];
  targetVoltageMin: number;
  targetVoltageMax: number;
}>();

defineEmits<{
  serialConnect: [];
  applyCommunicationSettings: [];
  restoreSettingsDefaults: [];
  applyTargetSettings: [];
  resetTargetDefaults: [];
  debugValveCommand: [target: DebugValveTarget, open: boolean];
  debugFanDutyCommand: [duty: number];
  readOnlineCalibration: [];
  applyOnlineCalibration: [];
  resetOnlineCalibrationDefaults: [];
  updateOnlineCalibrationValue: [key: string, value: number];
  readPurgeCalibration: [];
  applyPurgeCalibration: [];
  updatePurgeCalibrationValue: [stage: number, field: PurgeCalibrationField, value: number];
}>();
</script>
