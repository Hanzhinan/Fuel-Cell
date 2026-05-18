<template>
  <article class="panel-card timeline-card">
    <div class="panel-head timeline-head">
      <h2>事件时间线</h2>
      <label class="timeline-search">
        <el-icon><Search /></el-icon>
        <input v-model="keyword" placeholder="搜索事件 / 错误码" />
      </label>
    </div>
    <div class="event-timeline interactive">
      <button
        v-for="(item, index) in rows"
        :key="item.time + item.type + item.text"
        type="button"
        :class="['event-item', item.tone, activeIndex === index ? 'selected' : '']"
        @mouseenter="activeIndex = index"
        @click="activeIndex = index"
      >
        <time>{{ item.time }}</time><b>{{ item.type }}</b><span>{{ item.text }}</span>
      </button>
      <div v-if="!rows.length" class="empty-note">暂无事件数据</div>
    </div>
    <div class="timeline-footer">
      <span>共 {{ rows.length }} 条事件</span>
      <button type="button" :disabled="rows.length === 0" @click="moveToLatest">
        <el-icon><Position /></el-icon><span>跳至最新</span>
      </button>
    </div>
  </article>
</template>

<script setup lang="ts">
import { ref, watch } from 'vue';
import { ElIcon } from 'element-plus/es/components/icon/index.mjs';
import { Position, Search } from '@element-plus/icons-vue';
import type { TimelineItem } from '../../../api/types';

const keyword = defineModel<string>('keyword', { required: true });
const props = defineProps<{ rows: TimelineItem[] }>();
const activeIndex = ref(0);

const moveToLatest = () => {
  activeIndex.value = Math.max(props.rows.length - 1, 0);
};

watch(
  () => props.rows.length,
  (length) => {
    activeIndex.value = Math.min(activeIndex.value, Math.max(length - 1, 0));
  },
);
</script>
