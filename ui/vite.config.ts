import { defineConfig } from 'vite'

export default defineConfig({
  // Relative URLs, so the page works from the plugin's resource provider
  // as well as from the dev server.
  base: './',

  server: {
    // A Debug build of the plugin looks for the dev server on this port (see
    // Source/PluginEditor.cpp). strictPort makes a clash fail loudly instead
    // of moving to 5174, where the plugin would never find it.
    host: '127.0.0.1',
    port: 5173,
    strictPort: true,
  },

  build: {
    // Flat output with stable names (index.html, index.js, index.css, ...).
    // CMake embeds every file in dist/, and the C++ resource provider finds
    // each one by its name, so there are no folders and no content hashes.
    outDir: 'dist',
    emptyOutDir: true,
    assetsDir: '',
    // Fonts and images are served from the plugin's memory anyway, so keep
    // them as files rather than base64 inside the CSS.
    assetsInlineLimit: 0,
    rolldownOptions: {
      // JUCE's check_native_interop.js uses eval for Android's user scripts.
      // That is JUCE's code, used as shipped, so its warning is dropped here.
      onLog(level, log, handle) {
        if (log.code === 'EVAL' && log.id?.includes('/src/juce/')) return
        handle(level, log)
      },
      output: {
        entryFileNames: '[name].js',
        chunkFileNames: 'chunk-[name].js',
        assetFileNames: '[name].[ext]',
      },
    },
  },
})
