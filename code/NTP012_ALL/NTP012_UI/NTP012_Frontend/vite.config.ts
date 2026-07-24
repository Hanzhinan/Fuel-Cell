import { defineConfig } from 'vite'
import vue from '@vitejs/plugin-vue'

// https://vite.dev/config/
export default defineConfig({
  plugins: [vue()],
  build: {
    rollupOptions: {
      output: {
        manualChunks(id) {
          const moduleId = id.replace(/\\/g, "/");
          if (!moduleId.includes("node_modules")) return undefined;
          if (moduleId.includes("node_modules/vue") || moduleId.includes("node_modules/@vue")) {
            return "vendor-vue";
          }
          if (moduleId.includes("node_modules/element-plus")) {
            return "vendor-element-plus";
          }
          if (moduleId.includes("node_modules/echarts") || moduleId.includes("node_modules/zrender")) {
            return "vendor-echarts";
          }
          return "vendor";
        },
      },
    },
  },
})
