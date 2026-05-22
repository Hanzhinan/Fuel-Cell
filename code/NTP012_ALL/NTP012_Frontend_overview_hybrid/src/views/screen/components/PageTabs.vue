<template>
  <nav class="tab-strip" aria-label="page tabs">
    <button type="button" @click="$emit('update:activePage', 'overview')">首页</button>
    <button
      v-for="item in pages"
      :key="item.key"
      type="button"
      :class="{ active: activePage === item.key }"
      @click="$emit('update:activePage', item.key)"
    >
      {{ item.label }} <span v-if="item.key !== 'overview'">×</span>
    </button>
  </nav>
</template>

<script setup lang="ts">
import type { PageKey, PageTab } from '../../../api/types';

defineProps<{
  pages: PageTab[];
  activePage: PageKey;
}>();

defineEmits<{
  'update:activePage': [value: PageKey];
}>();
</script>
