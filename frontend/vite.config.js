import path from 'node:path'
import react from '@vitejs/plugin-react'
import { defineConfig, loadEnv } from 'vite'

// https://vite.dev/config/
export default defineConfig(({ mode }) => {
  const prefixes = ['VITE_', 'GEMINI_', 'OPENAI_', 'OLLAMA_', 'DEFAULT_']
  const rootEnv = loadEnv(mode, path.resolve(import.meta.dirname, '..'), prefixes)
  const localEnv = loadEnv(mode, import.meta.dirname, prefixes)
  const env = { ...rootEnv, ...localEnv }

  const pick = (viteKey, plainKey, fallback = '') =>
    env[viteKey] || env[plainKey] || fallback

  return {
    plugins: [react()],
    define: {
      'import.meta.env.VITE_GEMINI_API_KEY': JSON.stringify(pick('VITE_GEMINI_API_KEY', 'GEMINI_API_KEY')),
      'import.meta.env.VITE_OPENAI_API_KEY': JSON.stringify(pick('VITE_OPENAI_API_KEY', 'OPENAI_API_KEY')),
      'import.meta.env.VITE_OLLAMA_URL': JSON.stringify(pick('VITE_OLLAMA_URL', 'OLLAMA_URL', 'http://localhost:11434')),
      'import.meta.env.VITE_DEFAULT_PROVIDER': JSON.stringify(pick('VITE_DEFAULT_PROVIDER', 'DEFAULT_PROVIDER', 'gemini')),
      'import.meta.env.VITE_DEFAULT_MODEL': JSON.stringify(pick('VITE_DEFAULT_MODEL', 'DEFAULT_MODEL', '')),
    },
    server: {
      port: 5173,
      proxy: {
        '/api': {
          target: 'http://127.0.0.1:8000',
          changeOrigin: true,
          rewrite: (p) => p.replace(/^\/api/, ''),
        },
      },
    },
  }
})
