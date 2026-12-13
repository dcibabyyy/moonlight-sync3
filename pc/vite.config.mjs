import tailwindcss from '@tailwindcss/vite'
import react from '@vitejs/plugin-react'
import { defineConfig } from 'vite'

export default defineConfig({
  plugins: [react(), tailwindcss()],
  base: './',
  build: { target: 'chrome140', rollupOptions: { input: ['index.html', 'handle.html', 'keys.html'] } },
})
