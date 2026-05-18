<template>
  <aside class="dock-panel">
    <button
      v-for="item in pages"
      :key="item.key"
      class="dock-item"
      :class="{ active: activePage === item.key }"
      type="button"
      @click="$emit('update:activePage', item.key)"
    >
      <AppIcon :name="dockIconMap[item.key]" />
      <span>{{ item.label }}</span>
    </button>
    <button class="dock-collapse" type="button">‹</button>
  </aside>
</template>

<script setup lang="ts">
import type { PageKey, PageTab } from '../../../api/types';
import AppIcon from './AppIcon.vue';

const dockIconMap: Record<PageKey, string> = {
  overview: 'overview',
  diagnostic: 'diagnostic',
  logs: 'logs',
  settings: 'settings',
};

defineProps<{
  pages: PageTab[];
  activePage: PageKey;
}>();

defineEmits<{
  'update:activePage': [value: PageKey];
}>();
</script>
