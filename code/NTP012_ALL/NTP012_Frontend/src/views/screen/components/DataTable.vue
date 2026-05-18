<template>
  <div v-if="!rows.length" class="empty-note">暂无记录</div>
  <table v-else class="data-table">
    <thead>
      <tr><th v-for="key in headers" :key="key">{{ key }}</th></tr>
    </thead>
    <tbody>
      <tr v-for="(row, rowIndex) in rows" :key="rowIndex">
        <td v-for="key in headers" :key="key">
          <span v-if="key === '系统状态'" :class="['state-tag', String(row[key] ?? '').toLowerCase()]">{{ row[key] }}</span>
          <span v-else-if="key === '事件' && row[key] !== '--'" class="event-tag">{{ row[key] }}</span>
          <template v-else>{{ row[key] }}</template>
        </td>
      </tr>
    </tbody>
  </table>
</template>

<script setup lang="ts">
import { computed } from 'vue';
import type { TableRow } from '../../../api/types';

const props = defineProps<{ rows: TableRow[] }>();
const headers = computed(() => (props.rows.length ? Object.keys(props.rows[0] ?? {}) : []));
</script>
