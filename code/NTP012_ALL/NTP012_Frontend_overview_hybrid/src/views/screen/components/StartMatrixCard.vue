<template>
  <article class="panel-card">
    <div class="panel-head"><h2>启动条件矩阵</h2></div>
    <table class="data-table compact-table">
      <thead><tr><th>条件名称</th><th>当前值</th><th>阈值/目标</th><th>结果</th></tr></thead>
      <tbody>
        <tr v-for="row in rows" :key="row.name">
          <td>{{ row.name }}</td><td>{{ row.current }}</td><td>{{ row.target }}</td>
          <td><span :class="['result-pill', row.result]">{{ row.resultText }}</span></td>
        </tr>
      </tbody>
    </table>
  </article>
</template>

<script setup lang="ts">
import type { StartMatrixRow } from '../../../api/types';

defineProps<{ rows: StartMatrixRow[] }>();
</script>
