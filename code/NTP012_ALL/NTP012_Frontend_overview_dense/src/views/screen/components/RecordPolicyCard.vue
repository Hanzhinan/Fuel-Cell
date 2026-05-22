<template>
  <article class="panel-card record-policy-card">
    <div class="panel-head record-policy-head">
      <div class="head-with-icon"><span class="head-icon blue"><el-icon><CollectionTag /></el-icon></span><h2>记录策略</h2></div>
    </div>
    <div class="setting-list">
      <span v-for="row in rows" :key="row[0]">{{ row[0] }}<strong>{{ row[1] }}</strong></span>
    </div>
  </article>
</template>

<script setup lang="ts">
import { computed } from 'vue';
import { ElIcon } from 'element-plus/es/components/icon/index.mjs';
import { CollectionTag } from '@element-plus/icons-vue';

const props = defineProps<{
  logStart: number;
  logStable: number;
  freezeWindow: string;
}>();

const rows = computed(() => [
  ['启动阶段', props.logStart + 's'],
  ['稳态运行', props.logStable + 's'],
  ['故障阶段', props.freezeWindow === '10-30' ? '0.5s' : props.freezeWindow],
  ['最大保存', '24h'],
  ['本地缓存', '正常'],
  ['上传策略', '关键事件'],
]);
</script>
