// Merge this into the existing /data/settings.js module.exports object.
// Keep the rest of settings.js (especially any credentialSecret) unchanged.
module.exports = {
  contextStorage: {
    default: "memory",
    memory: { module: "memory" },
    influxRetry: {
      module: "localfilesystem",
      config: {
        dir: "/data",
        base: "context-influx-retry",
        cache: false
      }
    }
  }
};
